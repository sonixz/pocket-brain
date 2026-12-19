// The page's reasoning, without a browser. Run by `make hub-test` (through tests/test_web_logic.py)
// or directly: node --test hub/tests/web/core.test.mjs
import assert from "node:assert/strict";
import { test } from "node:test";

import * as core from "../../pocket_hub/web/core.mjs";

const SIM = { device_source: "simulated", hardware_actions: "disabled" };
const x4 = (over = {}) => ({
  id: "sim-x4pro-1",
  label: "Xteink X4 Pro (simulated #1)",
  chip: "ESP32-S3",
  flash_size: "16MB",
  mode: "app",
  port: "SIM1",
  vid: "303A",
  pid: "1001",
  firmware: "Pocket Brain RC5 (0.6.0)",
  status: "Running its firmware",
  simulated: "yes",
  ...over,
});
const RULES = {
  kinds: ["backup", "restore", "flash_app"],
  write_kinds: ["flash_app", "restore"],
  plan_ttl_s: 300,
  backup_max_age_s: 86400,
  flash_size: 16777216,
  app_offset: 65536,
  app_slot_size: 6553600,
};

test("the six sections, in the owner's order", () => {
  assert.deepEqual(core.SECTIONS, ["home", "device", "firmware", "backups", "assistant", "settings"]);
});

test("parseRoute reads section, language and theme, and falls back on anything else", () => {
  assert.deepEqual(core.parseRoute(""), { section: "home", lang: "auto", theme: "auto" });
  assert.deepEqual(core.parseRoute("#/device"), { section: "device", lang: "auto", theme: "auto" });
  assert.deepEqual(core.parseRoute("#/backups?lang=fr&theme=dark"), { section: "backups", lang: "fr", theme: "dark" });
  assert.deepEqual(core.parseRoute("#settings?theme=light"), { section: "settings", lang: "auto", theme: "light" });
  assert.deepEqual(core.parseRoute("#/nowhere?lang=de&theme=pink"), { section: "home", lang: "auto", theme: "auto" });
  assert.deepEqual(core.parseRoute("#main"), { section: "home", lang: "auto", theme: "auto" });
  assert.deepEqual(core.parseRoute(undefined), { section: "home", lang: "auto", theme: "auto" });
});

test("buildHash is the reverse of parseRoute and leaves automatic choices out", () => {
  assert.equal(core.buildHash({ section: "home", lang: "auto", theme: "auto" }), "#/home");
  assert.equal(core.buildHash({ section: "device", lang: "fr", theme: "auto" }), "#/device?lang=fr");
  assert.equal(core.buildHash({ section: "nope", lang: "xx", theme: "dark" }), "#/home?theme=dark");
  for (const section of core.SECTIONS) {
    for (const lang of ["auto", ...core.LANGUAGES]) {
      for (const theme of ["auto", ...core.THEMES]) {
        const route = { section, lang, theme };
        assert.deepEqual(core.parseRoute(core.buildHash(route)), route);
      }
    }
  }
});

test("pickLanguage: the choice, else the browser's first known language, else English", () => {
  assert.equal(core.pickLanguage("fr", ["en-US"]), "fr");
  assert.equal(core.pickLanguage("auto", ["fr-CA", "en-US"]), "fr");
  assert.equal(core.pickLanguage("auto", ["de-DE", "fr"]), "fr");
  assert.equal(core.pickLanguage("auto", ["de-DE"]), "en");
  assert.equal(core.pickLanguage("auto", []), "en");
  assert.equal(core.pickLanguage("auto", undefined), "en");
  assert.equal(core.pickLanguage("xx", ["en"]), "en");
});

test("fill and parts replace named places only", () => {
  assert.equal(core.fill("{done} of {total}", { done: 2, total: 4 }), "2 of 4");
  assert.equal(core.fill("{a} and {b}", { a: "x" }), "x and {b}");
  assert.equal(core.fill("plain", null), "plain");
  assert.deepEqual(core.parts("a {x} b {y}"), ["a ", { name: "x" }, " b ", { name: "y" }]);
  assert.deepEqual(core.parts("no place"), ["no place"]);
});

test("sourceMode never says real: simulation needs both of the server's facts", () => {
  assert.equal(core.sourceMode(null), "loading");
  assert.equal(core.sourceMode(SIM), "simulation");
  assert.equal(core.sourceMode({ device_source: "usb", hardware_actions: "disabled" }), "unknown");
  assert.equal(core.sourceMode({ device_source: "simulated", hardware_actions: "enabled" }), "unknown");
  assert.equal(core.sourceMode({}), "unknown");
  for (const source of ["real", "usb", "serial", "", undefined, 1, "SIMULATED"]) {
    const mode = core.sourceMode({ device_source: source, hardware_actions: "disabled" });
    assert.ok(["simulation", "unknown"].includes(mode), String(source));
    assert.notEqual(mode, "real");
  }
  assert.deepEqual(core.KNOWN_SOURCES, ["simulated"]);
});

test("a device is tagged simulated only when the server marked it, otherwise unverified", () => {
  assert.equal(core.isSimulated(x4()), true);
  assert.equal(core.isSimulated(x4({ simulated: "no" })), false);
  assert.equal(core.isSimulated(null), false);
  assert.equal(core.deviceTag("simulation", x4()), "tag.simulated");
  assert.equal(core.deviceTag("simulation", x4({ simulated: undefined })), "tag.unverified");
  assert.equal(core.deviceTag("unknown", x4()), "tag.unverified");
});

test("homeLead follows the connection, the mode and the number of readers", () => {
  assert.deepEqual(core.homeLead("ok", "loading", []), { key: "home.lead.loading" });
  assert.deepEqual(core.homeLead("ok", "simulation", []), { key: "home.lead.none" });
  assert.deepEqual(core.homeLead("ok", "simulation", [x4()]), { key: "home.lead.one" });
  assert.deepEqual(core.homeLead("ok", "simulation", [x4(), x4()]), { key: "home.lead.many", params: { n: 2 } });
  assert.deepEqual(core.homeLead("ok", "unknown", [x4()]), { key: "home.lead.unknown" });
  assert.deepEqual(core.homeLead("offline", "simulation", [x4()]), { key: "home.lead.offline" });
  assert.deepEqual(core.homeLead("unauthorized", "simulation", [x4()]), { key: "home.lead.offline" });
});

test("the Reader card always carries a tag when it shows something", () => {
  const one = core.readerCard("simulation", [x4()]);
  assert.deepEqual(one.value, { text: "Xteink X4 Pro (simulated #1)" });
  assert.equal(one.tag, "tag.simulated");
  assert.equal(one.sim, true);
  assert.deepEqual(one.note, { key: "device.mode.app" });

  const none = core.readerCard("simulation", []);
  assert.deepEqual(none.value, { key: "home.reader.none" });
  assert.deepEqual(none.note, { key: "home.reader.none.note" });
  assert.equal(none.tag, "tag.simulated");

  const two = core.readerCard("simulation", [x4(), x4({ id: "sim-x4pro-2", mode: "download" })]);
  assert.deepEqual(two.more, { key: "home.reader.more", params: { n: 1 } });

  const unknown = core.readerCard("unknown", [x4()]);
  assert.equal(unknown.tag, "tag.unverified");
  assert.equal(unknown.value.text, undefined, "an unverified source shows no device name as a fact");
  assert.equal(core.readerCard("loading", []).tag, null);
});

test("the Firmware card says where its value comes from", () => {
  const running = core.firmwareCard("simulation", [x4()]);
  assert.deepEqual(running.value, { text: "Pocket Brain RC5 (0.6.0)" });
  assert.deepEqual(running.note, { key: "home.firmware.note" });
  assert.equal(running.tag, "tag.simulated");

  const download = core.firmwareCard("simulation", [x4({ mode: "download", firmware: "unknown" })]);
  assert.deepEqual(download.value, { key: "home.firmware.unknown" });
  assert.deepEqual(download.note, { key: "home.firmware.note.download" });

  const busy = core.firmwareCard("simulation", [x4({ mode: "busy", firmware: "unknown" })]);
  assert.deepEqual(busy.note, { key: "home.firmware.note.busy" });

  assert.deepEqual(core.firmwareCard("simulation", []).value, { key: "home.firmware.none" });
  assert.equal(core.firmwareCard("unknown", [x4()]).tag, "tag.unverified");
});

test("deviceView describes each mode and never calls an unmarked device simulated", () => {
  const app = core.deviceView("simulation", x4());
  assert.deepEqual(
    { status: app.status, screen: app.screen, icon: app.icon, face: app.face, simulated: app.simulated },
    { status: "device.mode.app", screen: "device.screen.app", icon: "i-check", face: true, simulated: true },
  );
  const download = core.deviceView("simulation", x4({ mode: "download", firmware: "unknown" }));
  assert.equal(download.icon, "i-download");
  assert.equal(download.face, false);
  assert.equal(download.firmwareKnown, false);
  const busy = core.deviceView("simulation", x4({ mode: "busy", firmware: "unknown" }));
  assert.equal(busy.status, "device.mode.busy");
  assert.equal(busy.explain, "device.explain.busy");
  const odd = core.deviceView("simulation", x4({ mode: "sleeping" }));
  assert.equal(odd.status, "device.mode.other");
  assert.equal(odd.screen, null);
  const unmarked = core.deviceView("simulation", x4({ simulated: "no" }));
  assert.equal(unmarked.simulated, false);
  assert.equal(unmarked.tag, "tag.unverified");
});

test("first steps tick from the journal, and a refusal ticks nothing", () => {
  const start = core.firstSteps([]);
  assert.deepEqual(start.steps.map((s) => s.done), [true, false, false, false]);
  assert.equal(start.done, 1);
  assert.equal(start.next, "planned");
  assert.equal(core.firstCta(start), "first.cta.start");

  const refused = core.firstSteps([{ event: "refused" }]);
  assert.equal(refused.done, 1);

  const half = core.firstSteps([{ event: "planned" }, { event: "confirmed" }]);
  assert.equal(half.done, 3);
  assert.equal(half.next, "dry_run");
  assert.equal(core.firstCta(half), "first.cta.continue");

  const all = core.firstSteps([{ event: "planned" }, { event: "confirmed" }, { event: "dry_run" }]);
  assert.equal(all.done, 4);
  assert.equal(all.next, null);
  assert.equal(core.firstCta(all), "first.cta.again");
  assert.equal(core.firstSteps(undefined).done, 1);
});

test("journal rows are newest first; the chain's state is the server's verdict", () => {
  const entries = [1, 2, 3, 4, 5, 6, 7, 8].map((seq) => ({ seq }));
  assert.deepEqual(core.journalRows(entries, 3, false).map((e) => e.seq), [8, 7, 6]);
  assert.equal(core.journalRows(entries, 3, true).length, 8);
  assert.equal(entries[0].seq, 1, "the input is not reordered");
  assert.equal(core.chainState({ entries: [], chain_ok: true }), "empty");
  assert.equal(core.chainState({ entries, chain_ok: true }), "ok");
  assert.equal(core.chainState({ entries, chain_ok: false }), "broken");
  assert.equal(core.chainState({ entries }), "broken", "no verdict is not a good verdict");
  assert.equal(core.chainState(null), "empty");
});

test("digestState describes what is typed without deciding anything", () => {
  assert.deepEqual(core.digestState(""), { state: "empty", length: 0 });
  assert.deepEqual(core.digestState("abc"), { state: "short", length: 3 });
  assert.deepEqual(core.digestState("xyz"), { state: "bad", length: 3 });
  assert.deepEqual(core.digestState("a".repeat(64)), { state: "ok", length: 64 });
  assert.deepEqual(core.digestState(" " + "A".repeat(64) + " "), { state: "ok", length: 64 });
  assert.deepEqual(core.digestState("a".repeat(66)), { state: "long", length: 66, extra: 2 });
});

test("planRequest builds exactly what the Hub expects", () => {
  const now = 1_800_000_000_000;
  assert.deepEqual(core.planRequest("backup", "sim-x4pro-1", { image_sha256: "ignored" }, now), {
    kind: "backup",
    device_id: "sim-x4pro-1",
  });
  const flash = core.planRequest(
    "flash_app",
    "sim-x4pro-1",
    { image_sha256: " ABCDEF ", image_size: "5 673 104", backup_sha256: "0f", backup_age: "1,5" },
    now,
  );
  assert.deepEqual(flash, {
    kind: "flash_app",
    device_id: "sim-x4pro-1",
    image_sha256: "abcdef",
    image_size: 5673104,
    backup_sha256: "0f",
    backup_taken_at: 1_800_000_000 - 5400,
  });
  const empty = core.planRequest("restore", "d", {}, now);
  assert.equal(empty.image_size, 0);
  assert.equal(empty.backup_taken_at, 0);
  assert.equal(core.planRequest("restore", "d", { image_size: "12x" }, now).image_size, 0);
  assert.equal(core.backupTakenAt("abc", now), 0);
  assert.equal(core.backupTakenAt("-1", now), 0);
  assert.equal(core.backupTakenAt("0", now), 1_800_000_000);
});

test("refusals point at their fields and at plain words", () => {
  assert.deepEqual(core.refusalFields("bad_image"), ["image_sha256", "image_size"]);
  assert.deepEqual(core.refusalFields("backup_too_old"), ["backup_age"]);
  assert.deepEqual(core.refusalFields("port_busy"), ["device"]);
  assert.deepEqual(core.refusalFields("something_new"), []);
  assert.equal(core.refusalKey("wrong_phrase"), "refusal.wrong_phrase");
  assert.equal(core.refusalKey("something_new"), "refusal.other");
});

test("example values come from the Hub's limits and are made up", () => {
  let calls = 0;
  const hex = () => String(++calls).repeat(64).slice(0, 64);
  assert.equal(core.exampleValues("backup", RULES, hex), null);
  assert.equal(core.exampleValues("flash_app", null, hex), null);
  const flash = core.exampleValues("flash_app", RULES, hex);
  assert.equal(Number(flash.image_size) <= RULES.app_slot_size, true);
  assert.equal(Number(flash.image_size) > 0, true);
  assert.notEqual(flash.image_sha256, flash.backup_sha256);
  assert.equal(core.digestState(flash.image_sha256).state, "ok");
  const restore = core.exampleValues("restore", RULES, hex);
  assert.equal(restore.image_size, String(RULES.flash_size));
  const small = core.exampleValues("flash_app", { ...RULES, app_slot_size: 1000 }, hex);
  assert.equal(small.image_size, "1000");
});

test("countdown, address and the planner's switch", () => {
  assert.equal(core.secondsLeft(1_000_000, 700_000), 300);
  assert.equal(core.secondsLeft(1_000_000, 700_001), 300);
  assert.equal(core.secondsLeft(1_000_000, 999_999), 1);
  assert.equal(core.secondsLeft(1_000_000, 1_000_000), 0);
  assert.equal(core.secondsLeft(1_000_000, 2_000_000), 0);
  assert.equal(core.formatCountdown(272), "4:32");
  assert.equal(core.formatCountdown(5), "0:05");
  assert.equal(core.formatCountdown(-3), "0:00");
  assert.equal(core.formatAddress(65536), "0x10000");
  assert.equal(core.plannerOff("ok", "simulation"), null);
  assert.equal(core.plannerOff("offline", "simulation"), "plan.off.offline");
  assert.equal(core.plannerOff("unauthorized", "simulation"), "plan.off.offline");
  assert.equal(core.plannerOff("ok", "unknown"), "plan.off.unknown");
});

test("a plan's countdown starts from the Hub's limit, not from the time of day", () => {
  // The Hub's limit is used as it is, whatever the two clocks say.
  assert.equal(core.planLifetime(RULES, 1_800_000_362, 1_800_000_000_000), 300);
  assert.equal(core.planLifetime(RULES, 1_800_000_238, 1_800_000_000_000), 300);
  // Without the limits, the Hub's absolute time against this computer's clock is all there is.
  assert.equal(core.planLifetime(null, 1_800_000_300, 1_800_000_000_000), 300);
  assert.equal(core.planLifetime({}, 1_800_000_120.5, 1_800_000_000_000), 120.5);
  assert.equal(core.planLifetime(null, 1_799_999_000, 1_800_000_000_000), 0);
  assert.equal(core.planLifetime(null, undefined, 1_800_000_000_000), 0);
  assert.equal(core.planLifetime({ plan_ttl_s: 0 }, 1_800_000_060, 1_800_000_000_000), 60);
});

test("contrast follows the WCAG formula", () => {
  assert.equal(Math.round(core.contrast("#000000", "#ffffff")), 21);
  assert.equal(core.contrast("#777777", "#777777"), 1);
  assert.ok(core.contrast("#202020", "#efeeea") > 13);
});

// --- the read-only USB list --------------------------------------------------------------------

const PORT = { id: "usb-com5", port: "COM5", vid: "303A", pid: "1001", identification: "possible_x4pro", simulated: "no" };

test("the USB button works only when the server offers a read-only list", () => {
  assert.deepEqual(core.usbButton("ok", "read-only"), { enabled: true, note: "usb.note.ready" });
  assert.deepEqual(core.usbButton("ok", "unsupported"), { enabled: false, note: "usb.note.unsupported" });
  assert.deepEqual(core.usbButton("ok", "off"), { enabled: false, note: "usb.note.off" });
  assert.deepEqual(core.usbButton("offline", "read-only"), { enabled: false, note: "usb.note.offline" });
  for (const odd of [undefined, "read-write", "", "READ-ONLY"]) {
    assert.equal(core.usbButton("ok", odd).enabled, false, String(odd));
  }
});

test("a listed port is at most « possibly an X4 Pro », and odd values are shown as unknown", () => {
  assert.deepEqual(core.usbPortView(PORT), {
    port: "COM5", ids: "303A:1001", ident: "usb.ident.possible_x4pro", explain: "usb.explain.possible_x4pro", maybeReader: true,
  });
  const odd = core.usbPortView({ port: "COM9", vid: "", pid: "", identification: "x4pro" });
  assert.equal(odd.ident, "usb.ident.unknown");
  assert.equal(odd.ids, null);
  assert.equal(odd.maybeReader, false);
  assert.equal(core.usbPortView({ ...PORT, vid: "303a<b>" }).ids, null);
  for (const ident of core.IDENTIFICATIONS) assert.ok(!/^x4pro$|confirmed|real/.test(ident), ident);
});

test("the strip's real-device line follows the last listing", () => {
  assert.deepEqual(core.usbSummary(null), { key: "strip.real.ro" });
  assert.deepEqual(core.usbSummary({ ports: [], listed_at: null }), { key: "strip.real.ro" });
  assert.deepEqual(core.usbSummary({ ports: [], listed_at: 1 }), { key: "usb.summary.none" });
  assert.deepEqual(core.usbSummary({ ports: [], listed_at: 1, error: "registry_unreadable" }), { key: "usb.summary.error" });
  assert.deepEqual(core.usbSummary({ ports: [PORT], listed_at: 1 }), { key: "usb.summary.maybe", params: { port: "COM5" } });
  assert.deepEqual(core.usbSummary({ ports: [PORT, { ...PORT, port: "COM6" }], listed_at: 1 }), {
    key: "usb.summary.maybe.many", params: { n: 2 },
  });
  const adapter = { port: "COM3", vid: "1A86", pid: "7523", identification: "serial_adapter" };
  assert.deepEqual(core.usbSummary({ ports: [adapter], listed_at: 1 }), { key: "usb.summary.other.one", params: { n: 1 } });
});

// --- firmware releases and the update assistant (Loop 018) -----------------------------------------

const SHA_A = "a".repeat(64);
const PUBLISHED = {
  tag: "rc6", manifest: "ok", compatible: true, downloaded: false, prerelease: true,
  version: "0.7.0", image_bytes: 4096, image_sha256: SHA_A, upgrade_from: ["rc5"],
};

test("the releases button follows the server's catalogue state", () => {
  assert.deepEqual(core.releasesButton("ok", "github"), { enabled: true, note: "rel.note.ready" });
  assert.equal(core.releasesButton("ok", "local-only").enabled, false);
  assert.equal(core.releasesButton("ok", "off").enabled, false);
  assert.equal(core.releasesButton("offline", "github").enabled, false);
  assert.equal(core.releasesButton("ok", undefined).note, "rel.note.wait");
});

test("a published release is downloadable only when its manifest passed every check", () => {
  const ok = core.releaseView(PUBLISHED, "github");
  assert.equal(ok.state, "rel.state.available");
  assert.equal(ok.downloadable, true);
  assert.equal(ok.tag, "rel.tag.pre");
  assert.equal(core.releaseView({ ...PUBLISHED, downloaded: true }, "github").downloadable, false);
  assert.equal(core.releaseView({ ...PUBLISHED, compatible: false }, "github").state, "rel.state.incompatible");
  assert.equal(core.releaseView({ tag: "rc1", manifest: "missing" }, "github").downloadable, false);
  assert.equal(core.releaseView({ tag: "rc2", manifest: "invalid" }, "github").state, "rel.state.bad_manifest");
  assert.equal(core.releaseView({ ...PUBLISHED, image_sha256: "<b>" }, "github").sha, "");
});

test("a local release that changed on disk is shown as changed and never usable", () => {
  const here = { ...PUBLISHED, origin: "github" };
  assert.equal(core.releaseView(here, "local").state, "rel.state.verified");
  assert.equal(core.releaseView({ ...here, origin: "elsewhere" }, "local").tag, "rel.origin.unknown");
  const changed = { tag: "rc6", origin: "github", problem: "digest_mismatch", compatible: false };
  assert.equal(core.releaseView(changed, "local").state, "rel.state.changed");
  assert.deepEqual(core.usableReleases([here, changed, { ...here, tag: "rc7", compatible: false }]).map((r) => r.tag), ["rc6"]);
  assert.deepEqual(core.usableReleases(null), []);
});

test("the made-up example uses a verified image when there is one", () => {
  const rules = { flash_size: 16777216, app_slot_size: 6553600 };
  const hex = () => "b".repeat(64);
  const values = core.exampleValues("flash_app", rules, hex, [{ ...PUBLISHED, origin: "github" }]);
  assert.equal(values.image_sha256, SHA_A);
  assert.equal(values.image_size, "4096");
  assert.equal(core.exampleValues("flash_app", rules, hex, []).image_sha256, "b".repeat(64));
  assert.equal(core.exampleValues("restore", rules, hex, [PUBLISHED]).image_size, "16777216");
});

test("the update request names a kept backup by file and its verdict comes with a plan", () => {
  const body = core.updateRequest("sim-x4pro-1", "rc6", "x4pro-20270115-080000-a.bin", "verify_fails");
  assert.deepEqual(body, { device_id: "sim-x4pro-1", tag: "rc6", backup: "x4pro-20270115-080000-a.bin", outcome: "verify_fails" });
  assert.equal(core.updateRequest("d", "t", "b", "erase").outcome, "works", "an unknown outcome is never sent");
  const checks = core.UPDATE_CHECKS.map((id) => ({ id, ok: true, found: "x" }));
  const plan = { id: "c".repeat(64), phrase: "flash sim-x4pro-1 cccc", steps: ["check the backup"] };
  const ready = core.updateView({ checks, ready: true, from: "rc5", to: "rc6", plan, expires_at: 9 });
  assert.equal(ready.ready, true);
  assert.equal(ready.plan.phrase, plan.phrase);
  assert.equal(ready.expiresAt, 9);
  assert.equal(ready.verdict, "upd.verdict.ready");
  assert.deepEqual(ready.params, { n: 0, from: "rc5", to: "rc6" });
  const one = core.updateView({ checks: [...checks.slice(1), { id: "device", ok: false }], ready: false });
  assert.equal(one.verdict, "upd.verdict.one");
  assert.equal(one.plan, null);
  // The page never believes « ready » without every check and a plan.
  assert.equal(core.updateView({ checks: [{ id: "backup_passes", ok: false }], ready: true, plan }).ready, false);
  assert.equal(core.updateView({ checks, ready: true }).ready, false);
  assert.equal(core.updateView({ checks: [{ id: "<script>", ok: true }] }).checks[0].id, "unknown");
  assert.equal(core.updateView(null), null);
});

test("backupChoices: only kept, read-only backups that passed, newest first", () => {
  const record = (file, takenAt, ok, readOnly) => ({ file, sha256: "d".repeat(64), taken_at: takenAt, ok, read_only: readOnly, checks: [] });
  const choices = core.backupChoices([
    record("old.bin", 1, true, true),
    record("failed.bin", 5, false, true),
    record("writable.bin", 6, true, false),
    record("new.bin", 3, true, true),
    { file: "no-digest.bin" },
  ]);
  assert.deepEqual(choices.map((c) => c.file), ["new.bin", "old.bin"]);
  assert.deepEqual(core.backupChoices(null), []);
});

test("jobView: an install job has its own stages and words", () => {
  const job = {
    id: "j1",
    kind: "flash_app",
    state: "failed",
    stages: [{ id: "recheck", state: "done" }, { id: "flash_id", state: "done" }, { id: "write", state: "failed" }, { id: "read_1", state: "done" }],
    result: { code: "write_failed", message: "write-flash did not confirm its hash", record: { sha256: "e".repeat(64) } },
  };
  const view = core.jobView(job);
  assert.equal(view.install, true);
  assert.deepEqual(view.stages.map((s) => s.id), core.UPDATE_STAGES);
  assert.deepEqual(view.stages.map((s) => s.state), ["done", "done", "failed", "waiting"]);
  assert.equal(view.stagePrefix, "upd.stage");
  assert.equal(view.resultKey, "upd.result.write_failed");
  assert.equal(view.record, null, "an install never shows a backup record as its result");
  assert.equal(core.jobView({ ...job, state: "done", result: { code: "flashed" } }).ok, true);
  assert.equal(core.jobView({ ...job, result: { code: "erased" } }).resultKey, "upd.result.other");
  assert.equal(core.jobView({ ...job, kind: "backup" }).stagePrefix, "take.stage");
});

test("backupCheckView: a plan only when every check passed", () => {
  const checks = core.BACKUP_CHECKS.map((id) => ({ id, ok: true, found: "x" }));
  const plan = { id: "a".repeat(64), phrase: "backup sim-x4pro-1 aaaa", steps: ["read"] };
  const ready = core.backupCheckView({ checks, ready: true, plan, expires_at: 5 });
  assert.equal(ready.ready, true);
  assert.equal(ready.plan.phrase, plan.phrase);
  assert.equal(ready.verdict, "take.verdict.ready");
  const one = core.backupCheckView({ checks: [{ id: "free_space", ok: false }, { id: "nope", ok: true }], ready: false });
  assert.equal(one.ready, false);
  assert.equal(one.plan, null);
  assert.equal(one.verdict, "upd.verdict.one");
  assert.equal(one.checks[1].id, "unknown");
  assert.equal(core.backupCheckView({ checks, ready: true }).ready, false, "no plan, not ready");
  assert.equal(core.backupCheckView(null), null);
});

test("phraseMatches: exact, spaces around allowed, nothing else", () => {
  assert.equal(core.phraseMatches(" backup x 1a2b ", "backup x 1a2b"), true);
  assert.equal(core.phraseMatches("backup x 1A2B", "backup x 1a2b"), false);
  assert.equal(core.phraseMatches("", ""), false);
});

test("jobView: stages in order, unknown states waiting, a result key for every code", () => {
  const running = core.jobView({ id: "j", state: "running", stages: [{ id: "read_1", state: "running" }, { id: "flash_id", state: "done" }] });
  assert.deepEqual(running.stages.map((s) => s.state), ["done", "running", "waiting", "waiting"]);
  assert.equal(running.resultKey, "");
  const record = { file: "x4pro-a.bin", sha256: "b".repeat(64), bytes: 16777216, taken_at: 1, ok: true, read_only: true, checks: [] };
  const done = core.jobView({ id: "j", state: "done", stages: [], result: { code: "backed_up", message: "m", record } });
  assert.equal(done.ok, true);
  assert.equal(done.resultKey, "take.result.backed_up");
  assert.equal(done.record.short, "bbbbbbbbbbbb");
  assert.equal(core.jobView({ id: "j", state: "failed", result: { code: "weird" } }).resultKey, "take.result.other");
});

test("recordView: what failed, never more than the Hub sent", () => {
  const view = core.recordView({ sha256: "c".repeat(64), checks: [{ id: "boots_0x10000", ok: false }, { id: "size", ok: true }] });
  assert.deepEqual(view.failed, ["boots_0x10000"]);
  assert.equal(view.ok, false);
  assert.equal(core.recordView({}), null);
});

test("rollback (Loop 023): request, checks and job are the rehearsal's own", () => {
  assert.deepEqual(core.rollbackRequest("sim-x4pro-1", "x4pro-1.bin", "erase"), {
    device_id: "sim-x4pro-1",
    backup: "x4pro-1.bin",
    outcome: "works",
  });
  const checks = core.ROLLBACK_CHECKS.map((id) => ({ id, ok: true, found: "" }));
  const plan = { id: "f".repeat(64), phrase: "restore sim-x4pro-1 ffff", steps: ["write from 0x0"], request: { kind: "restore" } };
  const view = core.updateView({ checks, ready: true, plan, expires_at: 1 });
  assert.equal(view.rollback, true);
  assert.equal(view.verdict, "rb.verdict.ready");
  assert.equal(view.checks.find((c) => c.id === "backup_fresh").id, "backup_fresh");
  assert.equal(core.updateView({ checks, ready: true, plan: { ...plan, request: { kind: "flash_app" } } }).rollback, false);
  const job = { id: "j1", kind: "restore", state: "running", stages: [{ id: "write", state: "running" }] };
  const running = core.jobView(job);
  assert.equal(running.rollback, true);
  assert.equal(running.stagePrefix, "rb.stage");
  assert.equal(running.canRollBack, false);
  assert.deepEqual(running.stages.map((s) => s.id), core.UPDATE_STAGES);
  assert.equal(core.jobView({ ...job, state: "done", result: { code: "restored" } }).ok, true);
  assert.equal(core.jobView({ ...job, state: "failed", result: { code: "write_failed" } }).resultKey, "rb.result.write_failed");
  assert.equal(core.jobView({ ...job, state: "failed", result: { code: "erased" } }).resultKey, "rb.result.other");
  // A rollback is offered after an install, whether it finished or failed, never during it.
  const install = { id: "j2", kind: "flash_app", stages: [] };
  assert.equal(core.jobView({ ...install, state: "running" }).canRollBack, false);
  assert.equal(core.jobView({ ...install, state: "failed", result: { code: "verify_failed" } }).canRollBack, true);
  assert.equal(core.jobView({ ...install, state: "done", result: { code: "flashed" } }).canRollBack, true);
});

// --- « My device » (Loop 024) ----------------------------------------------------------------------

test("the strip says REAL only while the Hub's real job runs", () => {
  const on = { device_source: "simulated", hardware_actions: "on_request", my_device: "on" };
  const off = { device_source: "simulated", hardware_actions: "disabled" };
  assert.equal(core.sourceMode(on), "simulation");
  assert.equal(core.sourceMode({ ...on, my_device: "off" }), "unknown");
  assert.equal(core.stripMode(off, null), "simulation");
  assert.equal(core.stripMode(on, null), "simulation_real");
  assert.equal(core.stripMode(on, { real: true, state: "running", port: "COM7" }), "real");
  assert.equal(core.stripMode(on, { real: true, state: "done" }), "simulation_real");
  assert.equal(core.stripMode(on, { state: "running" }), "simulation_real", "a job not marked real is not real");
  assert.equal(core.stripMode({ ...on, device_source: "usb" }, { real: true, state: "running" }), "unknown");
  assert.equal(core.realOffered(off), false);
});

test("My device chooses no port, and a backup needs a fresh identify", () => {
  const ports = [
    { port: "COM7", vid: "303A", pid: "1001", identification: "possible_x4pro", choosable: true },
    { port: "COM4", vid: "", pid: "", identification: "bluetooth", choosable: false },
  ];
  const base = { state: "on", ports, chosen: null, listed: false, identified_at: null, identify_fresh_s: 900, records: [], journal: [], chain_ok: true };
  let v = core.myDeviceView(base, "ok", 1000);
  assert.equal(v.chosen, null);
  assert.equal(v.canIdentify, false);
  assert.equal(v.hintKey, "my.hint.choose");
  v = core.myDeviceView({ ...base, chosen: "COM4", listed: false }, "ok", 1000);
  assert.equal(v.canIdentify, false);
  assert.equal(v.hintKey, "my.hint.not_x4");
  v = core.myDeviceView({ ...base, chosen: "COM7", listed: true }, "ok", 1000);
  assert.deepEqual([v.canIdentify, v.canBackup, v.hintKey], [true, false, "my.hint.identify_first"]);
  v = core.myDeviceView({ ...base, chosen: "COM7", listed: true, identified_at: 400 }, "ok", 1000);
  assert.deepEqual([v.canBackup, v.identifiedMinutes, v.hintKey], [true, 10, "my.hint.ready"]);
  v = core.myDeviceView({ ...base, chosen: "COM7", listed: true, identified_at: 1 }, "ok", 1000);
  assert.equal(v.canBackup, false, "older than 15 minutes");
  v = core.myDeviceView({ ...base, chosen: "COM7", listed: true, identified_at: 400, running: { state: "running" } }, "ok", 1000);
  assert.deepEqual([v.canIdentify, v.canBackup, v.canChoose], [false, false, false]);
  v = core.myDeviceView({ ...base, chosen: "COM9", listed: true }, "ok", 1000);
  assert.equal(v.chosen, null, "a port the list no longer has is not shown as chosen");
});

test("My device is off unless the Hub says on, and says why", () => {
  assert.equal(core.myDeviceView(null, "ok", 0).offKey, "my.off.off");
  assert.equal(core.myDeviceView({ state: "no_port_list" }, "ok", 0).offKey, "my.off.no_port_list");
  assert.equal(core.myDeviceView({ state: "weird" }, "ok", 0).offKey, "my.off.off");
  assert.equal(core.myDeviceView({ state: "on", ports: [] }, "offline", 0).offKey, "my.off.offline");
  assert.equal(core.myDeviceView({ state: "on", ports: [] }, "offline", 0).on, false);
});

test("a real plan and a real job are drawn only when the Hub marked them real", () => {
  const plan = { id: "a".repeat(64), phrase: "identify usb-com7 aaaa", steps: ["flash-id"] };
  const checks = [{ id: "port_chosen", ok: true, found: "COM7" }];
  assert.equal(core.myCheckView({ kind: "identify", real: true, ready: true, checks, plan, port: "COM7" }).ready, true);
  assert.equal(core.myCheckView({ kind: "identify", ready: true, checks, plan }).ready, false);
  assert.equal(core.myCheckView({ kind: "erase", real: true, ready: true, checks, plan }), null);
  const job = { id: "j", kind: "backup", real: true, state: "done", port: "COM7", stages: [], result: { code: "backed_up", record: { sha256: "b".repeat(64), real: true, file: "x4pro-1-a.bin" } } };
  const view = core.myJobView(job);
  assert.deepEqual([view.ok, view.resultKey, view.record.real, view.record.simulated], [true, "my.result.backed_up", true, false]);
  assert.equal(core.myJobView({ ...job, real: false }), null);
  assert.equal(core.myJobView({ ...job, result: { code: "something_new" }, state: "failed" }).resultKey, "my.result.other");
  assert.equal(core.refusalKey("not_built"), "refusal.not_built");
});

// --- Loop 025: writes on the real reader, and the reader over Wi-Fi ---------------------------------

test("a write job turns the strip to REAL WRITE; a read job stays REAL", () => {
  const on = { device_source: "simulated", hardware_actions: "on_request", my_device: "on" };
  assert.equal(core.stripMode(on, { real: true, state: "running", kind: "flash_app" }), "real_write");
  assert.equal(core.stripMode(on, { real: true, state: "running", kind: "restore" }), "real_write");
  assert.equal(core.stripMode(on, { real: true, state: "running", kind: "backup" }), "real");
});

test("writes are offered only with the lock open, this reader identified, nothing running", () => {
  const base = {
    state: "on", ports: [{ port: "COM7", choosable: true, likely: true }], chosen: "COM7", listed: true,
    identified_at: 1000, identify_fresh_s: 900, writes_open: true, identified_reader: true,
    releases: [{ tag: "pocket-brain-v0.7.0-rc6", version: "0.7.0-rc6" }, { version: "no tag" }],
  };
  const open = core.myDeviceView(base, "ok", 1100);
  assert.equal(open.canWrite, true);
  assert.deepEqual(open.releases.map((r) => r.tag), ["pocket-brain-v0.7.0-rc6"]);
  assert.equal(core.myDeviceView({ ...base, writes_open: false }, "ok", 1100).canWrite, false);
  assert.equal(core.myDeviceView({ ...base, writes_open: "yes" }, "ok", 1100).canWrite, false, "only true opens");
  assert.equal(core.myDeviceView({ ...base, identified_reader: false }, "ok", 1100).canWrite, false);
  assert.equal(core.myDeviceView(base, "ok", 3000).canWrite, false, "identify too old");
  assert.equal(core.myDeviceView({ ...base, running: { state: "running" } }, "ok", 1100).canWrite, false);
  assert.equal(core.myDeviceView(base, "offline", 1100).canWrite, false);
});

test("write checks, jobs and records read as writes", () => {
  const answer = {
    kind: "restore", real: true, ready: true, port: "COM7", expires_at: 1,
    checks: [{ id: "writes_open", ok: true }, { id: "same_reader", ok: true }, { id: "made_up", ok: true }],
    plan: { id: "p1", phrase: "restore x 0a1b", steps: [] },
  };
  const check = core.myCheckView(answer);
  assert.equal(check.write, true);
  assert.equal(check.verdict, "my.verdict.ready.restore");
  assert.deepEqual(check.checks.map((c) => c.id), ["writes_open", "same_reader", "unknown"]);
  const job = core.myJobView({
    id: "j", real: true, kind: "flash_app", state: "done", port: "COM7",
    stages: [{ id: "flash_id", state: "done" }, { id: "write", state: "done" }, { id: "verify", state: "done" }],
    result: { code: "flashed" },
  });
  assert.equal(job.ok, true);
  assert.equal(job.write, true);
  assert.equal(job.resultKey, "my.result.flashed");
  assert.equal(core.myJobView({ id: "j", real: true, kind: "restore", state: "failed", result: { code: "other_reader" } }).resultKey, "my.result.other_reader");
  const record = core.recordView({ sha256: "ab".repeat(32), real: true, reader_known: true, this_reader: true });
  assert.equal(record.thisReader, true);
  assert.equal("reader_ref" in record, false);
});

test("the reader link says simulated or real, and only the Hub's word makes it real", () => {
  assert.equal(core.mcpView(null, "ok").on, false);
  assert.equal(core.mcpView({ mode: "simulated" }, "offline").on, false);
  const sim = core.mcpView({ mode: "simulated", real: false, sim_code: "ABCD2345", sim_waiting: true }, "ok");
  assert.equal(sim.real, false);
  assert.equal(sim.tagKey, "mcp.tag.sim");
  assert.equal(sim.simCode, "ABCD2345");
  assert.equal(sim.canPair, true);
  const half = core.mcpView({ mode: "real", real: false }, "ok");
  assert.equal(half.real, false, "mode alone does not make it real");
  const real = core.mcpView({ mode: "real", real: true, target: null }, "ok");
  assert.equal(real.needsTarget, true);
  assert.equal(real.canPair, false);
  assert.equal(core.mcpView({ mode: "weird" }, "ok").on, false);
});

test("the reader link never carries a token, and only read tools are callable", () => {
  const view = core.mcpView(
    {
      mode: "real", real: true, paired: true, protection: "dpapi-user",
      target: { address: "192.168.1.42", port: 8765, pin: "sha256//abcdefghijklmnopqrstuvwxyz0123456789ABCDEFG=" },
      token: { id: "tok_1", scopes: ["read"], token: "pbt_must_not_pass" },
      tools: [
        { name: "pb_read_note", callable: true, read_only: true, arguments: [{ name: "path", type: "string" }] },
        { name: "pb_capture_note", callable: true, read_only: false },
        { name: "pb_list_places", callable: false, read_only: true },
      ],
      status: { checked_at: 5, reachable: true, auth: "accepted", server: "pocket-brain 0.7.0" },
    },
    "ok",
  );
  assert.deepEqual(view.token, { id: "tok_1", scopes: ["read"] });
  assert.equal(JSON.stringify(view).includes("pbt_must_not_pass"), false);
  assert.deepEqual(view.callable.map((t) => t.name), ["pb_read_note"], "a write tool is never callable");
  assert.equal(view.readOnlyToken, true);
  assert.equal(view.protectionKey, "mcp.protection.dpapi-user");
  assert.equal(view.target.pin.length, 20, "the pin is shortened");
  assert.equal(view.status.authKey, "mcp.auth.accepted");
  const wide = core.mcpView({ mode: "real", real: true, paired: true, token: { id: "t", scopes: ["read", "write"] } }, "ok");
  assert.equal(wide.readOnlyToken, false);
});

test("an answer is real only when the Hub says real and not simulated", () => {
  assert.equal(core.mcpAnswerView(null), null);
  assert.equal(core.mcpAnswerView({ tool: "pb_read_note", real: true, simulated: false, text: "x" }).tagKey, "mcp.answer.real");
  assert.equal(core.mcpAnswerView({ tool: "pb_read_note", real: true, simulated: true }).real, false);
  assert.equal(core.mcpAnswerView({ tool: "pb_read_note", text: 5 }).text, "5");
  assert.equal(core.refusalKey("wrong_pin"), "refusal.wrong_pin");
  assert.equal(core.refusalKey("not_read_only"), "refusal.not_read_only");
});

test("pairing shows the Hub's countdown, and a reachable reader says when it answered", () => {
  const view = core.mcpView({ mode: "simulated", pairing: { status: "pending" }, pairing_seconds_left: 97.6, status: { checked_at: 1700000000, reachable: true } }, "ok");
  assert.equal(view.pending, true);
  assert.equal(view.secondsLeft, 97);
  assert.equal(view.status.checkedAt, 1700000000);
  assert.equal(core.mcpView({ mode: "simulated", pairing_seconds_left: 50 }, "ok").secondsLeft, 0, "no pairing, no countdown");
});
