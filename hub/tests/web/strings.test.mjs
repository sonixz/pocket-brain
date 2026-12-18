// The page's words and colours: both languages complete, every key the code uses exists,
// nothing claims a reader was found, and the text is readable in both themes.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";

import { contrast } from "../../pocket_hub/web/core.mjs";
import { FR_STATIC, MESSAGES } from "../../pocket_hub/web/strings.mjs";

const web = new URL("../../pocket_hub/web/", import.meta.url);
const read = (name) => readFileSync(new URL(name, web), "utf8");
const html = read("index.html");
const app = read("app.js");
const core = read("core.mjs");
const css = read("style.css");

function htmlKeys() {
  const keys = new Set();
  for (const match of html.matchAll(/data-i18n="([^"]+)"/g)) keys.add(match[1]);
  for (const match of html.matchAll(/data-i18n-attr="([^"]+)"/g)) {
    for (const pair of match[1].split(";")) keys.add(pair.split(":")[1]);
  }
  return keys;
}

const places = (text) => [...text.matchAll(/\{(\w+)\}/g)].map((m) => m[1]).sort();

test("every text of the page has its French, and no French is left over", () => {
  const keys = htmlKeys();
  assert.ok(keys.size > 150, `only ${keys.size} keys found`);
  const missing = [...keys].filter((key) => !(key in FR_STATIC));
  const orphans = Object.keys(FR_STATIC).filter((key) => !keys.has(key));
  assert.deepEqual(missing, [], "keys of index.html without French");
  assert.deepEqual(orphans, [], "French for keys index.html does not have");
  for (const [key, value] of Object.entries(FR_STATIC)) assert.ok(value.trim().length > 0, key);
});

test("the built messages cover the same keys and the same places in both languages", () => {
  const en = Object.keys(MESSAGES.en).sort();
  const fr = Object.keys(MESSAGES.fr).sort();
  assert.deepEqual(fr, en);
  for (const key of en) {
    assert.ok(MESSAGES.en[key].length > 0 && MESSAGES.fr[key].length > 0, key);
    assert.deepEqual(places(MESSAGES.fr[key]), places(MESSAGES.en[key]), `places of ${key}`);
  }
  assert.deepEqual(Object.keys(MESSAGES).sort(), ["en", "fr"]);
});

test("every key the scripts name exists", () => {
  const families = new Set(Object.keys(MESSAGES.en).map((key) => key.split(".")[0]));
  const known = (key) => key in MESSAGES.en;
  const prefixKnown = (prefix) => Object.keys(MESSAGES.en).some((key) => key.startsWith(prefix));
  const missing = [];
  for (const source of [app, core]) {
    for (const match of source.matchAll(/"([a-z_]+(?:\.[a-z_0-9]+)+)"/g)) {
      const key = match[1];
      if (families.has(key.split(".")[0]) && !known(key) && !prefixKnown(`${key}.`)) missing.push(key);
    }
    for (const match of source.matchAll(/`([a-z_]+(?:\.[a-z_]+)*\.)\$\{/g)) {
      if (families.has(match[1].split(".")[0]) && !prefixKnown(match[1])) missing.push(`${match[1]}*`);
    }
  }
  assert.deepEqual(missing, []);
  const families2 = {
    "conn.": ["loading", "ok", "offline", "unauthorized", "error"],
    "journal.chain.": ["ok", "broken", "empty"],
    "journal.event.": ["planned", "confirmed", "dry_run", "refused", "executed"],
    "plan.hint.digest.": ["empty", "short", "long", "bad", "ok"],
    "device.mode.": ["app", "download", "busy", "other"],
    "device.explain.": ["app", "download", "busy", "other"],
    "device.screen.": ["app", "download", "busy"],
    "scenario.": ["none", "x4pro", "download", "two", "busy"],
    "refusal.": [
      "bad_request", "unknown_operation", "no_device", "port_busy", "bad_image", "backup_required",
      "backup_too_old", "unknown_plan", "plan_expired", "wrong_phrase", "not_confirmed", "device_changed",
      "other", "offline", "unauthorized",
    ],
  };
  for (const [prefix, names] of Object.entries(families2)) {
    for (const name of names) assert.ok(known(prefix + name), prefix + name);
  }
  for (const kind of ["offline", "unauthorized", "error"]) {
    assert.ok(known(`alert.${kind}.title`) && known(`alert.${kind}.body`), kind);
  }
});

test("no sentence says a reader was found or is connected", () => {
  const sentences = [
    ...Object.values(FR_STATIC),
    ...Object.values(MESSAGES.en),
    ...Object.values(MESSAGES.fr),
    ...[...html.matchAll(/data-i18n="[^"]+"[^>]*>([^<]*)</g)].map((m) => m[1]),
  ];
  const claims = /\b(detect|détect|connected|connecté|found|trouvé|recognis|recogniz|reconnu)/i;
  assert.deepEqual(sentences.filter((text) => claims.test(text)), []);
});

test("the mode strip says SIMULATION and the exact safety sentence, in both languages", () => {
  assert.match(html, /id="strip-mode"[^>]*>Simulation</);
  assert.match(html, /id="strip-main"[^>]*>Hardware actions are disabled in this version\.</);
  assert.equal(FR_STATIC["strip.sim.mode"], "Simulation");
  assert.match(FR_STATIC["strip.sim.main"], /actions matérielles sont désactivées/);
  assert.match(html, /id="strip"[\s\S]*<main id="main"/, "the strip comes before the content, outside it");
});

function tokens(block) {
  const out = {};
  for (const match of block.matchAll(/--([a-z-]+):\s*(#[0-9a-f]{6})\s*;/g)) out[match[1]] = match[2];
  return out;
}

test("text is readable in the light and the dark theme (WCAG AA, 4.5 to 1)", () => {
  const light = tokens(css.slice(css.indexOf(":root {"), css.indexOf("@media (prefers-color-scheme: dark)")));
  const darkBlock = css.slice(css.indexOf(':root[data-theme="dark"]'));
  const dark = { ...light, ...tokens(darkBlock.slice(0, darkBlock.indexOf("}"))) };
  const auto = css.slice(css.indexOf("@media (prefers-color-scheme: dark)"), css.indexOf(':root[data-theme="dark"]'));
  assert.deepEqual({ ...light, ...tokens(auto) }, dark, "the automatic and the chosen dark theme are the same");
  for (const [name, theme] of [["light", light], ["dark", dark]]) {
    for (const [fg, bg] of [
      ["ink", "page"], ["ink", "card"], ["ink", "body"],
      ["soft", "page"], ["soft", "card"], ["soft", "body"],
      ["on-ink", "ink"],
    ]) {
      const ratio = contrast(theme[fg], theme[bg]);
      assert.ok(ratio >= 4.5, `${name}: ${fg} on ${bg} is ${ratio.toFixed(2)}`);
    }
  }
  assert.ok(contrast("#202020", "#dedede") >= 4.5, "ink on the drawn screen's paper");
  assert.ok(contrast("#202020", light.paper) >= 4.5, "code on paper");
});

test("the brand's colours are the ones of docs/brand.md", () => {
  const light = tokens(css.slice(css.indexOf(":root {"), css.indexOf("@media (prefers-color-scheme: dark)")));
  assert.equal(light.ink, "#202020");
  assert.equal(light.paper, "#dedede");
  assert.equal(light.page, "#efeeea");
  assert.equal(light.body, "#f7f7f5");
  assert.equal(light.shade, "#bcbbb6");
});
