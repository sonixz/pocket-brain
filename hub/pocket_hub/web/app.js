// Pocket Hub page. Talks only to its own server (CSP connect-src 'self').
// No key of any kind lives here: the session cookie is HttpOnly, and nothing is kept in the browser.
// The reasoning is in core.mjs (tested without a browser); this file only draws it.

import {
  backupCheckView,
  backupChoices,
  buildHash,
  chainState,
  deviceView,
  digestState,
  exampleValues,
  fill,
  firmwareCard,
  firstCta,
  firstSteps,
  formatAddress,
  formatCountdown,
  homeLead,
  jobView,
  journalRows,
  modeKey,
  mcpAnswerView,
  mcpView,
  myCheckView,
  myDeviceView,
  myJobView,
  parseRoute,
  parts,
  phraseMatches,
  pickLanguage,
  plannerOff,
  planRequest,
  readerCard,
  recordView,
  refusalFields,
  refusalKey,
  planLifetime,
  releasesButton,
  releasesSummary,
  releaseView,
  updateRequest,
  rollbackRequest,
  updateView,
  usableReleases,
  secondsLeft,
  sourceMode,
  realOffered,
  stripMode,
  usbButton,
  usbPortView,
  usbSummary,
} from "./core.mjs";
import { FR_STATIC, MESSAGES } from "./strings.mjs";

const $ = (id) => document.getElementById(id);
const SVG = document.querySelector("svg").namespaceURI;
const JOURNAL_SHORT = 6;
const REFRESH_AFTER_MS = 5000;

const state = {
  route: parseRoute(location.hash),
  lang: "en",
  conn: "loading", // loading | ok | offline | unauthorized | error
  connDetail: "",
  lastAnswer: null,
  lastRefresh: -Infinity, // on the steady clock; nothing asked yet
  loaded: false, // true once one refresh has brought the whole picture
  status: null,
  devices: [],
  scenario: "",
  scenarios: [],
  journal: { entries: [], chain_ok: true },
  rules: null,
  journalAll: false,
  focusPlanner: null,
  usb: null, // the last read-only USB listing; asked for only when the button is pressed
  usbBusy: false,
  releases: null, // the last GET /api/releases; asked for only when the button is pressed
  relBusy: false,
  downloading: "", // the tag being downloaded
  local: null, // verified releases on this computer (GET /api/firmware)
  localStale: false, // asked again when the Firmware view opens, the tab comes back or an install is checked
  update: null, // the last answer of POST /api/update/prepare
  updDeadline: 0, // when its plan expires, on the steady clock
  updBusy: false,
  updError: "", // a refusal key
  updJob: null, // the install or rollback job being followed (GET /api/jobs/<id>)
  updRollback: false, // the assistant rehearses a rollback to the install's backup
  take: null, // the last answer of POST /api/backup/prepare
  takeDeadline: 0, // when its plan expires, on the steady clock
  takeBusy: false,
  takeError: "", // a refusal key
  job: null, // the backup job being followed (GET /api/jobs/<id>)
  records: [], // GET /api/backups
  my: null, // GET /api/mydevice: the real reader (Loop 024)
  myCheck: null, // the last answer of POST /api/mydevice/prepare
  myDeadline: 0,
  myBusy: false,
  myError: "", // a refusal key
  myJob: null, // the real job being followed (GET /api/mydevice/jobs/<id>)
  mcp: null, // GET /api/mcp: the reader over Wi-Fi, simulated or real (Loop 025); never the token
  mcpBusy: false,
  mcpError: "",
  mcpNote: "", // a short sentence after an action (saved, forgotten…)
  mcpAnswer: null, // the last answer of POST /api/mcp/call
};
const planners = {};
const drawn = {};

// --- words ---------------------------------------------------------------------------------------

function t(key, params) {
  const table = MESSAGES[state.lang] || MESSAGES.en;
  return fill(table[key] ?? MESSAGES.en[key] ?? key, params);
}

const english = new WeakMap();
const englishAttrs = new WeakMap();

/** The static text of one node, in the page's language. English is what index.html holds. */
function staticText(node) {
  if (!english.has(node)) english.set(node, node.textContent);
  const french = state.lang === "fr" ? FR_STATIC[node.dataset.i18n] : undefined;
  return french === undefined ? english.get(node) : french;
}

function localize(root) {
  for (const node of root.querySelectorAll("[data-i18n]")) node.textContent = staticText(node);
  for (const node of root.querySelectorAll("[data-i18n-attr]")) {
    if (!englishAttrs.has(node)) englishAttrs.set(node, {});
    const saved = englishAttrs.get(node);
    for (const pair of node.dataset.i18nAttr.split(";")) {
      const [attr, key] = pair.split(":");
      if (!(attr in saved)) saved[attr] = node.getAttribute(attr) || "";
      const french = state.lang === "fr" ? FR_STATIC[key] : undefined;
      node.setAttribute(attr, french === undefined ? saved[attr] : french);
    }
  }
}

function number(n) {
  return new Intl.NumberFormat(state.lang).format(n);
}

function clock(date) {
  return date.toLocaleTimeString(state.lang, { hour: "2-digit", minute: "2-digit", second: "2-digit" });
}

function announce(text) {
  const live = $("live");
  live.textContent = "";
  window.setTimeout(() => {
    live.textContent = text;
  }, 50);
}

// --- small builders ------------------------------------------------------------------------------

function el(tag, cls, text) {
  const node = document.createElement(tag);
  if (cls) node.className = cls;
  if (text !== undefined && text !== null) node.textContent = text;
  return node;
}

function icon(name, cls) {
  const svg = document.createElementNS(SVG, "svg");
  svg.setAttribute("class", cls || "ico");
  svg.setAttribute("viewBox", "0 0 24 24");
  svg.setAttribute("aria-hidden", "true");
  const use = document.createElementNS(SVG, "use");
  use.setAttribute("href", `#${name}`);
  svg.append(use);
  return svg;
}

/** Text that comes from the Hub's server: English, whatever the page's language. */
function serverText(tag, cls, text) {
  const node = el(tag, cls, text);
  node.lang = "en";
  return node;
}

/** A `{ key, params }` or `{ text }` pair from core.mjs, written into a node. */
function put(node, what) {
  if (!what) {
    node.textContent = "";
    node.removeAttribute("lang");
    return;
  }
  if (what.text !== undefined) {
    node.textContent = what.text;
    node.lang = "en";
  } else {
    node.textContent = t(what.key, what.params);
    node.removeAttribute("lang");
  }
}

/** "a {x} b" with { x: <code> } -> text and elements appended to `node`. */
function rich(node, key, nodes) {
  node.replaceChildren();
  for (const part of parts(t(key))) {
    if (typeof part === "string") node.append(part);
    else node.append(nodes[part.name] ?? `{${part.name}}`);
  }
  return node;
}

function tag(cls, text, iconName) {
  const node = el("span", `tag ${cls || ""}`.trim());
  if (iconName) node.append(icon(iconName));
  node.append(el("span", "", text));
  return node;
}

function syncLinks(root) {
  for (const link of root.querySelectorAll("a[data-route]")) {
    link.setAttribute("href", buildHash({ ...state.route, section: link.dataset.route }));
  }
}

/** One reader, as a line drawing. Decorative: the words next to it say the same. */
function drawReader(device, view) {
  const frag = $("tpl-reader").content.cloneNode(true);
  const reader = frag.querySelector(".reader");
  reader.dataset.mode = view.face ? "app" : "other";
  if (view.simulated) reader.dataset.sim = "";
  frag.querySelector('[data-slot="r-glyph"]').setAttribute("href", `#${view.icon}`);
  frag.querySelector('[data-slot="r-line"]').textContent = view.screen ? t(view.screen) : "";
  frag.querySelector('[data-slot="r-port"]').textContent = device.port || "";
  return frag;
}

function ghostReader() {
  const reader = el("div", "reader ghost");
  const body = el("div", "reader-body");
  body.append(el("div", "reader-screen"));
  reader.append(body);
  return reader;
}

// --- the Hub -------------------------------------------------------------------------------------

class HubError extends Error {
  constructor(kind, code, message) {
    super(message || code || kind);
    this.kind = kind; // offline | unauthorized | error | refused
    this.code = code;
    this.words = message || "";
  }
}

function setConn(conn, detail) {
  const changed = state.conn !== conn || state.connDetail !== (detail || "");
  state.conn = conn;
  state.connDetail = detail || "";
  if (conn === "ok") state.lastAnswer = new Date();
  if (changed) renderChrome();
}

async function api(path, body) {
  const init =
    body === undefined
      ? {}
      : { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body) };
  let res;
  try {
    res = await fetch(path, { credentials: "same-origin", cache: "no-store", ...init });
  } catch {
    setConn("offline");
    throw new HubError("offline", "offline", "");
  }
  const data = await res.json().catch(() => ({}));
  if (res.status === 401) {
    setConn("unauthorized");
    throw new HubError("unauthorized", "unauthorized", data.message);
  }
  if (res.status >= 500) {
    setConn("error", data.message || `HTTP ${res.status}`);
    throw new HubError("error", data.error || "error", data.message);
  }
  // "Answering" is only said once the first full picture is in: until then the page is loading.
  state.lastAnswer = new Date();
  if (state.loaded) setConn("ok");
  if (!res.ok) throw new HubError("refused", data.error || "other", data.message || `HTTP ${res.status}`);
  return data;
}

let refreshing = null;

/** Asks the Hub for everything the page shows. Never throws: a failure becomes a state. */
function refresh() {
  if (refreshing) return refreshing;
  refreshing = (async () => {
    try {
      const [status, devices, journal] = await Promise.all([
        api("/api/status"),
        api("/api/devices"),
        api("/api/journal"),
      ]);
      state.status = status;
      state.devices = devices.devices;
      state.scenario = devices.scenario;
      state.journal = journal;
      if (state.scenarios.length === 0) state.scenarios = (await api("/api/scenarios")).scenarios;
      if (!state.rules) state.rules = await api("/api/rules");
      if (status.backup && status.backup !== "off") state.records = (await api("/api/backups")).records;
      state.my = realOffered(status) ? await api("/api/mydevice") : null;
      state.mcp = status.reader_mcp && status.reader_mcp !== "off" ? await api("/api/mcp") : null;
      if ((state.local === null || state.localStale) && status.releases && status.releases !== "off") {
        state.localStale = false;
        state.local = (await api("/api/firmware")).releases; // import-release may have replaced a folder
      }
      state.loaded = true;
      setConn("ok");
    } catch (err) {
      if (!(err instanceof HubError)) throw err;
    }
    state.lastRefresh = performance.now();
    refreshing = null;
    render();
  })();
  return refreshing;
}

// --- chrome: strip, connection, alert ------------------------------------------------------------

function mode() {
  return sourceMode(state.status);
}

function stale() {
  return state.conn === "offline" || state.conn === "unauthorized" || state.conn === "error";
}

function renderChrome() {
  const m = mode();
  const strip = $("strip");
  const sm = stripMode(state.status, state.myJob);
  strip.dataset.mode = m === "unknown" ? "unknown" : sm === "real" || sm === "real_write" ? "real" : "simulation";
  if (sm === "real" || sm === "real_write") {
    const port = String(state.myJob.port || "");
    const family = sm === "real_write" ? "strip.write" : "strip.real";
    $("strip-mode").textContent = t(`${family}.mode`);
    $("strip-main").textContent = t(`${family}.main`, { port });
    $("strip-sub").textContent = t(`${family}.sub`);
    $("strip-real-value").textContent = t("strip.real.chosen", { port });
  } else if (sm === "simulation_real") {
    for (const node of strip.querySelectorAll("[data-i18n]")) node.textContent = staticText(node);
    $("strip-main").textContent = t("strip.simreal.main");
    $("strip-sub").textContent = t("strip.simreal.sub");
    const chosen = state.my && state.my.chosen;
    const summary = usbSummary(state.usb);
    $("strip-real-value").textContent = chosen ? t("strip.real.chosen", { port: chosen }) : t(summary.key, summary.params);
  } else if (m === "unknown") {
    $("strip-mode").textContent = t("strip.unknown.mode");
    $("strip-main").textContent = t("strip.unknown.main", {
      source: String(state.status.device_source),
      hardware: String(state.status.hardware_actions),
    });
    $("strip-sub").textContent = t("strip.unknown.sub");
    strip.querySelector(".strip-real-value").textContent = t("strip.real.unknown");
  } else {
    for (const node of strip.querySelectorAll("[data-i18n]")) node.textContent = staticText(node);
    const summary = usbSummary(state.usb);
    $("strip-real-value").textContent = t(summary.key, summary.params);
  }

  document.body.dataset.conn = state.conn;
  const conn = $("conn");
  conn.dataset.conn = state.conn;
  $("conn-state").textContent = t(`conn.${state.conn}`);
  const when = state.lastAnswer ? clock(state.lastAnswer) : null;
  let detail = "";
  if (state.conn === "ok" && state.status) {
    detail = `${t("conn.detail", { address: state.status.listening, version: state.status.version })} · ${t("conn.checked", { time: when })}`;
  } else if (stale()) {
    detail = when ? t("conn.last", { time: when }) : t("conn.never");
  }
  $("conn-detail").textContent = detail;

  const alert = $("alert");
  if (stale()) {
    const kind = state.conn;
    $("alert-title").textContent = t(`alert.${kind}.title`);
    let body = t(`alert.${kind}.body`, { time: when, detail: state.connDetail });
    if (kind === "offline" && !when) body = t("alert.offline.body.never");
    $("alert-body").textContent = body;
    alert.hidden = false;
  } else {
    alert.hidden = true;
  }

  $("foot-version").textContent = state.status ? t("foot.version", { version: state.status.version }) : "";
}

// --- Home ----------------------------------------------------------------------------------------

function renderStat(card, view) {
  put(card.querySelector('[data-slot="value"]'), view.value);
  const note = card.querySelector('[data-slot="note"]');
  put(note, view.note);
  if (view.more) note.append(` ${t(view.more.key, view.more.params)}`);
  const badge = card.querySelector('[data-slot="tag"]');
  badge.hidden = !view.tag;
  badge.className = `tag ${view.tag === "tag.simulated" ? "sim" : ""}`.trim();
  badge.replaceChildren(el("span", "", view.tag ? t(view.tag) : ""));
  card.classList.toggle("sim-card", Boolean(view.sim));
}

function renderHome() {
  const m = mode();
  const lead = homeLead(state.conn, m, state.devices);
  put($("home-lead"), lead);

  const art = $("home-art");
  if (m === "simulation" && state.devices.length > 0) {
    art.replaceChildren(drawReader(state.devices[0], deviceView(m, state.devices[0])));
  } else {
    art.replaceChildren(ghostReader());
  }

  renderStat($("card-reader"), readerCard(m, state.devices));
  renderStat($("card-firmware"), firmwareCard(m, state.devices));

  const hub = $("card-hub");
  if (state.status) {
    hub.querySelector('[data-slot="value"]').textContent = state.status.listening;
    hub.querySelector('[data-slot="note"]').textContent = t("home.hub.note", {
      hardware: state.status.hardware_actions === "disabled" ? t("value.disabled") : state.status.hardware_actions,
      version: state.status.version,
    });
  } else {
    hub.querySelector('[data-slot="value"]').textContent = t("home.wait");
  }

  const progress = firstSteps(state.journal.entries);
  for (const step of progress.steps) {
    const item = $("first-steps").querySelector(`[data-step="${step.id}"]`);
    item.toggleAttribute("data-done", step.done);
    item.toggleAttribute("data-next", step.id === progress.next);
    item.querySelector('[data-slot="state"]').textContent = step.done ? t("first.done") : t("first.todo");
  }
  $("first-progress").textContent = t("first.progress", { done: progress.done, total: progress.total });
  $("first-progress").classList.toggle("solid", progress.done === progress.total);
  $("first-sub").textContent = progress.done === progress.total ? t("first.sub.done") : staticText($("first-sub"));
  $("first-cta").textContent = t(firstCta(progress));

  renderJournal();
}

const EVENT_ICONS = { planned: "i-file", confirmed: "i-check", dry_run: "i-shield", refused: "i-cross", executed: "i-alert" };

function renderJournal() {
  const entries = state.journal.entries || [];
  const chain = chainState(state.journal);
  const badge = $("journal-chain");
  badge.className = `tag ${chain === "broken" ? "solid" : ""}`.trim();
  badge.replaceChildren();
  if (chain !== "empty") badge.append(icon(chain === "ok" ? "i-check" : "i-alert"));
  badge.append(el("span", "", t(`journal.chain.${chain}`)));

  $("journal-empty").hidden = entries.length > 0;
  const list = $("journal");
  list.hidden = entries.length === 0;
  const rows = journalRows(entries, JOURNAL_SHORT, state.journalAll).map((entry) => {
    const item = el("li");
    const when = el("span", "j-time");
    when.append(el("span", "j-seq", `#${entry.seq}`), ` ${clock(new Date(entry.at * 1000))}`);
    const known = Object.prototype.hasOwnProperty.call(EVENT_ICONS, entry.event);
    const label = known ? t(`journal.event.${entry.event}`) : entry.event;
    const event = tag(entry.event === "refused" ? "solid" : "", label, EVENT_ICONS[entry.event] || "i-info");
    event.classList.add("j-event");
    const body = el("span", "j-body");
    if (entry.detail) body.append(serverText("span", "j-detail", entry.detail));
    const meta = el("span", "j-meta");
    if (entry.code && entry.code !== "ok") meta.append(el("code", "", entry.code));
    if (entry.plan_id) meta.append(el("span", "", t("journal.plan", { id: entry.plan_id.slice(0, 8) })));
    if (meta.childNodes.length) body.append(meta);
    item.append(when, event, body);
    return item;
  });
  list.replaceChildren(...rows);

  const more = $("journal-more");
  more.hidden = entries.length <= JOURNAL_SHORT;
  more.textContent = state.journalAll
    ? t("journal.less", { n: JOURNAL_SHORT })
    : t("journal.more", { n: entries.length });
  more.setAttribute("aria-expanded", String(state.journalAll));
}

// --- Device --------------------------------------------------------------------------------------

function scenarioName(scenario) {
  const key = `scenario.${scenario.name}`;
  return Object.prototype.hasOwnProperty.call(MESSAGES.en, key) ? t(key) : scenario.description;
}

function renderScenarios() {
  const list = $("scenario-list");
  const signature = `${state.lang}|${state.scenarios.map((s) => s.name).join(",")}`;
  if (drawn.scenarios !== signature) {
    drawn.scenarios = signature;
    list.replaceChildren(
      ...state.scenarios.map((scenario) => {
        const label = el("label", "choice");
        const input = el("input");
        input.type = "radio";
        input.name = "scenario";
        input.value = scenario.name;
        const words = el("span");
        words.append(el("span", "", scenarioName(scenario)), el("small", "", scenario.name));
        label.append(input, words);
        return label;
      }),
    );
  }
  for (const input of list.querySelectorAll("input")) {
    input.checked = input.value === state.scenario;
    input.disabled = stale();
  }
}

// --- the read-only USB list: apart from the bench, never a target of a plan ---------------------

function renderUsb() {
  const button = usbButton(state.conn, state.status ? state.status.usb_listing : undefined);
  $("usb-look").disabled = !button.enabled || state.usbBusy;
  $("usb-note").textContent = t(state.usbBusy ? "usb.note.busy" : button.note);
  const listing = state.usb;
  const listed = $("usb-listed");
  listed.hidden = !listing || listing.listed_at == null;
  if (listed.hidden) {
    $("usb-ports").replaceChildren();
    return;
  }
  const n = listing.ports.length;
  const time = clock(new Date(listing.listed_at * 1000));
  const which = listing.error ? "error" : n === 0 ? "none" : n === 1 ? "one" : "many";
  listed.textContent = t(`usb.listed.${which}`, { n, time });
  $("usb-ports").replaceChildren(
    ...listing.ports.map((port) => {
      const view = usbPortView(port);
      const frag = $("tpl-usb-port").content.cloneNode(true);
      const slot = (name) => frag.querySelector(`[data-slot="${name}"]`);
      slot("port").textContent = view.port;
      slot("tag").textContent = t("tag.usb");
      slot("ident").textContent = t(view.ident);
      slot("explain").textContent = t(view.explain);
      slot("ids").textContent = view.ids || t("usb.ids.none");
      slot("firmware").textContent = t("usb.not_read");
      frag.querySelector(".usb-port").toggleAttribute("data-maybe", view.maybeReader);
      localize(frag);
      return frag;
    }),
  );
}

async function listUsb() {
  if (state.usbBusy) return;
  state.usbBusy = true;
  renderUsb();
  try {
    state.usb = await api("/api/usb");
    const summary = usbSummary(state.usb);
    announce(t(summary.key, summary.params));
  } catch (err) {
    if (!(err instanceof HubError)) throw err;
    announce(t("usb.failed"));
  }
  state.usbBusy = false;
  render();
}

function renderDevice() {
  renderScenarios();
  renderUsb();
  const m = mode();
  const n = state.devices.length;
  const count = $("bench-count");
  count.replaceChildren(el("span", "", n === 0 ? t("device.count.none") : n === 1 ? t("device.count.one") : t("device.count.many", { n })));
  count.className = `tag ${m === "simulation" ? "sim" : ""}`.trim();
  if (m === "unknown") count.replaceChildren(el("span", "", t("tag.unverified")));
  $("devices-empty").hidden = n > 0 || m === "loading";

  const signature = JSON.stringify([state.lang, m, state.devices, state.route.lang, state.route.theme]);
  if (drawn.devices === signature) return;
  drawn.devices = signature;
  const list = $("devices");
  list.replaceChildren(
    ...state.devices.map((device) => {
      const view = deviceView(m, device);
      const frag = $("tpl-device").content.cloneNode(true);
      const slot = (name) => frag.querySelector(`[data-slot="${name}"]`);
      const card = frag.querySelector(".device");
      card.classList.toggle("sim-card", view.simulated);
      frag.querySelector(".device-art").append(drawReader(device, view));
      const badge = slot("tag");
      badge.className = `tag ${view.simulated ? "sim" : ""}`.trim();
      badge.append(el("span", "", t(view.tag)));
      put(slot("label"), { text: device.label });
      slot("status-icon").setAttribute("href", `#${view.icon}`);
      slot("status").textContent = t(view.status);
      slot("explain").textContent = t(view.explain);
      slot("chip").textContent = device.chip;
      slot("flash").textContent = device.flash_size;
      slot("port").textContent = device.port;
      slot("usb").textContent = `${device.vid}:${device.pid}`;
      slot("firmware").textContent = view.firmwareKnown ? device.firmware : t("device.firmware.unknown");
      slot("id").textContent = device.id;
      slot("origin").textContent = t(view.simulated ? "device.origin" : "device.origin.unverified");
      localize(frag);
      syncLinks(frag);
      return frag;
    }),
  );
}

// --- Firmware, rules, Settings -------------------------------------------------------------------

function renderFirmware() {
  const m = mode();
  $("fw-empty").hidden = state.devices.length > 0 || m === "loading";
  $("fw-list").replaceChildren(
    ...state.devices.map((device) => {
      const view = deviceView(m, device);
      const row = el("li", "row");
      const words = el("div", "row-words");
      words.append(
        serverText("p", "row-name", device.label),
        el("p", "row-note", t(view.status)),
      );
      const value = el("p", "row-value", view.firmwareKnown ? device.firmware : t("device.firmware.unknown"));
      row.append(words, value);
      return row;
    }),
  );
}

// --- firmware releases: GitHub (read only) and the verified copies here -------------------------

function drawRelease(entry, where) {
  const view = releaseView(entry, where);
  const frag = $("tpl-release").content.cloneNode(true);
  localize(frag); // first: the slots below then get their own words
  const slot = (name) => frag.querySelector(`[data-slot="${name}"]`);
  put(slot("name"), { text: view.name });
  slot("tag").textContent = t(view.tag);
  slot("state").textContent = t(view.state);
  slot("explain").textContent = t(view.explain);
  slot("version").textContent = view.version || "–";
  slot("size").textContent = view.size == null ? "–" : t("rel.bytes", { n: number(view.size) });
  slot("sha").textContent = view.sha || "–";
  slot("from").textContent = view.from.length ? view.from.join(", ") : "–";
  frag.querySelector(".rel").toggleAttribute("data-ok", view.ok);
  const button = frag.querySelector('[data-act="download"]');
  button.hidden = !view.downloadable;
  slot("download").textContent = t(state.downloading === view.name ? "rel.downloading" : "rel.download", { tag: view.name });
  button.disabled = Boolean(state.downloading) || stale();
  button.addEventListener("click", () => downloadRelease(view.name));
  return frag;
}

function renderReleases() {
  const button = releasesButton(state.conn, state.status ? state.status.releases : undefined);
  $("rel-look").disabled = !button.enabled || state.relBusy;
  const summary = releasesSummary(state.releases);
  $("rel-note").textContent = state.relBusy ? t("rel.note.busy") : state.releases ? t(summary.key, summary.params) : t(button.note);
  $("rel-list").replaceChildren(...((state.releases && state.releases.releases) || []).map((r) => drawRelease(r, "github")));
  const local = state.local || [];
  $("rel-local-note").textContent = t(local.length ? "rel.local.some" : "rel.local.none");
  $("rel-local").replaceChildren(...local.map((r) => drawRelease(r, "local")));
}

async function lookReleases() {
  if (state.relBusy) return;
  state.relBusy = true;
  renderReleases();
  try {
    state.releases = await api(`/api/releases${state.releases ? "?refresh=1" : ""}`);
    const summary = releasesSummary(state.releases);
    announce(t(summary.key, summary.params));
  } catch (err) {
    if (!(err instanceof HubError)) throw err;
    announce(t("rel.failed"));
  }
  state.relBusy = false;
  render();
}

async function downloadRelease(tag) {
  if (state.downloading) return;
  state.downloading = tag;
  renderReleases();
  try {
    await api("/api/releases/download", { tag });
    state.local = (await api("/api/firmware")).releases;
    state.releases = await api("/api/releases");
    announce(t("rel.downloaded", { tag }));
  } catch (err) {
    if (!(err instanceof HubError)) throw err;
    announce(`${t("rel.download.failed", { tag })} ${t(refusalKey(err.code))}`);
  }
  state.downloading = "";
  render();
}

// --- the update assistant: prechecks with a kept backup, plan, phrase, simulated job ------------------

function renderUpdate() {
  const off = plannerOff(state.conn, mode()) || (state.status && state.status.update === "off");
  const running = Boolean(state.updJob && jobView(state.updJob).running);
  deviceOptions($("upd-device"));
  const release = $("upd-release");
  const pickedTag = release.value;
  const usable = usableReleases(state.local);
  release.replaceChildren(
    ...(usable.length
      ? usable.map((r) => {
          const option = el("option", "", t("upd.release.option", { tag: r.tag, version: r.version || "?" }));
          option.value = r.tag;
          return option;
        })
      : [el("option", "", t("upd.release.none"))]),
  );
  if (usable.some((r) => r.tag === pickedTag)) release.value = pickedTag;
  $("upd-release-hint").textContent = t(usable.length ? "upd.release.hint" : "upd.release.hint.none");

  const backup = $("upd-backup");
  const pickedBackup = backup.value;
  const kept = backupChoices(state.records);
  backup.replaceChildren(
    ...(kept.length
      ? kept.map((r) => {
          const when = new Date(r.takenAt * 1000).toLocaleString(state.lang);
          const option = el("option", "", t("upd.backup.option", { when, sha: r.short }));
          option.value = r.file;
          return option;
        })
      : [el("option", "", t("upd.backup.none"))]),
  );
  if (kept.some((r) => r.file === pickedBackup)) backup.value = pickedBackup;
  $("upd-backup-hint").textContent = t(kept.length ? "upd.backup.hint" : "upd.backup.hint.none");
  $("upd-take").hidden = kept.length > 0;

  const locked = Boolean(off) || state.updBusy || running;
  $("upd-device").disabled = locked || state.devices.length === 0;
  release.disabled = locked || usable.length === 0;
  backup.disabled = locked || kept.length === 0;
  $("upd-outcome").disabled = locked;
  // Checks run even without a release or a backup: the page then shows which ones are missing.
  $("upd-check").disabled = locked || state.devices.length === 0;

  const error = $("upd-error");
  error.hidden = !state.updError;
  error.textContent = state.updError ? t(state.updError) : "";

  const view = updateView(state.update);
  $("upd-rb-note").hidden = !state.updRollback;
  $("upd-start-label").textContent = t(state.updRollback ? "rb.start" : "upd.start");
  $("upd-verdict").hidden = !view;
  if (view) $("upd-verdict").textContent = t(view.verdict, view.params);
  $("upd-checks").replaceChildren(
    ...(view ? view.checks : []).map((check) => {
      const row = el("li");
      if (!check.ok) row.setAttribute("data-fail", "");
      const words = el("div");
      words.append(
        el("p", "", `${t(check.ok ? "upd.ok" : "upd.no")} ${t(checkKey(view, check.id))}`),
        serverText("p", "check-found", check.found),
      );
      row.append(icon(check.ok ? "i-check" : "i-cross"), words);
      return row;
    }),
  );
  const plan = view && view.ready && !state.updJob ? view.plan : null;
  $("upd-confirm").hidden = !plan;
  if (plan) {
    $("upd-plan-id").textContent = plan.id.slice(0, 12);
    $("upd-phrase").textContent = plan.phrase;
    $("upd-steps").replaceChildren(...plan.steps.map((step) => el("li", "", step)));
    $("upd-start").disabled = state.updBusy || !phraseMatches($("upd-typed").value, plan.phrase);
    tickUpdate();
  }
  renderJobInto("upd", state.updJob);
  const job = jobView(state.updJob);
  $("upd-rollback").hidden = !(job && job.canRollBack);
}

// A rollback writes no new image: its backup check has its own words.
function checkKey(view, id) {
  return view.rollback && id === "backup_passes" ? "rb.check.backup_passes" : `upd.check.${id}`;
}

function tickUpdate() {
  const view = updateView(state.update);
  if (!view || !view.ready || state.updJob) return;
  const left = secondsLeft(state.updDeadline, performance.now());
  $("upd-expiry").textContent = left > 0 ? t("plan.expires", { time: formatCountdown(left) }) : t("plan.expired");
  if (left === 0) $("upd-start").disabled = true;
}

async function runUpdateCheck(rollback = false) {
  if (state.updBusy) return;
  state.updBusy = true;
  state.updRollback = rollback;
  state.updError = "";
  state.updJob = null;
  state.update = null; // an earlier plan must not show while the new checks run
  state.localStale = true;
  $("upd-typed").value = "";
  renderUpdate();
  const device = $("upd-device").value;
  const backup = $("upd-backup").value;
  const outcome = $("upd-outcome").value;
  const [path, body] = rollback
    ? ["/api/rollback/prepare", rollbackRequest(device, backup, outcome)]
    : ["/api/update/prepare", updateRequest(device, $("upd-release").value, backup, outcome)];
  try {
    state.update = await api(path, body);
    const view = updateView(state.update);
    if (view.ready) state.updDeadline = performance.now() + planLifetime(state.rules, state.update.expires_at, Date.now()) * 1000;
    announce(t(view.verdict, view.params));
  } catch (err) {
    if (!(err instanceof HubError)) throw err;
    state.update = null;
    state.updError = refusalKey(err.code);
    announce(t(state.updError));
  }
  state.updBusy = false;
  await refresh();
  if (updateView(state.update)?.ready) $("upd-typed").focus();
}

async function startUpdate() {
  const view = updateView(state.update);
  if (state.updBusy || !view || !view.ready) return;
  state.updBusy = true;
  state.updError = "";
  renderUpdate();
  try {
    const start = view.rollback ? "/api/rollback/start" : "/api/update/start";
    const answer = await api(start, { plan_id: view.plan.id, phrase: $("upd-typed").value });
    state.updJob = answer.job;
    announce(t(view.rollback ? "rb.started" : "upd.started"));
    state.updBusy = false;
    renderUpdate();
    $("upd-job").focus();
    followJob(answer.job.id, "upd");
  } catch (err) {
    if (!(err instanceof HubError)) throw err;
    state.updError = refusalKey(err.code);
    if (err.code === "plan_expired" || err.code === "unknown_plan") state.update = null;
    state.updBusy = false;
    announce(t(state.updError));
    renderUpdate();
  }
}

function cancelUpdate() {
  state.update = null;
  state.updError = "";
  $("upd-typed").value = "";
  announce(t("take.cancelled"));
  renderUpdate();
  $("upd-check").focus();
}

function againUpdate() {
  state.update = null;
  state.updJob = null;
  state.updRollback = false;
  state.updError = "";
  renderUpdate();
  $("upd-check").focus();
}

// --- « My device »: the real reader, on the owner's click (Loop 024) ------------------------------

function renderMyDevice() {
  const view = myDeviceView(state.my, state.conn, Date.now() / 1000);
  const off = $("my-off");
  off.hidden = view.on;
  off.textContent = view.on ? "" : t(view.offKey || "my.off.off");
  $("my-on").hidden = !view.on;
  if (!view.on) return;

  const busy = state.myBusy || view.running || Boolean(state.myJob && myJobView(state.myJob)?.running);
  const box = $("my-ports");
  const signature = `${state.lang}|${view.ports.map((p) => `${p.port}:${p.ident}:${p.ids}`).join(",")}`;
  if (drawn.myPorts !== signature) {
    drawn.myPorts = signature; // drawn again only when the list changes, so the keyboard keeps its place
    box.replaceChildren(
      ...view.ports.map((p) => {
        const label = el("label", "choice");
        const input = el("input");
        input.type = "radio";
        input.name = "my-port";
        input.value = p.port;
        const words = el("span");
        words.append(el("strong", "", t("my.port.option", { port: p.port, ident: t(p.ident) })), el("small", "", p.ids ? t("my.port.ids", { ids: p.ids }) : t(p.explain)));
        label.append(input, words);
        return label;
      }),
    );
  }
  for (const input of box.querySelectorAll("input")) {
    input.checked = input.value === view.chosen; // never checked unless the owner chose it
    input.disabled = busy;
  }
  $("my-ports-empty").hidden = view.ports.length > 0;
  $("my-forget").hidden = !view.chosen || busy;
  $("my-look").disabled = busy;
  $("my-hint").textContent = view.hintKey ? t(view.hintKey, { minutes: view.identifiedMinutes ?? 0 }) : "";
  $("my-identify").disabled = busy || !view.canIdentify;
  $("my-backup").disabled = busy || !view.canBackup;

  // Writes (Loop 025): the lock, the firmware and backup to write, then the same checks, plan and phrase.
  $("my-lock-state").textContent = t(view.writesOpen ? "my.lock.opened" : "my.lock.closed");
  $("my-lock-state").toggleAttribute("data-open", view.writesOpen);
  $("my-lock-form").hidden = view.writesOpen;
  $("my-lock-close").hidden = !view.writesOpen;
  fillOptions(
    $("my-release"),
    view.releases.map((r) => ({ value: r.tag, text: r.version ? `${r.tag} · ${r.version}` : r.tag })),
    t("my.release.none"),
  );
  fillOptions(
    $("my-restore-from"),
    view.records
      .filter((r) => r.ok && r.real)
      .map((r) => ({
        value: r.file,
        text: t("my.restore.option", {
          file: r.file,
          when: new Date(r.takenAt * 1000).toLocaleString(state.lang),
          mine: r.thisReader ? t("my.restore.mine") : r.readerKnown ? "" : t("my.restore.unknown"),
        }),
      })),
    t("my.restore.none"),
  );
  $("my-install").disabled = busy || !view.canWrite || !$("my-release").value;
  $("my-restore").disabled = busy || !view.canWrite || !$("my-restore-from").value;
  $("my-write-hint").textContent = t(
    !view.writesOpen ? "my.write.hint.locked" : !view.canWrite ? "my.write.hint.identify" : "my.write.hint.ready",
  );

  const error = $("my-error");
  error.hidden = !state.myError;
  error.textContent = state.myError ? t(state.myError) : "";

  const check = state.myJob ? null : myCheckView(state.myCheck);
  $("my-verdict").hidden = !check;
  if (check) $("my-verdict").textContent = t(check.verdict, check.params);
  $("my-checks").replaceChildren(
    ...(check ? check.checks : []).map((c) => {
      const row = el("li");
      if (!c.ok) row.setAttribute("data-fail", "");
      const words = el("div");
      words.append(el("p", "", `${t(c.ok ? "upd.ok" : "upd.no")} ${t(`my.check.${c.id}`)}`), serverText("p", "check-found", c.found));
      row.append(icon(c.ok ? "i-check" : "i-cross"), words);
      return row;
    }),
  );
  const plan = check && check.ready ? check.plan : null;
  $("my-confirm").hidden = !plan;
  if (plan) {
    $("my-warn").textContent = t(`my.warn.${check.kind}`, { port: check.port });
    $("my-plan-id").textContent = plan.id.slice(0, 12);
    $("my-phrase").textContent = plan.phrase;
    $("my-steps").replaceChildren(...plan.steps.map((step) => el("li", "", step)));
    $("my-start-label").textContent = t(`my.start.${check.kind}`, { port: check.port });
    $("my-start").disabled = state.myBusy || !phraseMatches($("my-typed").value, plan.phrase);
    tickMy();
  }

  const job = myJobView(state.myJob);
  $("my-job").hidden = !job;
  if (job) {
    $("my-job-title").textContent = t(`my.job.${job.kind}`, { port: job.port });
    $("my-stages").replaceChildren(
      ...job.stages.map((stage) => {
        const row = el("li");
        row.dataset.state = stage.state;
        if (stage.state === "failed") row.setAttribute("data-fail", "");
        const words = el("div");
        words.append(el("p", "", t(`my.stage.${stage.id}`)), el("p", "check-found", t(`take.state.${stage.state}`)));
        row.append(icon(STAGE_ICONS[stage.state]), words);
        return row;
      }),
    );
    $("my-result").hidden = job.running;
    $("my-again").hidden = job.running;
    if (!job.running) {
      $("my-result").toggleAttribute("data-fail", !job.ok);
      $("my-result-title").textContent = t(job.resultKey);
      $("my-result-message").textContent = job.message;
      $("my-result-record").textContent = job.record ? t("my.record.where", { file: job.record.file }) : "";
    }
  }

  $("my-records-empty").hidden = view.records.length > 0;
  $("my-records").replaceChildren(
    ...view.records.map((r) => {
      const row = el("li");
      if (!r.ok) row.setAttribute("data-fail", "");
      const words = el("div");
      const when = new Date(r.takenAt * 1000).toLocaleString(state.lang);
      words.append(
        el("p", "", t("my.record", { when, size: number(r.bytes), sha: r.short })),
        el("p", "check-found", r.ok ? t("my.record.ok") : t("my.record.failed", { checks: r.failed.join(", ") })),
        serverText("p", "check-found", r.file),
      );
      row.append(icon(r.ok ? "i-check" : "i-cross"), words);
      return row;
    }),
  );
  $("my-chain").textContent = view.journal.length ? t(view.chainOk ? "my.chain.ok" : "my.chain.bad") : t("my.journal.empty");
  $("my-journal").replaceChildren(
    ...view.journal.map((e) => {
      const when = new Date(Number(e.at) * 1000).toLocaleTimeString(state.lang);
      return serverText("li", "check-found", t("my.journal.entry", { when, event: String(e.event), code: `${e.code} ${e.detail || ""}`.trim() }));
    }),
  );
}

/** Options of a select, kept when unchanged so the choice and the keyboard stay where they are. */
function fillOptions(select, items, emptyText) {
  const signature = JSON.stringify([items, emptyText]);
  if (select.dataset.drawn === signature) return;
  select.dataset.drawn = signature;
  const chosen = select.value;
  if (items.length === 0) {
    const option = el("option", "", emptyText);
    option.value = "";
    select.replaceChildren(option);
    select.disabled = true;
    return;
  }
  select.disabled = false;
  select.replaceChildren(
    ...items.map((item) => {
      const option = el("option", "", item.text);
      option.value = item.value;
      return option;
    }),
  );
  if (items.some((item) => item.value === chosen)) select.value = chosen;
}

function tickMy() {
  const view = myCheckView(state.myCheck);
  if (!view || !view.ready || state.myJob) return;
  const left = secondsLeft(state.myDeadline, performance.now());
  $("my-expiry").textContent = left > 0 ? t("plan.expires", { time: formatCountdown(left) }) : t("plan.expired");
  if (left === 0) $("my-start").disabled = true;
}

async function myCall(path, body) {
  try {
    return await api(path, body);
  } catch (err) {
    if (!(err instanceof HubError)) throw err;
    state.myError = refusalKey(err.code);
    announce(t(state.myError));
    return null;
  }
}

async function chooseMyPort(port) {
  if (state.myBusy) return;
  state.myBusy = true;
  state.myError = "";
  state.myCheck = null;
  const answer = await myCall("/api/mydevice/choose", { port });
  if (answer) {
    state.my = answer;
    announce(t("my.chosen", { port: answer.chosen }));
  }
  state.myBusy = false;
  await refresh();
}

async function forgetMyPort() {
  if (state.myBusy) return;
  state.myError = "";
  state.myCheck = null;
  const answer = await myCall("/api/mydevice/forget", {});
  if (answer) {
    state.my = answer;
    announce(t("my.forgotten"));
  }
  await refresh();
}

async function openWrites() {
  if (state.myBusy) return;
  state.myError = "";
  const answer = await myCall("/api/mydevice/writes/open", { sentence: $("my-lock-typed").value });
  $("my-lock-typed").value = "";
  if (answer) announce(t("my.lock.done"));
  await refresh();
}

async function closeWrites() {
  state.myError = "";
  state.myCheck = null;
  const answer = await myCall("/api/mydevice/writes/close", {});
  if (answer) announce(t("my.lock.locked"));
  await refresh();
}

async function runMyCheck(kind) {
  if (state.myBusy) return;
  state.myBusy = true;
  state.myError = "";
  state.myCheck = null;
  state.myJob = null;
  $("my-typed").value = "";
  renderMyDevice();
  const request = { kind };
  if (kind === "flash_app") request.tag = $("my-release").value;
  if (kind === "restore") request.backup = $("my-restore-from").value;
  const answer = await myCall("/api/mydevice/prepare", request);
  state.myCheck = answer;
  const view = myCheckView(answer);
  if (view) {
    if (view.ready) state.myDeadline = performance.now() + planLifetime(state.rules, answer.expires_at, Date.now()) * 1000;
    state.myBusy = false;
    renderMyDevice(); // the checks are on screen before a screen reader hears the verdict
    announce(t(view.verdict, view.params));
  }
  state.myBusy = false;
  await refresh();
  if (view && view.ready) $("my-typed").focus();
}

async function startMy() {
  const view = myCheckView(state.myCheck);
  if (state.myBusy || !view || !view.ready) return;
  state.myBusy = true;
  state.myError = "";
  renderMyDevice();
  const answer = await myCall("/api/mydevice/start", { plan_id: view.plan.id, phrase: $("my-typed").value });
  state.myBusy = false;
  if (!answer) {
    if (state.myError === "refusal.plan_expired" || state.myError === "refusal.unknown_plan") state.myCheck = null;
    renderMyDevice();
    return;
  }
  state.myJob = answer.job;
  $("my-typed").value = "";
  announce(t("my.started"));
  render();
  $("my-job").focus();
  followMyJob(answer.job.id);
}

async function followMyJob(jobId) {
  const answer = await myCall(`/api/mydevice/jobs/${encodeURIComponent(jobId)}`);
  if (!answer) {
    renderMyDevice();
    return;
  }
  state.myJob = answer.job;
  const view = myJobView(answer.job);
  render();
  if (view && view.running) {
    window.setTimeout(() => followMyJob(jobId), 500);
    return;
  }
  if (view) announce(t(view.resultKey));
  await refresh();
}

// --- « MCP / My device »: the reader over Wi-Fi, read-only (Loop 025) -----------------------------

function renderMcp() {
  const view = mcpView(state.mcp, state.conn);
  $("mcp-off").hidden = view.on;
  $("mcp-off").textContent = view.on ? "" : t("mcp.off");
  $("mcp-on").hidden = !view.on;
  const tag = $("mcp-tag");
  tag.textContent = view.on ? t(view.tagKey) : "";
  tag.classList.toggle("solid", view.real);
  tag.toggleAttribute("data-real", view.real);
  if (!view.on) return;
  const busy = state.mcpBusy;
  for (const input of document.querySelectorAll('input[name="mcp-mode"]')) {
    if (!busy) input.checked = input.value === view.mode; // during a request, the owner's click stays
    input.disabled = busy;
  }
  $("mcp-config").hidden = !view.real;
  $("mcp-target").textContent = view.target
    ? t("mcp.target", { address: view.target.address, port: view.target.port, pin: view.target.pin })
    : t("mcp.target.none");
  $("mcp-sim").hidden = view.real;
  $("mcp-sim-code").textContent = view.simCode;
  $("mcp-sim-decide").hidden = !view.simWaiting;
  $("mcp-pair").hidden = view.paired;
  $("mcp-pair-go").disabled = busy || !view.canPair;
  $("mcp-pair-state").textContent = view.pending ? t("mcp.pair.pending", { seconds: view.secondsLeft }) : state.mcpNote;
  $("mcp-paired").textContent = view.token
    ? t("mcp.paired", { id: view.token.id, scopes: view.token.scopes.join(", "), protection: t(view.protectionKey) }) +
      (view.readOnlyToken ? "" : ` ${t("mcp.paired.wide")}`)
    : t("mcp.paired.no");
  for (const id of ["mcp-test", "mcp-tools"]) $(id).disabled = busy || (view.real && !view.target);
  $("mcp-forget").disabled = busy || !view.paired;

  const st = view.status;
  const rows = [];
  if (!st.checked) rows.push(serverText("li", "check-found", t("mcp.status.none")));
  else {
    rows.push(mcpRow(st.reachable, st.reachable ? t("mcp.status.reachable", { time: new Date(st.checkedAt * 1000).toLocaleTimeString(state.lang) }) : t("mcp.status.unreachable", { message: st.error ? t(refusalKey(st.error)) : st.message })));
    rows.push(mcpRow(st.authKey === "mcp.auth.accepted", t(st.authKey)));
    if (st.server) rows.push(mcpRow(true, t("mcp.status.server", { server: st.server })));
    if (st.instructions) rows.push(mcpRow(true, t("mcp.status.instructions", { text: st.instructions })));
  }
  $("mcp-status").replaceChildren(...rows);
  $("mcp-tool-list").replaceChildren(
    ...(view.tools.length
      ? view.tools.map((tool) => mcpRow(tool.callable, `${t("mcp.tool.row", { name: tool.name, title: tool.title })} · ${t(tool.callable ? "mcp.tool.read" : "mcp.tool.not_called")}`))
      : [serverText("li", "check-found", t("mcp.tools.none"))]),
  );

  $("mcp-query").hidden = !view.paired;
  fillOptions(
    $("mcp-tool"),
    (view.callable.length ? view.callable : MCP_DEFAULT_TOOLS).map((tool) => ({ value: tool.name, text: tool.title ? `${tool.name} · ${tool.title}` : tool.name })),
    t("mcp.tools.none"),
  );
  drawMcpArguments(view);
  $("mcp-query-go").disabled = busy || !view.paired;

  const error = $("mcp-error");
  error.hidden = !state.mcpError;
  error.textContent = state.mcpError ? t(state.mcpError) : "";
  const answer = mcpAnswerView(state.mcpAnswer);
  $("mcp-answer").hidden = !answer;
  if (answer) {
    const answerTag = $("mcp-answer-tag");
    answerTag.textContent = `${t(answer.tagKey)} · ${answer.tool}`;
    answerTag.classList.toggle("solid", answer.real);
    answerTag.toggleAttribute("data-real", answer.real);
    $("mcp-answer-text").textContent =
      (answer.error ? `${t("mcp.answer.error")}\n` : "") + answer.text + (answer.cut ? `\n${t("mcp.answer.cut")}` : "");
  }
  $("mcp-journal").replaceChildren(
    ...(view.journal.length
      ? view.journal.map((e) => {
          const when = new Date(Number(e.at) * 1000).toLocaleTimeString(state.lang);
          return serverText("li", "check-found", t("mcp.journal.entry", { when, event: String(e.event), detail: String(e.detail || "") }));
        })
      : [serverText("li", "check-found", t("mcp.journal.empty"))]),
  );
}

// Before « List the tools », the four read tools the Hub knows (their arguments come with the list).
const MCP_DEFAULT_TOOLS = [
  { name: "pb_list_places", title: "", arguments: [] },
  { name: "pb_list_notes", title: "", arguments: [{ name: "folder", type: "string" }, { name: "limit", type: "integer" }] },
  { name: "pb_memory_search", title: "", arguments: [{ name: "query", type: "string" }, { name: "limit", type: "integer" }] },
  { name: "pb_read_note", title: "", arguments: [{ name: "path", type: "string" }] },
];

function mcpRow(ok, text) {
  const row = el("li");
  if (!ok) row.setAttribute("data-fail", "");
  row.append(icon(ok ? "i-check" : "i-cross"), serverText("p", "", text));
  return row;
}

function drawMcpArguments(view) {
  const name = $("mcp-tool").value;
  const tool = [...view.callable, ...MCP_DEFAULT_TOOLS].find((item) => item.name === name);
  const args = tool ? tool.arguments : [];
  const box = $("mcp-args");
  const signature = JSON.stringify([name, args]);
  if (box.dataset.drawn === signature) return;
  box.dataset.drawn = signature;
  if (args.length === 0) {
    box.replaceChildren(el("p", "hint", t("mcp.args.none")));
    return;
  }
  box.replaceChildren(
    ...args.map((arg) => {
      const field = el("div", "field");
      const label = el("label", "", arg.name);
      label.htmlFor = `mcp-arg-${arg.name}`;
      const input = el("input");
      input.id = `mcp-arg-${arg.name}`;
      input.dataset.arg = arg.name;
      input.dataset.type = arg.type;
      input.autocomplete = "off";
      input.spellcheck = false;
      if (arg.type === "integer") input.inputMode = "numeric";
      field.append(label, input);
      return field;
    }),
  );
}

async function mcpDo(action, body) {
  if (state.mcpBusy) return null;
  state.mcpBusy = true;
  state.mcpError = "";
  renderMcp();
  let answer = null;
  try {
    answer = await api(`/api/mcp/${action}`, body || {});
  } catch (err) {
    if (!(err instanceof HubError)) throw err;
    state.mcpError = refusalKey(err.code);
    announce(t(state.mcpError));
  }
  state.mcpBusy = false;
  if (answer && answer.view) state.mcp = answer.view;
  else if (answer && answer.mode) state.mcp = answer;
  renderMcp();
  return answer;
}

async function mcpPair() {
  state.mcpNote = "";
  const answer = await mcpDo("pair", { code: $("mcp-code").value.trim() });
  if (!answer) return;
  announce(t("mcp.pair.pending", { seconds: mcpView(state.mcp, state.conn).secondsLeft }));
  mcpPoll(0);
}

async function mcpPoll(round) {
  const answer = await mcpDo("poll");
  if (!answer) return;
  if (answer.paired) {
    $("mcp-code").value = "";
    state.mcpNote = t("mcp.pair.done");
    announce(state.mcpNote);
    renderMcp();
    return;
  }
  // Every 3 s, one request at a time; the Hub itself gives up after the reader's 120 s window.
  const every = Number(answer.poll_every_s) || 3;
  const rounds = Math.ceil((Number(answer.pairing_window_s) || 125) / every) + 1;
  if (answer.pairing && round < rounds) window.setTimeout(() => mcpPoll(round + 1), every * 1000);
}

async function mcpConfigure() {
  const text = $("mcp-pair-text").value.trim();
  const port = Number.parseInt($("mcp-port").value, 10);
  const body = text
    ? { pair_text: text }
    : { address: $("mcp-address").value.trim(), port: Number.isFinite(port) ? port : 0, pin: $("mcp-pin").value.trim() };
  const answer = await mcpDo("configure", body);
  if (!answer) return;
  $("mcp-pair-text").value = "";
  if (answer.code) $("mcp-code").value = answer.code;
  state.mcpNote = t("mcp.configured");
  announce(state.mcpNote);
  renderMcp();
}

async function mcpCall() {
  const name = $("mcp-tool").value;
  const args = {};
  for (const input of $("mcp-args").querySelectorAll("input[data-arg]")) {
    const value = input.value.trim();
    if (!value) continue;
    args[input.dataset.arg] = input.dataset.type === "integer" ? Number.parseInt(value, 10) : value;
  }
  const answer = await mcpDo("call", { name, arguments: args });
  if (!answer) return;
  state.mcpAnswer = answer.answer;
  renderMcp();
  $("mcp-answer").focus();
}

// --- taking a backup: prechecks, plan, phrase, job --------------------------------------------------

function deviceOptions(select) {
  const chosen = select.value;
  select.replaceChildren(
    ...(state.devices.length
      ? state.devices.map((d) => {
          const option = el("option", "", t("plan.device.option", { label: d.label, status: t(modeKey("device.mode", d.mode)) }));
          option.value = d.id;
          return option;
        })
      : [el("option", "", t("plan.device.none"))]),
  );
  if (state.devices.some((d) => d.id === chosen)) select.value = chosen;
}

const STAGE_ICONS = { waiting: "i-clock", running: "i-clock", done: "i-check", failed: "i-cross" };

function renderTake() {
  const off = plannerOff(state.conn, mode()) || (state.status && state.status.backup === "off");
  const running = Boolean(state.job && jobView(state.job).running);
  deviceOptions($("take-device"));
  const locked = Boolean(off) || state.takeBusy || running;
  $("take-device").disabled = locked || state.devices.length === 0;
  $("take-outcome").disabled = locked;
  $("take-check").disabled = locked || state.devices.length === 0;

  const error = $("take-error");
  error.hidden = !state.takeError;
  error.textContent = state.takeError ? t(state.takeError) : "";

  const view = backupCheckView(state.take);
  $("take-verdict").hidden = !view;
  if (view) $("take-verdict").textContent = t(view.verdict, view.params);
  $("take-checks").replaceChildren(
    ...(view ? view.checks : []).map((check) => {
      const row = el("li");
      if (!check.ok) row.setAttribute("data-fail", "");
      const words = el("div");
      words.append(el("p", "", `${t(check.ok ? "upd.ok" : "upd.no")} ${t(`take.check.${check.id}`)}`), serverText("p", "check-found", check.found));
      row.append(icon(check.ok ? "i-check" : "i-cross"), words);
      return row;
    }),
  );
  const confirm = $("take-confirm");
  const plan = view && view.ready && !state.job ? view.plan : null;
  confirm.hidden = !plan;
  if (plan) {
    $("take-plan-id").textContent = plan.id.slice(0, 12);
    $("take-phrase").textContent = plan.phrase;
    $("take-steps").replaceChildren(...plan.steps.map((step) => el("li", "", step)));
    $("take-start").disabled = state.takeBusy || !phraseMatches($("take-typed").value, plan.phrase);
    tickTake();
  }
  renderJob();
}

function tickTake() {
  const view = backupCheckView(state.take);
  if (!view || !view.ready || state.job) return;
  const left = secondsLeft(state.takeDeadline, performance.now());
  $("take-expiry").textContent = left > 0 ? t("plan.expires", { time: formatCountdown(left) }) : t("plan.expired");
  if (left === 0) $("take-start").disabled = true;
}

function renderJob() {
  renderJobInto("take", state.job);
}

/** Draws a job (backup or install) into the boxes whose ids start with `prefix`. */
function renderJobInto(prefix, job) {
  const box = $(`${prefix}-job`);
  const view = jobView(job);
  box.hidden = !view;
  if (!view) return;
  $(`${prefix}-stages`).replaceChildren(
    ...view.stages.map((stage) => {
      const row = el("li");
      row.dataset.state = stage.state;
      if (stage.state === "failed") row.setAttribute("data-fail", "");
      const words = el("div");
      words.append(el("p", "", t(`${view.stagePrefix}.${stage.id}`)), el("p", "check-found", t(`take.state.${stage.state}`)));
      row.append(icon(STAGE_ICONS[stage.state]), words);
      return row;
    }),
  );
  const result = $(`${prefix}-result`);
  result.hidden = view.running;
  if (!view.running) {
    result.toggleAttribute("data-fail", !view.ok);
    $(`${prefix}-result-title`).textContent = t(view.resultKey);
    $(`${prefix}-result-message`).textContent = view.message;
  }
  $(`${prefix}-again`).hidden = view.running;
}

function renderRecords() {
  const records = state.records.map(recordView).filter(Boolean);
  $("bk-empty").hidden = records.length > 0;
  $("bk-records").replaceChildren(
    ...records.map((r) => {
      const row = el("li");
      if (!r.ok) row.setAttribute("data-fail", "");
      const words = el("div");
      const when = new Date(r.takenAt * 1000).toLocaleString(state.lang);
      words.append(
        el("p", "", t("bk.record.title", { when })),
        el("p", "check-found", t("bk.record.meta", { size: number(r.bytes), sha: r.short })),
        el("p", "check-found", r.ok ? t("bk.record.ok") : t("bk.record.failed", { checks: r.failed.join(", ") })),
        serverText("p", "check-found", r.file),
      );
      row.append(icon(r.ok ? "i-check" : "i-cross"), words);
      return row;
    }),
  );
}

async function runTakeCheck() {
  if (state.takeBusy) return;
  state.takeBusy = true;
  state.takeError = "";
  state.job = null;
  $("take-typed").value = "";
  renderTake();
  try {
    state.take = await api("/api/backup/prepare", { device_id: $("take-device").value, outcome: $("take-outcome").value });
    const view = backupCheckView(state.take);
    if (view.ready) state.takeDeadline = performance.now() + planLifetime(state.rules, state.take.expires_at, Date.now()) * 1000;
    renderTake(); // the checks are on screen before a screen reader hears the verdict
    announce(t(view.verdict, view.params));
  } catch (err) {
    if (!(err instanceof HubError)) throw err;
    state.take = null;
    state.takeError = refusalKey(err.code);
    announce(t(state.takeError));
  }
  state.takeBusy = false;
  await refresh();
  if (backupCheckView(state.take)?.ready) $("take-typed").focus();
}

async function startTake() {
  const view = backupCheckView(state.take);
  if (state.takeBusy || !view || !view.ready) return;
  state.takeBusy = true;
  state.takeError = "";
  renderTake();
  try {
    const answer = await api("/api/backup/start", { plan_id: view.plan.id, phrase: $("take-typed").value });
    state.job = answer.job;
    announce(t("take.started"));
    state.takeBusy = false;
    renderTake();
    $("take-job").focus();
    followJob(answer.job.id);
  } catch (err) {
    if (!(err instanceof HubError)) throw err;
    state.takeError = refusalKey(err.code);
    if (err.code === "plan_expired" || err.code === "unknown_plan") state.take = null;
    state.takeBusy = false;
    announce(t(state.takeError));
    renderTake();
  }
}

async function followJob(jobId, prefix = "take") {
  const install = prefix === "upd";
  let job;
  try {
    job = (await api(`/api/jobs/${encodeURIComponent(jobId)}`)).job;
  } catch (err) {
    if (!(err instanceof HubError)) throw err;
    if (install) state.updError = refusalKey(err.code);
    else state.takeError = refusalKey(err.code);
    if (install) renderUpdate();
    else renderTake();
    return;
  }
  if (install) state.updJob = job;
  else state.job = job;
  const view = jobView(job);
  if (install) renderUpdate();
  else renderTake();
  if (view.running) {
    window.setTimeout(() => followJob(jobId, prefix), 400);
    return;
  }
  announce(t(view.resultKey));
  await refresh();
}

function cancelTake() {
  state.take = null;
  state.takeError = "";
  $("take-typed").value = "";
  announce(t("take.cancelled"));
  renderTake();
  $("take-check").focus();
}

function againTake() {
  state.take = null;
  state.job = null;
  state.takeError = "";
  renderTake();
  $("take-check").focus();
}

function renderRules() {
  const rules = state.rules;
  for (const list of document.querySelectorAll("ul[data-rules]")) {
    if (!rules) {
      list.replaceChildren(el("li", "", t("rules.pending")));
      continue;
    }
    const kinds = el("span", "codes");
    rules.kinds.forEach((kind, index) => {
      if (index) kinds.append(", ");
      kinds.append(el("code", "", kind));
    });
    list.replaceChildren(
      rich(el("li"), "rules.kinds", { kinds }),
      rich(el("li"), "rules.backup", { hours: el("strong", "", number(rules.backup_max_age_s / 3600)) }),
      rich(el("li"), "rules.ttl", { minutes: el("strong", "", number(rules.plan_ttl_s / 60)) }),
      rich(el("li"), "rules.app", {
        max: el("strong", "", number(rules.app_slot_size)),
        offset: el("code", "", formatAddress(rules.app_offset)),
      }),
      rich(el("li"), "rules.restore", { size: el("strong", "", number(rules.flash_size)) }),
      el("li", "", t("rules.dry")),
    );
  }
}

function renderSettings() {
  for (const input of document.querySelectorAll('#set-lang input, #set-theme input')) {
    input.checked = input.value === state.route[input.name];
  }
  const badge = $("set-hub-tag");
  badge.textContent = stale() ? t("fact.tag.stale") : state.status ? t("fact.tag.ok") : t("fact.tag.wait");
  badge.classList.toggle("solid", stale());

  const facts = $("hub-facts");
  const status = state.status;
  if (!status) {
    facts.replaceChildren();
    return;
  }
  const scenario = state.scenarios.find((s) => s.name === status.scenario);
  const rows = [
    ["fact.version", status.version],
    ["fact.listening", status.listening],
    ["fact.source", status.device_source === "simulated" ? t("value.simulated") : String(status.device_source)],
    ["fact.hardware", status.hardware_actions === "disabled" ? t("value.disabled") : String(status.hardware_actions)],
    ["fact.scenario", scenario ? scenarioName(scenario) : status.scenario],
    ["fact.devices", number(state.devices.length)],
    ["fact.usb", t(`value.usb.${["read-only", "unsupported", "off"].includes(status.usb_listing) ? status.usb_listing : "unsupported"}`)],
  ];
  if (state.rules) {
    rows.push(
      ["fact.ttl", t("fact.minutes", { n: number(state.rules.plan_ttl_s / 60) })],
      ["fact.backup_age", t("fact.hours", { n: number(state.rules.backup_max_age_s / 3600) })],
    );
  }
  facts.replaceChildren(
    ...rows.map(([key, value]) => {
      const row = el("div");
      row.append(el("dt", "", t(key)), el("dd", "", value));
      return row;
    }),
  );
}

// --- planner: plan, phrase, dry run --------------------------------------------------------------

class Planner {
  constructor(host, prefix, kinds) {
    this.prefix = prefix;
    this.kinds = kinds;
    this.plan = null;
    this.deadline = 0; // on the steady clock, performance.now()
    this.phase = "idle"; // idle | planned | confirmed | done | expired | refused
    this.result = null;
    this.errors = {};
    this.waiting = false;

    const frag = $("tpl-planner").content.cloneNode(true);
    for (const node of frag.querySelectorAll("[data-id]")) node.id = `${prefix}-${node.dataset.id}`;
    for (const node of frag.querySelectorAll("[data-for]")) node.htmlFor = `${prefix}-${node.dataset.for}`;
    for (const node of frag.querySelectorAll("[data-describedby]")) {
      node.setAttribute("aria-describedby", `${prefix}-${node.dataset.describedby}`);
    }
    for (const node of frag.querySelectorAll("[data-name]")) node.name = `${prefix}-${node.dataset.name}`;
    this.root = frag.querySelector(".planner");
    localize(frag);
    host.append(frag);

    this.root.querySelector(".kind-field").hidden = kinds.length < 2;
    this.root.querySelector(".plan-form").addEventListener("submit", (ev) => {
      ev.preventDefault();
      this.makePlan();
    });
    this.root.querySelector(".confirm-form").addEventListener("submit", (ev) => {
      ev.preventDefault();
      this.confirm();
    });
    this.act("run").addEventListener("click", () => this.run());
    this.act("reset").addEventListener("click", () => this.reset(true));
    this.act("example").addEventListener("click", () => this.fillExample());
    for (const radio of this.root.querySelectorAll('input[type="radio"]')) {
      radio.addEventListener("change", () => this.update());
    }
    this.field("device").addEventListener("change", () => this.update());
    for (const name of ["image_sha256", "backup_sha256"]) {
      this.field(name).addEventListener("input", () => this.hints());
    }
    this.update();
  }

  field(name) {
    return $(`${this.prefix}-${name}`);
  }

  slot(name) {
    return this.root.querySelector(`[data-slot="${name}"]`);
  }

  act(name) {
    return this.root.querySelector(`[data-act="${name}"]`);
  }

  step(name) {
    return this.root.querySelector(`[data-step="${name}"]`);
  }

  get kind() {
    if (this.kinds.length === 1) return this.kinds[0];
    return this.root.querySelector('input[type="radio"]:checked').value;
  }

  /** Brings everything the planner shows in line with its state and with the Hub's. */
  update() {
    const off = plannerOff(state.conn, mode());
    const select = this.field("device");
    const chosen = select.value;
    if (state.devices.length === 0) {
      const none = el("option", "", t("plan.device.none"));
      none.value = "";
      select.replaceChildren(none);
    } else {
      select.replaceChildren(
        ...state.devices.map((device) => {
          const option = el("option", "", t("plan.device.option", { label: device.label, status: t(modeKey("device.mode", device.mode)) }));
          option.value = device.id;
          return option;
        }),
      );
      if (state.devices.some((device) => device.id === chosen)) select.value = chosen;
    }
    const device = state.devices.find((d) => d.id === select.value);
    const blocked = Boolean(off) || state.devices.length === 0 || this.waiting;
    select.disabled = Boolean(off) || state.devices.length === 0;
    this.act("plan").disabled = blocked;
    this.field("device-hint").textContent = off
      ? t(off)
      : !device
        ? t("plan.device.hint.none")
        : device.mode === "busy"
          ? t("plan.device.hint.busy")
          : t("plan.device.hint.ok");

    this.root.querySelector(".write-fields").hidden = this.kind === "backup";
    this.hints();
    this.phases(Boolean(off));
    for (const [name, err] of Object.entries(this.errors)) this.drawRefusal(name, err);
  }

  hints() {
    for (const name of ["image_sha256", "backup_sha256"]) {
      const info = digestState(this.field(name).value);
      this.field(`${name}-hint`).textContent = t(`plan.hint.digest.${info.state}`, { n: info.length, extra: info.extra });
    }
    const rules = state.rules;
    const kind = this.kind;
    this.field("image_size-hint").textContent = !rules
      ? t("plan.hint.pending")
      : kind === "restore"
        ? t("plan.hint.size.restore", { size: number(rules.flash_size) })
        : t("plan.hint.size.flash_app", { max: number(rules.app_slot_size) });
    this.field("backup_age-hint").textContent = rules
      ? t("plan.hint.age", { hours: number(rules.backup_max_age_s / 3600) })
      : t("plan.hint.pending");
    this.act("example").disabled = !rules;
  }

  phases(off) {
    const phase = this.phase;
    this.root.dataset.state = phase;
    const has = phase === "planned" || phase === "confirmed" || phase === "done";
    const prepare = this.step("prepare");
    prepare.toggleAttribute("data-active", phase === "idle" || phase === "expired" || phase === "refused");
    prepare.toggleAttribute("data-done", has);

    const confirm = this.step("confirm");
    const showPlan = has || phase === "expired" || phase === "refused";
    confirm.toggleAttribute("data-active", phase === "planned");
    confirm.toggleAttribute("data-done", phase === "confirmed" || phase === "done");
    confirm.toggleAttribute("data-locked", !showPlan);
    confirm.querySelector(".step-wait").hidden = showPlan;
    confirm.querySelector(".step-body").hidden = !showPlan;
    confirm.querySelector(".confirm-form").hidden = phase !== "planned";
    this.slot("confirmed").hidden = !(phase === "confirmed" || phase === "done");
    this.act("confirm").disabled = off || this.waiting;
    this.field("phrase").disabled = off;

    const run = this.step("run");
    const canRun = phase === "confirmed" || phase === "done" || (phase === "refused" && this.errors["run-error"]);
    run.toggleAttribute("data-active", phase === "confirmed");
    run.toggleAttribute("data-done", phase === "done");
    run.toggleAttribute("data-locked", !canRun);
    run.querySelector(".step-wait").hidden = canRun;
    run.querySelector(".step-body").hidden = !canRun;
    this.act("run").hidden = phase !== "confirmed";
    this.slot("run-note").hidden = phase !== "confirmed";
    this.act("run").disabled = off || this.waiting;
    this.act("reset").hidden = !(phase === "done" || phase === "expired" || phase === "refused");

    if (this.plan) {
      this.slot("plan-id").textContent = this.plan.id.slice(0, 12);
      this.slot("phrase").textContent = this.plan.phrase;
      this.slot("plan-steps").replaceChildren(...this.plan.steps.map((text) => el("li", "", text)));
    }
    this.tick(true);

    const result = this.slot("result");
    result.hidden = !(phase === "done" && this.result);
    if (this.result) {
      this.slot("result-title").textContent = this.result.executed ? t("plan.result.executed") : t("plan.result.title");
      const message = this.slot("result-message");
      message.textContent = this.result.message;
      message.lang = "en";
      this.slot("result-steps").replaceChildren(...this.result.would_run.map((text) => el("li", "", text)));
    }
  }

  /** The expiry countdown. Called every second, and once after each state change. */
  tick(quiet) {
    const node = this.slot("expiry");
    const live = this.phase === "planned" || this.phase === "confirmed";
    node.hidden = !(live || this.phase === "expired");
    if (this.phase === "expired") {
      this.slot("expiry-text").textContent = t("plan.expired");
      return;
    }
    if (!live) return;
    const left = secondsLeft(this.deadline, performance.now());
    this.slot("expiry-text").textContent = t("plan.expires", { time: formatCountdown(left) });
    if (left === 0 && !quiet) this.expire();
  }

  expire() {
    this.phase = "expired";
    this.errors = { "confirm-error": new HubError("refused", "plan_expired", "") };
    announce(t("plan.expired.title"));
    this.update();
  }

  clearErrors() {
    this.errors = {};
    for (const node of this.root.querySelectorAll(".refusal")) {
      node.hidden = true;
      node.replaceChildren();
    }
    for (const node of this.root.querySelectorAll('[aria-invalid="true"]')) node.removeAttribute("aria-invalid");
  }

  refuse(slotName, err) {
    this.errors[slotName] = err;
    this.drawRefusal(slotName, err);
    for (const name of refusalFields(err.code)) this.field(name)?.setAttribute("aria-invalid", "true");
  }

  drawRefusal(slotName, err) {
    const box = this.slot(slotName);
    const words = el("div", "refusal-words");
    words.append(el("p", "refusal-title", t("refusal.title")), el("p", "", t(refusalKey(err.code))));
    if (err.kind === "refused" && err.words) {
      const said = el("p", "refusal-said");
      said.append(`${t("refusal.words")} `, serverText("q", "", err.words));
      words.append(said);
    }
    box.replaceChildren(icon("i-alert"), words);
    box.hidden = false;
  }

  async ask(work) {
    this.waiting = true;
    this.update();
    try {
      return await work();
    } finally {
      this.waiting = false;
    }
  }

  async makePlan() {
    this.clearErrors();
    const fields = {};
    for (const name of ["image_sha256", "image_size", "backup_sha256", "backup_age"]) fields[name] = this.field(name).value;
    const body = planRequest(this.kind, this.field("device").value, fields, Date.now());
    this.result = null;
    try {
      const answer = await this.ask(() => api("/api/plans", body));
      this.plan = answer.plan;
      this.deadline = performance.now() + planLifetime(state.rules, answer.expires_at, Date.now()) * 1000;
      this.phase = "planned";
      this.field("phrase").value = "";
      announce(t("plan.made"));
    } catch (err) {
      if (!(err instanceof HubError)) throw err;
      this.plan = null;
      this.phase = "idle";
      this.refuse("plan-error", err);
    }
    await refresh();
    if (this.phase === "planned") this.field("phrase").focus();
  }

  async confirm() {
    if (!this.plan) return;
    this.clearErrors();
    try {
      await this.ask(() => api(`/api/plans/${this.plan.id}/confirm`, { phrase: this.field("phrase").value }));
      this.phase = "confirmed";
      announce(t("plan.confirmed.live"));
    } catch (err) {
      if (!(err instanceof HubError)) throw err;
      if (err.code === "plan_expired" || err.code === "unknown_plan") this.phase = "expired";
      this.refuse("confirm-error", err);
    }
    await refresh();
    if (this.phase === "confirmed") this.act("run").focus();
    else if (this.phase === "planned") this.field("phrase").focus();
  }

  async run() {
    if (!this.plan) return;
    this.clearErrors();
    try {
      const answer = await this.ask(() => api(`/api/plans/${this.plan.id}/execute`, {}));
      this.result = answer.result;
      this.phase = "done";
      announce(t("plan.result.live"));
    } catch (err) {
      if (!(err instanceof HubError)) throw err;
      this.phase = "refused";
      this.refuse("run-error", err);
    }
    await refresh();
    if (this.phase === "done") this.slot("result").focus();
    else this.act("reset").focus();
  }

  reset(focus) {
    this.plan = null;
    this.result = null;
    this.phase = "idle";
    this.clearErrors();
    this.field("phrase").value = "";
    this.update();
    if (focus) this.focusStart();
  }

  fillExample() {
    const hex64 = () => {
      const bytes = new Uint8Array(32);
      crypto.getRandomValues(bytes);
      return Array.from(bytes, (b) => b.toString(16).padStart(2, "0")).join("");
    };
    const values = exampleValues(this.kind, state.rules, hex64, state.local);
    if (!values) return;
    for (const [name, value] of Object.entries(values)) this.field(name).value = value;
    this.hints();
    announce(t("plan.example.done"));
  }

  focusStart() {
    const select = this.field("device");
    const target = select.disabled ? this.root.closest("section").querySelector("h2") : select;
    this.root.closest(".panel").scrollIntoView({ block: "start" });
    if (!target.hasAttribute("tabindex") && target.tagName === "H2") target.tabIndex = -1;
    target.focus({ preventScroll: true });
  }
}

// --- everything ----------------------------------------------------------------------------------

function render() {
  renderChrome();
  renderHome();
  renderDevice();
  renderFirmware();
  renderReleases();
  renderUpdate();
  renderTake();
  renderRecords();
  renderMyDevice();
  renderMcp();
  renderRules();
  renderSettings();
  for (const planner of Object.values(planners)) planner.update();
}

function applyRoute(moved) {
  state.route = parseRoute(location.hash);
  const wanted = buildHash(state.route);
  if (location.hash !== wanted) history.replaceState(null, "", wanted);
  state.lang = pickLanguage(state.route.lang, navigator.languages || [navigator.language]);
  const root = document.documentElement;
  root.lang = state.lang;
  if (state.route.theme === "auto") delete root.dataset.theme;
  else root.dataset.theme = state.route.theme;

  let title = "";
  for (const section of document.querySelectorAll("main > section[data-section]")) {
    section.hidden = section.dataset.section !== state.route.section;
  }
  for (const link of document.querySelectorAll(".nav a[data-route]")) {
    if (link.dataset.route === state.route.section) link.setAttribute("aria-current", "page");
    else link.removeAttribute("aria-current");
  }
  localize(document);
  render();
  syncLinks(document);
  const heading = $(`h-${state.route.section}`);
  title = heading.textContent;
  document.title = t("title", { section: title });

  if (!moved) return;
  const planner = state.focusPlanner === state.route.section ? planners[state.route.section] : null;
  state.focusPlanner = null;
  if (planner) {
    planner.focusStart();
  } else {
    window.scrollTo(0, 0);
    heading.focus({ preventScroll: true });
  }
  if (state.route.section === "firmware") {
    state.localStale = true; // a folder imported from a terminal shows without a reload
    refresh();
  } else if (performance.now() - state.lastRefresh > REFRESH_AFTER_MS) refresh();
}

function setChoice(name, value) {
  location.hash = buildHash({ ...state.route, [name]: value });
}

async function setScenario(name) {
  try {
    await api("/api/scenario", { name });
    const scenario = state.scenarios.find((s) => s.name === name);
    await refresh();
    announce(t("scenario.changed", { name: scenario ? scenarioName(scenario) : name }));
  } catch (err) {
    if (!(err instanceof HubError)) throw err;
    await refresh();
    announce(t("scenario.failed"));
  }
}

function start() {
  planners.firmware = new Planner($("planner-firmware"), "fw", ["flash_app"]);
  planners.backups = new Planner($("planner-backups"), "bk", ["backup", "restore"]);

  window.addEventListener("hashchange", () => applyRoute(true));
  document.querySelector(".skip").addEventListener("click", (ev) => {
    ev.preventDefault();
    $("main").focus();
  });
  document.addEventListener("click", (ev) => {
    const link = ev.target.closest('a[data-focus="planner"]');
    if (link) state.focusPlanner = link.dataset.route;
  });
  $("refresh").addEventListener("click", async () => {
    await refresh();
    announce(t(`conn.${state.conn}`));
  });
  $("alert-retry").addEventListener("click", () => refresh());
  $("usb-look").addEventListener("click", () => listUsb());
  $("rel-look").addEventListener("click", () => lookReleases());
  $("upd-form").addEventListener("submit", (ev) => {
    ev.preventDefault();
    runUpdateCheck();
  });
  $("upd-confirm").addEventListener("submit", (ev) => {
    ev.preventDefault();
    startUpdate();
  });
  $("upd-typed").addEventListener("input", () => {
    const view = updateView(state.update);
    $("upd-start").disabled = state.updBusy || !view || !view.ready || !phraseMatches($("upd-typed").value, view.plan.phrase);
    tickUpdate();
  });
  $("upd-cancel").addEventListener("click", () => cancelUpdate());
  $("upd-again").addEventListener("click", () => againUpdate());
  // The rollback names the backup the install's plan named: the select still holds it.
  $("upd-rollback").addEventListener("click", () => runUpdateCheck(true));
  $("take-form").addEventListener("submit", (ev) => {
    ev.preventDefault();
    runTakeCheck();
  });
  $("take-confirm").addEventListener("submit", (ev) => {
    ev.preventDefault();
    startTake();
  });
  $("take-typed").addEventListener("input", () => {
    const view = backupCheckView(state.take);
    $("take-start").disabled = state.takeBusy || !view || !view.ready || !phraseMatches($("take-typed").value, view.plan.phrase);
    tickTake();
  });
  $("take-cancel").addEventListener("click", () => cancelTake());
  $("take-again").addEventListener("click", () => againTake());
  $("my-ports").addEventListener("change", (ev) => {
    if (ev.target.name === "my-port") chooseMyPort(ev.target.value);
  });
  $("my-look").addEventListener("click", () => refresh());
  $("my-forget").addEventListener("click", () => forgetMyPort());
  $("my-identify").addEventListener("click", () => runMyCheck("identify"));
  $("my-backup").addEventListener("click", () => runMyCheck("backup"));
  $("my-install").addEventListener("click", () => runMyCheck("flash_app"));
  $("my-restore").addEventListener("click", () => runMyCheck("restore"));
  $("my-lock-form").addEventListener("submit", (ev) => {
    ev.preventDefault();
    openWrites();
  });
  $("my-lock-close").addEventListener("click", () => closeWrites());
  $("mcp-mode").addEventListener("change", (ev) => {
    if (ev.target.name !== "mcp-mode") return;
    state.mcpAnswer = null;
    state.mcpNote = "";
    mcpDo("mode", { mode: ev.target.value }).then((answer) => {
      if (answer) announce(t("mcp.mode.changed", { mode: t(ev.target.value === "real" ? "mcp.tag.real" : "mcp.tag.sim") }));
    });
  });
  $("mcp-config").addEventListener("submit", (ev) => {
    ev.preventDefault();
    mcpConfigure();
  });
  $("mcp-lookup").addEventListener("click", async () => {
    const answer = await mcpDo("lookup", { name: "pocketbrain.local" });
    if (answer && answer.address) {
      $("mcp-address").value = answer.address;
      state.mcpNote = t("mcp.looked_up", { address: answer.address });
      announce(state.mcpNote);
      renderMcp();
    }
  });
  $("mcp-sim-approve").addEventListener("click", () => mcpDo("sim/approve"));
  $("mcp-sim-deny").addEventListener("click", () => mcpDo("sim/deny"));
  $("mcp-pair").addEventListener("submit", (ev) => {
    ev.preventDefault();
    mcpPair();
  });
  $("mcp-test").addEventListener("click", () => mcpDo("test"));
  $("mcp-tools").addEventListener("click", () => mcpDo("tools"));
  $("mcp-forget").addEventListener("click", async () => {
    const answer = await mcpDo("forget");
    if (answer) {
      state.mcpAnswer = null;
      state.mcpNote = t("mcp.forgotten", { id: answer.revoke_on_reader || "?" });
      announce(state.mcpNote);
      renderMcp();
    }
  });
  $("mcp-tool").addEventListener("change", () => drawMcpArguments(mcpView(state.mcp, state.conn)));
  $("mcp-query").addEventListener("submit", (ev) => {
    ev.preventDefault();
    mcpCall();
  });
  $("my-confirm").addEventListener("submit", (ev) => {
    ev.preventDefault();
    startMy();
  });
  $("my-typed").addEventListener("input", () => {
    const view = myCheckView(state.myCheck);
    $("my-start").disabled = state.myBusy || !view || !view.ready || !phraseMatches($("my-typed").value, view.plan.phrase);
  });
  $("my-cancel").addEventListener("click", () => {
    state.myCheck = null;
    state.myError = "";
    $("my-typed").value = "";
    announce(t("my.cancelled"));
    renderMyDevice();
  });
  $("my-again").addEventListener("click", () => {
    state.myJob = null;
    state.myCheck = null;
    render();
    $("my-identify").focus();
  });
  $("journal-more").addEventListener("click", () => {
    state.journalAll = !state.journalAll;
    renderJournal();
  });
  $("scenario-list").addEventListener("change", (ev) => {
    if (ev.target.name === "scenario") setScenario(ev.target.value);
  });
  for (const input of document.querySelectorAll("#set-lang input, #set-theme input")) {
    input.addEventListener("change", () => setChoice(input.name, input.value));
  }
  document.addEventListener("visibilitychange", () => {
    if (document.visibilityState !== "visible") return;
    state.localStale = true;
    if (performance.now() - state.lastRefresh > REFRESH_AFTER_MS) refresh();
  });
  window.setInterval(() => {
    for (const planner of Object.values(planners)) planner.tick(false);
    tickTake();
    tickUpdate();
    tickMy();
  }, 1000);

  applyRoute(false);
  refresh();
}

start();
