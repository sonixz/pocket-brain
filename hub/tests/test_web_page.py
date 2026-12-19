"""The page as written, without a browser: structure, names, honest controls, nothing inline.

These checks read ``web/index.html`` and ``web/401.html`` with the standard library's parser.
What the page does once its script runs is checked in ``tests/web`` (logic) and in
``tests/test_browser.py`` (a real browser, when one is installed).
"""

from __future__ import annotations

import re
import unittest
from dataclasses import dataclass, field
from html.parser import HTMLParser
from pathlib import Path

from pocket_hub.server import STATIC, WEB_DIR

REPO = Path(__file__).resolve().parents[2]
SECTIONS = ["home", "device", "firmware", "backups", "assistant", "settings"]
VOID = {"meta", "link", "input", "br", "hr", "img", "source", "wbr", "area", "base", "col", "embed", "track"}
CONTROLS = {"input", "select", "textarea", "button"}
SAFETY_SENTENCE = "Hardware actions are disabled in this version."


@dataclass
class Node:
    tag: str
    attrs: dict[str, str]
    parent: Node | None
    children: list[Node] = field(default_factory=list)
    text: str = ""

    def ancestors(self) -> list[Node]:
        out = []
        node = self.parent
        while node is not None:
            out.append(node)
            node = node.parent
        return out

    def within(self, tag: str) -> bool:
        return any(node.tag == tag for node in self.ancestors())

    def walk(self) -> list[Node]:
        out = [self]
        for child in self.children:
            out.extend(child.walk())
        return out

    def all_text(self) -> str:
        return " ".join((self.text + " " + " ".join(c.all_text() for c in self.children)).split())

    def has(self, name: str) -> bool:
        return name in self.attrs


class Tree(HTMLParser):
    def __init__(self) -> None:
        super().__init__(convert_charrefs=True)
        self.root = Node("#root", {}, None)
        self.here = self.root

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        node = Node(tag, {key: value or "" for key, value in attrs}, self.here)
        self.here.children.append(node)
        if tag not in VOID:
            self.here = node

    def handle_startendtag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        self.here.children.append(Node(tag, {key: value or "" for key, value in attrs}, self.here))

    def handle_endtag(self, tag: str) -> None:
        node: Node | None = self.here
        while node is not None and node.tag != tag:
            node = node.parent
        if node is None or node.parent is None:
            raise AssertionError(f"</{tag}> closes nothing")
        if node is not self.here:
            raise AssertionError(f"</{tag}> closes <{self.here.tag}> first")
        self.here = node.parent

    def handle_data(self, data: str) -> None:
        self.here.text += data


def parse(name: str) -> list[Node]:
    tree = Tree()
    tree.feed((WEB_DIR / name).read_text(encoding="utf-8"))
    tree.close()
    if tree.here is not tree.root:
        raise AssertionError(f"{name}: <{tree.here.tag}> is never closed")
    return tree.root.walk()[1:]


class PageTests(unittest.TestCase):
    nodes: list[Node]
    live: list[Node]

    @classmethod
    def setUpClass(cls) -> None:
        cls.nodes = parse("index.html")
        # What exists when the page loads: everything but the templates' contents.
        cls.live = [node for node in cls.nodes if not node.within("template")]

    def by_id(self, ident: str) -> Node:
        found = [node for node in self.nodes if node.attrs.get("id") == ident]
        self.assertEqual(len(found), 1, ident)
        return found[0]

    def of(self, tag: str, nodes: list[Node] | None = None) -> list[Node]:
        return [node for node in (self.live if nodes is None else nodes) if node.tag == tag]

    # --- shape ----------------------------------------------------------------

    def test_document_basics(self) -> None:
        html = self.of("html")[0]
        self.assertEqual(html.attrs["lang"], "en")
        self.assertEqual(self.of("title")[0].all_text(), "Pocket Hub")
        viewport = [m for m in self.of("meta") if m.attrs.get("name") == "viewport"]
        self.assertEqual(viewport[0].attrs["content"], "width=device-width, initial-scale=1")
        self.assertEqual(len(self.of("main")), 1)
        self.assertEqual(len(self.of("nav")), 1)
        self.assertTrue(self.of("nav")[0].has("aria-label"))

    def test_six_sections_in_the_owners_order(self) -> None:
        links = [a for a in self.of("a") if a.within("nav")]
        self.assertEqual([a.attrs["href"] for a in links], [f"#/{name}" for name in SECTIONS])
        self.assertEqual([a.attrs["data-route"] for a in links], SECTIONS)
        sections = [s for s in self.of("section") if s.has("data-section")]
        self.assertEqual([s.attrs["data-section"] for s in sections], SECTIONS)
        self.assertEqual([s.attrs["data-section"] for s in sections if not s.has("hidden")], ["home"])
        for section in sections:
            self.assertEqual(section.parent.tag if section.parent else "", "main")

    def test_each_section_has_one_heading_that_names_it(self) -> None:
        for section in [s for s in self.of("section") if s.has("data-section")]:
            name = section.attrs["data-section"]
            headings = [n for n in section.walk() if n.tag == "h1"]
            self.assertEqual(len(headings), 1, name)
            self.assertEqual(headings[0].attrs["id"], f"h-{name}")
            self.assertEqual(headings[0].attrs["tabindex"], "-1", "focus lands on it after a move")
            self.assertEqual(section.attrs["aria-labelledby"], f"h-{name}")
            self.assertEqual(section.attrs["id"], f"s-{name}")
        self.assertEqual(len(self.of("h1")), len(SECTIONS))

    def test_headings_do_not_skip_a_level(self) -> None:
        for section in [s for s in self.of("section") if s.has("data-section")]:
            level = 0
            for node in section.walk():
                if re.fullmatch(r"h[1-6]", node.tag):
                    now = int(node.tag[1])
                    self.assertLessEqual(now, level + 1, f"{section.attrs['id']}: {node.all_text()}")
                    level = now
        # The planner is copied under an h2: its own headings are h3.
        planner = self.by_id("tpl-planner")
        self.assertEqual({n.tag for n in planner.walk() if re.fullmatch(r"h[1-6]", n.tag)}, {"h3"})

    def test_skip_link_comes_first_and_reaches_the_content(self) -> None:
        first = next(node for node in self.live if node.tag in {"a", "button", "input"})
        self.assertEqual(first.attrs.get("href"), "#main")
        self.assertEqual(self.by_id("main").attrs["tabindex"], "-1")

    # --- the mode strip ---------------------------------------------------------

    def test_the_mode_is_said_outside_the_sections_so_every_section_shows_it(self) -> None:
        strip = self.by_id("strip")
        self.assertFalse(strip.within("main"))
        self.assertFalse(strip.within("section"))
        self.assertFalse(any(node.has("hidden") for node in [strip, *strip.ancestors()]))
        self.assertEqual(strip.attrs["role"], "note")
        self.assertEqual(strip.attrs["data-mode"], "simulation")
        self.assertEqual(self.by_id("strip-mode").all_text(), "Simulation")
        self.assertEqual(self.by_id("strip-main").all_text(), SAFETY_SENTENCE)
        words = strip.all_text()
        self.assertIn("Real device", words)
        self.assertIn("Not listed yet. A read-only list is in Device.", words)
        order = [node.attrs.get("id") for node in self.live if node.attrs.get("id") in {"strip", "main"}]
        self.assertEqual(order, ["strip", "main"])

    def test_states_that_change_are_announced(self) -> None:
        live = self.by_id("live")
        self.assertEqual((live.attrs["role"], live.attrs["aria-live"]), ("status", "polite"))
        alert = self.by_id("alert")
        self.assertEqual(alert.attrs["role"], "alert")
        self.assertTrue(alert.has("hidden"))
        for slot in ("plan-error", "confirm-error", "run-error"):
            box = next(n for n in self.nodes if n.attrs.get("data-slot") == slot)
            self.assertEqual(box.attrs["role"], "alert", slot)

    # --- nothing inline, nothing from elsewhere ---------------------------------

    def test_nothing_inline(self) -> None:
        for name in ("index.html", "401.html"):
            for node in parse(name):
                self.assertNotEqual(node.tag, "style", name)
                self.assertNotIn("style", node.attrs, f"{name}: <{node.tag}>")
                for attr in node.attrs:
                    self.assertFalse(attr.startswith("on"), f"{name}: {attr} on <{node.tag}>")
                if node.tag == "script":
                    self.assertTrue(node.attrs.get("src"), name)
                    self.assertEqual(node.text.strip(), "", name)
                if node.tag in {"iframe", "object", "embed", "form"} and name == "401.html":
                    self.fail(f"401.html holds a <{node.tag}>")

    def test_the_page_names_only_files_the_server_gives_out(self) -> None:
        for name in ("index.html", "401.html"):
            for node in parse(name):
                for attr in ("src", "href", "action", "poster", "data"):
                    value = node.attrs.get(attr)
                    if value is None or node.tag == "use" or value.startswith("#"):
                        continue
                    self.assertIn(value, STATIC, f"{name}: {attr}={value}")
        css = (WEB_DIR / "style.css").read_text(encoding="utf-8")
        for target in re.findall(r"url\(\s*[\"']?([^\"')]+)", css):
            self.assertIn(target, STATIC, f"style.css: {target}")
        scripts = {"app.js", "core.mjs", "strings.mjs"}
        for script in scripts:
            text = (WEB_DIR / script).read_text(encoding="utf-8")
            for target in re.findall(r"""from\s+["']([^"']+)["']""", text):
                self.assertTrue(target.startswith("./"), f"{script}: {target}")
                self.assertIn(f"/static/{target[2:]}", STATIC, f"{script}: {target}")
        module = self.of("script")
        self.assertEqual([(s.attrs["type"], s.attrs["src"]) for s in module], [("module", "/static/app.js")])

    # --- names and references ---------------------------------------------------

    def test_ids_are_unique_and_references_resolve(self) -> None:
        ids = [node.attrs["id"] for node in self.nodes if node.has("id")]
        self.assertEqual(len(ids), len(set(ids)), [i for i in ids if ids.count(i) > 1])
        known = set(ids)
        for node in self.nodes:
            for attr in ("for", "aria-labelledby", "aria-describedby", "aria-controls"):
                for ref in node.attrs.get(attr, "").split():
                    self.assertIn(ref, known, f"{attr}={ref} on <{node.tag}>")
            href = node.attrs.get("href", "")
            if href.startswith("#/"):
                self.assertIn(href[2:], SECTIONS, href)
                self.assertEqual(node.attrs.get("data-route"), href[2:], "the script rewrites these links")
            elif href.startswith("#"):
                self.assertIn(href[1:], known, f"href={href} on <{node.tag}>")

    def test_template_names_resolve_once_prefixed(self) -> None:
        for template in self.of("template"):
            inside = template.walk()[1:]
            names = [node.attrs["data-id"] for node in inside if node.has("data-id")]
            self.assertEqual(len(names), len(set(names)), template.attrs["id"])
            for node in inside:
                self.assertNotIn("id", node.attrs, "a template is copied: fixed ids would repeat")
                for attr in ("data-for", "data-describedby"):
                    if node.has(attr):
                        self.assertIn(node.attrs[attr], names, f"{attr}={node.attrs[attr]}")

    def test_every_control_has_a_name(self) -> None:
        labelled = {n.attrs["for"] for n in self.nodes if n.tag == "label" and n.has("for")}
        labelled_in_template = {
            n.attrs["data-for"] for n in self.nodes if n.tag == "label" and n.has("data-for")
        }
        for node in self.nodes:
            if node.tag not in {"input", "select", "textarea"}:
                continue
            wrapped = node.within("label")
            named = node.attrs.get("id") in labelled or node.attrs.get("data-id") in labelled_in_template
            self.assertTrue(wrapped or named or node.has("aria-label"), f"<{node.tag}> {node.attrs}")
            if node.attrs.get("type") == "radio":
                group = next((a for a in node.ancestors() if a.tag == "fieldset"), None)
                self.assertIsNotNone(group, "radios sit in a fieldset")
                assert group is not None
                self.assertTrue(any(child.tag == "legend" for child in group.children))
        for node in self.nodes:
            if node.tag in {"button", "a"}:
                self.assertTrue(
                    node.all_text() or node.has("aria-label") or node.has("id"), f"<{node.tag}> {node.attrs}"
                )
            if node.tag == "a":
                self.assertTrue(node.all_text() or node.has("aria-label"), f"<a> {node.attrs}")

    def test_every_button_states_its_type(self) -> None:
        for node in self.nodes:
            if node.tag == "button":
                self.assertIn(node.attrs.get("type"), {"button", "submit"}, node.all_text())

    def test_drawings_are_hidden_or_named(self) -> None:
        for node in self.nodes:
            if node.tag != "svg":
                continue
            hidden = any(n.attrs.get("aria-hidden") == "true" for n in [node, *node.ancestors()])
            named = node.attrs.get("role") == "img" and bool(node.attrs.get("aria-label"))
            self.assertTrue(hidden or named, f"<svg class={node.attrs.get('class')}>")
        symbols = {n.attrs["id"] for n in self.nodes if n.tag == "symbol"}
        for node in self.nodes:
            if node.tag == "use":
                self.assertIn(node.attrs["href"].lstrip("#"), symbols)

    # --- honest controls ---------------------------------------------------------

    def test_what_is_not_built_is_disabled_and_says_so(self) -> None:
        later = [node for node in self.nodes if node.has("data-later")]
        self.assertGreaterEqual(len(later), 2)
        # The read-only USB list is built: its button is not "later". The page switches it off
        # itself, with the reason in #usb-note, when the Hub offers no list.
        look = self.by_id("usb-look")
        self.assertFalse(look.has("data-later"))
        self.assertEqual(look.attrs["aria-describedby"], "usb-note")
        for node in later:
            self.assertIn(node.tag, CONTROLS)
            self.assertTrue(node.has("disabled"), node.all_text())
            reason = self.by_id(node.attrs["aria-describedby"])
            self.assertGreater(len(reason.all_text()), 20, node.attrs["aria-describedby"])
        # And the other way round: nothing is switched off in the page without a reason beside it.
        for node in self.nodes:
            if node.tag in CONTROLS and node.has("disabled"):
                self.assertTrue(node.has("data-later"), f"<{node.tag}> {node.all_text()}")

    def test_no_control_reaches_usb_files_or_a_key(self) -> None:
        for node in self.nodes:
            if node.tag == "input":
                self.assertNotIn(node.attrs.get("type", "text"), {"file", "password", "hidden"})
            self.assertNotIn(node.tag, {"iframe", "object", "embed", "video", "audio", "canvas"})
        forms = self.of("form", self.nodes)
        self.assertEqual(
            len(forms),
            11,
            "the planner's two, the update assistant's two, the backup's two, My device's two (phrase, write "
            "lock), the reader link's three (address, pairing, read query)",
        )
        for form in forms:
            self.assertNotIn("action", form.attrs)
            self.assertNotIn("method", form.attrs)

    def test_the_assistant_is_announced_as_not_built(self) -> None:
        section = self.by_id("s-assistant")
        controls = [n for n in section.walk() if n.tag in CONTROLS]
        self.assertGreaterEqual(len(controls), 2)
        for node in controls:
            self.assertTrue(node.has("disabled"))
        self.assertIn("No assistant runs in this version.", section.all_text())
        link = next(a for a in self.of("a") if a.attrs.get("href") == "#/assistant" and a.within("nav"))
        self.assertIn("Later", link.all_text())

    # --- identity ------------------------------------------------------------------

    def test_the_mark_is_the_brands_own_drawing(self) -> None:
        source = REPO / "docs" / "brand" / "mark-light.svg"
        if not source.is_file():
            self.skipTest("the Hub is used outside the Pocket Brain repository")
        tree = Tree()
        tree.feed(source.read_text(encoding="utf-8"))
        brand = [(n.tag, n.attrs) for n in tree.root.walk() if n.tag in {"line", "ellipse", "circle", "path"}]
        symbol = self.by_id("pb-face-good")
        ours = [(n.tag, dict(n.attrs)) for n in symbol.walk()[1:]]
        self.assertEqual(symbol.attrs["viewbox"], "12 6 216 276")  # the parser lower-cases names
        self.assertEqual(len(ours), len(brand))
        for (tag, attrs), (brand_tag, brand_attrs) in zip(ours, brand, strict=True):
            self.assertEqual(tag, brand_tag)
            expected = {k: ("currentColor" if v == "#202020" else v) for k, v in brand_attrs.items()}
            self.assertEqual(attrs, expected)
        mark = next(n for n in self.live if n.attrs.get("class") == "mark")
        self.assertEqual(mark.attrs["aria-label"], "Pocket Brain")
        self.assertEqual(mark.children[0].attrs["href"], "#pb-face-good")
        self.assertEqual(
            (WEB_DIR / "icon.svg").read_bytes(), (REPO / "docs" / "brand" / "icon.svg").read_bytes()
        )

    # --- the page without its key ------------------------------------------------

    def test_page_without_key_explains_itself_in_both_languages(self) -> None:
        nodes = parse("401.html")
        text = next(n for n in nodes if n.tag == "body").all_text()
        self.assertIn("printed in the terminal", text)
        self.assertIn("affichée dans le terminal", text)
        french = [n for n in nodes if n.attrs.get("lang") == "fr"]
        self.assertEqual(len(french), 1)
        self.assertIn("clé", french[0].all_text())
        self.assertEqual([n.tag for n in nodes if n.tag in CONTROLS | {"a", "script", "form"}], [])
        self.assertEqual(len([n for n in nodes if n.tag == "h1"]), 1)


if __name__ == "__main__":
    unittest.main()
