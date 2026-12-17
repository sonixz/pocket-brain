#!/usr/bin/env python3
"""Checks the web portal contract in a real browser (headless Chromium), against pbsim.

Optional: it needs the Playwright Python module and a Chromium it can start, so
it is not part of `make e2e` or of CI. It answers what curl cannot:
  - does a browser keep and send the `__Host-` session cookie, and hide it from the page;
  - does the page's Content-Security-Policy let its own script run, and no other;
  - what does a page on another origin get when it calls the portal;
  - how many bytes of request headers a browser sends (the reader's web server
    has a limit, 1024 bytes as built today).

The browser is told to accept the simulator's self-signed certificate, which
stands for a person choosing "continue" on the browser's warning page.
No cookie value or token is printed.

Usage: python3 test/e2e/portal_browser_probe.py [path-to-pbsim]
Set PB_PROBE_SHOT=<file.png> to keep a picture of the signed-in test page.
"""
import http.server
import json
import os
import re
import subprocess
import sys
import tempfile
import threading
import time

from playwright.sync_api import sync_playwright

HERE = os.path.dirname(os.path.abspath(__file__))
PBSIM = sys.argv[1] if len(sys.argv) > 1 else "build/host/pbsim"
PORT = int(os.environ.get("PBSIM_PROBE_PORT", "18785"))
ORIGIN = f"https://localhost:{PORT}"
OTHER_PORT = PORT + 2
OTHER_ORIGIN = f"http://127.0.0.1:{OTHER_PORT}"  # another origin and another site, on this machine
checks = []


def check(name, ok, detail=""):
    checks.append((name, bool(ok), detail))
    print(("ok   " if ok else "FAIL ") + name + (f" ({detail})" if detail else ""))


def wait_state(page, wanted, seconds=30.0):
    """Waits until the page's status line says `wanted` (or stops saying it, with "!").

    The page's policy forbids eval, which the browser driver's own wait helpers
    use, so the status line is read from here instead.
    """
    negate = wanted.startswith("!")
    wanted = wanted.lstrip("!")
    deadline = time.time() + seconds
    while time.time() < deadline:
        if (wanted in (page.text_content("#state") or "")) != negate:
            return
        time.sleep(0.05)
    raise RuntimeError(f"the page never showed {wanted!r}: {page.text_content('#state')!r}")


class OtherSite(http.server.BaseHTTPRequestHandler):
    """A page of another site: no policy of its own, nothing but a title."""

    def do_GET(self):  # noqa: N802 (the base class names it)
        body = b"<!doctype html><title>another site</title><p>another site</p>"
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


class Sim:
    """One pbsim with its device console."""

    def __init__(self, work, port, *extra):
        self.log_path = os.path.join(work, f"pbsim-{port}.log")
        self.log = open(self.log_path, "w", encoding="utf-8")
        self.process = subprocess.Popen(
            [PBSIM, "--port", str(port), "--card", os.path.join(work, "card"),
             "--state", os.path.join(work, f"tokens-{port}.json"),
             "--portal-page", os.path.join(HERE, "portal_probe.html"), *extra],
            stdin=subprocess.PIPE, stdout=self.log, stderr=subprocess.STDOUT, text=True)
        self.wait_for(r"type `help`")

    def text(self):
        with open(self.log_path, encoding="utf-8") as f:
            return f.read()

    def wait_for(self, pattern, seconds=10.0):
        deadline = time.time() + seconds
        while time.time() < deadline:
            found = re.findall(pattern, self.text())
            if found:
                return found[-1]
            time.sleep(0.05)
        raise RuntimeError(f"pbsim never printed {pattern!r}")

    def device(self, command):
        self.process.stdin.write(command + "\n")
        self.process.stdin.flush()

    def portal_code(self):
        seen = len(re.findall(r"Portal sign-in open", self.text()))
        self.device("portal")
        deadline = time.time() + 10
        while time.time() < deadline:
            codes = re.findall(r"Portal sign-in open.*Code: ([A-Z2-7]{4}-[A-Z2-7]{4})", self.text())
            if len(codes) > seen:
                return codes[-1]
            time.sleep(0.05)
        raise RuntimeError("no portal code")

    def requests(self):
        """(method, path, status, header bytes) of each portal request so far."""
        return [(m, p, int(s), int(n)) for m, p, s, n in re.findall(
            r"\[http\] (\S+) (\S+) -> (\d+)\n\[portal\] request headers: (\d+) bytes", self.text())]

    def stop(self):
        self.process.kill()
        self.process.wait()
        self.log.close()


def main():
    work = tempfile.mkdtemp(prefix="pb-portal-probe-")
    os.makedirs(os.path.join(work, "card", "Projects"))
    with open(os.path.join(work, "card", "Projects", "plan.md"), "w", encoding="utf-8") as f:
        f.write("# Plan\nShip the portal.\n")
    sim = Sim(work, PORT)
    limited = None
    report = {}
    try:
        with sync_playwright() as playwright:
            browser = playwright.chromium.launch(headless=True)
            report["browser"] = "Chromium " + browser.version
            context = browser.new_context(ignore_https_errors=True)
            page = context.new_page()
            console = []
            page.on("console", lambda message: console.append(message.text))

            # 1. The page loads and its own script runs under the policy.
            response = page.goto(ORIGIN + "/portal")
            check("the page loads", response.status == 200)
            csp = response.headers.get("content-security-policy", "")
            check("the page carries a policy that names its script by hash",
                  "script-src 'sha256-" in csp and "unsafe" not in csp)
            wait_state(page, "device")
            check("the page's own script runs",
                  "Start the portal on the device" in page.text_content("#state"))

            # 2. Sign in with the code in the link a QR code would carry.
            # A new tab, as when a phone opens the link: going to the same page with
            # only a new "#..." would not load it again.
            code = sim.portal_code()
            page.close()
            page = context.new_page()
            page.on("console", lambda message: console.append(message.text))
            page.goto(ORIGIN + "/portal#code=" + code)
            wait_state(page, "Signed in")
            check("signing in with the code from the link works", True)
            check("the code left the address bar", "#" not in page.url, page.url.replace(ORIGIN, ""))

            # 3. The cookie: kept by the browser, hidden from the page.
            cookies = [c for c in context.cookies() if c["name"] == "__Host-pb_session"]
            check("the browser keeps the __Host- session cookie", len(cookies) == 1)
            if cookies:
                c = cookies[0]
                check("the cookie is Secure, HttpOnly, SameSite=Strict, for this host only",
                      c["secure"] and c["httpOnly"] and c["sameSite"] == "Strict"
                      and c["path"] == "/" and c["domain"] == "localhost" and c["expires"] == -1,
                      f"secure={c['secure']} httpOnly={c['httpOnly']} sameSite={c['sameSite']} "
                      f"session-only={c['expires'] == -1}")
            check("the page's script cannot read the cookie", page.evaluate("() => document.cookie") == "")

            # 4. The session works from the page, and survives a reload.
            page.click("#list")
            page.wait_for_selector("#notes li")
            check("the page lists the notes", "Projects/plan.md" in page.text_content("#notes"))
            page.reload()
            wait_state(page, "Signed in")
            page.click("#list")
            page.wait_for_selector("#notes li")
            check("after a reload the page is still signed in and can act", True)
            if os.environ.get("PB_PROBE_SHOT"):
                page.set_viewport_size({"width": 720, "height": 620})
                page.screenshot(path=os.environ["PB_PROBE_SHOT"])

            # 5. The policy: a script added to the page does not run.
            page.evaluate("""() => { const s = document.createElement('script');
                s.textContent = 'window.injected = true'; document.body.appendChild(s); }""")
            check("an injected inline script does not run", page.evaluate("() => window.injected") is None)
            # From a timer, so that it runs as the page's own code: the browser lifts
            # the eval ban for code its debugging interface runs directly.
            refused = page.evaluate("""() => new Promise((resolve) => setTimeout(() => {
                try { resolve(String(eval('1 + 1'))); } catch (e) { resolve('refused'); } }, 0))""")
            check("eval is refused to the page's code", refused == "refused", str(refused))
            framed = page.evaluate("""async () => { const f = document.createElement('iframe');
                f.src = '/portal'; document.body.appendChild(f);
                await new Promise((r) => setTimeout(r, 500));
                try { return f.contentDocument && f.contentDocument.title; } catch (e) { return 'blocked'; } }""")
            check("the page cannot be put in a frame", framed in (None, "", "blocked"), repr(framed))

            # 6. A page on another origin, with the owner signed in next door.
            # The other page is served by the test itself, without any policy of its
            # own, under another origin (and another site) than the portal's.
            before = len(sim.requests())
            other = http.server.HTTPServer(("127.0.0.1", OTHER_PORT), OtherSite)
            threading.Thread(target=other.serve_forever, daemon=True).start()
            attacker = context.new_page()
            attacker.goto(OTHER_ORIGIN + "/attacker")
            results = attacker.evaluate("""async (target) => {
                const out = {};
                const attempt = async (name, init) => {
                  try { const r = await fetch(target + '/portal/api/v1/notes/list', init);
                        out[name] = 'answer of type ' + r.type + ', status ' + r.status; }
                  catch (e) { out[name] = 'blocked by the browser'; } };
                await attempt('json', { method: 'POST', credentials: 'include',
                  headers: { 'Content-Type': 'application/json' }, body: '{}' });
                await attempt('plain', { method: 'POST', credentials: 'include', mode: 'no-cors',
                  headers: { 'Content-Type': 'text/plain' }, body: '{}' });
                return out; }""", ORIGIN)
            # A form that posts itself, the oldest cross-site request there is.
            attacker.evaluate("""(target) => { const f = document.createElement('form');
                f.method = 'POST'; f.enctype = 'text/plain';
                f.action = target + '/portal/api/v1/notes/write';
                const i = document.createElement('input'); i.name = '{"path":"Inbox/x.md","content":"';
                i.value = '"}'; f.appendChild(i); document.body.appendChild(f); f.submit(); }""", ORIGIN)
            attacker.wait_for_load_state()
            time.sleep(0.3)
            cross = [r for r in sim.requests()[before:] if r[1].startswith("/portal/api/")]
            report["cross_origin"] = {"page_saw": results,
                                      "device_answered": [f"{m} {p} -> {s}" for m, p, s, _ in cross]}
            print("another site's requests, as the device answered them:")
            for line in report["cross_origin"]["device_answered"]:
                print("  " + line)
            check("another site's JSON request never gets an answer it can read",
                  results["json"] == "blocked by the browser", results["json"])
            check("another site's plain request is refused by the device",
                  "opaque" in results["plain"] or results["plain"] == "blocked by the browser",
                  results["plain"])
            check("the device refused every request another site got through to it",
                  len(cross) >= 1 and all(s == 403 for _, _, s, _ in cross),
                  f"{len(cross)} requests, statuses {sorted({s for _, _, s, _ in cross})}")
            check("nothing was written", not os.path.exists(os.path.join(work, "card", "Inbox", "x.md")))
            # A link on that other site may open the portal page; the session is still there.
            attacker.goto(OTHER_ORIGIN + "/attacker")
            attacker.evaluate("""(target) => { const a = document.createElement('a');
                a.href = target + '/portal'; a.textContent = 'portal'; document.body.appendChild(a);
                a.click(); }""", ORIGIN)
            attacker.wait_for_url(ORIGIN + "/portal")
            wait_state(attacker, "Signed in")
            check("a link on another site opens the page, which finds its session again", True)
            attacker.close()
            other.shutdown()
            page.click("#list")
            page.wait_for_selector("#notes li")
            check("the owner's own page still works afterwards", True)

            # 7. Request header sizes, as the simulator counted them.
            sizes = {}
            for method, path, status, size in sim.requests():
                key = f"{method} {path}"
                sizes[key] = max(sizes.get(key, 0), size)
            report["header_bytes"] = sizes
            largest = max(sizes.values())
            print("request header bytes sent by the browser (largest per route):")
            for key, size in sorted(sizes.items()):
                print(f"  {size:5d}  {key}")
            check("measured the browser's request headers", largest > 0, f"largest {largest} bytes")
            report["largest_header_bytes"] = largest
            report["fits_in_1024"] = largest <= 1024

            # 8. Sign out: the cookie goes away.
            page.click("#logout")
            wait_state(page, "!Signed in")
            check("signing out removes the cookie",
                  not [c for c in context.cookies() if c["name"] == "__Host-pb_session"])

            # 9. The same browser against a server with the reader's present limit.
            limited = Sim(work, PORT + 1, "--max-header-bytes", "1024")
            limited_page = context.new_page()
            response = limited_page.goto(f"https://localhost:{PORT + 1}/portal")
            report["status_with_1024_limit"] = response.status
            print(f"with a 1024-byte header limit, the page load answers {response.status}")
            check("recorded what the present 1024-byte limit does to this browser",
                  response.status in (200, 431), str(response.status))

            unexpected = [m for m in console if "Content Security Policy" not in m]
            check("the console holds nothing but the refusal of the injected script",
                  not unexpected and len(console) >= 1, f"{len(console)} message(s)")
            browser.close()
    finally:
        sim.stop()
        if limited:
            limited.stop()
    leaked = "pbs_" in open(sim.log_path, encoding="utf-8").read()
    check("no session token in the device log", not leaked)
    report["checks"] = [{"name": n, "ok": ok, "detail": d} for n, ok, d in checks]
    print(json.dumps({k: v for k, v in report.items() if k != "checks"}, indent=2))
    failed = [n for n, ok, _ in checks if not ok]
    print(f"portal browser probe: {len(checks)} checks, {len(failed)} failures")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
