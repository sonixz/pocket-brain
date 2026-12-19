"""The page in a real browser, against a real Hub on 127.0.0.1.

Optional: it needs Playwright and a Chromium, which the Hub itself never needs. Without them
every test here is skipped, and says so. They are not run in CI: see hub/README.md.

    pip install playwright && playwright install chromium
    python -m unittest tests.test_browser -v

Environment:
- POCKET_HUB_CHROMIUM: path of a Chromium to use instead of Playwright's own.
- POCKET_HUB_SHOTS: a folder; when set, the screenshots of the devlog are written there.
"""

from __future__ import annotations

import importlib.util
import os
import subprocess
import sys
import tempfile
import threading
import unittest
from pathlib import Path
from typing import Any, ClassVar

from pocket_hub.devices import SimulatedSource
from pocket_hub.operations import PLAN_TTL_S, OperationsService
from pocket_hub.server import HOST, HubHandler, HubServer
from pocket_hub.usb import UsbLister

from .fakes_firmware import FakeTransport, fake_image, release_files, write_release
from .test_usb import FAKE_INSTANCE, FAKE_MAC_SERIAL, X4PRO_PLUGGED

MADE_UP = "made-up-rc"  # a fake release's tag in pictures: never « rc6 », which is not a firmware yet

# A release made for another board: its manifest says so, so the list shows it as « not for the X4 Pro ».
C3_HARDWARE = {
    "board": "other-board",
    "chip": "esp32c3",
    "flash_bytes": 4 * 1024 * 1024,
    "app_offset": "0x10000",
    "app_max_bytes": 6553600,
}

HUB_DIR = Path(__file__).resolve().parents[1]
SECTIONS = {
    "home": ("Home", "Accueil"),
    "device": ("Device", "Appareil"),
    "firmware": ("Firmware", "Firmware"),
    "backups": ("Backups", "Sauvegardes"),
    "assistant": ("Assistant", "Assistant"),
    "settings": ("Settings", "Paramètres"),
}
SAFETY_SENTENCE = "Hardware actions are disabled in this version."
# Words that would claim a reader was seen. None may appear, whatever the scenario.
CLAIMS = ("detected", "connected", "found", "recognised", "recognized", "détect", "connecté", "trouvé")

# Measures, in the page, the contrast of every piece of text that is shown. Returns the failures.
CONTRAST_JS = """
() => {
  const parse = (value) => {
    const m = value.match(/rgba?\\(([^)]+)\\)/);
    if (!m) return [0, 0, 0, 0];
    const p = m[1].split(/[ ,/]+/).filter(Boolean).map(Number);
    return [p[0], p[1], p[2], p.length > 3 ? p[3] : 1];
  };
  const over = (top, under) => {
    const a = top[3];
    return [0, 1, 2].map((i) => top[i] * a + under[i] * (1 - a)).concat(1);
  };
  const lum = (c) => {
    const f = (v) => { v /= 255; return v <= 0.03928 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4; };
    return 0.2126 * f(c[0]) + 0.7152 * f(c[1]) + 0.0722 * f(c[2]);
  };
  const background = (el) => {
    const layers = [];
    for (let node = el; node; node = node.parentElement) {
      const bg = parse(getComputedStyle(node).backgroundColor);
      if (bg[3] > 0) layers.push(bg);
      if (bg[3] === 1) break;
    }
    let colour = [255, 255, 255, 1];
    for (const layer of layers.reverse()) colour = over(layer, colour);
    return colour;
  };
  const failures = [];
  let measured = 0;
  const walker = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT);
  while (walker.nextNode()) {
    const text = walker.currentNode.textContent.trim();
    const el = walker.currentNode.parentElement;
    if (!text || !el || el.closest("template, noscript, .sr, script, style")) continue;
    if (!el.checkVisibility({ opacityProperty: true, visibilityProperty: true })) continue;
    if (el.closest(":disabled, [aria-hidden='true']")) continue;  // inactive or decorative
    const disabledChoice = el.closest("label.choice");
    if (disabledChoice && disabledChoice.querySelector("input:disabled")) continue;
    const style = getComputedStyle(el);
    let opacity = 1;
    for (let node = el; node; node = node.parentElement) opacity *= Number(getComputedStyle(node).opacity);
    const bg = background(el);
    const ink = parse(style.color);
    const fg = over([ink[0], ink[1], ink[2], ink[3] * opacity], bg);
    const [hi, lo] = [lum(fg), lum(bg)].sort((a, b) => b - a);
    const ratio = (hi + 0.05) / (lo + 0.05);
    measured += 1;
    const where = `${el.tagName}.${el.className} "${text.slice(0, 40)}"`;
    if (ratio < 4.5) failures.push(`${ratio.toFixed(2)} ${where}`);
  }
  return { measured, failures };
}
"""

# Every control a finger must be able to hit, with its size. Links inside a sentence are left out
# (WCAG 2.5.8 makes the same exception): they are as tall as their line.
TARGETS_JS = """
() => {
  const out = [];
  for (const el of document.querySelectorAll("a, button, select, textarea, input, label.choice")) {
    if (el.matches("input[type=radio]") || !el.checkVisibility()) continue;
    const around = el.parentElement;
    const inSentence = around.tagName === "P" && around.textContent.trim() !== el.textContent.trim();
    if (el.tagName === "A" && inSentence) continue;
    const box = el.getBoundingClientRect();
    if (box.width === 0 || box.height === 0) continue;
    const what = `${el.tagName} "${el.textContent.trim().slice(0, 30)}"`;
    out.push({ what, w: Math.round(box.width), h: Math.round(box.height) });
  }
  return out;
}
"""


# The controls the Tab key should stop on, in page order (one stop per group of radio buttons).
FOCUSABLE_JS = """
(root) => {
  const out = [];
  const groups = new Set();
  const all = ["a[href]", "button", "select", "textarea", "input"];
  const within = document.querySelector(root);
  for (const el of within.querySelectorAll(all.map((tag) => `${tag}:not(:disabled)`).join(","))) {
    if (!el.checkVisibility() || el.tabIndex < 0) continue;
    if (el.type === "radio") {
      if (groups.has(el.name)) continue;
      groups.add(el.name);
      out.push(`radio ${el.name}`);
    } else {
      out.push(`${el.tagName} ${el.id || el.dataset.act || el.textContent.trim().slice(0, 24)}`);
    }
  }
  return out;
}
"""

# What has the focus, and whether a ring at least 2 pixels thick is drawn around it (for a radio
# button, which is drawn by the label's text, around that text).
FOCUS_RING_JS = """
() => {
  const el = document.activeElement;
  const drawn = el.type === "radio" ? el.nextElementSibling : el;
  const style = getComputedStyle(drawn);
  const ring = style.outlineStyle !== "none" && parseFloat(style.outlineWidth) >= 2;
  const what = el.type === "radio"
    ? `radio ${el.name}`
    : `${el.tagName} ${el.id || el.dataset.act || el.textContent.trim().slice(0, 24)}`;
  return { what, ring };
}
"""


# A page opened by hand must not take its language or its theme from the machine that runs the
# tests: on a computer set to French the page would, rightly, answer in French.
ENGLISH_LIGHT_DESKTOP: dict[str, Any] = {
    "viewport": {"width": 1280, "height": 800},
    "locale": "en-US",
    "color_scheme": "light",
}


def start_hub(scenario: str = "x4pro") -> tuple[HubServer, OperationsService]:
    source = SimulatedSource(scenario)
    ops = OperationsService(source=source)
    server = HubServer(0, source, ops)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server, ops


class BrowserTests(unittest.TestCase):
    playwright: ClassVar[Any]
    browser: ClassVar[Any]

    @classmethod
    def setUpClass(cls) -> None:
        if importlib.util.find_spec("playwright") is None:
            raise unittest.SkipTest("Playwright is not installed: the browser checks did not run")
        from playwright.sync_api import Error, sync_playwright

        HubHandler.quiet = True
        cls.playwright = sync_playwright().start()
        try:
            cls.browser = cls.playwright.chromium.launch(
                executable_path=os.environ.get("POCKET_HUB_CHROMIUM") or None
            )
        except Error as err:
            cls.playwright.stop()
            reason = str(err).splitlines()[0]
            raise unittest.SkipTest(
                f"no Chromium to start: the browser checks did not run ({reason})"
            ) from err

    @classmethod
    def tearDownClass(cls) -> None:
        cls.browser.close()
        cls.playwright.stop()

    def setUp(self) -> None:
        self.server, self.ops = start_hub()
        self.addCleanup(self.stop_hub)
        self.base = f"http://{HOST}:{self.server.port}"
        self.problems: list[str] = []
        self.requests: list[str] = []
        self.opened = False
        self.allowed_hosts = {self.base}
        self.addCleanup(self.check_page_was_quiet_and_local)

    def stop_hub(self) -> None:
        self.server.shutdown()
        self.server.server_close()

    def check_page_was_quiet_and_local(self) -> None:
        self.assertEqual(self.problems, [], "the page logged an error")
        if self.opened:
            self.assertTrue(self.requests, "the page asked for nothing: the test did not really run")
        for url in self.requests:
            self.assertTrue(any(url.startswith(f"{host}/") for host in self.allowed_hosts), url)

    def open(
        self,
        route: str = "",
        *,
        width: int = 1280,
        height: int = 800,
        scheme: str = "light",
        locale: str = "en-US",
        url: str | None = None,
        ready: bool = True,
    ) -> Any:
        context = self.browser.new_context(
            viewport={"width": width, "height": height}, color_scheme=scheme, locale=locale
        )
        self.addCleanup(context.close)
        page = context.new_page()
        page.on("pageerror", lambda err: self.problems.append(f"uncaught: {err}"))
        page.on("console", lambda msg: self.console(msg))
        page.on("request", lambda req: self.requests.append(req.url))
        self.opened = True
        page.goto(url or self.server.url)
        if route:
            page.goto(f"{page.url.split('#')[0]}#/{route}")
        if ready:
            page.wait_for_selector('body[data-conn="ok"]')
            page.wait_for_function("() => document.fonts.status === 'loaded'")
        return page

    def console(self, msg: Any) -> None:
        # A refusal is an HTTP answer in the 400s, which the browser itself reports as a failed
        # load. That is the Hub saying no, not the page going wrong.
        if msg.type in {"error", "warning"} and "Failed to load resource" not in msg.text:
            self.problems.append(f"console {msg.type}: {msg.text}")

    def go(self, page: Any, section: str) -> None:
        page.evaluate("(s) => { location.hash = '#/' + s; }", section)
        page.wait_for_selector(f"#s-{section}:not([hidden])")

    def tab_to(self, page: Any, selector: str) -> None:
        for _ in range(60):
            page.keyboard.press("Tab")
            if page.evaluate("(sel) => document.activeElement.matches(sel)", selector):
                return
        self.fail(f"the Tab key never reaches {selector}")

    def active(self, page: Any) -> str:
        return str(
            page.evaluate(
                "() => { const a = document.activeElement;"
                " return a.id || a.dataset.act || a.dataset.slot || a.tagName; }"
            )
        )

    def text(self, page: Any, selector: str) -> str:
        return " ".join(str(page.locator(selector).first.text_content()).split())

    def shown(self, page: Any, selector: str) -> bool:
        return bool(page.locator(selector).first.is_visible())

    def said(self, page: Any, words: str) -> None:
        """What a screen reader is told: the live region ends up holding these words."""
        page.wait_for_function("(w) => document.querySelector('#live').textContent === w", arg=words)

    def state(self, page: Any, planner: str, state: str) -> None:
        page.wait_for_selector(f'#planner-{planner} .planner[data-state="{state}"]')

    # --- navigation ---------------------------------------------------------------

    def test_six_sections_by_address_and_each_shows_the_mode(self) -> None:
        page = self.open()
        self.assertTrue(self.shown(page, "#s-home"), "the page opens on Home")
        for name in [*list(SECTIONS)[1:], "home"]:
            title = SECTIONS[name][0]
            self.go(page, name)
            visible = page.evaluate(
                "() => [...document.querySelectorAll('main > section')]"
                ".filter((s) => !s.hidden).map((s) => s.dataset.section)"
            )
            self.assertEqual(visible, [name])
            self.assertEqual(self.text(page, f"#h-{name}"), title)
            self.assertEqual(page.title(), f"{title} · Pocket Hub")
            self.assertEqual(self.active(page), f"h-{name}", "focus moves to the section's heading")
            current = page.evaluate(
                "() => [...document.querySelectorAll('.nav a[aria-current=page]')]"
                ".map((a) => a.dataset.route)"
            )
            self.assertEqual(current, [name])
            # The mode strip is in view at the top and at the bottom of every section.
            for scroll in ("0", "document.body.scrollHeight"):
                page.evaluate(f"() => window.scrollTo(0, {scroll})")
                self.assertTrue(page.locator("#strip").is_visible())
                self.assertTrue(
                    page.locator("#strip").evaluate("(el) => el.getBoundingClientRect().top === 0")
                )
                self.assertEqual(self.text(page, "#strip-mode").upper(), "SIMULATION")
                self.assertEqual(self.text(page, "#strip-main"), SAFETY_SENTENCE)
                self.assertIn("Not listed yet", self.text(page, ".strip-real"))
        # An address that names no section falls back on Home, and the address is put right.
        page.goto(f"{self.base}/#/nowhere")
        page.wait_for_selector("#s-home:not([hidden])")
        self.assertTrue(page.url.endswith("#/home"))
        # Opening a section straight from its address works too.
        direct = self.open("settings")
        self.assertTrue(self.shown(direct, "#s-settings"))
        self.assertFalse(self.shown(direct, "#s-home"))

    def test_page_loads_its_own_typeface_and_nothing_from_elsewhere(self) -> None:
        page = self.open()
        self.assertTrue(page.evaluate("() => document.fonts.check('700 16px \"PB UI\"')"))
        self.assertIn("PB UI", page.evaluate("() => getComputedStyle(document.body).fontFamily"))
        self.assertIn(f"{self.base}/static/fonts/ubuntu.ttf", self.requests)
        kinds = {url.rsplit("/", 1)[-1].split("?")[0] for url in self.requests}
        for name in (
            "app.js",
            "core.mjs",
            "strings.mjs",
            "style.css",
            "status",
            "devices",
            "journal",
            "rules",
        ):
            self.assertIn(name, kinds)

    def test_keyboard_reaches_every_control_and_focus_is_always_visible(self) -> None:
        page = self.open()
        seen: set[str] = set()
        for name in SECTIONS:
            self.go(page, name)
            page.evaluate("() => document.activeElement.blur()")
            # On Home the focus starts at the top of the page; after a move it is on the section's
            # heading, so the Tab key goes on through the section.
            expected = page.evaluate(FOCUSABLE_JS, "body" if name == "home" else "main")
            reached = []
            for _ in range(len(expected) + 5):
                page.keyboard.press("Tab")
                info = page.evaluate(FOCUS_RING_JS)
                if info["what"] in reached or info["what"].startswith("BODY"):
                    break
                # Past the section's last control (or from a section with none, like Assistant) the
                # Tab key goes round to the top of the page: that is the end of this section's walk.
                if name != "home" and not page.evaluate(
                    "() => Boolean(document.activeElement.closest('main'))"
                ):
                    break
                reached.append(info["what"])
                self.assertTrue(info["ring"], f"{name}: no visible focus on {info['what']}")
            self.assertEqual(reached, expected, f"{name}: the Tab key follows the page's order")
            seen.update(reached)
        self.assertGreaterEqual(len(seen), 25, "the walk met too few controls to mean anything")

    # --- the rehearsal ------------------------------------------------------------

    def test_backup_rehearsal_with_the_keyboard_only(self) -> None:
        page = self.open()
        self.assertEqual(self.text(page, "#first-progress"), "1 of 4")
        self.tab_to(page, "#cta-rehearse")
        page.keyboard.press("Enter")
        page.wait_for_selector("#s-backups:not([hidden])")
        self.assertEqual(self.active(page), "bk-device", "the rehearsal starts in its first field")

        self.tab_to(page, '#planner-backups [data-act="plan"]')
        page.keyboard.press("Enter")
        self.state(page, "backups", "planned")
        self.assertEqual(self.active(page), "bk-phrase", "focus moves to the phrase to type")
        phrase = self.text(page, '#planner-backups [data-slot="phrase"]')
        self.assertRegex(phrase, r"^backup sim-x4pro-1 [0-9a-f]{4}$")
        self.assertGreaterEqual(page.locator('#planner-backups [data-slot="plan-steps"] li').count(), 2)
        self.assertRegex(
            self.text(page, '#planner-backups [data-slot="expiry-text"]'), r"^expires in (5:00|4:5\d)$"
        )

        page.keyboard.type(phrase)
        page.keyboard.press("Enter")
        self.state(page, "backups", "confirmed")
        self.assertEqual(self.active(page), "run")
        page.keyboard.press("Enter")
        self.state(page, "backups", "done")
        self.assertEqual(self.active(page), "result", "focus moves to the result")
        result = self.text(page, '#planner-backups [data-slot="result"]')
        self.assertIn("Nothing was sent to a device.", result)
        self.assertGreaterEqual(page.locator('#planner-backups [data-slot="result-steps"] li').count(), 2)
        self.said(page, "Dry run finished. Nothing was sent to a device.")

        # The journal saw all of it, and nothing says a backup now exists.
        self.assertEqual(
            [e["event"] for e in self.ops.journal.entries()], ["planned", "confirmed", "dry_run"]
        )
        self.go(page, "home")
        self.assertEqual(page.locator("#journal li").count(), 3)
        events = [" ".join(t.split()) for t in page.locator("#journal .j-event").all_text_contents()]
        self.assertEqual(events, ["Dry run", "Confirmed", "Plan made"])
        self.assertEqual(self.text(page, "#first-progress"), "4 of 4")
        self.assertEqual(page.locator("#first-steps li[data-done]").count(), 4)
        self.assertEqual(self.text(page, "#card-backups .stat-value"), "None")
        self.assertEqual(self.text(page, "#journal-chain"), "Chain verified")

    def test_refusals_show_beside_the_form_and_in_the_journal(self) -> None:
        page = self.open("firmware")
        page.click('#planner-firmware [data-act="plan"]')
        box = '#planner-firmware [data-slot="plan-error"]'
        page.wait_for_selector(f"{box}:not([hidden])")
        self.assertIn("Check the image's SHA-256 and its size.", self.text(page, box))
        self.assertEqual(page.locator(f"{box} q[lang=en]").count(), 1, "the Hub's own words are quoted")
        self.assertEqual(page.get_attribute("#fw-image_sha256", "aria-invalid"), "true")
        self.assertEqual(page.get_attribute("#fw-image_size", "aria-invalid"), "true")
        self.assertEqual(page.get_attribute("#planner-firmware .planner", "data-state"), "idle")

        page.click('#planner-firmware [data-act="example"]')
        self.assertEqual(len(page.input_value("#fw-image_sha256")), 64)
        page.click('#planner-firmware [data-act="plan"]')
        self.state(page, "firmware", "planned")
        self.assertFalse(self.shown(page, box))
        self.assertIsNone(page.get_attribute("#fw-image_sha256", "aria-invalid"))
        self.assertRegex(
            self.text(page, '#planner-firmware [data-slot="phrase"]'), r"^flash sim-x4pro-1 [0-9a-f]{4}$"
        )

        page.fill("#fw-phrase", "flash it")
        page.click('#planner-firmware [data-act="confirm"]')
        wrong = '#planner-firmware [data-slot="confirm-error"]'
        page.wait_for_selector(f"{wrong}:not([hidden])")
        self.assertIn("The phrase does not match.", self.text(page, wrong))
        self.assertEqual(page.get_attribute("#planner-firmware .planner", "data-state"), "planned")
        self.assertFalse(self.shown(page, '#planner-firmware [data-act="run"]'), "no run without the phrase")

        # A reader whose port is held by another program: refused, and the form says why.
        self.server.source.set_scenario("busy")
        self.go(page, "backups")
        page.click("#refresh")
        page.wait_for_function("() => document.querySelector('#bk-device-hint').textContent.includes('port')")
        page.click('#planner-backups [data-act="plan"]')
        busy = '#planner-backups [data-slot="plan-error"]'
        page.wait_for_selector(f"{busy}:not([hidden])")
        self.assertIn("Another program holds this reader's port.", self.text(page, busy))

        self.go(page, "home")
        refused = [e for e in self.ops.journal.entries() if e["event"] == "refused"]
        self.assertEqual(len(refused), 3)
        self.assertEqual(page.locator("#journal .j-event.solid").count(), 3)
        self.assertEqual(self.text(page, "#first-progress"), "2 of 4", "a refusal ticks nothing")

    def test_expired_plan_is_said_and_a_new_one_can_be_made(self) -> None:
        now = [1_800_000_000.0]
        self.ops.clock = lambda: now[0]
        page = self.open("backups")
        page.click('#planner-backups [data-act="plan"]')
        self.state(page, "backups", "planned")
        phrase = self.text(page, '#planner-backups [data-slot="phrase"]')
        now[0] += PLAN_TTL_S + 1
        page.fill("#bk-phrase", phrase)
        page.click('#planner-backups [data-act="confirm"]')
        self.state(page, "backups", "expired")
        box = '#planner-backups [data-slot="confirm-error"]'
        self.assertIn("The plan waited too long. Make a new one.", self.text(page, box))
        self.assertFalse(self.shown(page, '#planner-backups [data-act="confirm"]'))
        self.assertFalse(self.shown(page, '#planner-backups [data-act="run"]'))
        page.click('#planner-backups [data-act="reset"]')
        self.state(page, "backups", "idle")
        self.assertFalse(self.shown(page, box))
        self.assertEqual(self.active(page), "bk-device")

    def test_countdown_reaches_zero_and_the_page_says_expired(self) -> None:
        context = self.browser.new_context(**ENGLISH_LIGHT_DESKTOP)
        self.addCleanup(context.close)
        page = context.new_page()
        page.on("pageerror", lambda err: self.problems.append(f"uncaught: {err}"))
        page.on("request", lambda req: self.requests.append(req.url))
        page.clock.install()
        page.goto(self.server.url)
        page.goto(f"{self.base}/#/backups")
        page.wait_for_selector('body[data-conn="ok"]')
        page.click('#planner-backups [data-act="plan"]')
        self.state(page, "backups", "planned")
        page.clock.fast_forward((PLAN_TTL_S + 5) * 1000)
        self.state(page, "backups", "expired")
        self.assertEqual(self.text(page, '#planner-backups [data-slot="expiry-text"]'), "expired")
        page.clock.run_for(200)
        self.said(page, "This plan has expired.")

    # --- simulation, said everywhere ------------------------------------------------

    def test_scenarios_change_the_bench_and_no_reader_is_said_plainly(self) -> None:
        page = self.open("device")
        self.assertEqual(page.locator("#scenario-list input").count(), 5)
        self.assertEqual(page.locator("#devices > li").count(), 1)
        self.assertEqual(self.text(page, "#devices .tag").upper(), "SIMULATED")
        self.assertEqual(self.text(page, '#devices [data-slot="port"]'), "SIM1")
        # Off where the Hub offers no list (any system but Windows), with the reason beside it.
        offered = self.server.usb.state == "read-only"
        self.assertEqual(page.is_disabled("#usb-look"), not offered)
        if not offered:
            self.assertEqual(
                self.text(page, "#usb-note"), "The read-only list works on Windows only in this version."
            )

        page.check('#scenario-list input[value="two"]')
        page.wait_for_function("() => document.querySelectorAll('#devices > li').length === 2")
        self.assertEqual(self.server.source.scenario, "two")
        tags = [t.strip().upper() for t in page.locator("#devices .device-main > .tag").all_text_contents()]
        self.assertEqual(tags, ["SIMULATED", "SIMULATED"])
        self.assertEqual(self.text(page, "#bench-count"), "2 simulated")
        self.assertEqual(page.locator("#devices .reader[data-sim]").count(), 2)

        page.check('#scenario-list input[value="none"]')
        page.wait_for_selector("#devices-empty:not([hidden])")
        empty = self.text(page, "#devices-empty")
        self.assertIn("No simulated reader.", empty)
        self.assertIn("A real reader is never put on the bench", empty)
        self.assertEqual(page.locator("#devices > li").count(), 0)
        self.go(page, "home")
        self.assertEqual(self.text(page, "#home-lead"), "The bench is empty: no simulated reader.")
        self.assertEqual(self.text(page, "#card-reader .stat-value"), "None")
        self.assertEqual(self.text(page, "#card-reader .tag").upper(), "SIMULATED")
        self.assertEqual(page.locator("#home-art .reader.ghost").count(), 1)
        self.go(page, "backups")
        self.assertTrue(page.is_disabled('#planner-backups [data-act="plan"]'))
        self.assertTrue(page.is_disabled("#bk-device"))
        self.go(page, "firmware")
        self.assertTrue(self.shown(page, "#fw-empty"))

        for scenario in ("none", "x4pro", "download", "two", "busy"):
            self.server.source.set_scenario(scenario)
            page.click("#refresh")
            page.wait_for_function(
                "(s) => document.querySelector('#scenario-list input:checked')?.value === s", arg=scenario
            )
            for name in SECTIONS:
                self.go(page, name)
                words = str(page.inner_text("body")).lower()
                for claim in CLAIMS:
                    self.assertNotIn(claim, words, f"{scenario} / {name}")
                self.assertEqual(page.locator("#strip").get_attribute("data-mode"), "simulation")

    def with_catalogue(self, tags: dict[str, dict[str, bytes]]) -> FakeTransport:
        """A made-up GitHub behind the Hub: the page still talks only to 127.0.0.1."""
        from pocket_hub.releases import Catalogue

        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        net = FakeTransport(tags)
        self.server.catalogue = Catalogue(net, Path(folder.name))
        return net

    def with_backups(self, read_s: float = 0.2) -> Path:
        """The page's backup workflow, on the simulated bench, in a scratch data folder."""
        from pocket_hub.backup_flow import BackupFlow

        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.server.backups = BackupFlow(
            self.server.source,
            Path(folder.name),
            self.ops.journal,
            read_s=read_s,
            catalogue=self.server.catalogue,
        )
        return Path(folder.name)

    def with_made_up_release(self) -> None:
        """A made-up release on this computer, named so that no one takes it for RC6 (Loop 021)."""
        self.with_catalogue({})
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        files = release_files(tag=MADE_UP, version="0.0.1-test")
        assert self.server.catalogue is not None
        self.server.catalogue.import_folder(write_release(Path(folder.name) / MADE_UP, files))

    def install(self, page: Any, outcome: str) -> None:
        page.select_option("#upd-outcome", outcome)
        page.click("#upd-check")
        page.wait_for_selector("#upd-confirm:not([hidden])")
        page.fill("#upd-typed", self.text(page, "#upd-phrase"))
        page.click("#upd-start")
        page.wait_for_selector("#upd-result:not([hidden])", timeout=20000)

    def rollback(self, page: Any, outcome: str) -> None:
        page.select_option("#upd-outcome", outcome)
        page.click("#upd-rollback")
        page.wait_for_selector("#upd-confirm:not([hidden])")
        self.assertFalse(page.locator("#upd-rb-note").is_hidden())
        self.assertEqual(page.locator("#upd-checks > li").count(), 7)
        self.assertNotIn("new image", self.text(page, "#upd-checks"))
        self.assertTrue(self.text(page, "#upd-phrase").startswith("restore "))
        self.assertIn("from 0x0", self.text(page, "#upd-steps"))
        page.fill("#upd-typed", self.text(page, "#upd-phrase"))
        page.click("#upd-start")
        page.wait_for_selector("#upd-result:not([hidden])", timeout=20000)

    def take_backup(self, page: Any, outcome: str) -> None:
        page.select_option("#take-outcome", outcome)
        page.click("#take-check")
        page.wait_for_selector("#take-confirm:not([hidden])")
        page.fill("#take-typed", self.text(page, "#take-phrase"))
        page.click("#take-start")
        page.wait_for_selector("#take-result:not([hidden])", timeout=20000)

    def test_a_backup_is_checked_confirmed_followed_and_listed(self) -> None:
        data = self.with_backups(read_s=0.4)
        page = self.open("backups")
        self.assertTrue(self.shown(page, "#bk-empty"))
        page.click("#take-check")
        self.said(page, "Every check passed. Read the plan, then type its phrase.")
        self.assertEqual(page.locator("#take-checks > li").count(), 7)
        self.assertTrue(page.is_disabled("#take-start"), "no phrase typed yet")
        page.fill("#take-typed", "backup")
        self.assertTrue(page.is_disabled("#take-start"), "a wrong phrase does not wake the button")
        page.fill("#take-typed", self.text(page, "#take-phrase"))
        self.assertFalse(page.is_disabled("#take-start"))
        page.click("#take-start")
        self.said(page, "The backup started. Its progress is shown below.")
        page.wait_for_selector('#take-stages > li[data-state="running"]')
        self.assertTrue(page.is_disabled("#take-check"), "one backup at a time")
        page.wait_for_selector("#take-result:not([hidden])", timeout=20000)
        self.said(page, "Backup kept: both reads matched and every check passed. The file is read-only.")
        self.assertEqual(page.locator('#take-stages > li[data-state="done"]').count(), 4)
        page.wait_for_selector("#bk-records > li")
        self.assertTrue(page.locator("#bk-empty").is_hidden())
        self.assertIn("Every check passed · read-only", self.text(page, "#bk-records > li"))
        self.assertEqual(len(list((data / "simulated" / "backups").glob("*.bin"))), 1)
        self.assertFalse((data / "backups").exists())
        events = [e["event"] for e in self.ops.journal.entries()]
        self.assertEqual(events[-3:], ["planned", "confirmed", "executed"])

    def test_an_unplugged_reader_is_explained_and_leaves_no_file(self) -> None:
        data = self.with_backups(read_s=0.05)
        page = self.open("backups", locale="fr-CA")
        self.take_backup(page, "unplugged")
        self.said(
            page,
            "La liseuse a cessé de répondre pendant une lecture. Aucun fichier n'est gardé : "
            "rebranche-la et recommence.",
        )
        self.assertEqual(page.locator('#take-stages > li[data-state="failed"]').count(), 1)
        self.assertEqual(list((data / "simulated" / "backups").glob("*.bin")), [])
        page.click("#take-again")
        self.assertTrue(page.locator("#take-job").is_hidden())
        self.server.source.set_scenario("busy")
        page.click("#refresh")
        self.said(
            page, "Le Hub répond"
        )  # Refresh's own announcement first, so it cannot replace the verdict's
        page.click("#take-check")
        self.said(page, "Un contrôle ne passe pas. Rien ne peut encore être planifié.")
        self.assertTrue(page.locator("#take-confirm").is_hidden())

    def test_releases_are_listed_on_demand_downloaded_and_rehearsed(self) -> None:
        net = self.with_catalogue(
            {
                MADE_UP: release_files(tag=MADE_UP),
                "rc0": release_files(fake_image(chip_id=5), tag="rc0", hardware=C3_HARDWARE),
            }
        )
        page = self.open("firmware")
        self.assertFalse(page.is_disabled("#rel-look"))
        self.assertEqual(net.asked, [], "GitHub is not asked before the click")
        self.assertTrue(page.is_disabled("#upd-check"), "no verified release yet")
        self.assertEqual(self.text(page, "#upd-release-hint"), "Download or import a release first.")

        page.click("#rel-look")
        self.said(page, "2 published releases.")
        rows = "#rel-list > li"
        self.assertEqual(page.locator(rows).count(), 2)
        self.assertEqual(
            self.text(page, f'{rows}:nth-child(1) [data-slot="state"]'), "Checked, ready to download"
        )
        self.assertEqual(self.text(page, f'{rows}:nth-child(2) [data-slot="state"]'), "Not for the X4 Pro")
        self.assertTrue(page.locator(f'{rows}:nth-child(2) [data-act="download"]').is_hidden())
        self.assertFalse([u for u in net.asked if u.endswith("firmware.bin")], "listing reads manifests only")

        page.click(f'{rows}:nth-child(1) [data-act="download"]')
        self.said(page, f"{MADE_UP} downloaded and verified.")
        self.assertEqual(self.text(page, '#rel-local > li [data-slot="state"]'), "Verified")
        self.assertEqual(
            self.text(page, f'{rows}:nth-child(1) [data-slot="state"]'), "Already on this computer"
        )

        page.click('#planner-firmware [data-act="example"]')
        image = page.input_value("#fw-image_sha256")
        self.assertRegex(image, r"^[0-9a-f]{64}$")
        page.click('#planner-firmware [data-act="plan"]')
        self.state(page, "firmware", "planned")
        page.fill("#fw-phrase", self.text(page, '#planner-firmware [data-slot="phrase"]'))
        page.click('#planner-firmware [data-act="confirm"]')
        self.state(page, "firmware", "confirmed")
        page.click('#planner-firmware [data-act="run"]')
        self.state(page, "firmware", "done")
        self.assertEqual(self.text(page, "#strip-mode").upper(), "SIMULATION")

        # A typed digest is no longer enough: the Hub names only images it verified.
        page.fill("#fw-image_sha256", "c" * 64)
        page.click('#planner-firmware [data-act="reset"]')
        page.fill("#fw-image_sha256", "c" * 64)
        page.click('#planner-firmware [data-act="plan"]')
        page.wait_for_selector('#planner-firmware [data-slot="plan-error"]:not([hidden])')
        self.assertIn(
            "not a release the Hub verified", self.text(page, '#planner-firmware [data-slot="plan-error"]')
        )

        french = self.open("firmware?lang=fr")
        self.assertEqual(self.text(french, "#h-fw-rel"), "Versions publiées")
        self.assertEqual(self.text(french, '#rel-local > li [data-slot="state"]'), "Vérifiée")

    def with_my_device(self, outcome: str = "works", read_s: float = 0.15, catalogue: bool = False) -> Path:
        """« My device » with a made-up port list and the simulated esptool as its runner (Loop 024)."""
        from pocket_hub.backup_flow import SimulatedEsptool
        from pocket_hub.mydevice import MyDevice

        from .test_mydevice import FakePorts, FakeRunner

        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        if outcome == "port_silent":
            factory: Any = lambda: FakeRunner("port_silent")  # noqa: E731
        else:
            factory = lambda: SimulatedEsptool(outcome, read_s=read_s)  # noqa: E731
        shelf: Any = None
        if catalogue:
            from .test_mydevice import FakeCatalogue

            (Path(folder.name) / "releases").mkdir()
            shelf = FakeCatalogue(Path(folder.name) / "releases")
        self.server.mydevice = MyDevice(
            FakePorts(), Path(folder.name), factory, ("esptool",), catalogue=shelf
        )
        return Path(folder.name)

    def with_reader_mcp(self) -> Path:
        """« MCP / My device » with the simulated reader only (Loop 025): nothing leaves this computer."""
        from pocket_hub.reader_mcp import ReaderMcp
        from pocket_hub.secret_store import SecretStore

        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        data = Path(folder.name)
        self.server.reader_mcp = ReaderMcp(data, SecretStore(data, use_dpapi=False))
        return data

    def my_action(self, page: Any, button: str, checks: int) -> None:
        page.click(button)
        page.wait_for_selector("#my-confirm:not([hidden])")
        self.assertEqual(page.locator("#my-checks > li").count(), checks)
        self.assertEqual(page.locator("#my-checks > li[data-fail]").count(), 0)
        self.assertTrue(self.text(page, "#my-warn").startswith("REAL:"))
        self.assertTrue(page.is_disabled("#my-start"), "no phrase typed yet")
        page.fill("#my-typed", self.text(page, "#my-phrase"))
        page.click("#my-start")

    def test_my_device_is_off_unless_the_hub_offers_it(self) -> None:
        page = self.open("device")
        self.assertFalse(page.locator("#my-off").is_hidden())
        self.assertIn("Real actions are off", self.text(page, "#my-off"))
        self.assertTrue(page.locator("#my-identify").is_hidden())
        self.assertEqual(self.text(page, "#strip-main"), "Hardware actions are disabled in this version.")

    def test_my_device_identifies_then_backs_up_a_reader_only_after_each_phrase(self) -> None:
        data = self.with_my_device()
        page = self.open("device")
        page.wait_for_selector("#my-ports input[value=COM7]")
        self.assertEqual(page.locator("#my-ports input:checked").count(), 0, "no port chosen for the owner")
        self.assertTrue(page.is_disabled("#my-identify"))
        self.assertIn("Choose a port first", self.text(page, "#my-hint"))
        self.assertEqual(self.text(page, "#strip-mode"), "Simulation")
        self.assertIn("Only « My device » reaches your real reader", self.text(page, "#strip-main"))
        self.assertEqual(self.text(page, ".tag.realact"), "Real · your reader")

        page.check("#my-ports input[value=COM7]")
        page.wait_for_function("() => !document.querySelector('#my-identify').disabled")
        self.assertTrue(page.is_disabled("#my-backup"), "a backup needs an identify first")
        self.assertIn("COM7 chosen", self.text(page, "#strip-real-value"))
        self.my_action(page, "#my-identify", 4)
        page.wait_for_selector("#my-result:not([hidden])")
        self.assertIn("Identified", self.text(page, "#my-result-title"))
        page.click("#my-again")
        page.wait_for_function("() => !document.querySelector('#my-backup').disabled")

        self.my_action(page, "#my-backup", 7)
        page.wait_for_selector('#strip[data-mode="real"]')
        self.assertEqual(self.text(page, "#strip-mode"), "Real")
        self.assertIn("A real action is running on your reader on COM7", self.text(page, "#strip-main"))
        self.assertTrue(page.locator('#my-ports input[value="COM4"]').is_disabled())
        page.wait_for_selector("#my-result:not([hidden])", timeout=20000)
        self.assertIn("Real backup kept", self.text(page, "#my-result-title"))
        page.wait_for_selector('#strip[data-mode="simulation"]')
        page.wait_for_function("() => document.querySelectorAll('#my-records > li').length === 1")
        self.assertEqual(len(list((data / "backups").glob("*.bin"))), 1)
        self.assertNotIn(str(data), page.content())
        self.assertGreaterEqual(page.locator("#my-journal > li").count(), 4)

    def test_my_device_explains_a_port_that_does_not_answer_and_a_port_that_is_not_a_reader(self) -> None:
        self.with_my_device("port_silent")
        page = self.open("device?lang=fr")
        page.wait_for_selector("#my-ports input[value=COM4]")
        page.check("#my-ports input[value=COM4]")
        page.wait_for_function("() => document.querySelector('#my-hint').textContent.includes('X4 Pro')")
        self.assertTrue(page.is_disabled("#my-identify"))
        page.check("#my-ports input[value=COM7]")
        page.wait_for_function("() => !document.querySelector('#my-identify').disabled")
        page.click("#my-identify")
        page.wait_for_selector("#my-confirm:not([hidden])")
        self.assertTrue(self.text(page, "#my-warn").startswith("RÉEL"))
        page.fill("#my-typed", self.text(page, "#my-phrase"))
        page.click("#my-start")
        page.wait_for_selector("#my-result[data-fail]:not([hidden])")
        self.assertIn("esptool n'a pas pu joindre la liseuse", self.text(page, "#my-result-title"))
        page.click("#my-again")
        self.assertTrue(page.is_disabled("#my-backup"))

    def test_my_device_installs_only_after_the_lock_sentence_and_the_phrase(self) -> None:
        data = self.with_my_device(catalogue=True)
        page = self.open("device")
        page.wait_for_selector("#my-ports input[value=COM7]")
        self.assertIn("Writes are locked", self.text(page, "#my-lock-state"))
        self.assertTrue(page.is_disabled("#my-install"))
        self.assertTrue(page.is_disabled("#my-restore"))
        page.check("#my-ports input[value=COM7]")
        page.wait_for_function("() => !document.querySelector('#my-identify').disabled")
        self.my_action(page, "#my-identify", 4)
        page.wait_for_selector("#my-result:not([hidden])")
        page.click("#my-again")
        self.my_action(page, "#my-backup", 7)
        page.wait_for_selector("#my-result:not([hidden])", timeout=20000)
        page.click("#my-again")
        self.assertTrue(page.is_disabled("#my-install"), "locked: a backup is not enough")

        page.fill("#my-lock-typed", "write to my reader please")
        page.click("#my-lock-open")
        page.wait_for_selector("#my-error:not([hidden])")
        self.assertIn("not typed exactly", self.text(page, "#my-error"))
        page.fill("#my-lock-typed", "  Write to my  reader ")
        page.click("#my-lock-open")
        page.wait_for_selector("#my-lock-state[data-open]")
        self.assertIn("REAL WRITES ALLOWED", self.text(page, "#my-lock-state"))
        page.wait_for_function("() => !document.querySelector('#my-install').disabled")
        self.assertEqual(page.input_value("#my-release"), "rc6")
        self.assertIn("this reader", self.text(page, "#my-restore-from"))

        page.click("#my-install")
        page.wait_for_selector("#my-confirm:not([hidden])")
        self.assertEqual(page.locator("#my-checks > li[data-fail]").count(), 0)
        self.assertTrue(self.text(page, "#my-warn").startswith("REAL WRITE:"))
        self.assertIn("0x10000", self.text(page, "#my-warn"))
        page.fill("#my-typed", self.text(page, "#my-phrase"))
        page.click("#my-start")
        page.wait_for_selector('#strip[data-mode="real"]')
        self.assertEqual(self.text(page, "#strip-mode"), "Real write")
        page.wait_for_selector("#my-result:not([hidden])", timeout=20000)
        self.assertIn("Firmware written and checked", self.text(page, "#my-result-title"))
        page.click("#my-again")
        page.click("#my-lock-close")
        page.wait_for_selector("#my-lock-state:not([data-open])")
        self.assertTrue(page.is_disabled("#my-install"))
        self.assertNotIn(str(data), page.content())
        self.assertNotIn("02:00:00:00:00", page.content(), "the reader's MAC never reaches the page")

    def test_the_reader_link_pairs_lists_and_reads_with_the_simulated_reader(self) -> None:
        data = self.with_reader_mcp()
        page = self.open("device")
        page.wait_for_selector("#mcp-on:not([hidden])")
        self.assertEqual(self.text(page, "#mcp-tag"), "Simulated · made-up reader")
        self.assertTrue(page.is_checked('input[name="mcp-mode"][value="simulated"]'))
        self.assertIn("Not paired", self.text(page, "#mcp-paired"))
        self.assertTrue(page.locator("#mcp-query").is_hidden(), "no query before pairing")
        code = self.text(page, "#mcp-sim-code")
        self.assertRegex(code, r"^[A-Z2-7]{8}$")

        page.fill("#mcp-code", code)
        page.click("#mcp-pair-go")
        page.wait_for_selector("#mcp-sim-decide:not([hidden])")
        self.assertIn("approve « Pocket Hub (read-only) »", self.text(page, "#mcp-pair-state"))
        page.click("#mcp-sim-approve")
        page.wait_for_function(
            "() => document.querySelector('#mcp-paired').textContent.includes('rights read')"
        )
        self.assertIn("memory only", self.text(page, "#mcp-paired"))

        page.click("#mcp-test")
        page.wait_for_selector("#mcp-status > li >> nth=1")
        self.assertIn("accepts this Hub's token", self.text(page, "#mcp-status"))
        page.click("#mcp-tools")
        page.wait_for_function("() => document.querySelectorAll('#mcp-tool-list > li').length === 4")
        self.assertEqual(page.locator("#mcp-tool-list > li[data-fail]").count(), 0)

        page.select_option("#mcp-tool", "pb_memory_search")
        page.fill("#mcp-arg-query", "portal")
        page.click("#mcp-query-go")
        page.wait_for_selector("#mcp-answer:not([hidden])")
        self.assertTrue(self.text(page, "#mcp-answer-tag").startswith("Simulated answer"))
        self.assertIn("Inbox/idea.md", self.text(page, "#mcp-answer-text"))

        mcp = self.server.reader_mcp
        assert mcp is not None
        token = mcp._sim_token
        assert token
        self.assertNotIn(token, page.content())
        for path in data.rglob("*"):
            if path.is_file():
                self.assertNotIn(token, path.read_text(errors="replace"))

        page.click("#mcp-forget")
        page.wait_for_function(
            "() => document.querySelector('#mcp-pair-state').textContent.includes('list of agents')"
        )
        self.assertIn("Not paired", self.text(page, "#mcp-paired"))

    def test_the_reader_link_refuses_an_address_off_the_home_network(self) -> None:
        self.with_reader_mcp()
        page = self.open("device?lang=fr")
        page.wait_for_selector("#mcp-on:not([hidden])")
        page.check('input[name="mcp-mode"][value="real"]')
        page.wait_for_selector("#mcp-config:not([hidden])")
        self.assertEqual(self.text(page, "#mcp-tag"), "Réel · ta liseuse par Wi-Fi")
        self.assertTrue(page.is_disabled("#mcp-pair-go"), "no address yet")
        page.click("#mcp-config summary")
        page.fill("#mcp-address", "8.8.8.8")
        page.fill("#mcp-pin", "A" * 43 + "=")
        page.click("#mcp-save")
        page.wait_for_selector("#mcp-error:not([hidden])")
        self.assertIn("réseau de la maison", self.text(page, "#mcp-error"))
        self.assertIn("Pas encore d'adresse", self.text(page, "#mcp-target"))

    def test_a_folder_imported_while_the_page_is_open_shows_its_new_image(self) -> None:
        """Loop 023a: a rebuilt release replaces the kept one from a terminal; the old digest must go."""
        import hashlib

        self.with_made_up_release()
        page = self.open("firmware")
        page.wait_for_selector("#rel-local > li")
        assert self.server.catalogue is not None
        old = self.server.catalogue.local()[0]["image_sha256"]
        self.assertIn(old, self.text(page, "#rel-local"))
        rebuilt = fake_image(size=8192, version="fake-2")
        new = hashlib.sha256(rebuilt).hexdigest()
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        files = release_files(rebuilt, tag=MADE_UP, version="0.0.1-test")
        answer = self.server.catalogue.import_folder(write_release(Path(folder.name) / MADE_UP, files))
        self.assertEqual(answer["replaced"], {"image_sha256": old})
        self.go(page, "backups")
        self.go(page, "firmware")
        page.wait_for_function(
            "(sha) => document.querySelector('#rel-local').textContent.includes(sha)", arg=new
        )
        self.assertNotIn(old, self.text(page, "#rel-local"))
        self.assertEqual(page.locator("#rel-local > li").count(), 1)

    def test_an_install_needs_a_kept_backup_then_runs_in_simulation(self) -> None:
        self.with_made_up_release()
        data = self.with_backups(read_s=0.05)
        assert self.server.catalogue is not None
        release_dir = self.server.catalogue.folder / MADE_UP
        before = {p.name: p.read_bytes() for p in release_dir.iterdir()}
        page = self.open("firmware")
        self.assertIn("RC6", self.text(page, "#rel-rc6"))
        self.assertIn("never started on a reader", self.text(page, "#rel-rc6"))
        self.assertIn("D-051 to D-056", self.text(page, "#rel-rc6"))
        self.assertTrue(page.is_disabled("#upd-backup"), "no backup kept yet")
        self.assertFalse(page.locator("#upd-take").is_hidden())
        page.click("#upd-check")
        self.said(page, "3 checks did not pass. Nothing can be planned yet.")
        page.wait_for_selector("#upd-checks > li[data-fail]")
        failed = page.locator("#upd-checks > li[data-fail]")
        self.assertEqual(failed.count(), 3)
        self.assertTrue(page.locator("#upd-confirm").is_hidden())

        page.click("#upd-take")
        page.wait_for_selector("#s-backups:not([hidden])")
        self.take_backup(page, "works")
        self.go(page, "firmware")
        page.wait_for_selector("#upd-backup:not([disabled])")
        self.assertTrue(page.locator("#upd-take").is_hidden())
        page.click("#upd-check")
        self.said(page, f"Every check passed: rc5 to {MADE_UP}. Read the plan, then type its phrase.")
        page.wait_for_selector("#upd-confirm:not([hidden])")
        self.assertEqual(page.locator("#upd-checks > li").count(), 12)
        steps = self.text(page, "#upd-steps")
        self.assertIn("check the backup", steps)
        self.assertIn("at 0x10000 only", steps)
        self.assertTrue(page.is_disabled("#upd-start"))
        page.fill("#upd-typed", "flash")
        self.assertTrue(page.is_disabled("#upd-start"), "a wrong phrase does not wake the button")
        page.fill("#upd-typed", self.text(page, "#upd-phrase"))
        page.click("#upd-start")
        self.said(page, "The simulated install started. Its progress is shown below.")
        page.wait_for_selector("#upd-result:not([hidden])", timeout=20000)
        self.said(
            page, "Simulated install finished: written and verified. Nothing was written to any reader."
        )
        self.assertEqual(page.locator('#upd-stages > li[data-state="done"]').count(), 4)
        self.assertEqual({p.name: p.read_bytes() for p in release_dir.iterdir()}, before)
        self.assertFalse((data / "backups").exists())
        events = [e["event"] for e in self.ops.journal.entries()]
        self.assertEqual(events[-3:], ["planned", "confirmed", "executed"])

        page.click("#upd-again")
        self.install(page, "verify_fails")
        self.said(
            page,
            "What was written does not match the image. With a real reader: restore the backup named "
            "in the plan.",
        )
        self.assertEqual(page.locator('#upd-stages > li[data-state="failed"]').count(), 1)

        # Loop 023: the failed install offers the rollback to the backup its plan named.
        self.assertFalse(page.locator("#upd-rollback").is_hidden())
        self.rollback(page, "works")
        self.said(
            page,
            "Simulated rollback finished: the backup written back and verified. Nothing was written to "
            "any reader.",
        )
        self.assertTrue(page.locator("#upd-confirm").is_hidden(), "the plan is gone once the job started")
        self.assertEqual(page.locator('#upd-stages > li[data-state="done"]').count(), 4)
        self.assertIn("Write the whole backup from 0x0", self.text(page, "#upd-stages"))
        self.assertTrue(page.locator("#upd-rollback").is_hidden(), "no rollback of a rollback")
        self.assertEqual({p.name: p.read_bytes() for p in release_dir.iterdir()}, before)
        self.assertFalse((data / "backups").exists())
        page.click("#upd-again")
        self.assertTrue(page.locator("#upd-rb-note").is_hidden())
        self.assertEqual(self.text(page, "#upd-start-label"), "Start the simulated install")

    def test_the_real_usb_list_is_read_only_asked_for_and_kept_apart(self) -> None:
        self.server.usb = UsbLister(X4PRO_PLUGGED)
        page = self.open("device")
        self.assertFalse(page.is_disabled("#usb-look"))
        self.assertEqual(
            self.text(page, "#usb-note"), "Reads Windows's list only. Nothing is sent to the reader."
        )
        self.assertTrue(page.locator("#usb-listed").is_hidden())
        self.assertFalse(
            any("/api/usb" in url for url in self.requests), "nothing is listed before the click"
        )
        self.assertEqual(
            self.text(page, "#strip-real-value"), "Not listed yet. A read-only list is in Device."
        )

        page.click("#usb-look")
        page.wait_for_selector("#usb-listed:not([hidden])")
        self.said(page, "COM5: possibly your X4 Pro (read-only).")
        self.assertEqual(sum("/api/usb" in url for url in self.requests), 1)
        self.assertRegex(self.text(page, "#usb-listed"), r"^Windows lists 1 serial port \(.+\)\.$")
        port = "#usb-ports > li"
        self.assertEqual(page.locator(port).count(), 1)
        self.assertEqual(self.text(page, f'{port} [data-slot="port"]'), "COM5")
        self.assertEqual(self.text(page, f'{port} [data-slot="tag"]').upper(), "REAL · READ-ONLY")
        self.assertEqual(self.text(page, f'{port} [data-slot="ident"]'), "Possibly your X4 Pro")
        self.assertEqual(self.text(page, f'{port} [data-slot="ids"]'), "303A:1001")
        self.assertEqual(self.text(page, f'{port} [data-slot="firmware"]'), "Not read: the port stays closed")
        self.assertEqual(page.locator("#usb .tag.sim, #usb [data-sim]").count(), 0, "no checkerboard on real")
        # The strip keeps saying simulation for the bench, and names the real port apart.
        self.assertEqual(self.text(page, "#strip-mode").upper(), "SIMULATION")
        self.assertEqual(self.text(page, "#strip-real-value"), "COM5: possibly your X4 Pro (read-only).")
        # The bench is unchanged, and the planners offer only the simulated reader.
        self.assertEqual(self.text(page, '#devices [data-slot="port"]'), "SIM1")
        self.go(page, "backups")
        options = page.locator("#bk-device option").evaluate_all("(os) => os.map((o) => o.value)")
        self.assertEqual(options, ["sim-x4pro-1"])
        body = str(page.inner_text("body"))
        for secret in (FAKE_MAC_SERIAL, FAKE_INSTANCE):
            self.assertNotIn(secret, body)
        for name in SECTIONS:
            self.go(page, name)
            words = str(page.inner_text("body")).lower()
            for claim in CLAIMS:
                self.assertNotIn(claim, words, f"usb / {name}")

        french = self.open("device?lang=fr")
        french.click("#usb-look")
        french.wait_for_selector("#usb-listed:not([hidden])")
        self.assertEqual(self.text(french, '#usb-ports [data-slot="ident"]'), "Peut-être ta X4 Pro")
        self.assertEqual(
            self.text(french, "#strip-real-value"), "COM5 : peut-être ta X4 Pro (lecture seule)."
        )

    def test_a_source_the_page_does_not_know_is_never_called_a_simulation(self) -> None:
        for change in ({"device_source": "usb"}, {"hardware_actions": "enabled"}):
            with self.subTest(change=change):
                context = self.browser.new_context(**ENGLISH_LIGHT_DESKTOP)
                self.addCleanup(context.close)
                page = context.new_page()
                page.on("pageerror", lambda err: self.problems.append(f"uncaught: {err}"))
                page.on("request", lambda req: self.requests.append(req.url))

                def altered(route: Any, _request: Any = None, change: dict[str, str] = change) -> None:
                    answer = route.fetch()
                    route.fulfill(response=answer, json={**answer.json(), **change})

                page.route("**/api/status", altered)
                page.goto(self.server.url)
                page.wait_for_selector('#strip[data-mode="unknown"]')
                self.assertEqual(self.text(page, "#strip-mode").upper(), "UNKNOWN STATE")
                self.assertIn(next(iter(change.values())), self.text(page, "#strip-main"))
                self.assertEqual(page.locator("main .tag.sim:visible").count(), 0)
                self.assertEqual(self.text(page, "#card-reader .tag").upper(), "UNVERIFIED")
                self.assertNotIn("Xteink", self.text(page, "#card-reader .stat-value"))
                self.assertEqual(page.locator("#home-art .reader.ghost").count(), 1)
                self.go(page, "backups")
                self.assertTrue(page.is_disabled('#planner-backups [data-act="plan"]'))
                self.assertIn("rehearsals are switched off", self.text(page, "#bk-device-hint"))
                self.go(page, "device")
                self.assertEqual(self.text(page, "#devices .device-main > .tag").upper(), "UNVERIFIED")
                self.assertEqual(page.locator("#devices .reader[data-sim]").count(), 0)

    # --- language and appearance ----------------------------------------------------

    def test_language_and_appearance_live_in_the_address_and_nowhere_else(self) -> None:
        page = self.open("settings")
        self.assertEqual(page.get_attribute("html", "lang"), "en")
        page.check('#set-lang input[value="fr"]')
        page.wait_for_function("() => document.documentElement.lang === 'fr'")
        self.assertEqual(self.text(page, "#h-settings"), "Paramètres")
        self.assertIn("lang=fr", page.url)
        self.assertEqual(page.title(), "Paramètres · Pocket Hub")
        self.assertEqual(
            self.text(page, "#strip-main"), "Les actions matérielles sont désactivées dans cette version."
        )
        self.assertEqual(page.get_attribute('.nav a[data-route="device"]', "href"), "#/device?lang=fr")
        self.assertTrue(page.is_checked('#set-lang input[value="fr"]'))

        page.check('#set-theme input[value="dark"]')
        page.wait_for_function("() => document.documentElement.dataset.theme === 'dark'")
        self.assertIn("theme=dark", page.url)
        self.assertEqual(
            page.evaluate("() => getComputedStyle(document.body).backgroundColor"), "rgb(22, 22, 22)"
        )

        # The choices follow the links, and survive a reload because they are in the address.
        page.click('.nav a[data-route="device"]')
        page.wait_for_selector("#s-device:not([hidden])")
        self.assertEqual(self.text(page, "#h-device"), "Appareil")
        self.assertEqual(self.text(page, "#devices .device-main > .tag").upper(), "SIMULÉ")
        page.reload()
        page.wait_for_selector('body[data-conn="ok"]')
        self.assertTrue(self.shown(page, "#s-device"), "a reload stays on the same section")
        self.assertFalse(self.shown(page, "#s-home"))
        self.assertEqual(page.get_attribute("html", "lang"), "fr")
        self.assertEqual(page.get_attribute("html", "data-theme"), "dark")
        # The Hub's own sentences stay in English, and are marked as such.
        self.go(page, "backups")
        page.click('#planner-backups [data-act="plan"]')
        self.state(page, "backups", "planned")
        self.assertEqual(page.get_attribute('#planner-backups [data-slot="plan-steps"]', "lang"), "en")

        stored = page.evaluate(
            "() => ({ local: window.localStorage.length, session: window.sessionStorage.length,"
            " cookie: document.cookie })"
        )
        self.assertEqual(stored, {"local": 0, "session": 0, "cookie": ""})
        cookies = page.context.cookies()
        self.assertEqual([c["name"] for c in cookies], ["pocket_hub"])
        self.assertTrue(cookies[0]["httpOnly"])
        self.assertEqual(cookies[0]["sameSite"], "Strict")

        # With no choice in the address, the browser's language and the system's theme decide.
        french = self.open(locale="fr-CA", scheme="dark")
        self.assertEqual(french.get_attribute("html", "lang"), "fr")
        self.assertIsNone(french.get_attribute("html", "data-theme"))
        self.assertEqual(self.text(french, "#h-home"), "Accueil")
        self.assertEqual(
            french.evaluate("() => getComputedStyle(document.body).backgroundColor"), "rgb(22, 22, 22)"
        )
        self.assertEqual(french.locator("main > section:not([hidden]) [data-i18n]:empty").count(), 0)

    # --- the Hub going away -----------------------------------------------------------

    def launch(self, port: int) -> tuple[subprocess.Popen[str], str]:
        """Starts the real command, as its user would, and returns it with the address it prints."""
        hub = subprocess.Popen(
            # --no-hardware: a test never holds the real runner, even on the owner's Windows (D-070)
            [sys.executable, "-m", "pocket_hub", "serve", "--port", str(port), "--no-hardware"],
            cwd=HUB_DIR,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            env={**os.environ, "PYTHONUNBUFFERED": "1"},
        )
        self.addCleanup(self.end, hub)
        assert hub.stdout is not None
        for line in hub.stdout:
            if "http://" in line:
                return hub, line.strip()
        self.fail("the Hub printed no address")

    def end(self, hub: subprocess.Popen[str]) -> None:
        if hub.poll() is None:
            hub.kill()
        hub.wait(timeout=10)
        if hub.stdout is not None:
            hub.stdout.close()

    def test_stopped_hub_then_restarted_hub(self) -> None:
        hub, address = self.launch(0)
        origin = address.split("/?")[0]
        self.allowed_hosts.add(origin)
        page = self.open(url=address)
        self.assertEqual(self.text(page, "#conn-state"), "Hub answering")
        self.assertFalse(self.shown(page, "#alert"))

        self.end(hub)
        page.click("#refresh")
        page.wait_for_selector('body[data-conn="offline"]')
        self.assertEqual(self.text(page, "#conn-state"), "Not answering")
        self.assertTrue(self.shown(page, "#alert"))
        self.assertEqual(self.text(page, "#alert-title"), "The Hub is not answering.")
        self.assertIn("the last state this page received", self.text(page, "#alert-body"))
        self.assertEqual(self.text(page, "#home-lead"), "The Hub is not answering.")
        self.assertEqual(self.text(page, "#strip-main"), SAFETY_SENTENCE)
        self.go(page, "backups")
        self.assertTrue(page.is_disabled('#planner-backups [data-act="plan"]'))
        self.assertIn("rehearsals are paused", self.text(page, "#bk-device-hint"))
        self.go(page, "device")
        self.assertTrue(page.is_disabled('#scenario-list input[value="none"]'))
        page.evaluate("() => window.scrollTo(0, document.body.scrollHeight)")
        self.assertTrue(page.locator("#alert").is_visible(), "the alert stays in view")

        # Started again on the same port: a new key, so this page is told it cannot be reused.
        _, again = self.launch(int(origin.rsplit(":", 1)[1]))
        self.assertNotEqual(again, address)
        page.click("#alert-retry")
        page.wait_for_selector('body[data-conn="unauthorized"]')
        self.assertEqual(self.text(page, "#conn-state"), "Key no longer valid")
        self.assertEqual(self.text(page, "#alert-title"), "This page's key is no longer valid.")
        # Reloading does not let the old page in: the Hub answers with its own explanation.
        answer = page.reload()
        self.assertEqual(answer.status, 401)
        self.assertIn("printed in the terminal", self.text(page, "main"))
        self.assertEqual(page.locator("script").count(), 0)
        self.assertGreater(page.evaluate("() => document.styleSheets[0].cssRules.length"), 50)
        self.problems.clear()  # a refused connection is what this test asks for

    # --- sizes and legibility -----------------------------------------------------------

    def test_phone_width_no_sideways_scroll_and_targets_a_finger_can_hit(self) -> None:
        page = self.open(width=390, height=844)
        self.server.source.set_scenario("two")
        page.click("#refresh")
        page.wait_for_function("() => document.querySelectorAll('#devices > li').length === 2")
        for lang in ("en", "fr"):
            for name in SECTIONS:
                page.evaluate("([s, l]) => { location.hash = `#/${s}?lang=${l}`; }", [name, lang])
                page.wait_for_selector(f"#s-{name}:not([hidden])")
                if name == "firmware":
                    page.click('#planner-firmware [data-act="example"]')
                    page.click('#planner-firmware [data-act="plan"]')
                    self.state(page, "firmware", "planned")
                widths = page.evaluate(
                    "() => [document.documentElement.scrollWidth, document.documentElement.clientWidth]"
                )
                self.assertLessEqual(widths[0], widths[1], f"{name} ({lang}) scrolls sideways")
                wide = page.evaluate(
                    "() => [...document.querySelectorAll('main *')].filter((el) => el.checkVisibility()"
                    " && el.getBoundingClientRect().right > window.innerWidth + 1"
                    " && !el.closest('.nav')).map((el) => el.tagName + '.' + el.className)"
                )
                self.assertEqual(wide, [], f"{name} ({lang})")
                small = [t for t in page.evaluate(TARGETS_JS) if t["h"] < 44 or t["w"] < 44]
                self.assertEqual(small, [], f"{name} ({lang})")
        # The six sections stay reachable: the navigation scrolls, the page does not.
        self.assertEqual(page.locator(".nav a:visible").count(), 6)

    def test_contrast_of_every_text_shown_in_both_themes(self) -> None:
        measured = 0
        for scheme in ("light", "dark"):
            page = self.open(scheme=scheme)
            self.go(page, "backups")
            page.click('#planner-backups [data-act="plan"]')
            self.state(page, "backups", "planned")
            self.go(page, "firmware")
            page.click('#planner-firmware [data-act="plan"]')
            page.wait_for_selector('#planner-firmware [data-slot="plan-error"]:not([hidden])')
            for name in SECTIONS:
                self.go(page, name)
                found = page.evaluate(CONTRAST_JS)
                self.assertEqual(found["failures"], [], f"{scheme} / {name}")
                measured += found["measured"]
        self.assertGreater(measured, 600, "the measure looked at too little to mean anything")

    # --- pictures for the devlog ----------------------------------------------------------

    def test_screenshots_for_the_devlog(self) -> None:
        folder = os.environ.get("POCKET_HUB_SHOTS")
        if not folder:
            self.skipTest("POCKET_HUB_SHOTS is not set: no screenshot written")
        out = Path(folder)
        out.mkdir(parents=True, exist_ok=True)

        def settle(page: Any) -> None:
            page.wait_for_function("() => document.fonts.status === 'loaded'")
            page.evaluate("() => window.scrollTo(0, 0)")

        def shot(page: Any, name: str, full: bool = True) -> None:
            settle(page)
            page.screenshot(path=str(out / f"{name}.png"), full_page=full)

        desk = self.open()
        shot(desk, "home-1280", full=False)
        self.go(desk, "device")
        desk.check('#scenario-list input[value="two"]')
        desk.wait_for_function("() => document.querySelectorAll('#devices > li').length === 2")
        shot(desk, "device-two-1280")
        desk.check('#scenario-list input[value="none"]')
        desk.wait_for_selector("#devices-empty:not([hidden])")
        shot(desk, "device-none-1280")
        desk.check('#scenario-list input[value="x4pro"]')
        desk.wait_for_function("() => document.querySelectorAll('#devices > li').length === 1")
        self.go(desk, "firmware")
        desk.click('#planner-firmware [data-act="plan"]')
        desk.wait_for_selector('#planner-firmware [data-slot="plan-error"]:not([hidden])')
        shot(desk, "firmware-refused-1280")
        self.go(desk, "backups")
        desk.click('#planner-backups [data-act="plan"]')
        self.state(desk, "backups", "planned")
        desk.fill("#bk-phrase", self.text(desk, '#planner-backups [data-slot="phrase"]'))
        desk.click('#planner-backups [data-act="confirm"]')
        self.state(desk, "backups", "confirmed")
        desk.click('#planner-backups [data-act="run"]')
        self.state(desk, "backups", "done")
        shot(desk, "backups-done-1280")
        self.go(desk, "assistant")
        shot(desk, "assistant-1280")
        self.go(desk, "settings")
        shot(desk, "settings-1280")
        self.go(desk, "home")
        shot(desk, "home-after-rehearsal-1280")

        self.with_catalogue(
            {
                MADE_UP: release_files(tag=MADE_UP),
                "rc0": release_files(fake_image(chip_id=5), tag="rc0", hardware=C3_HARDWARE),
            }
        )
        self.with_backups(read_s=0.05)
        fw = self.open("firmware")
        fw.click("#rel-look")
        fw.wait_for_selector("#rel-list > li")
        fw.click('#rel-list > li:nth-child(1) [data-act="download"]')
        fw.wait_for_selector("#rel-local > li")
        fw.click("#upd-check")
        fw.wait_for_selector("#upd-checks > li")
        shot(fw, "firmware-releases-1280")
        fw_fr = self.open("firmware", width=390, height=844, scheme="dark", locale="fr-CA")
        fw_fr.click("#upd-check")
        fw_fr.wait_for_selector("#upd-checks > li")
        fw_fr.wait_for_function("() => document.fonts.status === 'loaded'")
        fw_fr.screenshot(path=str(out / "firmware-update-390-dark-fr.png"), full_page=True)

        self.server.usb = UsbLister(X4PRO_PLUGGED)
        listed = self.open("device")
        listed.click("#usb-look")
        listed.wait_for_selector("#usb-listed:not([hidden])")
        shot(listed, "device-usb-1280")
        listed_fr = self.open("device", width=390, height=844, scheme="dark", locale="fr-CA")
        listed_fr.click("#usb-look")
        listed_fr.wait_for_selector("#usb-listed:not([hidden])")
        listed_fr.locator("#usb").scroll_into_view_if_needed()
        listed_fr.wait_for_function("() => document.fonts.status === 'loaded'")
        listed_fr.screenshot(path=str(out / "device-usb-390-dark-fr.png"), full_page=True)

        dark = self.open(scheme="dark", locale="fr-CA")
        shot(dark, "home-1280-dark-fr", full=False)

        phone = self.open(width=390, height=844)
        shot(phone, "home-390", full=False)
        self.go(phone, "device")
        shot(phone, "device-390")
        phone_dark = self.open(width=390, height=844, scheme="dark", locale="fr-CA")
        shot(phone_dark, "home-390-dark-fr", full=False)

        self.with_backups(read_s=0.05)
        take = self.open("backups")
        self.take_backup(take, "works")
        take.wait_for_selector("#bk-records > li")
        shot(take, "backups-take-1280")
        take_fr = self.open("backups", width=390, height=844, scheme="dark", locale="fr-CA")
        self.take_backup(take_fr, "reads_differ")
        take_fr.locator("#take-job").scroll_into_view_if_needed()
        take_fr.wait_for_function("() => document.fonts.status === 'loaded'")
        take_fr.screenshot(path=str(out / "backups-take-failed-390-dark-fr.png"), full_page=True)

        self.with_made_up_release()
        self.with_backups(read_s=0.05)
        upd = self.open("backups")
        self.take_backup(upd, "works")
        self.go(upd, "firmware")
        upd.wait_for_selector("#upd-backup:not([disabled])")
        self.install(upd, "works")
        upd.locator("#update").scroll_into_view_if_needed()
        shot(upd, "firmware-install-1280")
        upd_fr = self.open("firmware", width=390, height=844, scheme="dark", locale="fr-CA")
        upd_fr.wait_for_selector("#upd-backup:not([disabled])")
        self.install(upd_fr, "unplugged")
        upd_fr.locator("#upd-job").scroll_into_view_if_needed()
        upd_fr.wait_for_function("() => document.fonts.status === 'loaded'")
        upd_fr.screenshot(path=str(out / "firmware-install-failed-390-dark-fr.png"), full_page=True)
        self.rollback(upd_fr, "works")
        upd_fr.locator("#upd-job").scroll_into_view_if_needed()
        upd_fr.screenshot(path=str(out / "firmware-rollback-390-dark-fr.png"), full_page=True)
        upd.click("#upd-again")
        self.install(upd, "verify_fails")
        self.rollback(upd, "works")
        upd.locator("#update").scroll_into_view_if_needed()
        shot(upd, "firmware-rollback-1280")

        self.with_my_device(read_s=1.0)
        my = self.open("device")
        my.wait_for_selector("#my-ports input[value=COM7]")
        my.locator("#mydev").scroll_into_view_if_needed()
        my.screenshot(path=str(out / "mydevice-nothing-chosen-1280.png"))
        my.check("#my-ports input[value=COM7]")
        my.wait_for_function("() => !document.querySelector('#my-identify').disabled")
        self.my_action(my, "#my-identify", 4)
        my.wait_for_selector("#my-result:not([hidden])")
        my.click("#my-again")
        my.wait_for_function("() => !document.querySelector('#my-backup').disabled")
        my.click("#my-backup")
        my.wait_for_selector("#my-confirm:not([hidden])")
        my.fill("#my-typed", self.text(my, "#my-phrase"))
        my.locator("#my-confirm").scroll_into_view_if_needed()
        my.screenshot(path=str(out / "mydevice-backup-plan-1280.png"))
        my.click("#my-start")
        my.wait_for_selector('#strip[data-mode="real"]')
        my.wait_for_selector('#my-stages li[data-state="running"]')
        my.screenshot(path=str(out / "mydevice-backup-running-1280.png"))
        my.wait_for_selector("#my-result:not([hidden])", timeout=20000)
        my.locator("#my-job").scroll_into_view_if_needed()
        my.screenshot(path=str(out / "mydevice-backup-done-1280.png"))
        my_fr = self.open("device", width=390, height=844, scheme="dark", locale="fr-CA")
        my_fr.wait_for_selector("#my-ports input[value=COM7]")
        my_fr.click("#my-identify") if not my_fr.is_disabled("#my-identify") else None
        my_fr.wait_for_selector("#my-confirm:not([hidden])")
        my_fr.locator("#my-confirm").scroll_into_view_if_needed()
        my_fr.wait_for_function("() => document.fonts.status === 'loaded'")
        my_fr.screenshot(path=str(out / "mydevice-identify-390-dark-fr.png"))

        # Loop 025: the write lock, an install on the simulated runner, and the reader over Wi-Fi.
        self.with_my_device(catalogue=True, read_s=0.05)
        wr = self.open("device")
        wr.wait_for_selector("#my-ports input[value=COM7]")
        wr.locator("#my-writes").scroll_into_view_if_needed()
        wr.screenshot(path=str(out / "mydevice-writes-locked-1280.png"))
        wr.check("#my-ports input[value=COM7]")
        wr.wait_for_function("() => !document.querySelector('#my-identify').disabled")
        self.my_action(wr, "#my-identify", 4)
        wr.wait_for_selector("#my-result:not([hidden])")
        wr.click("#my-again")
        self.my_action(wr, "#my-backup", 7)
        wr.wait_for_selector("#my-result:not([hidden])", timeout=20000)
        wr.click("#my-again")
        wr.fill("#my-lock-typed", "write to my reader")
        wr.click("#my-lock-open")
        wr.wait_for_function("() => !document.querySelector('#my-install').disabled")
        wr.click("#my-install")
        wr.wait_for_selector("#my-confirm:not([hidden])")
        wr.fill("#my-typed", self.text(wr, "#my-phrase"))
        wr.locator("#my-checks").scroll_into_view_if_needed()
        wr.screenshot(path=str(out / "mydevice-install-plan-1280.png"))
        wr.click("#my-start")
        wr.wait_for_selector("#my-result:not([hidden])", timeout=20000)
        wr.locator("#my-job").scroll_into_view_if_needed()
        wr.screenshot(path=str(out / "mydevice-install-done-1280.png"))

        self.with_reader_mcp()
        link = self.open("device")
        link.wait_for_selector("#mcp-on:not([hidden])")
        link.fill("#mcp-code", self.text(link, "#mcp-sim-code"))
        link.click("#mcp-pair-go")
        link.wait_for_selector("#mcp-sim-decide:not([hidden])")
        link.click("#mcp-sim-approve")
        link.wait_for_selector("#mcp-query:not([hidden])")
        link.click("#mcp-test")
        link.wait_for_selector("#mcp-status > li >> nth=1")
        link.click("#mcp-tools")
        link.wait_for_function("() => document.querySelectorAll('#mcp-tool-list > li').length === 4")
        link.select_option("#mcp-tool", "pb_read_note")
        link.fill("#mcp-arg-path", "Projects/pocket-brain.md")
        link.click("#mcp-query-go")
        link.wait_for_selector("#mcp-answer:not([hidden])")
        link.locator("#mcp").screenshot(path=str(out / "mcp-simulated-1280.png"))
        link_fr = self.open("device", width=390, height=844, scheme="dark", locale="fr-CA")
        link_fr.wait_for_selector("#mcp-on:not([hidden])")
        link_fr.check('input[name="mcp-mode"][value="real"]')
        link_fr.wait_for_selector("#mcp-config:not([hidden])")
        link_fr.locator("#mcp-config").scroll_into_view_if_needed()
        link_fr.wait_for_function("() => document.fonts.status === 'loaded'")
        link_fr.screenshot(path=str(out / "mcp-real-setup-390-dark-fr.png"))

        gate = self.browser.new_context(**ENGLISH_LIGHT_DESKTOP).new_page()
        self.addCleanup(gate.context.close)
        gate.goto(f"{self.base}/")
        gate.wait_for_function("() => document.fonts.status === 'loaded'")
        gate.screenshot(path=str(out / "no-key-1280.png"))
        self.assertGreaterEqual(len(list(out.glob("*.png"))), 20)


if __name__ == "__main__":
    unittest.main()
