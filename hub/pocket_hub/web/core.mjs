// Pocket Hub: the page's reasoning, with no page in it. Everything here is a plain function of
// what the Hub's server returned, so it is tested without a browser (hub/tests/web/).
// Rule of this file: it never decides that a device is real. Only the server can say so: the bench
// is always "simulated", and the read-only USB list (its own endpoint, /api/usb) is the server's
// account of the ports Windows lists. Even there, nothing here says more than "possibly an X4 Pro".

export const SECTIONS = ["home", "device", "firmware", "backups", "assistant", "settings"];
export const LANGUAGES = ["en", "fr"];
export const THEMES = ["light", "dark"];

/** The device sources this page knows how to describe. A real one will be added with its loop. */
export const KNOWN_SOURCES = ["simulated"];

/** The journal's events that tick a first step, in order. "opened" is true as soon as the page runs. */
export const FIRST_STEPS = ["opened", "planned", "confirmed", "dry_run"];

// --- address: section, language and theme live after the # ------------------------------------

/** "#/device?lang=fr&theme=dark" -> { section, lang, theme }. Anything unknown falls back. */
export function parseRoute(hash) {
  const text = String(hash || "").replace(/^#\/?/, "");
  const [path, query = ""] = text.split("?");
  const section = SECTIONS.includes(path) ? path : "home";
  const params = new URLSearchParams(query);
  const lang = LANGUAGES.includes(params.get("lang")) ? params.get("lang") : "auto";
  const theme = THEMES.includes(params.get("theme")) ? params.get("theme") : "auto";
  return { section, lang, theme };
}

/** The reverse of parseRoute. Choices left on "auto" are not written. */
export function buildHash(route) {
  const section = SECTIONS.includes(route.section) ? route.section : "home";
  const params = [];
  if (LANGUAGES.includes(route.lang)) params.push(`lang=${route.lang}`);
  if (THEMES.includes(route.theme)) params.push(`theme=${route.theme}`);
  return `#/${section}${params.length ? "?" + params.join("&") : ""}`;
}

/** The language to show: the chosen one, else the browser's first known one, else English. */
export function pickLanguage(choice, browserLanguages) {
  if (LANGUAGES.includes(choice)) return choice;
  for (const tag of browserLanguages || []) {
    const base = String(tag).toLowerCase().split("-")[0];
    if (LANGUAGES.includes(base)) return base;
  }
  return "en";
}

// --- words ---------------------------------------------------------------------------------------

/** "{n} of {total}" with { n: 2, total: 4 } -> "2 of 4". Unknown names are left as they are. */
export function fill(template, params) {
  return String(template).replace(/\{(\w+)\}/g, (whole, name) =>
    params && Object.prototype.hasOwnProperty.call(params, name) ? String(params[name]) : whole,
  );
}

/** Splits "a {x} b" into ["a ", {name: "x"}, " b"], for text that holds an element. */
export function parts(template) {
  const out = [];
  let last = 0;
  for (const match of String(template).matchAll(/\{(\w+)\}/g)) {
    if (match.index > last) out.push(template.slice(last, match.index));
    out.push({ name: match[1] });
    last = match.index + match[0].length;
  }
  if (last < template.length) out.push(template.slice(last));
  return out;
}

// --- simulation or not ---------------------------------------------------------------------------

/**
 * What the page may claim about the devices it shows.
 * - "loading": the Hub has not answered yet.
 * - "simulation": the Hub says its devices are simulated and its hardware actions disabled.
 * - "unknown": anything else. The page then claims nothing and switches the rehearsals off.
 * There is no "real" answer in this version: no real source exists.
 */
export function sourceMode(status) {
  if (!status) return "loading";
  // « on_request » (Loop 024): the bench stays simulated; only « My device » reaches the real reader.
  const known = status.hardware_actions === "disabled" || (status.hardware_actions === "on_request" && status.my_device === "on");
  return status.device_source === "simulated" && known ? "simulation" : "unknown";
}

/** Whether the page offers real actions (« My device »), as the Hub says. */
export function realOffered(status) {
  return Boolean(status) && status.hardware_actions === "on_request" && status.my_device === "on";
}

/** What the strip says: REAL while a real job runs, whatever else the page shows. */
export function stripMode(status, realJob) {
  const m = sourceMode(status);
  if (m === "loading" || m === "unknown") return m;
  if (realJob && realJob.real === true && realJob.state === "running") {
    return MY_WRITES.includes(realJob.kind) ? "real_write" : "real";
  }
  return realOffered(status) ? "simulation_real" : "simulation";
}

/** True only when the server itself marked this device as simulated. */
export function isSimulated(device) {
  return Boolean(device) && device.simulated === "yes";
}

/** The tag a device carries: never empty, never "real". */
export function deviceTag(mode, device) {
  return mode === "simulation" && isSimulated(device) ? "tag.simulated" : "tag.unverified";
}

// --- the read-only USB list ----------------------------------------------------------------------

/** What the server may call a listed port. Anything else is shown as "unknown". */
export const IDENTIFICATIONS = [
  "possible_x4pro", "espressif_other", "serial_adapter", "other_usb", "bluetooth", "builtin", "unknown",
];

/** Whether the "Look for a reader" button works, and the line under it. `usbState` is the server's. */
export function usbButton(conn, usbState) {
  if (conn === "offline" || conn === "unauthorized") return { enabled: false, note: "usb.note.offline" };
  if (usbState === "read-only") return { enabled: true, note: "usb.note.ready" };
  if (usbState === "off") return { enabled: false, note: "usb.note.off" };
  if (usbState === "unsupported") return { enabled: false, note: "usb.note.unsupported" };
  return { enabled: false, note: "usb.note.wait" };
}

/** One listed port as the page draws it. Ids are shown only when the server gave both. */
export function usbPortView(port) {
  const ident = IDENTIFICATIONS.includes(port.identification) ? port.identification : "unknown";
  const ids = /^[0-9A-F]{4}$/.test(port.vid || "") && /^[0-9A-F]{4}$/.test(port.pid || "");
  return {
    port: String(port.port || ""),
    ids: ids ? `${port.vid}:${port.pid}` : null,
    ident: `usb.ident.${ident}`,
    explain: `usb.explain.${ident}`,
    maybeReader: ident === "possible_x4pro",
  };
}

/**
 * The words of a listing: "never" before the first one, then how many ports and what they may be.
 * Returns the key of the strip's "Real device" line and its parameters.
 */
export function usbSummary(listing) {
  if (!listing || listing.listed_at == null) return { key: "strip.real.ro" };
  const ports = listing.ports || [];
  if (listing.error) return { key: "usb.summary.error" };
  if (ports.length === 0) return { key: "usb.summary.none" };
  const maybe = ports.filter((port) => usbPortView(port).maybeReader);
  if (maybe.length === 1) return { key: "usb.summary.maybe", params: { port: maybe[0].port } };
  if (maybe.length > 1) return { key: "usb.summary.maybe.many", params: { n: maybe.length } };
  return { key: ports.length === 1 ? "usb.summary.other.one" : "usb.summary.other.many", params: { n: ports.length } };
}

// --- Home ----------------------------------------------------------------------------------------

/** The sentence under the Home title. */
export function homeLead(conn, mode, devices) {
  if (conn === "offline" || conn === "unauthorized") return { key: "home.lead.offline" };
  if (mode === "loading") return { key: "home.lead.loading" };
  if (mode === "unknown") return { key: "home.lead.unknown" };
  const n = devices.length;
  if (n === 0) return { key: "home.lead.none" };
  return n === 1 ? { key: "home.lead.one" } : { key: "home.lead.many", params: { n } };
}

/** The Reader card: what it shows, and under which tag. `text` is server text, `key` is ours. */
export function readerCard(mode, devices) {
  if (mode === "loading") return { value: { key: "home.wait" }, note: null, tag: null, sim: false };
  if (mode === "unknown") {
    return { value: { key: "home.unknown.value" }, note: { key: "home.unknown.note" }, tag: "tag.unverified", sim: false };
  }
  if (devices.length === 0) {
    return { value: { key: "home.reader.none" }, note: { key: "home.reader.none.note" }, tag: "tag.simulated", sim: true };
  }
  const first = devices[0];
  const note = { key: modeKey("device.mode", first.mode) };
  const more = devices.length > 1 ? { key: "home.reader.more", params: { n: devices.length - 1 } } : null;
  return { value: { text: first.label }, note, more, tag: deviceTag(mode, first), sim: true };
}

/** The Firmware card. A simulated reader's firmware is a claim of the simulation, and says so. */
export function firmwareCard(mode, devices) {
  if (mode === "loading") return { value: { key: "home.wait" }, note: null, tag: null, sim: false };
  if (mode === "unknown") {
    return { value: { key: "home.unknown.value" }, note: { key: "home.unknown.note" }, tag: "tag.unverified", sim: false };
  }
  if (devices.length === 0) {
    return { value: { key: "home.firmware.none" }, note: { key: "home.firmware.note.none" }, tag: null, sim: false };
  }
  const first = devices[0];
  if (first.mode === "app" && first.firmware && first.firmware !== "unknown") {
    return { value: { text: first.firmware }, note: { key: "home.firmware.note" }, tag: deviceTag(mode, first), sim: true };
  }
  const why = first.mode === "busy" ? "home.firmware.note.busy" : "home.firmware.note.download";
  return { value: { key: "home.firmware.unknown" }, note: { key: why }, tag: deviceTag(mode, first), sim: true };
}

/** "device.mode" + "app" -> "device.mode.app"; an unknown mode -> "device.mode.other". */
export function modeKey(prefix, mode) {
  return `${prefix}.${["app", "download", "busy"].includes(mode) ? mode : "other"}`;
}

/** How one device is drawn and described. */
export function deviceView(mode, device) {
  const known = ["app", "download", "busy"].includes(device.mode);
  return {
    tag: deviceTag(mode, device),
    simulated: mode === "simulation" && isSimulated(device),
    status: modeKey("device.mode", device.mode),
    explain: modeKey("device.explain", device.mode),
    screen: known ? `device.screen.${device.mode}` : null,
    icon: { app: "i-check", download: "i-download", busy: "i-lock" }[device.mode] || "i-info",
    face: device.mode === "app",
    firmwareKnown: Boolean(device.firmware) && device.firmware !== "unknown",
  };
}

// --- first steps and journal ---------------------------------------------------------------------

/** The first steps, ticked from what the Hub's journal holds. */
export function firstSteps(entries) {
  const seen = new Set((entries || []).map((entry) => entry.event));
  const steps = FIRST_STEPS.map((id) => ({ id, done: id === "opened" || seen.has(id) }));
  const done = steps.filter((step) => step.done).length;
  const next = steps.find((step) => !step.done);
  return { steps, done, total: steps.length, next: next ? next.id : null };
}

/** Which label the first-steps button carries. */
export function firstCta(progress) {
  if (progress.done >= progress.total) return "first.cta.again";
  return progress.done > 1 ? "first.cta.continue" : "first.cta.start";
}

/** The journal, newest first, cut to `limit` lines unless `all`. */
export function journalRows(entries, limit, all) {
  const rows = (entries || []).slice().reverse();
  return all ? rows : rows.slice(0, limit);
}

/** The chain's state: "empty", "ok" or "broken". Only the server verifies the chain. */
export function chainState(journal) {
  if (!journal || !journal.entries || journal.entries.length === 0) return "empty";
  return journal.chain_ok === true ? "ok" : "broken";
}

// --- planner -------------------------------------------------------------------------------------

/** The form of a SHA-256 as typed: for a hint under the field, never to block the request. */
export function digestState(value) {
  const text = String(value || "").trim().toLowerCase();
  if (text.length === 0) return { state: "empty", length: 0 };
  if (!/^[0-9a-f]*$/.test(text)) return { state: "bad", length: text.length };
  if (text.length < 64) return { state: "short", length: text.length };
  if (text.length > 64) return { state: "long", length: text.length, extra: text.length - 64 };
  return { state: "ok", length: 64 };
}

/** "1.5" hours ago -> Unix seconds, or 0 when the text is not a number (the Hub then refuses). */
export function backupTakenAt(hoursText, nowMs) {
  const text = String(hoursText ?? "").trim().replace(",", ".");
  if (text === "" || !/^\d+(\.\d+)?$/.test(text)) return 0;
  return Math.floor(nowMs / 1000 - Number.parseFloat(text) * 3600);
}

/** The JSON body of POST /api/plans. A backup carries no image and no earlier backup. */
export function planRequest(kind, deviceId, fields, nowMs) {
  const body = { kind, device_id: deviceId };
  if (kind === "backup") return body;
  const size = String(fields.image_size ?? "").replace(/[\s\u00a0\u202f,.]/g, "");
  body.image_sha256 = String(fields.image_sha256 || "").trim().toLowerCase();
  body.image_size = /^\d+$/.test(size) ? Number.parseInt(size, 10) : 0;
  body.backup_sha256 = String(fields.backup_sha256 || "").trim().toLowerCase();
  body.backup_taken_at = backupTakenAt(fields.backup_age, nowMs);
  return body;
}

/** Which fields a refusal is about, so the page can point at them. */
export function refusalFields(code) {
  return (
    {
      bad_image: ["image_sha256", "image_size"],
      backup_required: ["backup_sha256", "backup_age"],
      backup_too_old: ["backup_age"],
      image_not_verified: ["image_sha256", "image_size"],
      no_device: ["device"],
      port_busy: ["device"],
      wrong_phrase: ["phrase"],
    }[code] || []
  );
}

/** The key of the plain-words explanation of a refusal. */
export function refusalKey(code) {
  const known = [
    "bad_request", "unknown_operation", "no_device", "port_busy", "bad_image", "backup_required",
    "backup_too_old", "unknown_plan", "plan_expired", "wrong_phrase", "not_confirmed", "device_changed",
    "offline", "unauthorized", "image_not_verified", "job_running", "unknown_job", "backups_off",
    "releases_off", "hardware_off", "not_built", "port_not_listed", "wrong_sentence",
    // « MCP / My device » (Loop 025)
    "mcp_off", "wrong_mode", "no_reader", "not_an_address", "not_on_the_home_network", "not_a_local_name",
    "not_found", "bad_pair_text", "bad_pin", "pairing_refused", "pairing_denied", "pairing_expired",
    "pairing_ended", "no_pairing", "not_paired", "token_refused", "too_many", "reader_error",
    "unreachable", "wrong_pin", "not_read_only", "bad_certificate", "too_big",
  ];
  return `refusal.${known.includes(code) ? code : "other"}`;
}

/**
 * Made-up values for a write, so a rehearsal needs no real file. `hex64` gives 64 hex digits.
 * The sizes come from the Hub's own limits: nothing is hard-coded here.
 */
export function exampleValues(kind, rules, hex64, verified) {
  if (kind === "backup" || !rules) return null;
  const size = kind === "restore" ? rules.flash_size : Math.min(rules.app_slot_size, 4 * 1024 * 1024);
  // An app image the Hub verified itself, when there is one: with a catalogue, the Hub refuses any other.
  const image = kind === "flash_app" ? usableReleases(verified)[0] : undefined;
  return image
    ? { image_sha256: image.image_sha256, image_size: String(image.image_bytes), backup_sha256: hex64(), backup_age: "1" }
    : { image_sha256: hex64(), image_size: String(size), backup_sha256: hex64(), backup_age: "1" };
}

/**
 * How long a plan made just now lasts, in seconds: the Hub's own limit when the page has it,
 * otherwise what the Hub's absolute time leaves against this computer's clock.
 *
 * The countdown then runs on the browser's steady clock (performance.now()), not on the time of
 * day: a clock that is set while the page is open, or that jumps, must not show « 6:02 » for a plan
 * that lasts five minutes. The Hub stays the judge of what has expired.
 */
export function planLifetime(rules, expiresAt, wallMs) {
  if (rules && Number.isFinite(rules.plan_ttl_s) && rules.plan_ttl_s > 0) return rules.plan_ttl_s;
  const left = Number(expiresAt) - wallMs / 1000;
  return Number.isFinite(left) ? Math.max(0, left) : 0;
}

/** Whole seconds left before a deadline, never below zero; both in milliseconds of one steady clock. */
export function secondsLeft(deadlineMs, nowMs) {
  return Math.max(0, Math.ceil((deadlineMs - nowMs) / 1000));
}

/** 272 -> "4:32". */
export function formatCountdown(seconds) {
  const s = Math.max(0, Math.floor(seconds));
  return `${Math.floor(s / 60)}:${String(s % 60).padStart(2, "0")}`;
}

/** 65536 -> "0x10000". */
export function formatAddress(n) {
  return `0x${Number(n).toString(16)}`;
}

/** Whether rehearsals can be asked for right now. */
export function plannerOff(conn, mode) {
  if (conn === "offline" || conn === "unauthorized") return "plan.off.offline";
  if (mode === "unknown") return "plan.off.unknown";
  return null;
}

// --- colours (for the contrast test) -------------------------------------------------------------

/** WCAG 2 contrast ratio of two "#rrggbb" colours. */
export function contrast(a, b) {
  const lum = (hex) => {
    const n = Number.parseInt(hex.replace("#", ""), 16);
    const channel = (v) => {
      const c = v / 255;
      return c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4;
    };
    return 0.2126 * channel((n >> 16) & 255) + 0.7152 * channel((n >> 8) & 255) + 0.0722 * channel(n & 255);
  };
  const [hi, lo] = [lum(a), lum(b)].sort((x, y) => y - x);
  return (hi + 0.05) / (lo + 0.05);
}

// --- firmware releases and the update assistant --------------------------------------------------

export const RELEASE_ORIGINS = ["github", "local"];

/** Whether the "Look on GitHub" button works, and the line under it. `releases` is the server's. */
export function releasesButton(conn, releases) {
  if (conn === "offline" || conn === "unauthorized") return { enabled: false, note: "rel.note.offline" };
  if (releases === "github") return { enabled: true, note: "rel.note.ready" };
  if (releases === "local-only") return { enabled: false, note: "rel.note.local" };
  if (releases === "off") return { enabled: false, note: "rel.note.off" };
  return { enabled: false, note: "rel.note.wait" };
}

/** The words of GET /api/releases: never asked, an error, none published, or how many. */
export function releasesSummary(listing) {
  if (!listing) return { key: "rel.summary.never" };
  if (listing.state === "error") {
    const known = ["offline", "rate_limited", "not_found", "too_large", "bad_answer", "bad_host"];
    return { key: `rel.summary.error.${known.includes(listing.error) ? listing.error : "other"}` };
  }
  if (listing.state !== "ok") return { key: "rel.summary.off" };
  const n = (listing.releases || []).length;
  return n === 0 ? { key: "rel.summary.none" } : { key: n === 1 ? "rel.summary.one" : "rel.summary.many", params: { n } };
}

const SHA = /^[0-9a-f]{64}$/;

/**
 * One release as the page draws it, published (from GitHub's list) or on this computer.
 * `downloadable` is true only for a published release whose manifest the Hub checked and found
 * compatible, and that is not already here.
 */
export function releaseView(entry, where) {
  const local = where === "local";
  const sha = SHA.test(entry.image_sha256 || "") ? entry.image_sha256 : "";
  let state;
  if (local) state = entry.problem ? "changed" : entry.compatible ? "verified" : "incompatible";
  else if (entry.manifest === "missing") state = "no_manifest";
  else if (entry.manifest !== "ok") state = "bad_manifest";
  else if (!entry.compatible) state = "incompatible";
  else state = entry.downloaded ? "here" : "available";
  const origin = RELEASE_ORIGINS.includes(entry.origin) ? entry.origin : "unknown";
  return {
    name: String(entry.tag || ""),
    tag: local ? `rel.origin.${origin}` : entry.prerelease ? "rel.tag.pre" : "rel.tag.release",
    state: `rel.state.${state}`,
    explain: `rel.explain.${state}`,
    ok: state === "verified" || state === "available" || state === "here",
    version: String(entry.version || "") || null,
    size: Number.isInteger(entry.image_bytes) ? entry.image_bytes : null,
    sha,
    from: Array.isArray(entry.upgrade_from) ? entry.upgrade_from.map(String) : [],
    downloadable: !local && state === "available",
  };
}

/** The releases on this computer that a plan may name: verified and compatible. */
export function usableReleases(local) {
  return (local || []).filter((r) => !r.problem && r.compatible && SHA.test(r.image_sha256 || ""));
}

export const UPDATE_CHECKS = [
  "device", "running", "hardware", "release_verified", "release_compatible", "upgrade_path", "not_same",
  "backup_kept", "backup", "backup_passes", "esptool", "no_job",
];
export const UPDATE_OUTCOMES = ["works", "unplugged", "verify_fails", "wrong_flash"];
export const UPDATE_STAGES = ["recheck", "flash_id", "write", "verify"];
const UPDATE_RESULTS = [
  "flashed", "write_failed", "verify_failed", "wrong_flash", "image_not_verified", "image_changed",
  "backup_unknown", "backup_check_failed", "esptool_failed", "file_error", "plan_expired", "device_changed",
  "unknown_plan",
];

export const ROLLBACK_CHECKS = ["device", "hardware", "backup_kept", "backup_passes", "backup_fresh", "esptool", "no_job"];
const ROLLBACK_RESULTS = [
  "restored", "write_failed", "verify_failed", "wrong_flash", "backup_unknown", "backup_check_failed",
  "file_error", "plan_expired", "device_changed", "unknown_plan",
];

/** The body of POST /api/rollback/prepare: the reader and a kept backup's file name, never a path. */
export function rollbackRequest(deviceId, backup, outcome) {
  return {
    device_id: String(deviceId || ""),
    backup: String(backup || ""),
    outcome: UPDATE_OUTCOMES.includes(outcome) ? outcome : "works",
  };
}

/** The body of POST /api/update/prepare. The backup is named by its file name, never by a path. */
export function updateRequest(deviceId, tag, backup, outcome) {
  return {
    device_id: String(deviceId || ""),
    tag: String(tag || ""),
    backup: String(backup || ""),
    outcome: UPDATE_OUTCOMES.includes(outcome) ? outcome : "works",
  };
}

/** The kept backups an install may name: every check passed and the file is read-only. Newest first. */
export function backupChoices(records) {
  return (records || [])
    .map(recordView)
    .filter((r) => r && r.ok && r.readOnly)
    .sort((a, b) => b.takenAt - a.takenAt);
}

/** The server's checks, in its order, with the words to show, and the plan when all passed.
 * Serves the install and the rollback rehearsal: a rollback's plan is a ``restore``. */
export function updateView(answer) {
  if (!answer || !Array.isArray(answer.checks)) return null;
  const rollback = Boolean(answer.plan && answer.plan.request && answer.plan.request.kind === "restore");
  const checks = answer.checks.map((c) => ({
    id: UPDATE_CHECKS.includes(c.id) || ROLLBACK_CHECKS.includes(c.id) ? c.id : "unknown",
    ok: c.ok === true,
    found: String(c.found ?? ""),
  }));
  const plan = answer.plan && typeof answer.plan.phrase === "string" ? answer.plan : null;
  const ready = answer.ready === true && checks.every((c) => c.ok) && Boolean(plan);
  const failed = checks.filter((c) => !c.ok).length;
  return {
    checks,
    ready,
    rollback,
    plan: ready ? { id: String(plan.id), phrase: plan.phrase, steps: (plan.steps || []).map(String) } : null,
    expiresAt: ready ? Number(answer.expires_at) || 0 : 0,
    verdict: ready ? (rollback ? "rb.verdict.ready" : "upd.verdict.ready") : failed === 1 ? "upd.verdict.one" : "upd.verdict.many",
    params: { n: failed, from: String(answer.from || "?"), to: String(answer.to || "?") },
  };
}

// --- the backup workflow (Loop 020): prechecks, plan, job, records --------------------------------

export const BACKUP_CHECKS = ["reader_found", "port_free", "reader_is_x4pro", "esptool", "folder_ready", "free_space", "no_job"];
export const BACKUP_OUTCOMES = ["works", "unplugged", "reads_differ", "wrong_flash", "boots_app1"];
export const BACKUP_STAGES = ["flash_id", "read_1", "read_2", "checks"];
const BACKUP_RESULTS = [
  "backed_up", "read_failed", "reads_differ", "wrong_flash", "backup_check_failed", "esptool_failed",
  "file_exists", "file_error", "plan_expired", "device_changed", "unknown_plan",
];

/** The answer of POST /api/backup/prepare, as the page shows it. */
export function backupCheckView(answer) {
  if (!answer || !Array.isArray(answer.checks)) return null;
  const checks = answer.checks.map((c) => ({
    id: BACKUP_CHECKS.includes(c.id) ? c.id : "unknown",
    ok: c.ok === true,
    found: String(c.found ?? ""),
  }));
  const plan = answer.plan && typeof answer.plan.phrase === "string" ? answer.plan : null;
  const ready = answer.ready === true && checks.every((c) => c.ok) && Boolean(plan);
  const failed = checks.filter((c) => !c.ok).length;
  return {
    checks,
    ready,
    plan: ready ? { id: String(plan.id), phrase: plan.phrase, steps: (plan.steps || []).map(String) } : null,
    expiresAt: ready ? Number(answer.expires_at) || 0 : 0,
    verdict: ready ? "take.verdict.ready" : failed === 1 ? "upd.verdict.one" : "upd.verdict.many",
    params: { n: failed },
  };
}

/** Whether the typed phrase is the plan's, so the Start button can wake up. The Hub checks it again. */
export function phraseMatches(typed, phrase) {
  return typeof phrase === "string" && phrase.length > 0 && String(typed || "").trim() === phrase;
}

/** A job of GET /api/jobs/<id> (a backup, an install or a rollback rehearsal), as the page shows it. */
export function jobView(job) {
  if (!job || typeof job.id !== "string") return null;
  const rollback = job.kind === "restore";
  const install = job.kind === "flash_app";
  const writes = install || rollback;
  const byId = Object.fromEntries((job.stages || []).map((s) => [s.id, s.state]));
  const stages = (writes ? UPDATE_STAGES : BACKUP_STAGES).map((id) => {
    const value = byId[id];
    return { id, state: ["waiting", "running", "done", "failed"].includes(value) ? value : "waiting" };
  });
  const running = job.state === "running";
  const result = job.result || null;
  const code = result ? String(result.code || "") : "";
  const record = result && result.record && !writes ? recordView(result.record) : null;
  const known = rollback ? ROLLBACK_RESULTS : install ? UPDATE_RESULTS : BACKUP_RESULTS;
  const prefix = rollback ? "rb" : install ? "upd" : "take";
  return {
    id: job.id,
    install,
    rollback,
    running,
    // After an install, finished or not, the page offers to rehearse the rollback to the backup.
    canRollBack: install && !running,
    ok: job.state === "done" && code === (rollback ? "restored" : install ? "flashed" : "backed_up"),
    stages,
    stagePrefix: rollback ? "rb.stage" : install ? "upd.stage" : "take.stage",
    resultKey: running ? "" : `${prefix}.result.${known.includes(code) ? code : "other"}`,
    message: result ? String(result.message || "") : "",
    record,
  };
}

/** One kept backup, as listed. Only what the Hub sent: name, size, digest, checks, never a path. */
export function recordView(record) {
  if (!record || typeof record.sha256 !== "string") return null;
  const checks = Array.isArray(record.checks) ? record.checks : [];
  return {
    file: String(record.file || ""),
    sha256: record.sha256,
    short: record.sha256.slice(0, 12),
    bytes: Number(record.bytes) || 0,
    takenAt: Number(record.taken_at) || 0,
    ok: record.ok === true,
    readOnly: record.read_only === true,
    failed: checks.filter((c) => c && c.ok !== true).map((c) => String(c.id)),
    real: record.real === true,
    simulated: record.real !== true && record.simulated !== false,
    readerKnown: record.reader_known === true,
    thisReader: record.this_reader === true,
  };
}

// --- « My device »: the real reader, on the owner's click (Loop 024) ------------------------------

export const MY_CHECKS = [
  "writes_open", "port_chosen", "port_listed", "identified", "release", "backup", "same_reader",
  "esptool", "folder_ready", "free_space", "no_job",
];
export const MY_STAGES = {
  identify: ["flash_id"],
  backup: ["flash_id", "read_1", "read_2", "checks"],
  flash_app: ["flash_id", "write", "verify"],
  restore: ["flash_id", "write", "verify"],
};
export const MY_KINDS = ["identify", "backup", "flash_app", "restore"];
export const MY_WRITES = ["flash_app", "restore"];
const MY_DONE = { identify: "identified", backup: "backed_up", flash_app: "flashed", restore: "restored" };
const MY_RESULTS = [
  "identified", "backed_up", "flashed", "restored", "esptool_failed", "wrong_flash", "read_failed",
  "reads_differ", "backup_check_failed", "file_exists", "file_error", "no_device", "plan_expired",
  "device_changed", "unknown_plan", "not_built", "writes_locked", "other_reader", "no_reader_ref",
  "backup_not_protected", "backup_unknown", "image_not_verified", "image_changed", "write_failed",
  "verify_failed",
];

/** GET /api/mydevice, as the panel shows it. Nothing is offered unless the Hub says « on ». */
export function myDeviceView(view, conn, nowS) {
  const live = conn !== "offline" && conn !== "unauthorized";
  const state = view && typeof view.state === "string" ? view.state : "off";
  const on = live && state === "on";
  const running = Boolean(view && view.running && view.running.state === "running");
  const ports = on && Array.isArray(view.ports) ? view.ports.map((p) => ({ ...usbPortView(p), choosable: p.choosable === true })) : [];
  const chosen = on && typeof view.chosen === "string" && ports.some((p) => p.port === view.chosen) ? view.chosen : null;
  const port = ports.find((p) => p.port === chosen) || null;
  const usable = Boolean(port && port.choosable && view.listed === true);
  const at = Number(view && view.identified_at) || 0;
  const limit = Number(view && view.identify_fresh_s) || 0;
  const fresh = at > 0 && nowS - at >= 0 && nowS - at <= limit;
  return {
    on,
    offKey: on ? "" : live ? `my.off.${["off", "no_port_list"].includes(state) ? state : "off"}` : "my.off.offline",
    ports,
    chosen,
    running,
    canChoose: on && !running,
    canIdentify: on && usable && !running,
    canBackup: on && usable && fresh && !running,
    // Writes (Loop 025, D-072): offered only with the lock open, a fresh identify of this reader.
    writesOpen: on && view.writes_open === true,
    canWrite: on && usable && fresh && !running && view.writes_open === true && view.identified_reader === true,
    releases: on && Array.isArray(view.releases)
      ? view.releases.filter((r) => r && typeof r.tag === "string").map((r) => ({ tag: r.tag, version: String(r.version || "") }))
      : [],
    hintKey: !on ? "" : !chosen ? "my.hint.choose" : !usable ? "my.hint.not_x4" : !fresh ? "my.hint.identify_first" : "my.hint.ready",
    identifiedMinutes: at > 0 ? Math.max(0, Math.floor((nowS - at) / 60)) : null,
    records: on && Array.isArray(view.records) ? view.records.map(recordView).filter(Boolean) : [],
    journal: on && Array.isArray(view.journal) ? view.journal.slice(-8).reverse() : [],
    chainOk: Boolean(view && view.chain_ok),
  };
}

/** The answer of POST /api/mydevice/prepare. */
export function myCheckView(answer) {
  if (!answer || !Array.isArray(answer.checks) || !MY_KINDS.includes(answer.kind)) return null;
  const checks = answer.checks.map((c) => ({
    id: MY_CHECKS.includes(c.id) ? c.id : "unknown",
    ok: c.ok === true,
    found: String(c.found ?? ""),
  }));
  const plan = answer.plan && typeof answer.plan.phrase === "string" ? answer.plan : null;
  const ready = answer.real === true && answer.ready === true && checks.every((c) => c.ok) && Boolean(plan);
  const failed = checks.filter((c) => !c.ok).length;
  return {
    kind: answer.kind,
    write: MY_WRITES.includes(answer.kind),
    port: String(answer.port || ""),
    checks,
    ready,
    plan: ready ? { id: String(plan.id), phrase: plan.phrase, steps: (plan.steps || []).map(String) } : null,
    expiresAt: ready ? Number(answer.expires_at) || 0 : 0,
    verdict: ready ? `my.verdict.ready.${answer.kind}` : failed === 1 ? "upd.verdict.one" : "upd.verdict.many",
    params: { n: failed, port: String(answer.port || "") },
  };
}

/** A real job (GET /api/mydevice/jobs/<id>). Only a job the Hub marked real is drawn as one. */
export function myJobView(job) {
  if (!job || typeof job.id !== "string" || job.real !== true || !MY_KINDS.includes(job.kind)) return null;
  const byId = Object.fromEntries((job.stages || []).map((s) => [s.id, s.state]));
  const stages = MY_STAGES[job.kind].map((id) => {
    const value = byId[id];
    return { id, state: ["waiting", "running", "done", "failed"].includes(value) ? value : "waiting" };
  });
  const running = job.state === "running";
  const result = job.result || null;
  const code = result ? String(result.code || "") : "";
  return {
    id: job.id,
    kind: job.kind,
    port: String(job.port || ""),
    running,
    ok: job.state === "done" && code === MY_DONE[job.kind],
    write: MY_WRITES.includes(job.kind),
    stages,
    resultKey: running ? "" : `my.result.${MY_RESULTS.includes(code) ? code : "other"}`,
    message: result ? String(result.message || "") : "",
    record: result && result.record ? recordView(result.record) : null,
  };
}

// --- « MCP / My device »: the reader over Wi-Fi, read-only (Loop 025, D-074) ---------------------

export const MCP_READ_TOOLS = ["pb_list_places", "pb_list_notes", "pb_memory_search", "pb_read_note"];
const MCP_AUTH = ["accepted", "not_paired", "refused", "unknown"];

/** GET /api/mcp, as the panel shows it. Real only when the Hub says real; never the token. */
export function mcpView(view, conn) {
  const live = conn !== "offline" && conn !== "unauthorized";
  const mode = view && ["simulated", "real"].includes(view.mode) ? view.mode : "off";
  const on = live && mode !== "off";
  const real = on && mode === "real" && view.real === true;
  const paired = on && view.paired === true;
  const token = paired && view.token && typeof view.token.id === "string"
    ? { id: view.token.id, scopes: Array.isArray(view.token.scopes) ? view.token.scopes.map(String) : [] }
    : null;
  const status = view && view.status && typeof view.status === "object" ? view.status : {};
  const tools = on && Array.isArray(view.tools)
    ? view.tools.filter((t) => t && typeof t.name === "string").map((t) => ({
        name: t.name,
        title: String(t.title || ""),
        readOnly: t.read_only === true,
        callable: t.callable === true && MCP_READ_TOOLS.includes(t.name),
        arguments: Array.isArray(t.arguments)
          ? t.arguments.filter((a) => a && typeof a.name === "string").map((a) => ({ name: a.name, type: a.type === "integer" ? "integer" : "string" }))
          : [],
      }))
    : [];
  return {
    on,
    real,
    mode: on ? mode : "off",
    tagKey: real ? "mcp.tag.real" : "mcp.tag.sim",
    target: real && view.target ? { address: String(view.target.address), port: Number(view.target.port) || 0, pin: String(view.target.pin || "").slice(0, 20) } : null,
    needsTarget: real && !view.target,
    paired,
    token,
    readOnlyToken: Boolean(token) && token.scopes.length > 0 && token.scopes.every((s) => s === "read"),
    protectionKey: `mcp.protection.${["dpapi-user", "file-0600-not-encrypted"].includes(view && view.protection) ? view.protection : "memory"}`,
    pending: on && Boolean(view.pairing) && view.pairing.status === "pending",
    secondsLeft: on && view.pairing ? Math.max(0, Math.floor(Number(view.pairing_seconds_left) || 0)) : 0,
    simCode: on && mode === "simulated" && typeof view.sim_code === "string" ? view.sim_code : "",
    simWaiting: on && view.sim_waiting === true,
    canPair: on && !paired && !(real && !view.target),
    status: {
      checked: Number(status.checked_at) > 0,
      checkedAt: Number(status.checked_at) || 0, // « when it last answered », never « connected »
      reachable: status.reachable === true,
      authKey: `mcp.auth.${MCP_AUTH.includes(status.auth) ? status.auth : "unknown"}`,
      server: String(status.server || ""),
      instructions: String(status.instructions || ""),
      message: String(status.message || ""),
      error: typeof status.error === "string" ? status.error : "",
    },
    tools,
    callable: tools.filter((t) => t.callable),
    journal: on && Array.isArray(view.journal) ? view.journal.slice(-8).reverse() : [],
  };
}

/** One answer of POST /api/mcp/call: its text, and whether it came from the real reader. */
export function mcpAnswerView(answer) {
  if (!answer || typeof answer.tool !== "string") return null;
  const real = answer.real === true && answer.simulated !== true;
  return {
    tool: answer.tool,
    real,
    tagKey: real ? "mcp.answer.real" : "mcp.answer.sim",
    error: answer.error === true,
    text: String(answer.text || ""),
    cut: answer.cut === true,
  };
}
