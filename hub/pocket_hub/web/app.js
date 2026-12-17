// Pocket Hub page. Talks only to its own server (CSP connect-src 'self').
// No key of any kind lives here: the session cookie is HttpOnly.
"use strict";

const $ = (id) => document.getElementById(id);
let currentPlan = null;

async function api(path, body) {
  const init = body === undefined ? {} : {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify(body),
  };
  const res = await fetch(path, { credentials: "same-origin", ...init });
  const data = await res.json().catch(() => ({}));
  if (!res.ok) throw new Error(data.message || `HTTP ${res.status}`);
  return data;
}

function say(text) { $("message").textContent = text; }

function el(tag, text, cls) {
  const node = document.createElement(tag);
  if (text !== undefined) node.textContent = text;
  if (cls) node.className = cls;
  return node;
}

async function loadStatus() {
  const s = await api("/api/status");
  $("status").textContent =
    `Version ${s.version} · listening on ${s.listening} · devices: ${s.device_source} · hardware actions: ${s.hardware_actions}`;
}

async function loadScenarios() {
  const { scenarios } = await api("/api/scenarios");
  const select = $("scenario");
  select.replaceChildren(...scenarios.map((s) => {
    const o = el("option", s.description);
    o.value = s.name;
    return o;
  }));
}

async function loadDevices() {
  const { scenario, devices } = await api("/api/devices");
  $("scenario").value = scenario;
  const list = $("devices");
  if (devices.length === 0) {
    list.replaceChildren(el("li", "No device connected. Plug the reader in with a data cable."));
  } else {
    list.replaceChildren(...devices.map((d) => {
      const li = el("li");
      li.append(el("div", d.label, "state"), el("div", d.status),
        el("div", `${d.chip} · ${d.flash_size} · port ${d.port} · USB ${d.vid}:${d.pid} · firmware: ${d.firmware}`, "muted"));
      return li;
    }));
  }
  $("device").replaceChildren(...devices.map((d) => {
    const o = el("option", `${d.label} (${d.status})`);
    o.value = d.id;
    return o;
  }));
}

async function loadJournal() {
  const { entries, chain_ok } = await api("/api/journal");
  $("chain").textContent = entries.length === 0 ? "Nothing yet." :
    `${entries.length} entr${entries.length === 1 ? "y" : "ies"} · chain ${chain_ok ? "verified" : "BROKEN"}`;
  $("journal").replaceChildren(...entries.slice().reverse().map((e) => {
    const when = new Date(e.at * 1000).toLocaleTimeString();
    const plan = e.plan_id ? ` · plan ${e.plan_id.slice(0, 8)}` : "";
    return el("li", `${when} · ${e.event} (${e.code})${plan}${e.detail ? " · " + e.detail : ""}`);
  }));
}

function showPlan(plan) {
  currentPlan = plan;
  $("plan").hidden = false;
  $("plan-id").textContent = plan.id.slice(0, 12);
  $("plan-phrase").textContent = plan.phrase;
  $("plan-steps").replaceChildren(...plan.steps.map((s) => el("li", s)));
  $("phrase").value = "";
  $("execute").disabled = true;
}

$("kind").addEventListener("change", () => { $("write-fields").hidden = $("kind").value === "backup"; });

$("scenario").addEventListener("change", async () => {
  try {
    await api("/api/scenario", { name: $("scenario").value });
    $("plan").hidden = true;
    say("");
    await Promise.all([loadDevices(), loadStatus()]);
  } catch (e) { say(e.message); }
});

$("plan-form").addEventListener("submit", async (ev) => {
  ev.preventDefault();
  const body = { kind: $("kind").value, device_id: $("device").value };
  if (body.kind !== "backup") {
    body.image_sha256 = $("image_sha256").value.trim().toLowerCase();
    body.image_size = Number.parseInt($("image_size").value, 10) || 0;
    body.backup_sha256 = $("backup_sha256").value.trim().toLowerCase();
    const hours = Number.parseFloat($("backup_age").value);
    body.backup_taken_at = Number.isFinite(hours) ? Math.floor(Date.now() / 1000 - hours * 3600) : 0;
  }
  try {
    const { plan } = await api("/api/plans", body);
    showPlan(plan);
    say("Plan made. Read the steps, then type the phrase to confirm.");
  } catch (e) { $("plan").hidden = true; say(`Refused: ${e.message}`); }
  await loadJournal();
});

$("confirm-form").addEventListener("submit", async (ev) => {
  ev.preventDefault();
  if (!currentPlan) return;
  try {
    await api(`/api/plans/${currentPlan.id}/confirm`, { phrase: $("phrase").value });
    $("execute").disabled = false;
    say("Confirmed. You can now run it; this version only runs it dry.");
  } catch (e) { say(`Refused: ${e.message}`); }
  await loadJournal();
});

$("execute").addEventListener("click", async () => {
  if (!currentPlan) return;
  try {
    const { result } = await api(`/api/plans/${currentPlan.id}/execute`, {});
    say(result.message);
  } catch (e) { say(`Refused: ${e.message}`); }
  $("execute").disabled = true;
  currentPlan = null;
  await loadJournal();
});

(async () => {
  try {
    await loadScenarios();
    await Promise.all([loadStatus(), loadDevices(), loadJournal()]);
  } catch (e) { say(e.message); }
})();
