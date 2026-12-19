#!/usr/bin/env python3
"""Replays the reader's MCP contract over HTTPS, with the reader's key pinned.

The contract is contracts/reader-mcp/1/: `contract.json` (the facts) and
`fixtures/*.json` (the exchanges). This probe plays every exchange against a
server and says, step by step, whether the server answers as the reader does.

Against the simulator, which serves the reader's own code (the default in
`make e2e`):

    python3 test/e2e/reader_mcp_contract.py --pbsim build/host/pbsim --with-refused-writes

Against another server on this computer, such as a mock of the reader:

    python3 test/e2e/reader_mcp_contract.py --base https://127.0.0.1:18765 \\
        --pin 'sha256//…' --device-cmd './my-mock-device'

`--device-cmd` is run with one argument for each thing the owner does on the
reader in a fixture (`pair`, `approve`, `deny`, `revoke:<token id>`); for `pair`
the last line it prints is taken as the pairing code. Without it, fixtures that
need the owner are skipped and reported as skipped, never as passed.

What the probe refuses to do:
  - talk to anything but this computer (127.0.0.1, ::1, localhost): it is a tool
    for simulators and mocks, not a client for a reader;
  - send one byte of a request before the server's key matched the pin;
  - call a tool that can write, even to see it refused, unless
    --with-refused-writes is given (the fixtures mark those steps `"writes": true`);
  - print a token, a pairing code or a certificate: learned values are shown by
    name only.

Python's standard library only. Exit code 0 when every step played matched.
"""
import argparse
import base64
import glob
import hashlib
import json
import os
import re
import socket
import ssl
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
DEFAULT_CONTRACT = os.path.join(ROOT, "contracts", "reader-mcp", "1")
FIXTURE_SCHEMA = "pocket-brain-reader-mcp-fixture/1"
LOOPBACK = {"127.0.0.1", "::1", "localhost"}
PLACEHOLDER = re.compile(r"\{\{([a-z_]+)\}\}")
SECRET_SHAPE = re.compile(r"pbt_[A-Za-z0-9_-]+")


class ProbeError(Exception):
    """Something the probe itself cannot do (not a contract mismatch)."""


class PinMismatch(ProbeError):
    """The server's key is not the pinned one: nothing was sent."""


# ---- TLS: the pin is the SHA-256 of the certificate's SubjectPublicKeyInfo ----------


def _der_item(data, offset):
    """(tag, start of content, end of content) of the DER item at `offset`."""
    if offset + 2 > len(data):
        raise ProbeError("certificate: truncated DER")
    tag = data[offset]
    length = data[offset + 1]
    start = offset + 2
    if length & 0x80:
        count = length & 0x7F
        if count == 0 or count > 4 or start + count > len(data):
            raise ProbeError("certificate: bad DER length")
        length = int.from_bytes(data[start:start + count], "big")
        start += count
    end = start + length
    if end > len(data):
        raise ProbeError("certificate: DER item runs past the end")
    return tag, start, end


def spki_pin(certificate_der):
    """Base64 SHA-256 of the SubjectPublicKeyInfo, as curl's --pinnedpubkey computes it.

    Certificate ::= SEQUENCE { tbsCertificate SEQUENCE { [0] version OPTIONAL,
    serialNumber, signature, issuer, validity, subject, subjectPublicKeyInfo, ... } ... }
    """
    tag, start, _ = _der_item(certificate_der, 0)
    if tag != 0x30:
        raise ProbeError("certificate: not a SEQUENCE")
    tag, offset, tbs_end = _der_item(certificate_der, start)
    if tag != 0x30:
        raise ProbeError("certificate: no tbsCertificate")
    tag, _, end = _der_item(certificate_der, offset)
    if tag == 0xA0:  # explicit version
        offset = end
    for _ in range(5):  # serialNumber, signature, issuer, validity, subject
        _, _, offset = _der_item(certificate_der, offset)
    tag, _, end = _der_item(certificate_der, offset)
    if tag != 0x30 or end > tbs_end:
        raise ProbeError("certificate: no subjectPublicKeyInfo")
    return base64.b64encode(hashlib.sha256(certificate_der[offset:end]).digest()).decode("ascii")


def normal_pin(text):
    """'sha256//<base64>' or bare base64 or URL-safe base64 -> standard base64."""
    pin = text.strip()
    if pin.startswith("sha256//"):
        pin = pin[len("sha256//"):]
    pin = pin.replace("-", "+").replace("_", "/")
    pin += "=" * (-len(pin) % 4)
    try:
        raw = base64.b64decode(pin, validate=True)
    except ValueError as error:
        raise ProbeError("the pin is not base64") from error
    if len(raw) != 32:
        raise ProbeError("the pin is not a SHA-256")
    return base64.b64encode(raw).decode("ascii")


def https_request(host, port, pin, method, path, headers, body, timeout=10.0):
    """One request on its own connection. Returns (status, {lowercase header: value}, body).

    The certificate chain is not checked against any authority: the reader's
    certificate is self-signed. The key is checked against the pin instead, after
    the handshake and before anything is sent.
    """
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    context.check_hostname = False
    context.verify_mode = ssl.CERT_NONE
    context.minimum_version = ssl.TLSVersion.TLSv1_2
    raw = socket.create_connection((host, port), timeout=timeout)
    try:
        with context.wrap_socket(raw, server_hostname=None) as tls:
            if spki_pin(tls.getpeercert(binary_form=True)) != pin:
                raise PinMismatch("the server's key does not match the pin; nothing was sent")
            lines = [f"{method} {path} HTTP/1.1", f"Host: {host}:{port}", "Connection: close"]
            names = {name.lower() for name in headers}
            if body is not None and "content-length" not in names:
                lines.append(f"Content-Length: {len(body)}")
            lines += [f"{name}: {value}" for name, value in headers.items()]
            tls.sendall(("\r\n".join(lines) + "\r\n\r\n").encode("latin-1") + (body or b""))
            data = b""
            while b"\r\n\r\n" not in data:
                chunk = tls.recv(65536)
                if not chunk:
                    break
                data += chunk
            head, _, rest = data.partition(b"\r\n\r\n")
            head_lines = head.decode("latin-1").split("\r\n")
            parts = head_lines[0].split(" ", 2)
            if len(parts) < 2 or not parts[1].isdigit():
                raise ProbeError(f"not an HTTP answer: {head_lines[0][:60]!r}")
            answer_headers = {}
            for line in head_lines[1:]:
                name, _, value = line.partition(":")
                answer_headers[name.strip().lower()] = value.strip()
            length = answer_headers.get("content-length")
            while length is None or len(rest) < int(length):
                try:
                    chunk = tls.recv(65536)
                except (ssl.SSLError, ConnectionError):
                    break  # the server closed without a TLS goodbye
                if not chunk:
                    break
                rest += chunk
            return int(parts[1]), answer_headers, rest if length is None else rest[:int(length)]
    finally:
        raw.close()


# ---- Placeholders and matching -------------------------------------------------------


class Known:
    """Values learned from earlier answers, by name."""

    def __init__(self):
        self.values = {}

    def fill(self, value):
        """A request value with every {{name}} replaced by what was learned."""
        if isinstance(value, str):
            def known(match):
                name = match.group(1)
                if name not in self.values:
                    raise ProbeError(f"the fixture uses {{{{{name}}}}} before any answer gave it")
                return self.values[name]
            return PLACEHOLDER.sub(known, value)
        if isinstance(value, list):
            return [self.fill(item) for item in value]
        if isinstance(value, dict):
            return {key: self.fill(item) for key, item in value.items()}
        return value

    def hide(self, text):
        """`text` safe to print: learned values by name, anything token-shaped removed."""
        for name, value in sorted(self.values.items(), key=lambda item: -len(item[1])):
            if len(value) >= 6:
                text = text.replace(value, "{{" + name + "}}")
        return SECRET_SHAPE.sub("pbt_<hidden>", text)


def match(expected, actual, known, where, problems):
    """Checks `actual` against `expected`; learns {{names}}; appends what differs."""
    if isinstance(expected, dict):
        if not isinstance(actual, dict):
            problems.append(f"{where}: expected an object, got {type(actual).__name__}")
            return
        for key, value in expected.items():
            if key == "$absent":
                for name in value:
                    if name in actual:
                        problems.append(f"{where}.{name}: must not be there")
            elif key not in actual:
                problems.append(f"{where}.{key}: missing")
            else:
                match(value, actual[key], known, f"{where}.{key}", problems)
    elif isinstance(expected, list):
        if not isinstance(actual, list) or len(actual) != len(expected):
            size = len(actual) if isinstance(actual, list) else type(actual).__name__
            problems.append(f"{where}: expected a list of {len(expected)}, got {size}")
            return
        for index, value in enumerate(expected):
            match(value, actual[index], known, f"{where}[{index}]", problems)
    elif isinstance(expected, str) and PLACEHOLDER.search(expected):
        if not isinstance(actual, str):
            problems.append(f"{where}: expected a text, got {type(actual).__name__}")
            return
        pattern, names, last = "", [], 0
        for found in PLACEHOLDER.finditer(expected):
            pattern += re.escape(expected[last:found.start()])
            name = found.group(1)
            if name in known.values:
                pattern += re.escape(known.values[name])
            elif name == "any":
                pattern += "(?:.+?)"
            else:
                pattern += "(.+?)"
                names.append(name)
            last = found.end()
        pattern += re.escape(expected[last:])
        found = re.fullmatch(pattern, actual, re.S)
        if not found:
            problems.append(f"{where}: expected {expected!r}, got {known.hide(repr(actual))}")
            return
        for name, value in zip(names, found.groups()):
            known.values[name] = value
    elif isinstance(expected, bool) or isinstance(actual, bool):
        if expected is not actual:
            problems.append(f"{where}: expected {expected!r}, got {known.hide(repr(actual))}")
    elif expected != actual:
        problems.append(f"{where}: expected {expected!r}, got {known.hide(repr(actual))}")


# ---- The owner's side: what happens on the reader ------------------------------------


class SimDevice:
    """One pbsim per fixture; its terminal plays the reader's screen and keys."""

    def __init__(self, pbsim, work, port, card, clock):
        os.makedirs(os.path.join(work, "card"))
        for path, content in card.items():
            target = os.path.join(work, "card", *path.split("/"))
            os.makedirs(os.path.dirname(target), exist_ok=True)
            with open(target, "w", encoding="utf-8", newline="") as note:
                note.write(content)
        self.log_path = os.path.join(work, "pbsim.log")
        self.log = open(self.log_path, "w", encoding="utf-8")
        command = [pbsim, "--port", str(port), "--card", os.path.join(work, "card"),
                   "--state", os.path.join(work, "tokens.json")]
        if clock:
            command += ["--clock", clock]
        self.process = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=self.log,
                                        stderr=subprocess.STDOUT, text=True)
        self.wait_for(r"type `help`")
        self.pin = normal_pin(self.wait_for(r"certificate pin (sha256//[A-Za-z0-9+/=]+)"))

    def text(self):
        with open(self.log_path, encoding="utf-8") as log:
            return log.read()

    def wait_for(self, pattern, more_than=0, seconds=10.0):
        # A steady clock: the time of day can jump (it does under WSL), and a wait must not.
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            found = re.findall(pattern, self.text())
            if len(found) > more_than:
                return found[-1]
            if self.process.poll() is not None:
                break
            time.sleep(0.02)
        raise ProbeError(f"the simulator never printed {pattern!r}")

    def act(self, action, known):
        """Does one thing the owner does on the reader, and waits until it is done."""
        confirmations = {"pair": r"Pairing open for \d+ s\. Code: ([A-Z2-7]{8})",
                         "approve": r"\[device\] Approved ", "deny": r"\[device\] Denied\.",
                         "revoke": r"\[device\] Revoked "}
        verb, _, argument = action.partition(":")
        if verb not in confirmations:
            raise ProbeError(f"unknown device action {action!r}")
        before = len(re.findall(confirmations[verb], self.text()))
        self.process.stdin.write((verb + " " + known.fill(argument)).strip() + "\n")
        self.process.stdin.flush()
        shown = self.wait_for(confirmations[verb], more_than=before)
        if verb == "pair":
            known.values["code"] = shown

    def close(self):
        try:
            self.process.stdin.write("quit\n")
            self.process.stdin.flush()
            self.process.wait(timeout=5)
        except (OSError, subprocess.TimeoutExpired):
            self.process.kill()
            self.process.wait()
        self.log.close()


class CommandDevice:
    """Another server's owner side: a command the tester gives, run once per action."""

    def __init__(self, command):
        self.command = command

    def act(self, action, known):
        done = subprocess.run([self.command, known.fill(action)], capture_output=True, text=True,
                              timeout=30, check=False)
        if done.returncode != 0:
            raise ProbeError(f"--device-cmd failed for {action.partition(':')[0]!r}")
        if action == "pair":
            lines = [line.strip() for line in done.stdout.splitlines() if line.strip()]
            if not lines:
                raise ProbeError("--device-cmd printed no pairing code for 'pair'")
            known.values["code"] = lines[-1]


# ---- Playing a fixture ----------------------------------------------------------------


class Result:
    def __init__(self):
        self.passed = 0
        self.failed = 0
        self.skipped = 0
        self.tools_called = []
        self.printed = []

    def say(self, line):
        self.printed.append(line)
        print(line)


def request_body(step_request, known):
    """The bytes to send for a step's request, or None."""
    if "body_fill" in step_request:
        return b" " * int(step_request["body_fill"])
    if "body_text" in step_request:
        return known.fill(step_request["body_text"]).encode("utf-8")
    if "body" in step_request:
        return json.dumps(known.fill(step_request["body"]), separators=(",", ":")).encode("utf-8")
    return None


def tools_differences(listed, contract_tools):
    """How the tools a server lists differ from contract.json's (names, texts, schemas, hints)."""
    problems = []
    if [tool.get("name") for tool in listed] != [tool["name"] for tool in contract_tools]:
        return ["tools: not the contract's names in the contract's order"]
    for got, want in zip(listed, contract_tools):
        for field in ("title", "description", "inputSchema"):
            if got.get(field) != want[field]:
                problems.append(f"tool {want['name']}: {field} differs from contract.json")
        if got.get("annotations", {}).get("readOnlyHint") is not want["read_only"]:
            problems.append(f"tool {want['name']}: readOnlyHint differs from contract.json")
    return problems


def play_step(step, host, port, pin, known, result, label, contract_tools=()):
    request = step["request"]
    body = request_body(request, known)
    headers = {name: known.fill(value) for name, value in request.get("headers", {}).items()}
    sent = request.get("body", {})
    if isinstance(sent, dict) and sent.get("method") == "tools/call":
        result.tools_called.append(sent.get("params", {}).get("name", ""))
    status, answer_headers, answer = https_request(host, port, pin, request["method"],
                                                   known.fill(request["path"]), headers, body)
    expected = step["response"]
    problems = []
    if status != expected["status"]:
        problems.append(f"status: expected {expected['status']}, got {status}")
    for name, value in expected.get("headers", {}).items():
        got = answer_headers.get(name.lower())
        if value is None:
            if got is not None:
                problems.append(f"header {name}: must not be there")
        elif got is None:
            problems.append(f"header {name}: missing")
        else:
            match(value, got, known, f"header {name}", problems)
    if "body" in expected:
        if expected["body"] is None:
            if answer:
                problems.append(f"body: expected none, got {len(answer)} bytes")
        else:
            try:
                parsed = json.loads(answer.decode("utf-8"))
            except ValueError:
                problems.append("body: not JSON")
            else:
                match(expected["body"], parsed, known, "body", problems)
                if step.get("tools_as_contract"):
                    listed = parsed.get("result", {}).get("tools", [])
                    problems += tools_differences(listed, contract_tools)
    if problems:
        result.failed += 1
        result.say(f"FAIL {label}")
        for problem in problems:
            result.say(f"       {problem}")
    else:
        result.passed += 1
        result.say(f"ok   {label}")
    return status, answer_headers, answer


def recorded(step, status, answer_headers, answer, known):
    """What the server really answered, for someone writing a fixture. Never a token."""
    try:
        body = json.loads(answer.decode("utf-8")) if answer else None
    except ValueError:
        body = {"$not_json": len(answer)}
    text = known.hide(json.dumps({"status": status, "headers": answer_headers, "body": body},
                                 indent=1, sort_keys=True, ensure_ascii=False))
    return {"note": step.get("note", ""), "answer": json.loads(text)}


def play_fixture(path, options, result, port, contract_tools=()):
    with open(path, encoding="utf-8") as source:
        fixture = json.load(source)
    name = os.path.basename(path)
    if fixture.get("schema") != FIXTURE_SCHEMA:
        raise ProbeError(f"{name}: not a {FIXTURE_SCHEMA} file")
    steps = fixture["steps"]
    if options.group and fixture.get("group") != options.group:
        result.skipped += len(steps)
        result.say(f"skip {name}: group {fixture.get('group')}")
        return
    needs_owner = any(step.get("device") for step in steps)
    known = Known()
    device = None
    work = None
    if options.pbsim:
        work = tempfile.TemporaryDirectory(prefix="pb-reader-mcp-")
        device = SimDevice(options.pbsim, work.name, port, fixture.get("card", {}),
                           fixture.get("clock"))
        host, pin = "127.0.0.1", device.pin
    else:
        host, port, pin = options.host, options.port, options.pin
        if options.device_cmd:
            device = CommandDevice(options.device_cmd)
        elif needs_owner:
            result.skipped += len(steps)
            result.say(f"skip {name}: needs the owner's actions on the device (--device-cmd)")
            return
    result.say(f"== {name}: {fixture['name']}")
    known.values["pin"] = pin  # discovery must announce the key the server really presents
    record = []
    try:
        for index, step in enumerate(steps, 1):
            label = f"{name} #{index} {step.get('note', '')}".rstrip()
            if step.get("writes") and not options.with_refused_writes:
                result.skipped += 1
                result.say(f"skip {label} (calls a tool that can write)")
                continue
            try:
                for action in step.get("device", []):
                    device.act(action, known)
                answer = play_step(step, host, port, pin, known, result, label, contract_tools)
            except PinMismatch:
                raise
            except ProbeError as error:
                # The owner's action did not happen as the fixture says, or a step needs a
                # value an earlier answer should have given: the server differs from the
                # contract. That is a failed step, and the rest of this fixture cannot run.
                left = len(steps) - index
                result.failed += 1
                result.skipped += left
                result.say(f"FAIL {label}\n       {known.hide(str(error))}")
                if left:
                    result.say(f"skip {name}: {left} later step(s), not played after that")
                break
            if options.record:
                record.append(recorded(step, *answer, known))
        if options.pbsim:
            log = device.text()
            leaked = [key for key, value in known.values.items()
                      if key.endswith("token") and value in log]
            if leaked or SECRET_SHAPE.search(log):
                result.failed += 1
                result.say(f"FAIL {name}: a token appears in the simulator's log")
    finally:
        if options.pbsim:
            device.close()
            work.cleanup()
    if options.record:
        os.makedirs(options.record, exist_ok=True)
        with open(os.path.join(options.record, name), "w", encoding="utf-8") as out:
            json.dump(record, out, indent=1, ensure_ascii=False)
            out.write("\n")


def load_contract(contract_dir):
    """(names of the tools that only read, every tool as contract.json describes it)."""
    try:
        with open(os.path.join(contract_dir, "contract.json"), encoding="utf-8") as source:
            contract = json.load(source)
        tools = contract["tools"]
        by_hint = [tool["name"] for tool in tools if tool["read_only"]]
        for tool in tools:
            _ = tool["title"], tool["description"], tool["inputSchema"]
        listed = contract["read_only_tools"]
    except (OSError, ValueError, KeyError, TypeError) as error:
        raise ProbeError(f"contract.json cannot be used: {error!r}") from error
    if by_hint != listed:
        raise ProbeError("contract.json: read_only_tools is not the list of tools marked read_only")
    return set(by_hint), tools


def parse_arguments(argv):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--contract", default=DEFAULT_CONTRACT, help="folder of the contract")
    parser.add_argument("--pbsim", help="path to the simulator: one fresh simulator per fixture")
    parser.add_argument("--base", help="https://127.0.0.1:PORT of a server already running")
    parser.add_argument("--pin", help="the server's pin, 'sha256//…' (with --base)")
    parser.add_argument("--device-cmd", help="command that plays the owner's actions (with --base)")
    parser.add_argument("--group", choices=["protocol", "data"],
                        help="only the fixtures of this group (a mock without the fixture card "
                             "can still pass 'protocol')")
    parser.add_argument("--only", help="only fixture files whose name contains this text")
    parser.add_argument("--with-refused-writes", action="store_true",
                        help="also play the steps that call a writing tool to see it refused")
    parser.add_argument("--record", help="folder to write what the server really answered "
                                         "(tokens hidden), for writing fixtures")
    parser.add_argument("--port", type=int, default=int(os.environ.get("PB_CONTRACT_PORT", "18795")),
                        help="port for the simulators started with --pbsim")
    options = parser.parse_args(argv)
    if bool(options.pbsim) == bool(options.base):
        parser.error("give --pbsim PATH or --base URL")
    options.host = None
    if options.base:
        found = re.fullmatch(r"https://(\[::1\]|[A-Za-z0-9.]+):(\d{1,5})/?", options.base)
        if not found:
            parser.error("--base must look like https://127.0.0.1:18765 (there is no plain HTTP)")
        options.host = found.group(1).strip("[]")
        options.port = int(found.group(2))
        if options.host not in LOOPBACK:
            parser.error("this probe only talks to this computer (127.0.0.1, ::1, localhost): "
                         "it is not a client for a reader")
        if not options.pin:
            parser.error("--base needs --pin: nothing is sent to a server whose key is not pinned")
        options.pin = normal_pin(options.pin)
    return options


def main(argv=None):
    options = parse_arguments(sys.argv[1:] if argv is None else argv)
    fixtures = sorted(glob.glob(os.path.join(options.contract, "fixtures", "*.json")))
    if options.only:
        fixtures = [path for path in fixtures if options.only in os.path.basename(path)]
    if not fixtures:
        print("no fixture to play", file=sys.stderr)
        return 2
    result = Result()
    try:
        allowed, contract_tools = load_contract(options.contract)
        every_tool = {tool["name"] for tool in contract_tools}
        for index, path in enumerate(fixtures):
            play_fixture(path, options, result, options.port + index, contract_tools)
    except PinMismatch as error:
        print(f"STOP: {error}", file=sys.stderr)
        return 3
    except (ProbeError, OSError) as error:
        print(f"probe error: {error}", file=sys.stderr)
        return 2
    # A name the contract does not know cannot write: the fixtures use one to see the refusal.
    outside = sorted({tool for tool in result.tools_called
                      if tool in every_tool and tool not in allowed})
    if not options.with_refused_writes and outside:
        result.failed += 1
        result.say(f"FAIL the probe called {', '.join(outside)}, outside the read-only list")
    unknown = sorted({tool for tool in result.tools_called
                      if tool and tool not in every_tool and not tool.startswith("pb_no_such")})
    if unknown:
        result.failed += 1
        result.say(f"FAIL the fixtures call {', '.join(unknown)}, which contract.json does not list")
    if any(SECRET_SHAPE.search(line) for line in result.printed):
        result.failed += 1
        print("FAIL the probe printed something shaped like a token")
    print(f"READER MCP CONTRACT: {result.passed} matched, {result.failed} failed, "
          f"{result.skipped} skipped")
    return 0 if result.failed == 0 and result.passed > 0 else 1


if __name__ == "__main__":
    sys.exit(main())
