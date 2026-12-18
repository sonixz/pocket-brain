#!/usr/bin/env python3
"""Drives the portal's page (lib/pb_portal/web/portal.html) in a real browser, against pbsim.

Optional, like portal_browser_probe.py: it needs the Playwright Python module and a
Chromium it can start, so it is not part of `make e2e` or of CI (`make portal-page`).
It plays what a person does: sign in with the code, edit a note and meet a conflict,
remove a note and bring it back, correct a Pocket Habit day, export everything,
import the export into an empty reader, and try to import over notes that differ.
After each step it looks at the simulated card on disk, not at what the page says.

The exports are judged by the reference tool (tools/pbexchange) and by Python's own
zipfile. The browser is told to accept the simulator's self-signed certificate.
No cookie value, code or token is printed.

Usage: python3 test/e2e/portal_page_test.py [path-to-pbsim]
Set PB_PAGE_SHOTS=<folder> to keep pictures of the page (desktop and 390 px wide).
"""
import datetime
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile
import time
import zipfile
from pathlib import Path

from playwright.sync_api import sync_playwright

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / "tools" / "pbexchange"))
import pbexchange as px  # noqa: E402

PBSIM = sys.argv[1] if len(sys.argv) > 1 else "build/host/pbsim"
PAGE = ROOT / "lib" / "pb_portal" / "web" / "portal.html"
# What the simulator serves: the page's text (default), or with PB_PORTAL_PAGE=@firmware
# the gzip bytes and the policy hashes the firmware carries (`make portal-page-firmware`).
SERVED = os.environ.get("PB_PORTAL_PAGE", str(PAGE))
FIXTURES = ROOT / "test" / "fixtures" / "exchange"
PORT = int(os.environ.get("PBSIM_PAGE_PORT", "18795"))
SHOTS = os.environ.get("PB_PAGE_SHOTS", "")
checks = []


def check(name, ok, detail=""):
    checks.append((name, bool(ok), detail))
    print(("ok   " if ok else "FAIL ") + name + (f" ({detail})" if detail else ""), flush=True)


def rev(data):
    return hashlib.sha256(data).hexdigest()


class Sim:
    """One pbsim with its device console and its card folder."""

    def __init__(self, work, port):
        self.card = Path(work) / f"card-{port}"
        self.card.mkdir()
        self.origin = f"https://localhost:{port}"
        self.log_path = Path(work) / f"pbsim-{port}.log"
        self.log = open(self.log_path, "w", encoding="utf-8")
        self.process = subprocess.Popen(
            [PBSIM, "--port", str(port), "--card", str(self.card), "--state", str(Path(work) / f"tokens-{port}.json"),
             "--portal-page", SERVED],
            stdin=subprocess.PIPE, stdout=self.log, stderr=subprocess.STDOUT, text=True)
        self.wait_for(r"type `help`")

    def text(self):
        return self.log_path.read_text(encoding="utf-8")

    def wait_for(self, pattern, seconds=10.0):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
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
        deadline = time.monotonic() + 10
        while time.monotonic() < deadline:
            codes = re.findall(r"Portal sign-in open.*Code: ([A-Z2-7]{4}-[A-Z2-7]{4})", self.text())
            if len(codes) > seen:
                return codes[-1]
            time.sleep(0.05)
        raise RuntimeError("no portal code")

    def put(self, path, text):
        target = self.card / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(text if isinstance(text, bytes) else text.encode("utf-8"))

    def get(self, path):
        target = self.card / path
        return target.read_bytes() if target.is_file() else None

    def notes(self):
        return px.read_card(self.card)[0]

    def kept(self, folder):
        base = self.card / ".pocketbrain" / folder
        return sorted(p.relative_to(base).as_posix() for p in base.rglob("*") if p.is_file()) if base.is_dir() else []

    def stop(self):
        self.process.kill()
        self.process.wait()
        self.log.close()


class Tab:
    """A page of the portal, driven without the browser driver's eval-based waits
    (the page's policy forbids eval; reading text and clicking do not need it)."""

    def __init__(self, context, sim, errors):
        self.sim = sim
        self.context = context
        self.errors = errors
        self.requests = []
        self.page = None
        self.open("/portal")

    def open(self, path):
        if self.page:
            self.page.close()
        self.page = self.context.new_page()
        self.page.on("pageerror", lambda error: self.errors.append("page error: " + str(error)))
        self.page.on("console", lambda message: self.errors.append("console: " + message.text)
                     if message.type == "error" and "Failed to load resource" not in message.text else None)
        self.page.on("request", lambda request: self.requests.append(request.url))
        return self.page.goto(self.sim.origin + path)

    def wait(self, selector, seconds=15.0, state="visible"):
        self.page.wait_for_selector(selector, timeout=seconds * 1000, state=state)

    def gone(self, selector, seconds=15.0):
        self.page.wait_for_selector(selector, timeout=seconds * 1000, state="detached")

    def text(self, selector):
        return self.page.text_content(selector) or ""

    def wait_text(self, selector, wanted, seconds=15.0):
        deadline = time.monotonic() + seconds
        seen = ""
        while time.monotonic() < deadline:
            try:
                seen = self.page.text_content(selector, timeout=500) or ""
            except Exception:  # noqa: BLE001 (the element is not there yet)
                seen = ""
            if wanted in seen:
                return seen
            time.sleep(0.05)
        raise RuntimeError(f"{selector} never said {wanted!r}: {seen[:200]!r}")

    def sign_in(self):
        code = self.sim.portal_code()
        self.open("/portal#code=" + code)
        self.wait("#tab-notes")

    def tab(self, name):
        self.page.click("#tab-" + name)
        self.wait(f"#tab-{name}[aria-selected=true]")

    def open_note(self, path):
        self.tab("notes")
        self.page.fill("#note-filter", "")
        self.page.click(f'#note-list button[data-path="{path}"]')
        self.wait_text("#note-path", path)

    def yes(self):
        self.wait("#ask-yes")
        self.page.click("#ask-yes")

    def download(self, click):
        with self.page.expect_download() as waiting:
            self.page.click(click)
        target = Path(tempfile.mkdtemp(prefix="pb-download-")) / waiting.value.suggested_filename
        waiting.value.save_as(str(target))
        return target

    def width(self):
        return self.page.evaluate("() => document.documentElement.scrollWidth")

    def shot(self, name):
        if SHOTS:
            os.makedirs(SHOTS, exist_ok=True)
            deadline = time.monotonic() + 9  # let a passing message leave the picture
            while time.monotonic() < deadline and self.text("#toast"):
                time.sleep(0.2)
            self.page.screenshot(path=os.path.join(SHOTS, name + ".png"), full_page=True)


def day_note(date, extra=""):
    return (f'---\ntitle: Day {date}\ntype: habit-day\ndate: {date}\ntime: "21:04"\nsleep_hours: 7\nday: 6\n'
            f"exercise: 30\nalcohol: 7\n{extra}source: device\ntags: [habits, day]\n---\n# Day {date}\n")


def check_in(date, hhmm, energy):
    return (f'---\ntitle: Check-in {date} {hhmm}\ntype: checkin\ndate: {date}\ntime: "{hhmm}"\nenergy: {energy}\n'
            f"recovery: 6\nmood: 7\ncomfort: 8\ncalm: 7\nmotivation: 5\ntags: [checkin, habits]\n---\n# Check-in {date} {hhmm}\n")


def main():  # noqa: C901, PLR0915 (one story, told in order)
    work = tempfile.mkdtemp(prefix="pb-portal-page-")
    today = datetime.date.today()
    yesterday = (today - datetime.timedelta(days=1)).isoformat()
    before = (today - datetime.timedelta(days=2)).isoformat()
    day_path = f"Areas/Habits/{yesterday[:7]}/{yesterday}-day.md"
    checkin_path = f"Areas/Habits/{yesterday[:7]}/{yesterday}-0705.md"
    sim = Sim(work, PORT)
    empty = Sim(work, PORT + 1)
    plan_v1 = "---\ntitle: Plan\ntags: [portal]\n---\n# Plan\nShip the portal.\n"
    sim.put("Projects/plan.md", plan_v1)
    sim.put("Inbox/idea.md", "An idea, not sorted yet.\n")
    sim.put("Resources/café.md", "# Café\nUn allongé, s'il vous plaît.\n")
    sim.put("Resources/windows.md", b"line one\r\nline two\r\n")
    sim.put("Resources/list.json", '{"books": ["one", "two"]}\n')
    sim.put(day_path, day_note(yesterday))
    sim.put(checkin_path, check_in(yesterday, "07:05", 7))
    sim.put(f"Areas/Habits/{before[:7]}/{before}-0810.md", check_in(before, "08:10", 4))
    errors = []
    try:
        with sync_playwright() as playwright:
            browser = playwright.chromium.launch(headless=True)
            print("browser: Chromium " + browser.version)
            print("page served: " + ("the firmware's embedded bytes (gzip)" if SERVED == "@firmware" else SERVED))
            context = browser.new_context(ignore_https_errors=True, accept_downloads=True, locale="en-CA", viewport={"width": 1280, "height": 860})
            tab = Tab(context, sim, errors)
            page = tab.page

            # ---- the page, and signing in ------------------------------------------------
            response = tab.open("/portal")
            page = tab.page
            csp = response.headers.get("content-security-policy", "")
            check("the reader serves the page with a policy that names its script and its style by hash",
                  response.status == 200 and "script-src 'sha256-" in csp and "style-src 'sha256-" in csp and "unsafe" not in csp)
            if SERVED == "@firmware":
                # The firmware's bytes: sent gzip, unpacked by the browser into the repository's page.
                encoding = response.headers.get("content-encoding", "")
                check("the page comes as the firmware carries it: gzip, and it unpacks to the repository's page",
                      encoding == "gzip" and response.body() == PAGE.read_bytes(), f"content-encoding: {encoding or 'none'}")
            tab.wait("#code")
            check("the page's script runs under that policy and shows the sign-in form", "Sign in" in tab.text("#signin-go"))
            check("the page says the reader shows no code yet", "not showing a code" in tab.text("#signin-open"))
            tab.shot("01-sign-in")
            sim.portal_code()
            page.fill("#code", "aaaa2222")
            check("the code is shown as the reader shows it", page.input_value("#code") == "AAAA-2222")
            page.click("#signin-go")
            note = tab.wait_text("#signin-note", "Wrong code")
            check("a wrong code is refused, with the tries left", "Tries left: 4" in note, note)
            tab.sign_in()
            page = tab.page
            check("the code in a link signs in, and leaves the address bar", "#" not in page.url and "code" not in page.url)
            check("the page shows whose session this is and how long it lasts",
                  "Session: 15 min" in tab.text("#session-left") and "Firmware" in tab.text("#dev-sub"), tab.text("#session-left"))
            check("the reader's clock agrees with the browser's: no warning", tab.text("#banners").strip() == "")
            cookies = [c for c in context.cookies() if c["name"] == "__Host-pb_session"]
            check("the session is a cookie the page's script cannot read",
                  len(cookies) == 1 and cookies[0]["httpOnly"] and page.evaluate("() => document.cookie") == "")
            check("nothing about the session is kept in the browser's storage",
                  page.evaluate("() => JSON.stringify([Object.keys(localStorage), Object.keys(sessionStorage)])") in ('[[],[]]', '[["pb.lang"],[]]'))

            # ---- notes: list, filter, edit, conflict ---------------------------------------
            tab.wait('#note-list button[data-path="Projects/plan.md"]')
            check("the notes are listed", "8 of 8 notes" in tab.wait_text("#note-count", "8 of 8"), tab.text("#note-count"))
            page.fill("#note-filter", "idea")
            check("the filter narrows the list", "1 of 8 notes" in tab.wait_text("#note-count", "1 of 8"))
            tab.open_note("Projects/plan.md")
            check("opening a note shows its text", page.input_value("#editor") == plan_v1)
            check("nothing to save until the text changes", page.is_disabled("#note-save"))
            tab.shot("02-notes-editor")
            plan_v2 = plan_v1 + "Then rest.\n"
            page.fill("#editor", plan_v2)
            check("a change makes Save available", page.is_enabled("#note-save"))
            page.click("#note-save")
            said = tab.wait_text("#note-status", "Saved")
            check("saving writes the note on the card", sim.get("Projects/plan.md") == plan_v2.encode(), said)
            kept_name = f"Projects/plan.{rev(plan_v1.encode())[:12]}.md"
            check("the version it replaced is kept on the card", sim.kept("history") == [kept_name]
                  and sim.get(".pocketbrain/history/" + kept_name) == plan_v1.encode(), str(sim.kept("history")))

            theirs = plan_v1 + "Changed on the reader meanwhile.\n"
            sim.put("Projects/plan.md", theirs)
            mine = plan_v2 + "My own line.\n"
            page.fill("#editor", mine)
            page.click("#note-save")
            tab.wait("#conflict")
            check("a note changed on the reader meanwhile is not overwritten", sim.get("Projects/plan.md") == theirs.encode()
                  and "Nothing was written" in tab.text("#conflict"))
            check("the text being written is still in the editor", page.input_value("#editor") == mine)
            check("the page no longer says Saved once a save was refused", "Saved" not in tab.text("#note-status"), tab.text("#note-status"))
            page.click("#conflict-see")
            tab.wait("#theirs")
            check("the reader's version can be read next to it", tab.text("#theirs") == theirs)
            tab.shot("03-conflict")
            page.click("#conflict-copy")
            tab.gone("#conflict")
            copies = [p for p in sim.notes() if p.startswith("Projects/plan-copy-")]
            check("my text is kept as another note, and the reader's version stays",
                  len(copies) == 1 and sim.get(copies[0]) == mine.encode() and sim.get("Projects/plan.md") == theirs.encode(), str(copies))
            tab.wait_text("#note-meta", rev(theirs.encode())[:12])
            check("the editor then holds the reader's version", page.input_value("#editor") == theirs)

            # Replacing on purpose: the reader's version is kept first.
            page.fill("#editor", mine)
            sim.put("Projects/plan.md", theirs + "And again.\n")
            page.click("#note-save")
            tab.wait("#conflict")
            page.click("#conflict-replace")
            tab.yes()
            tab.wait_text("#note-status", "kept")
            kept_again = f"Projects/plan.{rev((theirs + 'And again.' + chr(10)).encode())[:12]}.md"
            check("replacing the reader's version on purpose keeps that version first",
                  sim.get("Projects/plan.md") == mine.encode() and kept_again in sim.kept("history"), str(sim.kept("history")))

            # Line ends, and a name the card cannot hold.
            tab.open_note("Resources/windows.md")
            page.fill("#editor", "line one\nline two\nline three\n")
            page.click("#note-save")
            tab.wait_text("#note-status", "Saved")
            check("a note with Windows line ends keeps them", sim.get("Resources/windows.md") == b"line one\r\nline two\r\nline three\r\n")
            page.click("#note-new")
            tab.wait("#new-name")
            page.fill("#new-name", "../escape")
            page.click("#new-go")
            check("a name that would leave the notebook is refused before anything is sent", ". or .." in tab.wait_text("#new-error", "."), tab.text("#new-error"))
            page.select_option("#new-folder", "Inbox")
            page.fill("#new-name", "from the portal")
            page.click("#new-go")
            tab.wait_text("#note-path", "Inbox/from the portal.md")
            page.fill("#editor", "# Written in the browser\n")
            page.click("#note-save")
            tab.wait_text("#note-status", "Created")
            check("a new note is created on the card", sim.get("Inbox/from the portal.md") == b"# Written in the browser\n")

            # ---- delete to trash, kept versions, restore --------------------------------------
            idea = b"An idea, not sorted yet.\n"
            tab.open_note("Inbox/idea.md")
            page.click("#note-delete")
            tab.yes()
            tab.gone('#note-list button[data-path="Inbox/idea.md"]')
            trashed = f"Inbox/idea.{rev(idea)[:12]}.md"
            check("removing a note moves it to the trash on the card: nothing is erased",
                  sim.get("Inbox/idea.md") is None and sim.kept("trash") == [trashed] and sim.get(".pocketbrain/trash/" + trashed) == idea, str(sim.kept("trash")))
            tab.tab("history")
            tab.wait(f'#kept-list [data-id="deleted/{trashed}"]')
            listed = page.locator("#kept-list .item").count()
            check("the kept versions are listed: replaced and removed", listed == len(sim.kept("history")) + 1, f"{listed} listed")
            tab.shot("04-kept-versions")
            page.click(f'#kept-list [data-id="deleted/{trashed}"] button[data-do=view]')
            tab.wait("#kept-text")
            check("a kept version can be read", tab.text("#kept-text") == idea.decode())
            page.click("#kept-restore")
            tab.yes()
            tab.wait_text("#toast", "Restored")
            check("restoring brings the note back, and the kept copy stays", sim.get("Inbox/idea.md") == idea and sim.kept("trash") == [trashed])

            # ---- Pocket Habit: history, one day, a correction -----------------------------------
            tab.tab("habits")
            tab.wait(f'#habit-days button[data-date="{yesterday}"]')
            row = tab.text(f'#habit-days button[data-date="{yesterday}"]')
            listed = page.locator("#habit-days .item").count()
            quiet = tab.text("#habit-quiet")
            page.click("#habit-all")
            tab.wait_text("#habit-all", "List only")
            check("days with nothing noted are listed on request only", listed == 2 and ": 28" in quiet and page.locator("#habit-days .item").count() == 30, quiet)
            page.click("#habit-all")
            tab.wait_text("#habit-all", "List every day")
            check("the history shows what the reader computes for that day", "Alcohol 7" in row and "Exercise 30 min" in row and "1 check-in " in row, row)
            page.select_option("#habit-metric", "habit:alcohol")
            tab.wait_text("#habit-title", "Alcohol")
            bars = page.locator("svg.chart path.mark").count()
            check("the chart draws one bar for the one day that has a value", bars == 1, f"{bars} bars")
            page.hover(f'svg.chart rect.hit[data-date="{yesterday}"]')
            check("pointing at a day reads its value out", "7" in tab.wait_text("#habit-readout", "Open this day"), tab.text("#habit-readout"))
            tab.shot("05-habit-history")
            page.click(f'#habit-days button[data-date="{yesterday}"]')
            tab.wait("#day-form")
            entries = tab.text("#day-entries")
            check("the day lists the notes it is made of", "07:05" in entries and "Check-in" in entries and "Day note" in entries and "Energy 7" in entries, entries)
            check("the form holds what the day note says", page.input_value('[data-field="habit:alcohol"]') == "7" and page.input_value('[data-field="sleep_hours"]') == "7")
            page.fill('[data-field="habit:alcohol"]', "100")
            page.click("#day-preview-go")
            check("a value the habit cannot hold is refused in the page", "Alcohol" in tab.wait_text("#day-status", "Alcohol"))
            page.fill('[data-field="habit:alcohol"]', "0")
            page.fill('[data-field="habit:reading"]', "20")
            page.select_option('[data-field="kept"]', "2")
            page.click("#day-preview-go")
            tab.wait("#day-changes")
            changes = tab.text("#day-changes")
            written = tab.text("#day-text")
            check("the preview says what changes, before and after", "Alcohol" in changes and "70" in changes.replace(" ", "") and "Reading" in changes and "20 min" in changes, changes)
            check("the preview shows the note the reader's own writer makes", "alcohol: 0" in written and "reading: 20" in written and "type: habit-day" in written)
            check("the preview wrote nothing", sim.get(day_path) == day_note(yesterday).encode())
            tab.shot("06-habit-correction")
            page.click("#day-save")
            tab.wait_text("#toast", "Correction saved")
            after = sim.get(day_path).decode()
            check("saving the correction rewrites the day note on the card", "alcohol: 0" in after and "reading: 20" in after and "exercise: 30" in after and after == written)
            check("the day note it replaced is kept", any(name.startswith(f"Areas/Habits/{yesterday[:7]}/{yesterday}-day.") for name in sim.kept("history")))
            tab.wait_text('[data-field="habit:alcohol"]', "", 5)
            check("the form then shows the corrected day", page.input_value('[data-field="habit:alcohol"]') == "0")
            page.click("#day-back")
            row = tab.wait_text(f'#habit-days button[data-date="{yesterday}"]', "Reading 20 min")
            check("and so does the history", "Alcohol 0" in row, row)
            # A wrong entry is removed like any note: to the trash.
            page.click(f'#habit-days button[data-date="{before}"]')
            tab.wait("#day-entries")
            page.click("#day-entries .item button")
            tab.wait_text("#note-path", f"{before}-0810.md")
            page.click("#note-delete")
            tab.yes()
            tab.wait_text("#toast", "trash")
            check("a check-in noted by mistake can be moved to the trash from its day",
                  sim.get(f"Areas/Habits/{before[:7]}/{before}-0810.md") is None and len(sim.kept("trash")) == 2)
            tab.tab("habits")
            said = tab.wait_text("#day-form", "Correct the day")
            check(
                "back on that day, the page has read it again: the check-in is gone from it",
                page.locator("#day-entries .item").count() == 0 and before in page.url or page.locator("#day-entries .item").count() == 0,
                said[:60],
            )
            page.click("#day-back")
            tab.wait("#habit-days")

            # ---- export -----------------------------------------------------------------
            tab.tab("export")
            tab.shot("07-export")
            archive = tab.download("#export-go")
            tab.wait("#export-result")
            card_now = sim.notes()
            report, contents = px.read_archive(archive.read_bytes())
            check("the ZIP export passes the reference tool: every note vouched for by the manifest",
                  px.all_ok(report) and report["manifest"] and report["complete"], f"{len(report.get('notes', []))} notes in {archive.name}")
            check("the export holds every note of the card, byte for byte", contents == card_now, f"{len(contents)} of {len(card_now)}")
            with zipfile.ZipFile(archive) as z:
                manifest = json.loads(z.read(px.MANIFEST_NAME))
                check("an ordinary ZIP reader opens it, and finds each note at its own path",
                      z.testzip() is None and sorted(z.namelist()) == sorted([px.MANIFEST_NAME, *card_now]))
            check("the manifest says where it comes from", manifest["format"] == px.FORMAT and manifest["scope"] == "all"
                  and manifest["generator"] == "pocket-brain-portal" and manifest["device"]["firmware"] and manifest["exported_at"][:10] == today.isoformat())
            check("the page says the export is complete", "Complete" in tab.text("#export-result"))
            page.check('input[name="export-format"][value="json"]')
            bundle = tab.download("#export-go")
            report, contents = px.read_archive(bundle.read_bytes())
            check("the JSON bundle passes the reference tool and holds the same notes", px.all_ok(report) and contents == card_now and bundle.suffix == ".json")
            page.select_option("#export-scope", "habits")
            habits_only = tab.download("#export-go")
            report, contents = px.read_archive(habits_only.read_bytes())
            check("an export of the Pocket Habit notes alone holds only those",
                  px.all_ok(report) and sorted(contents) == sorted(p for p in card_now if p.startswith("Areas/Habits/")) and len(contents) == 2)
            page.select_option("#export-scope", "notes")
            without = tab.download("#export-go")
            report, contents = px.read_archive(without.read_bytes())
            said = json.loads(without.read_bytes())  # the format is still "JSON bundle"
            check("and an export of everything else holds none of them, and says what it is",
                  px.all_ok(report) and sorted(contents) == sorted(p for p in card_now if not p.startswith("Areas/Habits/"))
                  and len(contents) == len(card_now) - 2 and said["scope"] == "notes" and said["complete"] is True, str(len(contents)))
            page.select_option("#export-scope", "Projects")
            one_folder = tab.download("#export-go")
            report, contents = px.read_archive(one_folder.read_bytes())
            check("one folder alone can be exported", px.all_ok(report) and contents and all(p.startswith("Projects/") for p in contents)
                  and sorted(contents) == sorted(p for p in card_now if p.startswith("Projects/")), str(sorted(contents)))
            table = tab.download("#export-habits").read_bytes().decode("utf-8")  # as written: CR LF line ends
            lines = table.split("\r\n")
            head = lines[0].split(",")
            that_day = dict(zip(head, next(line for line in lines if line.startswith(yesterday)).split(",")))
            check("the history exports as a table: one line a day, the corrected values in it",
                  head[:3] == ["date", "checkins", "readiness"] and len(lines) == 92 and that_day["alcohol"] == "0" and that_day["reading"] == "20"
                  and that_day["exercise"] == "30" and that_day["sleep_hours"] == "7", f"{len(lines) - 2} days")
            page.select_option("#export-table", "json")
            as_json = json.loads(tab.download("#export-habits").read_text(encoding="utf-8"))
            check("and as JSON", as_json["format"] == "pocket-brain-habits/1" and len(as_json["days"]) == 90 and as_json["to"] == today.isoformat())

            # ---- import into an empty reader: the round trip ------------------------------------
            other = Tab(browser.new_context(ignore_https_errors=True, locale="en-CA", viewport={"width": 1280, "height": 860}), empty, errors)
            other.sign_in()
            other.tab("import")
            other.shot("08-import-pick")
            other.page.set_input_files("#import-files", str(archive))
            other.wait("#import-rows")
            counts = other.text("#import-counts")
            total = len(card_now)
            check("the preview lists every note of the archive as new", f"New {total}" in counts and "Refused 0" in counts and "Would replace 0" in counts, counts)
            check("the preview says the archive vouches for its notes", "byte for byte" in other.text("#import-trust"))
            check("the preview wrote nothing on the card", empty.notes() == {})
            check("Pocket Habit notes are left out until asked for", f"Import {total - 2} notes" in other.text("#import-go"), other.text("#import-go"))
            other.shot("09-import-preview")
            other.page.check("#import-habits")
            other.wait_text("#import-go", f"Import {total} notes")
            other.page.click("#import-go")
            other.wait("#import-result")
            check("the import says what it did", f"Created: {total}" in other.text("#import-result"), other.text("#import-result"))
            check("round trip: the second reader's card holds the same notes, byte for byte", empty.notes() == card_now, f"{len(empty.notes())} notes")
            other.shot("10-import-done")
            other.page.click("#import-again")
            other.page.set_input_files("#import-files", str(bundle))
            other.wait("#import-rows")
            check("importing the same notes again finds them all there, and offers nothing to write",
                  f"Already there {total}" in other.text("#import-counts") and other.page.is_disabled("#import-go"), other.text("#import-counts"))

            # ---- an archive made by the other side: the reference tool, compressed --------------
            theirs_note = "# From the other side\nPacked by the reference tool, deflated: caf\u00e9.\n".encode("utf-8")
            packed = Path(tempfile.mkdtemp(prefix="pb-packed-")) / "from-the-reference-tool.zip"
            packed.write_bytes(px.write_archive({**card_now, "Resources/from-the-other-side.md": theirs_note}, exported_at="2026-12-17T09:05:00-05:00", deflate=True))
            other.page.click("#import-cancel")
            other.page.set_input_files("#import-files", str(packed))
            other.wait("#import-rows")
            counts = other.text("#import-counts")
            check("an archive packed by the reference tool is read by the page: one new note, the others already there",
                  "New 1" in counts and f"Already there {total}" in counts and "Refused 0" in counts and "byte for byte" in other.text("#import-trust"), counts)
            other.page.click("#import-go")
            other.wait("#import-result")
            check("and its note is written as packed", empty.get("Resources/from-the-other-side.md") == theirs_note)
            other.page.click("#import-again")
            card_now = {**card_now, "Resources/from-the-other-side.md": theirs_note}
            total = len(card_now)
            other.page.set_input_files("#import-files", str(bundle))
            other.wait("#import-rows")

            # ---- import over notes that differ ---------------------------------------------------
            local = "# Plan\nEdited on this reader; do not lose it.\n"
            empty.put("Projects/plan.md", local)
            other.page.click("#import-cancel")
            other.page.set_input_files("#import-files", str(archive))
            other.wait("#import-rows")
            row = other.text('#import-rows [data-path="Projects/plan.md"]')
            check("a note that differs on the reader is shown as a replacement, not ticked", "Would replace" in row
                  and not other.page.is_checked('#import-rows [data-path="Projects/plan.md"] input') and other.page.is_disabled("#import-go"), row)
            other.shot("11-import-would-replace")
            other.page.check('#import-rows [data-path="Projects/plan.md"] input')
            other.wait_text("#import-go", "Import 1 note")
            newer = local + "One more line, written after the preview.\n"
            empty.put("Projects/plan.md", newer)
            other.page.click("#import-go")
            other.wait("#import-result")
            check("a ticked note that changed after the preview is left alone", empty.get("Projects/plan.md") == newer.encode()
                  and "Left alone" in other.text("#import-result"), other.text("#import-result"))
            other.page.click("#import-again")
            other.page.set_input_files("#import-files", str(archive))
            other.wait("#import-rows")
            other.page.click("#import-tick-all")
            other.wait_text("#import-go", "Import 1 note")
            other.page.click("#import-go")
            other.wait("#import-result")
            check("ticked and unchanged since the preview, it is replaced, and the replaced version is kept",
                  empty.get("Projects/plan.md") == card_now["Projects/plan.md"] and "Replaced: 1" in other.text("#import-result")
                  and empty.kept("history") == [f"Projects/plan.{rev(newer.encode())[:12]}.md"], str(empty.kept("history")))

            # ---- loose files, and archives that are not what they say ------------------------------
            loose = Path(tempfile.mkdtemp(prefix="pb-loose-"))
            (loose / "meeting.md").write_text("# Meeting\nNotes.\n", encoding="utf-8")
            (loose / "data.json").write_text('{"a": 1}\n', encoding="utf-8")
            (loose / "broken.json").write_text('{"a": \n', encoding="utf-8")
            (loose / "photo.png").write_bytes(b"\x89PNG\r\n")
            other.page.click("#import-again")
            other.page.select_option("#import-folder", "Projects")
            other.page.fill("#import-sub", "drop")
            other.page.set_input_files("#import-files", [str(loose / name) for name in ("meeting.md", "data.json", "broken.json", "photo.png")])
            other.wait("#import-rows")
            rows = {name: other.text(f'#import-rows [data-path="Projects/drop/{name}"]') for name in ("meeting.md", "data.json", "broken.json", "photo.png")}
            check("loose notes get the folder chosen; what is not a note is refused with the reason",
                  "New" in rows["meeting.md"] and "New" in rows["data.json"] and "not valid JSON" in rows["broken.json"] and ".md or .json" in rows["photo.png"], json.dumps(rows))
            other.page.click("#import-go")
            other.wait("#import-result")
            check("the two good files are written, the others are not",
                  empty.get("Projects/drop/meeting.md") == b"# Meeting\nNotes.\n" and empty.get("Projects/drop/data.json") == b'{"a": 1}\n'
                  and empty.get("Projects/drop/broken.json") is None and not (empty.card / "Projects" / "drop" / "photo.png").exists())
            before_bad = empty.notes()
            other.page.click("#import-again")
            other.page.set_input_files("#import-files", str(FIXTURES / "bad-hash.zip"))
            other.wait("#import-rows")
            row = other.text('#import-rows [data-path="Projects/plan.md"]')
            check("a note whose bytes are not the ones the archive vouches for is refused", "Refused" in row and "vouches" in row
                  and other.page.is_disabled('#import-rows [data-path="Projects/plan.md"] input'), row)
            other.page.click("#import-cancel")
            other.page.set_input_files("#import-files", str(FIXTURES / "bad-paths.zip"))
            other.wait("#import-rows")
            check("paths that would leave the notebook are refused, each with its reason",
                  other.page.locator('#import-rows [data-state="refused"]').count() == 10 and ". or .." in other.text('#import-rows [data-path="../escape.md"]'))
            other.page.click("#import-cancel")
            other.page.set_input_files("#import-files", str(FIXTURES / "too-large.zip"))
            other.wait("#import-rows")
            check("a small file that would unpack to megabytes is refused without unpacking it",
                  "too large" in other.text('#import-rows [data-path="Resources/bomb.md"]'))
            other.page.click("#import-cancel")
            for name, said in (("bad-manifest.zip", "cannot be used"), ("cut.zip", "neither a ZIP"), ("zip64.zip", "not supported")):
                other.page.set_input_files("#import-files", str(FIXTURES / name))
                seen = other.wait_text("#import-error", said)
                check(f"{name} is refused as a whole, in words", said in seen, seen)
            check("none of these refused archives changed the card", empty.notes() == before_bad)

            # ---- French, and a phone's width ----------------------------------------------------------
            page.click("#lang")
            tab.wait_text("#tab-import", "Importer")
            check("the page speaks French on request", page.evaluate("() => document.documentElement.lang") == "fr" and "Exporter" in tab.text("#tab-export"))
            tab.shot("12-french-export")
            page.click("#lang")
            tab.wait_text("#tab-import", "Import")
            page.set_viewport_size({"width": 390, "height": 844})
            widths = {}
            for name in ("notes", "habits", "import", "export", "history"):
                tab.tab(name)
                time.sleep(0.3)
                widths[name] = tab.width()
                tab.shot(f"13-phone-{name}")
            tab.open_note("Projects/plan.md")
            widths["editor"] = tab.width()
            tab.shot("13-phone-editor")
            tab.tab("habits")
            page.click(f'#habit-days button[data-date="{yesterday}"]')
            tab.wait("#day-form")
            widths["day"] = tab.width()
            tab.shot("13-phone-day")
            check("at 390 px no screen scrolls sideways", all(width <= 390 for width in widths.values()), json.dumps(widths))
            page.set_viewport_size({"width": 1280, "height": 860})

            # ---- the session: reload, sign out, ended on the reader -------------------------------------
            page.reload()
            tab.wait("#tab-notes")
            check("a reload finds the session again", "Session:" in tab.text("#session-left"))
            page.click("#signout")
            tab.wait("#code")
            check("signing out removes the cookie and shows the sign-in form",
                  not [c for c in context.cookies() if c["name"] == "__Host-pb_session"] and "Signed out" in tab.text("#signin-note"))
            status = page.evaluate("""async () => (await fetch('/portal/api/v1/notes/list', {method: 'POST',
                headers: {'Content-Type': 'application/json'}, body: '{}'})).status""")
            check("signed out, the reader answers nothing", status == 401, str(status))
            tab.sign_in()
            page = tab.page
            tab.open_note("Projects/plan.md")
            page.fill("#editor", "Text I was writing when the session ended.\n")
            sim.device("portal-off")
            page.click("#note-save")
            tab.wait("#code")
            check("a session ended on the reader sends the page back to the sign-in form, and says why", "session ended" in tab.text("#signin-note"), tab.text("#signin-note"))
            code = sim.portal_code()
            page.fill("#code", code)
            page.click("#signin-go")
            tab.wait("#editor")
            check("after signing in again, the text being written is still there", page.input_value("#editor") == "Text I was writing when the session ended.\n")

            # ---- what the browser did on the wire --------------------------------------------------
            outside = sorted({url for url in tab.requests + other.requests if not url.startswith((sim.origin, empty.origin, "blob:", "data:"))})
            check("the page asked nothing of any address but the reader's", not outside, str(outside[:3]))
            check("the browser's console holds no error: nothing was blocked by the policy, nothing broke", not errors, "; ".join(errors[:3]))
            browser.close()
    finally:
        sim.stop()
        empty.stop()
    logs = sim.text() + empty.text()
    check("no session token in the simulator's log", "pbs_" not in logs)
    failed = [name for name, ok, _ in checks if not ok]
    print(f"portal page test: {len(checks)} checks, {len(failed)} failures")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
