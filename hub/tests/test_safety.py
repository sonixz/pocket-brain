"""Static guard: no code path in the package can reach hardware or another process.

The Hub's later loops will add a real executor behind explicit owner decisions.
Until then this test fails if any module imports a way to run programs, open a
serial port, load native code, or listen anywhere but 127.0.0.1.
"""

from __future__ import annotations

import ast
import re
import unittest
from pathlib import Path

PACKAGE = Path(__file__).resolve().parents[1] / "pocket_hub"
REPO = PACKAGE.parents[1]
WEB_TEXT = {".html", ".js", ".mjs", ".css", ".svg", ".txt"}
WEB_FONT = "Ubuntu[wdth,wght].ttf"

FORBIDDEN_MODULES = {
    "serial",
    "esptool",
    "espefuse",
    "espsecure",
    "ctypes",
    "cffi",
    "multiprocessing",
    "pty",
    "usb",
    "webbrowser",
}
# The registry is read in one module only, and only with these names: no write, no delete, no
# remote registry, no other hive. See pocket_hub/usb.py.
REGISTRY_MODULE = "usb.py"
REGISTRY_NAMES = {
    "OpenKey",
    "EnumKey",
    "EnumValue",
    "QueryValueEx",
    "HKEY_LOCAL_MACHINE",
    "KEY_READ",
    "HKEYType",
}
# A program is started from one module only (D-065): esptool, with fixed argument lists, no shell.
PROCESS_MODULE = "esptool_exec.py"
ESPTOOL_COMMANDS = {"flash-id", "read-flash", "write-flash", "verify-flash", "version"}
# No string the executor builds may name one of these esptool commands or options.
NEVER_IN_AN_ARGUMENT = (
    "erase",
    "efuse",
    "burn",
    "write-mem",
    "write-flash-status",
    "load-ram",
    "--force",
    "no-stub",
)
NEVER_IN_THE_CODE = ("shell=True", "os.system", "Popen", "check_output")
# The network is reached from one module only, with urllib over HTTPS, and only GitHub's hosts.
# See pocket_hub/releases.py. No other module may import a network library.
NETWORK_MODULE = "releases.py"
NETWORK_IMPORTS = {"urllib.request", "urllib.error"}
# Loop 025 (D-074): the reader over Wi-Fi, from one module, private addresses only, pinned HTTPS.
MCP_MODULE = "mcp_link.py"
MCP_IMPORTS = {"socket", "ssl", "http.client"}
# Loop 025 (D-075): native code in one module only, to ask Windows (DPAPI) to protect a secret.
NATIVE_MODULE = "secret_store.py"
NATIVE_NAMES = {
    "Structure",
    "POINTER",
    "c_char",
    "windll",
    "create_string_buffer",
    "cast",
    "byref",
    "string_at",
    "wintypes",
    "DWORD",
    "crypt32",
    "kernel32",
    "CryptProtectData",
    "CryptUnprotectData",
    "LocalFree",
}
NETWORK_ROOTS = {"socket", "ssl", "http", "urllib", "ftplib", "smtplib", "telnetlib", "xmlrpc", "asyncio"}
ALLOWED_ELSEWHERE = {"http.server", "http", "http.cookies", "urllib.parse"}
# server.py serves on 127.0.0.1 and imports socket only to refuse a shared port (SO_EXCLUSIVEADDRUSE).
SERVER_SOCKET = ("server.py", "socket")
EXPECTED_HOSTS = {
    "api.github.com",
    "github.com",
    "objects.githubusercontent.com",
    "release-assets.githubusercontent.com",
}
FORBIDDEN_CALLS = {
    ("os", "system"),
    ("os", "popen"),
    ("os", "startfile"),
    ("os", "fork"),
    ("os", "kill"),
}
FORBIDDEN_PREFIX_CALLS = (("os", "exec"), ("os", "spawn"))
FORBIDDEN_TEXT = (
    "0.0.0.0",  # noqa: S104 (the text this test forbids)
    "INADDR_ANY",
    "'::'",
    '"::"',
)


def python_files() -> list[Path]:
    return sorted(PACKAGE.rglob("*.py"))


class SafetyTests(unittest.TestCase):
    def test_package_found(self) -> None:
        self.assertGreaterEqual(len(python_files()), 5)

    def test_no_forbidden_import(self) -> None:
        for path in python_files():
            tree = ast.parse(path.read_text(encoding="utf-8"), filename=str(path))
            for node in ast.walk(tree):
                names: list[str] = []
                if isinstance(node, ast.Import):
                    names = [a.name for a in node.names]
                elif isinstance(node, ast.ImportFrom) and node.module and node.level == 0:
                    names = [node.module]
                elif (
                    isinstance(node, ast.Call)
                    and isinstance(node.func, ast.Name)
                    and node.func.id in {"__import__", "exec", "eval"}
                ):
                    self.fail(f"{path.name}:{getattr(node, "lineno", 0)}: {node.func.id}()")
                for name in names:
                    if name == "subprocess":
                        self.assertEqual(
                            path.name, PROCESS_MODULE, f"{path.name}: subprocess outside {PROCESS_MODULE}"
                        )
                        self.assertIsInstance(
                            node, ast.Import, "import subprocess, never from subprocess import"
                        )
                        continue
                    if name == "winreg":
                        self.assertEqual(
                            path.name, REGISTRY_MODULE, f"{path.name}: winreg outside {REGISTRY_MODULE}"
                        )
                        self.assertIsInstance(node, ast.Import, "import winreg, never from winreg import")
                        continue
                    if name.split(".")[0] == "ctypes" and path.name == NATIVE_MODULE:
                        continue  # D-075: DPAPI only, held by test_native_code_only_asks_windows_to_protect
                    self.assertNotIn(
                        name.split(".")[0], FORBIDDEN_MODULES, f"{path.name}:{getattr(node, "lineno", 0)}"
                    )
                    self.assertNotEqual(name, "importlib", f"{path.name}:{getattr(node, "lineno", 0)}")

    def test_no_forbidden_call(self) -> None:
        for path in python_files():
            tree = ast.parse(path.read_text(encoding="utf-8"), filename=str(path))
            for node in ast.walk(tree):
                if isinstance(node, ast.Attribute) and isinstance(node.value, ast.Name):
                    pair = (node.value.id, node.attr)
                    self.assertNotIn(pair, FORBIDDEN_CALLS, f"{path.name}:{getattr(node, "lineno", 0)}")
                    for mod, prefix in FORBIDDEN_PREFIX_CALLS:
                        self.assertFalse(
                            pair[0] == mod and pair[1].startswith(prefix),
                            f"{path.name}:{getattr(node, "lineno", 0)}",
                        )

    def test_registry_is_only_read(self) -> None:
        tree = ast.parse((PACKAGE / REGISTRY_MODULE).read_text(encoding="utf-8"))
        used = {
            node.attr
            for node in ast.walk(tree)
            if isinstance(node, ast.Attribute)
            and isinstance(node.value, ast.Name)
            and node.value.id == "winreg"
        }
        self.assertTrue(used, "the registry module reads through winreg")
        self.assertLessEqual(
            used, REGISTRY_NAMES, f"unexpected registry calls: {sorted(used - REGISTRY_NAMES)}"
        )
        # No file of any kind is opened there: a COM port is opened like a file (\\.\COM5).
        calls = {
            node.func.id
            for node in ast.walk(tree)
            if isinstance(node, ast.Call) and isinstance(node.func, ast.Name)
        }
        self.assertNotIn("open", calls)
        for path in python_files():
            text = path.read_text(encoding="utf-8")
            self.assertNotIn("\\\\.\\", text, f"{path.name}: a device path")
            self.assertNotIn("os.open", text, path.name)

    def test_programs_only_esptool_and_only_known_commands(self) -> None:
        text = (PACKAGE / PROCESS_MODULE).read_text(encoding="utf-8")
        tree = ast.parse(text)
        used = {
            node.attr
            for node in ast.walk(tree)
            if isinstance(node, ast.Attribute)
            and isinstance(node.value, ast.Name)
            and node.value.id == "subprocess"
        }
        self.assertEqual(used, {"run", "TimeoutExpired"})
        for call in ast.walk(tree):
            if (
                isinstance(call, ast.Call)
                and isinstance(call.func, ast.Attribute)
                and call.func.attr == "run"
                and isinstance(call.func.value, ast.Name)
                and call.func.value.id == "subprocess"
            ):
                shell = [k for k in call.keywords if k.arg == "shell"]
                self.assertTrue(
                    shell and isinstance(shell[0].value, ast.Constant) and shell[0].value.value is False
                )
        commands = {
            node.value
            for node in ast.walk(tree)
            if (
                isinstance(node, ast.Constant)
                and isinstance(node.value, str)
                and node.value.endswith("-flash")
            )
            or (isinstance(node, ast.Constant) and node.value in {"flash-id", "version"})
        }
        self.assertLessEqual(commands, ESPTOOL_COMMANDS)
        docstrings = {
            id(node.body[0].value)
            for node in ast.walk(tree)
            if isinstance(node, ast.Module | ast.ClassDef | ast.FunctionDef)
            and node.body
            and isinstance(node.body[0], ast.Expr)
            and isinstance(node.body[0].value, ast.Constant)
        }
        strings = [
            node.value.lower()
            for node in ast.walk(tree)
            if isinstance(node, ast.Constant) and isinstance(node.value, str) and id(node) not in docstrings
        ]
        for needle in NEVER_IN_AN_ARGUMENT:
            self.assertFalse([t for t in strings if needle in t], needle)
        for needle in NEVER_IN_THE_CODE:
            self.assertNotIn(needle, text, needle)

    def test_network_only_in_the_releases_module(self) -> None:
        for path in python_files():
            tree = ast.parse(path.read_text(encoding="utf-8"), filename=str(path))
            for node in ast.walk(tree):
                if isinstance(node, ast.Import):
                    names = [a.name for a in node.names]
                elif isinstance(node, ast.ImportFrom) and node.module and node.level == 0:
                    names = [node.module]
                else:
                    continue
                for name in names:
                    if name.split(".")[0] not in NETWORK_ROOTS or name in ALLOWED_ELSEWHERE:
                        continue
                    if (path.name, name) == SERVER_SOCKET:
                        continue
                    if path.name == MCP_MODULE and name in MCP_IMPORTS:
                        continue
                    where = f"{path.name}:{node.lineno}: {name}"
                    self.assertEqual(path.name, NETWORK_MODULE, where)
                    self.assertIn(name, NETWORK_IMPORTS, where)

    def test_native_code_only_asks_windows_to_protect(self) -> None:
        """D-075: ctypes in secret_store.py only, and only DPAPI's two calls and LocalFree."""
        tree = ast.parse((PACKAGE / NATIVE_MODULE).read_text(encoding="utf-8"))
        used = {n.attr for n in ast.walk(tree) if isinstance(n, ast.Attribute)}
        native = {n for n in used if n[:1].isupper() or n in {"windll", "cast", "byref", "string_at"}}
        allowed_self = {"Blob"}
        self.assertLessEqual(
            native - allowed_self, NATIVE_NAMES, sorted(native - NATIVE_NAMES - allowed_self)
        )
        text = (PACKAGE / NATIVE_MODULE).read_text(encoding="utf-8")
        for needle in ("LoadLibrary", "CDLL", "WinDLL(", "oledll", "advapi32", "ntdll", "user32"):
            self.assertNotIn(needle, text)

    def test_the_reader_link_reaches_only_the_home_network(self) -> None:
        """D-074: mcp_link.py dials private IPv4 addresses only, pins the key, knows four requests."""
        from pocket_hub import mcp_link

        self.assertEqual(mcp_link.PATHS, ("/.well-known/pocket-brain", "/pair", "/mcp"))
        self.assertEqual(
            [str(n) for n in mcp_link._NETWORKS],
            ["10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16", "169.254.0.0/16"],
        )
        text = (PACKAGE / MCP_MODULE).read_text(encoding="utf-8")
        for needle in ("print(", "logging", "log_message", "PUT", "DELETE", "PATCH"):
            self.assertNotIn(needle, text)
        for path in python_files():
            if path.name in {MCP_MODULE, "reader_mcp.py"}:
                continue
            self.assertNotIn("PinnedHttps", path.read_text(encoding="utf-8"), path.name)

    def test_releases_reach_only_github_and_only_read(self) -> None:
        from pocket_hub import releases

        self.assertEqual(set(releases.ALLOWED_HOSTS), EXPECTED_HOSTS)
        text = (PACKAGE / NETWORK_MODULE).read_text(encoding="utf-8")
        for verb in ('method="POST"', 'method="PUT"', 'method="PATCH"', 'method="DELETE"', "data="):
            self.assertNotIn(verb, text)
        self.assertIn('method="GET"', text)
        # No token is ever sent: the catalogue reads public releases without an account.
        for needle in ("Authorization", "GITHUB_TOKEN", "GH_TOKEN", "token"):
            self.assertNotIn(needle, text)

    def test_no_wildcard_address(self) -> None:
        for path in python_files():
            text = path.read_text(encoding="utf-8")
            for needle in FORBIDDEN_TEXT:
                self.assertNotIn(needle, text, path.name)

    def test_bind_address_is_the_loopback_constant(self) -> None:
        from pocket_hub import server

        self.assertEqual(server.HOST, "127.0.0.1")
        tree = ast.parse((PACKAGE / "server.py").read_text(encoding="utf-8"))
        assigns = [
            n
            for n in ast.walk(tree)
            if isinstance(n, ast.Assign)
            and any(isinstance(t, ast.Name) and t.id == "HOST" for t in n.targets)
        ]
        self.assertEqual(len(assigns), 1, "HOST is assigned exactly once")

    def test_only_dry_run_executor(self) -> None:
        from pocket_hub import operations

        executors = [
            name
            for name, obj in vars(operations).items()
            if isinstance(obj, type) and name.endswith("Executor") and name != "Executor"
        ]
        self.assertEqual(executors, ["DryRunExecutor"])

    def test_the_page_never_reaches_a_real_esptool(self) -> None:
        """Only cli.py builds the runner that starts esptool (D-065, Loop 020). Since Loop 024 (D-070)
        it hands one to « My device » too; the page's simulated flows never get it."""
        allowed = {"esptool_exec.py", "hardware.py", "cli.py"}
        for path in python_files():
            tree = ast.parse(path.read_text(encoding="utf-8"), filename=str(path))
            names = {n.id for n in ast.walk(tree) if isinstance(n, ast.Name)}
            names |= {a.name for n in ast.walk(tree) if isinstance(n, ast.ImportFrom) for a in n.names}
            if "SubprocessRunner" in names:
                self.assertIn(path.name, allowed, path.name)
        flow = (PACKAGE / "backup_flow.py").read_text(encoding="utf-8")
        self.assertNotIn("subprocess", flow.split('"""', 2)[-1])

    def test_the_page_reaches_the_real_reader_only_through_my_device(self) -> None:
        """Loop 024 (D-070): identify and backup only, a runner handed in, never built there."""
        from pocket_hub import mydevice

        self.assertEqual(mydevice.BUILT, ("identify", "backup", "flash_app", "restore"))
        self.assertEqual(mydevice.WRITES, ("flash_app", "restore"))  # Loop 025, behind the lock (D-072)
        text = (PACKAGE / "mydevice.py").read_text(encoding="utf-8")
        tree = ast.parse(text)
        imported = {a.name for n in ast.walk(tree) if isinstance(n, ast.ImportFrom) for a in n.names}
        imported |= {a.name for n in ast.walk(tree) if isinstance(n, ast.Import) for a in n.names}
        self.assertNotIn("SubprocessRunner", imported)
        self.assertNotIn("subprocess", imported)
        code = text.split('"""', 2)[-1]
        for pattern in (r"write-flash", r"verify-flash", r"\berase", r"\befuse", r"SimulatedEsptool"):
            self.assertIsNone(re.search(pattern, code, re.IGNORECASE), pattern)
        for name in ("backup_flow.py", "server.py", "operations.py"):
            other = (PACKAGE / name).read_text(encoding="utf-8")
            self.assertNotIn("SubprocessRunner", other, name)
        flow = (PACKAGE / "backup_flow.py").read_text(encoding="utf-8")
        self.assertNotIn("mydevice", flow)  # the rehearsals never reach the real reader's module

    def test_frontend_holds_no_key(self) -> None:
        web = PACKAGE / "web"
        files = sorted(path for path in web.rglob("*") if path.is_file())
        self.assertIn(web / "index.html", files)
        for path in files:
            if path.suffix not in WEB_TEXT:
                # The one file that is not text: the typeface, checked below.
                self.assertEqual(path.relative_to(web).as_posix(), f"fonts/{WEB_FONT}")
                continue
            text = path.read_text(encoding="utf-8").lower()
            for needle in (
                "sk-",
                "api_key",
                "apikey",
                "openai",
                "anthropic",
                "bearer",
                "localstorage",
                "sessionstorage",
                "indexeddb",
                "document.cookie",
            ):
                self.assertNotIn(needle, text, f"{path.name}: {needle}")

    def test_typeface_is_the_projects_own_unmodified(self) -> None:
        """The Ubuntu Font Licence asks that a changed font change its name: ours is not changed."""
        ours = PACKAGE / "web" / "fonts" / WEB_FONT
        self.assertTrue((ours.parent / "LICENCE.txt").is_file())
        reference = REPO / "tools" / "pbmock" / "fonts" / WEB_FONT
        if not reference.is_file():
            self.skipTest("the Hub is used outside the Pocket Brain repository")
        self.assertEqual(ours.read_bytes(), reference.read_bytes())
        self.assertEqual(
            (ours.parent / "LICENCE.txt").read_bytes(), (reference.parent / "LICENCE.txt").read_bytes()
        )

    def test_page_scripts_send_nothing_but_to_their_own_server(self) -> None:
        """The page talks to its server through one function, and to nothing else."""
        web = PACKAGE / "web"
        scripts = {path.name: path.read_text(encoding="utf-8") for path in web.glob("*.js")}
        scripts.update({path.name: path.read_text(encoding="utf-8") for path in web.glob("*.mjs")})
        self.assertEqual(sorted(scripts), ["app.js", "core.mjs", "strings.mjs"])
        for name, text in scripts.items():
            for needle in (
                "XMLHttpRequest",
                "WebSocket",
                "EventSource",
                "sendBeacon",
                "navigator.usb",
                "navigator.serial",
                "navigator.bluetooth",
                "navigator.hid",
                "eval(",
                "new Function",
                "innerHTML",
                "outerHTML",
                "insertAdjacentHTML",
                "document.write",
                "import(",
            ):
                self.assertNotIn(needle, text, f"{name}: {needle}")
        self.assertEqual(scripts["app.js"].count("fetch("), 1, "one way out, in api()")
        self.assertNotIn("fetch(", scripts["core.mjs"] + scripts["strings.mjs"])


if __name__ == "__main__":
    unittest.main()
