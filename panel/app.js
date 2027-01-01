/* ARMOR-NODE-HMI panel - the pages. Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
   text.js (the eight languages) is joined in front of this file when the panel is packed, so LANGS and L exist here.
   No framework and no inline style: the panel is served with a strict content-security policy. */
"use strict";

// ---- small tools ---------------------------------------------------------------------------------------------------------------------

const $app = document.getElementById("app");
let lang = 0;
const t = (key, ...args) => {
  const row = L[key];
  let text = row ? (row[lang] || row[0]) : key;
  args.forEach((a, i) => { text = text.split("{" + i + "}").join(a); });
  return text;
};

function el(tag, attrs, ...kids) {
  const node = document.createElement(tag);
  for (const [name, value] of Object.entries(attrs || {})) {
    if (value === undefined || value === null || value === false) continue;
    if (name === "tip") { const text = L["tip_" + value] ? t("tip_" + value) : ""; if (text) node.title = text; continue; }   // the hover hint, in the panel's language
    if (name === "class") node.className = value;
    else if (name.startsWith("on")) node.addEventListener(name.slice(2), value);
    else if (name in node && name !== "list") node[name] = value;
    else node.setAttribute(name, value === true ? "" : value);
  }
  const add = kid => {
    if (Array.isArray(kid)) kid.forEach(add);
    else if (kid !== null && kid !== undefined && kid !== false) node.append(kid instanceof Node ? kid : document.createTextNode(String(kid)));
  };
  kids.forEach(add);
  return node;
}

const S = {
  session: null, cfg: null, saved: "", channelAuto: 1, firmware: "", status: null, screen: null, users: [],
  page: "overview", problems: {}, message: null, restartNeeded: false, scan: { busy: false, list: null, error: "" }, log: { next: 0, text: "" }, busy: false, rebooting: false,
  store: { busy: false, error: "", notice: null },
  github: { busy: false, checked: false, available: false, latest: "", error: "", installing: false, state: "", pct: 0 },
};
const isAdmin = () => S.session && S.session.role === "admin";

// What a session alone may not do - a firmware, the download of the settings, switching a protection off - needs the password again (the node answers "password_required"). It is asked
// here, sent with that one request and not kept.
function askPassword() {
  return new Promise(resolve => {
    const input = el("input", { type: "password", autocomplete: "current-password" });
    const close = value => { over.remove(); resolve(value); };
    const over = el("div", { class: "confirm-over" }, el("form", { class: "card", onsubmit: e => { e.preventDefault(); close(input.value); } },
      el("p", {}, t("passwordAgain")), eyeRow(input),
      el("div", { class: "actions" }, el("button", { type: "submit", class: "b primary" }, t("passwordConfirm")), el("button", { type: "button", class: "b", onclick: () => close("") }, t("passwordCancel")))));
    document.body.appendChild(over);
    input.focus();
  });
}

async function api(method, path, body, password) {
  let response;
  try {
    response = await fetch("api/v1/" + path, {
      method, credentials: "same-origin",
      headers: Object.assign({ "X-Requested-With": "armor" }, body !== undefined ? { "Content-Type": "application/json" } : {}, password ? { "X-Armor-Password": encodeURIComponent(password) } : {}),
      body: body !== undefined ? JSON.stringify(body) : undefined,
    });
  } catch (error) { return { ok: false, status: 0, data: { error: "network" } }; }
  let data = {};
  try { data = await response.json(); } catch (error) { /* an empty answer */ }
  if (data.error === "password_required" && !password) {
    const typed = await askPassword();
    if (typed) return api(method, path, body, typed);
  }
  if (response.status === 401 && S.session && S.session.authenticated) { S.session.authenticated = false; start(); }
  return { ok: response.ok, status: response.status, data };
}

const errorText = code => (L["e_" + code] ? t("e_" + code) : /^http_\d{3}$/.test(String(code)) ? t("e_http") + " " + String(code).slice(5) : String(code || "?"));
const problemText = code => (L["p_" + code] ? t("p_" + code) : String(code));

function pickLanguage(preferred) {
  let code = "";
  try { code = localStorage.getItem("armor_lang") || ""; } catch (error) { /* storage may be blocked */ }
  if (!code) code = preferred || (navigator.language || "en").slice(0, 2);
  const index = LANGS.findIndex(l => l[0] === code);
  lang = index >= 0 ? index : 0;
  document.documentElement.lang = LANGS[lang][0];
}

// ---- the working copy of the settings -----------------------------------------------------------------------------------------------

const walk = (path, create) => {
  const parts = path.split(".");
  let obj = S.cfg;
  for (let i = 0; i < parts.length - 1; ++i) {
    const key = /^\d+$/.test(parts[i]) ? Number(parts[i]) : parts[i];
    if (obj[key] === undefined && create) obj[key] = {};
    obj = obj[key];
  }
  const last = parts[parts.length - 1];
  return [obj, /^\d+$/.test(last) ? Number(last) : last];
};
const getValue = path => { const [o, k] = walk(path); return o ? o[k] : undefined; };
function setValue(path, value) {
  const [o, k] = walk(path, true);
  o[k] = value;
  delete S.problems[path];
  refreshBar();
}
const isDirty = () => S.cfg && JSON.stringify(S.cfg) !== S.saved;

function field(labelKey, path, options = {}) {
  const current = getValue(path);
  const problem = S.problems[path];
  const disabled = !isAdmin() || options.disabled;
  let input;
  if (options.type === "checkbox") {
    input = el("input", { type: "checkbox", checked: !!current, disabled, onchange: e => { setValue(path, e.target.checked); if (options.rerender) render(); } });
    return el("label", { class: "check", tip: labelKey }, input, t(labelKey), problem ? el("span", { class: "err" }, problemText(problem)) : null);
  }
  if (options.type === "textarea") {
    input = el("textarea", { rows: options.rows || 6, disabled, placeholder: options.placeholder || "", maxLength: options.max, spellcheck: false, style: "font-family:monospace;font-size:.8rem", oninput: e => setValue(path, e.target.value) });
    input.value = current === undefined ? "" : current;
  } else if (options.type === "select") {
    input = el("select", { disabled, onchange: e => { const v = e.target.value; setValue(path, options.number ? Number(v) : v); if (options.after) options.after(v); if (options.rerender) render(); } },
      options.options.map(([value, text]) => el("option", { value: String(value), selected: String(current) === String(value) }, text)));
  } else if (options.type === "number") {
    input = el("input", { type: "number", min: options.min, max: options.max, step: options.step || 1, value: current === undefined ? "" : current, disabled,
      oninput: e => setValue(path, e.target.value === "" ? NaN : Number(e.target.value)) });
  } else if (options.type === "textarea") {
    input = el("textarea", { rows: options.rows || 6, maxLength: options.max, spellcheck: false, disabled, placeholder: options.placeholder || "", oninput: e => setValue(path, e.target.value) }, current === undefined ? "" : String(current));
  } else if (options.type === "password") {
    const stored = getValue(path.replace(/(password|token|pin|key)$/, "$1_set"));
    input = el("input", { type: "password", value: "", autocomplete: "new-password", disabled, placeholder: stored ? "••••••••" : "", oninput: e => setValue(path, e.target.value) });
  } else {
    input = el("input", { type: "text", value: current === undefined ? "" : current, disabled, maxLength: options.max, placeholder: options.placeholder || "", oninput: e => setValue(path, e.target.value) });
  }
  if (problem) input.classList.add("bad");
  return el("label", { class: "field", tip: labelKey }, el("span", {}, t(labelKey)), options.type === "password" ? eyeRow(input) : input, problem ? el("span", { class: "err" }, problemText(problem)) : null, options.hint ? el("span", { class: "hint" }, options.hint) : null);
}

// ---- the save bar --------------------------------------------------------------------------------------------------------------------

let barNode = null;
function refreshBar() {
  if (!barNode) return;
  const dirty = isDirty();
  const message = S.message || (dirty ? { kind: "warn", text: t("unsaved") } : S.restartNeeded ? { kind: "warn", text: t("savedRestart") } : null);
  barNode.replaceChildren(...[
    el("span", { class: "msg " + (message ? message.kind : "") }, message ? message.text : ""),
    S.restartNeeded && !dirty ? el("button", { class: "b danger", tip: "restart", onclick: () => reboot() }, t("restart")) : null,
    dirty ? el("button", { class: "b", tip: "discard", onclick: discard }, t("discard")) : null,
    dirty ? el("button", { class: "b primary", tip: "save", disabled: S.busy, onclick: () => save(false) }, t("save")) : null,
    dirty ? el("button", { class: "b danger", tip: "saveRestart", disabled: S.busy, onclick: () => save(true) }, t("saveRestart")) : null].filter(Boolean));
  barNode.hidden = !(message || dirty || S.restartNeeded);
}

// The panel's language also lives in the node's settings (ui.language, which the exported file shows): choosing it here saves it there at once, with
// no restart, instead of leaving the node on the language it was set up in. Only an admin can change settings.
async function persistLanguage() {
  if (!S.cfg || !S.session || !S.session.authenticated || !isAdmin()) return;
  const code = LANGS[lang][0];
  if (S.cfg.ui && S.cfg.ui.language === code) return;
  const r = await api("PUT", "config", { ui: { language: code } });
  if (!r.ok) return;
  S.cfg.ui.language = code;
  try { const saved = JSON.parse(S.saved); saved.ui = Object.assign({}, saved.ui, { language: code }); S.saved = JSON.stringify(saved); } catch (error) { /* the next save sorts it out */ }
  refreshBar();
}

function discard() { S.cfg = JSON.parse(S.saved); S.problems = {}; S.message = null; render(); }

// Exports the stored configuration (secrets included, like the flash itself) as a .json file: cloning the Wi-Fi, broker and the rest
// of a bench node onto a batch of identical ones, without retyping any of it by hand.
async function exportConfig() {
  const r = await api("GET", S.exportOrderKey ? "config/export?order_key=1" : "config/export");
  if (!r.ok) { S.message = { kind: "err", text: errorText(r.data.error) }; render(); return; }
  const blob = new Blob([JSON.stringify(r.data.config, null, 2)], { type: "application/json" });
  const url = URL.createObjectURL(blob);
  const a = el("a", { href: url, download: "armor-" + (r.data.config.node ? r.data.config.node.id : "node") + ".json" });
  document.body.appendChild(a); a.click(); a.remove();
  URL.revokeObjectURL(url);
}

// The copy of the settings the panel makes itself (also on the microSD card): without a passphrase it holds no password; with one it is encrypted and only travels over HTTPS. Unlike the
// import below it is applied by the panel at once, and acts after a restart.
async function saveSettingsFile() {
  const r = await api("POST", "config/export", { passphrase: S.passphrase || "" });
  if (!r.ok) { S.message = { kind: "err", text: errorText(r.data.error) }; render(); return; }
  const url = URL.createObjectURL(new Blob([JSON.stringify(r.data)], { type: "application/json" }));
  const a = el("a", { href: url, download: "armor-settings.json" });
  document.body.appendChild(a); a.click(); a.remove();
  URL.revokeObjectURL(url);
}

function loadSettingsFile(file) {
  const reader = new FileReader();
  reader.onload = async () => {
    const r = await api("POST", "config/import", { passphrase: S.passphrase || "", file: String(reader.result) });
    if (r.ok) { S.passphrase = ""; S.restartNeeded = true; S.message = { kind: "ok", text: t("fileLoaded") }; }
    else S.message = { kind: "err", text: errorText(r.data.error) };
    render();
  };
  reader.onerror = () => { S.message = { kind: "err", text: t("importBadFile") }; render(); };
  reader.readAsText(file);
}

// Loads a previously exported file on top of the form (not sent to the node yet): the usual Save/Save and restart bar applies it like
// any other edit. The node keeps its own identity - node.id is never overwritten by an import.
function importConfig(file) {
  const reader = new FileReader();
  reader.onload = () => {
    let parsed;
    try { parsed = JSON.parse(String(reader.result)); } catch (error) { S.message = { kind: "err", text: t("importBadFile") }; render(); return; }
    const keepId = S.cfg.node ? S.cfg.node.id : undefined;
    S.cfg = Object.assign({}, S.cfg, parsed, { node: Object.assign({}, S.cfg.node, parsed.node, { id: keepId }) });
    S.problems = {}; S.message = { kind: "warn", text: t("importLoaded") };
    render();
  };
  reader.onerror = () => { S.message = { kind: "err", text: t("importBadFile") }; render(); };
  reader.readAsText(file);
}

// Loads the broker's certificate (the authority of the installation, PEM) from a file into the box, not sent to the node yet: Save applies it like any other edit. A file that is not a
// certificate, that holds a private key, or that is longer than the node keeps is refused here, with the reason.
function loadCaFile(file) {
  const reader = new FileReader();
  reader.onload = () => {
    const text = String(reader.result).replace(/\r\n/g, "\n").trim();
    if (/PRIVATE KEY/.test(text)) { S.message = { kind: "err", text: t("brokerCaKey") }; render(); return; }
    if (!/-----BEGIN CERTIFICATE-----/.test(text) || !/-----END CERTIFICATE-----/.test(text)) { S.message = { kind: "err", text: t("brokerCaBad") }; render(); return; }
    if (text.length > 2048) { S.message = { kind: "err", text: t("brokerCaBig") }; render(); return; }
    setValue("mqtt.ca_pem", text);
    S.message = { kind: "warn", text: t("brokerCaLoaded") };
    render();
  };
  reader.onerror = () => { S.message = { kind: "err", text: t("brokerCaBad") }; render(); };
  reader.readAsText(file);
}

async function save(restartAfter) {
  S.busy = true; S.message = { kind: "warn", text: t("working") }; refreshBar();
  const r = await api("PUT", "config", S.cfg);
  S.busy = false;
  if (r.ok) {
    S.problems = {};
    await loadConfig();
    S.restartNeeded = S.restartNeeded || !!r.data.restart_required;
    S.message = { kind: "ok", text: r.data.restart_required ? t("savedRestart") : t("saved") };
    if (restartAfter && S.restartNeeded) { reboot(); return; }
  } else if (r.status === 422 && r.data.problems) {
    S.problems = {};
    r.data.problems.forEach(p => { S.problems[p.path] = p.code; });
    S.message = { kind: "bad", text: t("e_invalid") };
  } else S.message = { kind: "bad", text: errorText(r.data.error) };
  render();
}

async function loadConfig() {
  const r = await api("GET", "config");
  if (!r.ok) return;
  S.cfg = r.data.config; S.saved = JSON.stringify(S.cfg); S.channelAuto = r.data.channel_auto; S.firmware = r.data.firmware;
}

async function reboot() {
  await api("POST", "reboot", {});
  S.rebooting = true; render();
  const wait = async () => {
    const r = await api("GET", "session");
    if (r.ok) location.reload(); else setTimeout(wait, 2000);
  };
  setTimeout(wait, 4000);
}

// ---- pages -----------------------------------------------------------------------------------------------------------------------------

const PAGES = [
  { id: "overview", icon: "◎", label: "navOverview", group: "navPanel" },
  { id: "server", icon: "⇋", label: "navServer", group: "navPanel" },
  { id: "screen", icon: "▭", label: "navScreen", group: "navPanel" },
  { id: "voice", icon: "♪", label: "navVoice", group: "navPanel" },
  { id: "network", icon: "⇄", label: "navNetwork", group: "navNetwork" },
  { id: "wifi", icon: "◌", label: "navWifi", group: "navNetwork" },
  { id: "broker", icon: "⌁", label: "navBroker", group: "navNetwork" },
  { id: "setup", icon: "⚙", label: "navSetup", group: "navSetup" },
  { id: "users", icon: "☺", label: "navUsers", group: "navSystem" },
  { id: "update", icon: "⟳", label: "navUpdate", group: "navSystem" },
  { id: "help", icon: "?", label: "navHelp", group: "navSystem" },
  { id: "about", icon: "ⓘ", label: "navAbout", group: "navSystem" },
];

const card = (title, ...kids) => el("section", { class: "card" }, title ? el("h2", {}, title) : null, ...kids);
const kv = (rows, cls) => el("dl", { class: cls || "kv" }, rows.filter(Boolean).flatMap(([k, v]) => [el("dt", {}, k), el("dd", {}, v)]));
const kvf = rows => kv(rows, "kv framed");
const note = (text, kind) => el("p", { class: "note " + (kind || "") }, text);

const fmtBytes = b => b >= 1048576 ? (Math.round(b / 104857.6) / 10) + " MB" : b >= 1024 ? Math.round(b / 1024) + " kB" : b + " B";
const utcLabel = minutes => "UTC" + (minutes < 0 ? "-" : "+") + String(Math.floor(Math.abs(minutes) / 60)).padStart(2, "0") + ":" + String(Math.abs(minutes) % 60).padStart(2, "0");

// Common zones as POSIX rules (summer time changes by itself); anything else can be typed in as its own rule.
const TIME_ZONES = [
  ["UTC0", "UTC"], ["WET0WEST,M3.5.0/1,M10.5.0", "Lisbon · London · Dublin"], ["CET-1CEST,M3.5.0,M10.5.0/3", "Madrid · Paris · Berlin · Rome (CET/CEST)"],
  ["EET-2EEST,M3.5.0/3,M10.5.0/4", "Athens · Helsinki · Kyiv (EET/EEST)"], ["MSK-3", "Moscow · Istanbul"], ["GMT0", "Reykjavik · Dakar"],
  ["<-03>3", "Buenos Aires · São Paulo"], ["EST5EDT,M3.2.0,M11.1.0", "New York · Toronto"], ["CST6CDT,M3.2.0,M11.1.0", "Chicago · Mexico City"],
  ["MST7MDT,M3.2.0,M11.1.0", "Denver"], ["PST8PDT,M3.2.0,M11.1.0", "Los Angeles · Vancouver"], ["<-05>5", "Bogotá · Lima"], ["<-04>4", "Caracas · La Paz"],
  ["GST-4", "Dubai"], ["IST-5:30", "India"], ["<+07>-7", "Bangkok · Jakarta"], ["CST-8", "Beijing · Singapore · Hong Kong"], ["JST-9", "Tokyo · Seoul"],
  ["AEST-10AEDT,M10.1.0,M4.1.0/3", "Sydney · Melbourne"], ["NZST-12NZDT,M9.5.0,M4.1.0/3", "Auckland"], ["<+02>-2", "Cairo · Johannesburg"],
];
const zoneName = rule => { const hit = TIME_ZONES.find(z => z[0] === rule); return hit ? hit[1] + " (" + rule + ")" : rule; };

function flashCard(flash) {
  const parts = flash.partitions || [];
  const rows = [[t("flashTotal"), fmtBytes(flash.total)], [t("flashAllocated"), fmtBytes(flash.allocated) + " (" + Math.round(flash.allocated * 100 / flash.total) + " %)"], [t("flashUnallocated"), fmtBytes(flash.total - flash.allocated)]];
  parts.forEach(p => {
    const label = p.label.toUpperCase();
    if (p.app) {
      const state = p.running ? " · " + t("slotRunning") : p.next_boot ? " · " + t("slotNextBoot") : "";
      rows.push([label, p.used ? fmtBytes(p.used) + " / " + fmtBytes(p.size) + " (" + Math.round(p.used * 100 / p.size) + " %) · " + fmtBytes(p.size - p.used) + " " + t("flashFree") + " · v" + p.version + state : t("slotEmpty") + " · " + fmtBytes(p.size)]);
    } else rows.push([label, fmtBytes(p.size)]);
  });
  return card(t("ovFlash"), kvf(rows));
}

function formatUptime(seconds) {
  const d = Math.floor(seconds / 86400), h = Math.floor(seconds % 86400 / 3600), m = Math.floor(seconds % 3600 / 60);
  return (d ? d + " d " : "") + (h || d ? h + " h " : "") + m + " min";
}
const reasonText = code => (L["reason" + code.charAt(0).toUpperCase() + code.slice(1)] ? t("reason" + code.charAt(0).toUpperCase() + code.slice(1)) : t("reasonOther"));



const linkPill = state => el("span", { class: "pill " + (state === "online" ? "ok" : state === "denied" ? "bad" : state === "stale" ? "warn" : "") }, t("ls_" + state));

function overviewPage() {
  const s = S.status;
  if (!s) return el("p", { class: "muted" }, t("loading"));
  const n = s.network, m = s.mqtt, scr = S.screen;
  const layoutNote = n.ap_setup ? t("setupNetwork") : n.ap_active ? t("ownNetwork") : "";
  const summary = scr && scr.summary, link = scr && scr.link;
  return el("div", { class: "grid" },
    card(t("ovScreen"), link ? [linkPill(link.state), link.action_pending ? el("p", { class: "muted" }, t("actionPending")) : null] : el("p", { class: "muted" }, t("loading")),
      summary && link.have_summary ? kvf([[t("mode"), t(summary.mode)], [t("nodesOnline"), summary.nodes_online + " / " + summary.nodes_total], [t("alarmsActive"), summary.alarms_active + " (" + summary.alarms_unacknowledged + " " + t("alarmsUnack") + ")"]]) : null),
    card(t("ovVoice"), scr ? el("p", {}, t("vs_" + scr.voice.state)) : null, el("p", { class: "muted" }, s.sound ? t("soundOk") + " ✓" : t("soundNo"))),
    card(t("ovNode"), kvf([[t("nodeId"), s.node_id], [t("nodeName"), s.name], [t("firmware"), s.version + " (" + s.partition + ")"], [t("uptime"), formatUptime(s.uptime_s)],
      [t("resetReason"), reasonText(s.reset_reason)], [t("memory"), Math.round(s.heap_free / 1024) + " kB" + (s.psram_free ? " + " + Math.round(s.psram_free / 1048576 * 10) / 10 + " MB PSRAM" : "")], typeof s.chip_temperature_c === "number" ? [t("chipTemp"), s.chip_temperature_c.toFixed(1) + " °C"] : null, [t("board"), s.board]])),
        s.time ? card(t("ovTime"), kvf([[t("localTime"), s.time.set ? s.time.local + " (" + utcLabel(s.time.utc_offset_min) + ")" : t("clockNotSet")],
          [t("timeSource"), !s.time.set ? "—" : s.time.synced ? t("timeFromNtp") : s.time.ntp ? t("timeNtpWaiting") : t("timeManual")], [t("timeZone"), zoneName(s.time.zone)]])) : null,
        s.flash ? flashCard(s.flash) : null,
        s.hardware ? card(t("ovHardware"), kvf([[t("chip"), s.hardware.chip.toUpperCase() + " rev " + s.hardware.chip_revision + " · " + s.hardware.cores + " " + t("cores")],
      [t("flash"), s.hardware.flash_mb + " MB"], [t("psram"), s.hardware.psram_mb ? s.hardware.psram_mb + " MB" : t("none")],
      s.hardware.cpu_mhz ? [t("cpuFreq"), s.hardware.cpu_mhz + " MHz"] : null,
      s.hardware.wifi ? [t("radios"), "Wi-Fi"] : null,
      typeof s.hardware.brownout_level === "number" ? [t("brownoutLevel"), String(s.hardware.brownout_level)] : null,
      typeof s.hardware.secure_boot === "boolean" ? [t("secureBoot"), s.hardware.secure_boot ? t("yes") : t("no")] : null,
      typeof s.hardware.flash_encryption === "boolean" ? [t("flashEncryption"), s.hardware.flash_encryption ? t("yes") : t("no")] : null,
      [t("appIdf"), s.hardware.app_idf], [t("bootloaderIdf"), s.hardware.bootloader_idf]])) : null,
    card(t("ovNetwork"), kvf([[t("layout"), n.layout], [t("link"), n.link_up ? t("linkUp") : t("linkDown")], [t("address"), n.has_ip ? n.ip : "—"], [t("netmask"), n.netmask || "—"], [t("gateway"), n.gateway || "—"],
      [t("dns"), n.dns || "—"], [t("mac"), n.mac],
      n.ap_active ? [t("apActive"), "“" + n.ap_ssid + "” · " + t("channel") + " " + n.ap_channel + " · " + n.ap_clients + " " + t("apClients") + " · " + layoutNote] : null,
      n.sta_ssid ? [t("station"), n.sta_ssid + (n.sta_connected ? " · " + n.sta_rssi + " dBm" : " · " + t("notConnected"))] : null]),
      n.ap_active && n.sta_connected && !n.ap_setup ? note(t("apStaWarning")) : null,
      n.gateway_rescue ? note(t("gatewayRescueOpen", n.gateway_rescue_ssid)) : null),
    card(t("ovBroker"), kvf([[t("navBroker"), !m.enabled ? t("notConfigured") : m.connected ? t("connected") : t("notConnected")], [t("clock"), m.clock_set ? t("clockSet") : t("clockNotSet")], [t("messages"), m.published],
      m.dropped ? [t("mqDropped"), m.dropped] : null])));
}

const hasEthernet = () => !!(S.session && S.session.ethernet);
const isWired = () => hasEthernet() && S.cfg.uplink === "ethernet";

function networkPage() {
  const cfg = S.cfg, wired = isWired();
  return el("div", { class: "grid wide" },
    // DHCP or a fixed address is for every board and either connection; only the choice of cable or Wi-Fi, and what speaks of the cable, depend on the board.
    card(t(wired ? "netTitle" : "addressTitle"),
      hasEthernet() ? field("uplink", "uplink", { type: "select", rerender: true, options: [["ethernet", t("uplinkEthernet")], ["wifi", t("uplinkWifi")]] }) : null,
      field("dhcp", "ip.dhcp", { type: "checkbox", rerender: true }),
      !cfg.ip.dhcp ? el("div", { class: "row" }, field("address", "ip.address"), field("netmask", "ip.netmask"), field("gateway", "ip.gateway"), field("dns1", "ip.dns1"), field("dns2", "ip.dns2")) : null,
      hasEthernet() && S.status && S.status.network && S.status.network.ethernet_ok === false ? note(t("ethernetMissing"), "bad") : null,
      !cfg.ip.dhcp ? [field("gatewayRescue", "system.gateway_rescue", { type: "checkbox" }), field("gatewayRescueAfter", "system.gateway_rescue_after_s", { type: "number", min: 120, max: 3600 }), note(t("gatewayRescueNote"), "info")] : null,
      note(t("ipApplyNote"), "info"),
      wired ? note(t("wiredNote"), "info") : null),
    card(t("nodeTitle"), field("hostname", "node.hostname", { hint: t("hostnameHint") }), field("nodeName", "node.name"), field("nodeId", "node.id"), note(t("netRestartNote"), "info")),
    card(t("webTitle"), field("webMode", "web.mode", { type: "select", options: [["both", t("webBoth")], ["https", t("webHttps")], ["http", t("webHttp")]] }),
      field("adminSources", "web.admin_sources", { hint: t("adminSourcesHint") }),
      S.status && S.status.web ? el("p", { class: "muted" }, t(S.status.web.https ? "webRunning" : "webNotRunning")) : null,
      S.status && S.status.web && S.status.web.cert_sha256 ? el("p", { class: "muted mono" }, t("webFingerprint") + ": " + S.status.web.cert_sha256) : null, note(t("webNote"), "info")));
}

// What is not the network: the clock, the periodic restart, the security of the node and the backup of the settings.
function setupPage() {
  const cfg = S.cfg;
  return el("div", { class: "grid wide" },
    card(t("clockTitle"),
      field("timeZone", "time.zone", { type: "select", options: TIME_ZONES.some(z => z[0] === S.cfg.time.zone) ? TIME_ZONES.map(z => z) : [[S.cfg.time.zone, S.cfg.time.zone]].concat(TIME_ZONES) }),
      field("ntpEnabled", "time.ntp_enabled", { type: "checkbox", rerender: true }),
      field("rtcEnabled", "time.rtc_enabled", { type: "checkbox" }),
      cfg.time.ntp_enabled ? field("ntp", "time.ntp") : el("div", { class: "actions" }, el("button", { class: "b", tip: "setTimeFromBrowser", disabled: !isAdmin(), onclick: setClockFromBrowser }, t("setTimeFromBrowser"))),
      S.status && S.status.time ? el("p", { class: "muted" }, t("localTime") + ": " + (S.status.time.set ? S.status.time.local : t("clockNotSet"))) : null,
      note(t("clockNote"), "info")),
    card(t("systemTitle"), field("autoRestart", "system.auto_restart_hours", { type: "select", number: true,
      options: [[0, t("autoRestartNever")], [1, t("autoRestart1")], [2, t("autoRestart2")], [3, t("autoRestart3")], [4, t("autoRestart4")], [6, t("autoRestart6")], [12, t("autoRestart12")], [24, t("autoRestart24")], [48, t("autoRestart48")]] }),
      note(t("autoRestartNote"), "info"),
      field("loginLimit", "system.login_limit_per_minute", { type: "number", min: 0, max: 120 }), note(t("loginLimitNote"), "info"),
      field("updateCheck", "system.update_check", { type: "checkbox" }), note(t("updateCheckNote"), "info"),
      field("watchdogGuard", "system.watchdog_guard", { type: "checkbox", rerender: true }),
      cfg.system.watchdog_guard ? field("watchdogSeconds", "system.watchdog_s", { type: "number", min: 10, max: 120 }) : null,
      note(t("watchdogNote"), "info"),
      S.cfg.security && [S.cfg.security.sensitive_lock, S.cfg.security.ota_require_sig, S.cfg.security.seal_secrets, S.cfg.security.control_require_sig].includes(false) ? note(t("protectionsOff"), "warn") : null,
      field("sensitiveLock", "security.sensitive_lock", { type: "checkbox" }), note(t("sensitiveLockNote"), "info"),
      field("sealSecrets", "security.seal_secrets", { type: "checkbox" }), note(t("sealSecretsNote"), "info"),
      field("otaRequireSig", "security.ota_require_sig", { type: "checkbox" }), note(t("otaSigNote"), "info"),
      field("controlRequireSig", "security.control_require_sig", { type: "checkbox" }), field("commandKey", "security.command_key", { type: "password" })),
    isAdmin() ? card(t("configBackupTitle"),
      el("label", { class: "check" }, el("input", { type: "checkbox", checked: !!S.exportOrderKey, onchange: e => { S.exportOrderKey = e.target.checked; } }), t("exportOrderKey")),
      el("div", { class: "row" },
        el("button", { class: "b", tip: "exportConfig", onclick: exportConfig }, t("exportConfig")),
        el("label", { class: "b", tip: "importConfig" }, t("importConfig"), el("input", { type: "file", accept: "application/json", hidden: true, onchange: e => { if (e.target.files[0]) importConfig(e.target.files[0]); e.target.value = ""; } }))),
      note(t("configBackupNote"), "info"),
      el("label", { class: "field" }, el("span", {}, t("filePassphrase")), eyeRow(el("input", { type: "password", autocomplete: "new-password", value: S.passphrase || "", maxLength: 128, oninput: e => { S.passphrase = e.target.value; } }))),
      el("div", { class: "row" },
        el("button", { class: "b", onclick: saveSettingsFile }, t("fileSave")),
        el("label", { class: "b" }, t("fileLoad"), el("input", { type: "file", accept: "application/json", hidden: true, onchange: e => { if (e.target.files[0]) loadSettingsFile(e.target.files[0]); e.target.value = ""; } }))),
      note(t("fileNote"), "info")) : null);
}

async function scanNetworks() {
  S.scan = { busy: true, list: null, error: "" }; render();
  const r = await api("GET", "wifi/scan");
  S.scan = r.ok ? { busy: false, list: r.data.networks || [], error: "" } : { busy: false, list: null, error: errorText(r.data.error) };
  render();
}

function scanResults() {
  const scan = S.scan;
  if (scan.busy) return el("p", { class: "muted" }, t("scanning"));
  if (scan.error) return el("p", { class: "err" }, scan.error);
  if (!scan.list) return null;
  if (!scan.list.length) return el("p", { class: "muted" }, t("noNetworks"));
  return el("div", { class: "scroll" }, el("table", {}, el("thead", {}, el("tr", {}, el("th", {}, t("ssid")), el("th", {}, t("signal")), el("th", {}, t("wifiChannel")), el("th", {}, t("security")), el("th", {}))),
    el("tbody", {}, scan.list.map(n => el("tr", {}, el("td", {}, n.ssid), el("td", { class: "mono" }, n.rssi + " dBm"), el("td", {}, n.channel), el("td", {}, n.security),
      el("td", {}, el("button", { class: "b", disabled: !isAdmin(), onclick: () => { setValue("sta.enabled", true); setValue("sta.ssid", n.ssid); render(); } }, t("useNetwork"))))))));
}

function wifiPage() {
  const cfg = S.cfg, ap = cfg.ap;
  const channels = [[0, t("channelAuto")]].concat(Array.from({ length: 13 }, (_, i) => [i + 1, String(i + 1)]));
  return el("div", { class: "grid wide" },
    card(t("wifiAp"),
      field("apEnable", "ap.enabled", { type: "checkbox", rerender: true }),
      S.cfg.ap.enabled && S.cfg.sta.enabled ? note(t("apStaWarning")) : null,
      field("setupApPassword", "ap.setup_password", { type: "password" }),
      ap.enabled ? [
        el("div", { class: "row" }, field("ssid", "ap.ssid", { max: 32 }),
          field("security", "ap.security", { type: "select", rerender: true, options: [["wpa2", t("secWpa2")], ["wpa3", t("secWpa3")], ["wpa2wpa3", t("secWpa2Wpa3")], ["open", t("secOpen")]] })),
        ap.security !== "open" ? field("wifiPassword", "ap.password", { type: "password" }) : null,
        el("div", { class: "row" },
          field("wifiChannel", "ap.channel", { type: "select", number: true, options: channels, hint: ap.channel === 0 ? t("channelNow", S.channelAuto) : "" }),
          field("maxClients", "ap.max_clients", { type: "number", min: 1, max: 10 }), field("txPower", "ap.tx_power_dbm", { type: "number", min: 2, max: 20 }),
          field("bandwidth", "ap.bandwidth_mhz", { type: "select", number: true, options: [[20, t("bw20")], [40, t("bw40")]] }), field("country", "ap.country", { max: 2 })),
        field("hidden", "ap.hidden", { type: "checkbox" }),
        note(t("noWifiWarn"), "info")] : null),
    isWired() ? null : card(t("wifiSta"), field("staEnable", "sta.enabled", { type: "checkbox", rerender: true }),
      cfg.sta.enabled ? [el("div", { class: "row" }, field("ssid", "sta.ssid", { max: 32 }), field("wifiPassword", "sta.password", { type: "password" }))] : null,
      el("div", { class: "actions" }, el("button", { class: "b", tip: "scanNetworks", disabled: !isAdmin() || S.scan.busy, onclick: scanNetworks }, t("scanNetworks"))), scanResults(),
      el("p", { class: "hint" }, t("scanNote")), note(t("staNote"), "info"),
      cfg.sta.enabled ? backupNetworks() : null));
}

const MAX_BACKUP_NETWORKS = 3;
function backupNetworks() {
  const list = S.cfg.sta.backup;
  return el("div", {}, el("h3", {}, t("backupNetworksTitle")), el("p", { class: "hint" }, t("backupNetworksHint")),
    list.map((network, i) => {
      const base = "sta.backup." + i + ".";
      return el("div", { class: "row" }, field("backupUse", base + "enabled", { type: "checkbox" }), field("ssid", base + "ssid", { max: 32 }), field("wifiPassword", base + "password", { type: "password" }),
        el("button", { class: "b danger", tip: "removeNetwork", disabled: !isAdmin(), onclick: () => { list.splice(i, 1); refreshBar(); render(); } }, t("removeNetwork")));
    }),
    isAdmin() && list.length < MAX_BACKUP_NETWORKS
      ? el("div", { class: "actions" }, el("button", { class: "b", tip: "addBackupNetwork", onclick: () => { list.push({ ssid: "", password: "", enabled: true }); refreshBar(); render(); } }, t("addBackupNetwork")))
      : null);
}

const MAX_BACKUP_BROKERS = 2;
function backupBrokers() {
  const list = S.cfg.mqtt.backup;
  return el("div", {}, el("h3", {}, t("backupBrokersTitle")), el("p", { class: "hint" }, t("backupBrokersHint")),
    list.map((broker, i) => {
      const base = "mqtt.backup." + i + ".";
      return el("div", {}, el("div", { class: "row" }, field("backupBrokerUse", base + "enabled", { type: "checkbox" }), field("brokerUri", base + "uri", { placeholder: "mqtt://192.168.0.180:18883" }),
        el("button", { class: "b danger", tip: "removeNetwork", disabled: !isAdmin(), onclick: () => { list.splice(i, 1); refreshBar(); render(); } }, t("removeNetwork"))),
        el("div", { class: "row" }, field("brokerUser", base + "username"), field("brokerPassword", base + "password", { type: "password", hint: t("passwordHostBound") })));
    }),
    isAdmin() && list.length < MAX_BACKUP_BROKERS
      ? el("div", { class: "actions" }, el("button", { class: "b", tip: "addBackupBroker", onclick: () => { list.push({ uri: "", username: "", password: "", enabled: true }); refreshBar(); render(); } }, t("addBackupBroker")))
      : null);
}

// ---- the question to the server's store of firmware packages (off by default; asked only when the button is pressed, never on a timer) ----------------------------------------

// The settings of the question: the switch, the address of the server and the token of this node (never shown again once stored: the panel only learns that one is set).
function storeSettingsCard() {
  if (!S.cfg || !S.cfg.firmware_store) return null;
  return card(t("storeSettingsTitle"), field("storeCheckEnable", "firmware_store.check", { type: "checkbox", rerender: true }),
    S.cfg.firmware_store.check ? [field("storeUrl", "firmware_store.url", { placeholder: "https://armor.example.org:8443" }),
      field("storeToken", "firmware_store.token", { type: "password" })] : null,
    note(t("storeSettingsNote"), "info"));
}

// What the node found the last time it was asked (kept in its RAM only): from the answer of the button, or from the status the panel already reads.
function storeNotice() { return S.store.notice || (S.status && S.status.firmware_store) || null; }

function storeLine() {
  if (S.store.error) return el("p", { class: "err" }, S.store.error);
  if (S.store.busy) return el("p", { class: "muted" }, t("storeAsking"));
  const n = storeNotice();
  if (!n) return null;
  if (n.state === "newer") return el("p", { class: "msg ok" }, t("storeNewer", n.version));
  if (n.state === "up_to_date") return el("p", { class: "muted" }, t("storeUpToDate"));
  if (n.state === "store_off") return el("p", { class: "muted" }, t("storeStoreOff"));
  if (n.state === "off") return el("p", { class: "muted" }, t("storeOff"));
  if (n.state === "failed") return el("p", { class: "err" }, t("storeFailed", L["storeReason_" + n.reason] ? t("storeReason_" + n.reason) : String(n.reason || "?")));
  return null;
}

async function storeCheck() {
  S.store.busy = true; S.store.error = ""; render();
  // The question runs in the node in a task of its own (a TLS request takes seconds): it is started, and asked about every second or so.
  const start = await api("POST", "store/check", {});
  if (!start.ok) { S.store.busy = false; S.store.error = errorText((start.data && start.data.error) || "network"); render(); return; }
  const poll = async (tries) => {
    const r = await api("GET", "store/check");
    if (r.ok && r.data.asking && tries < 40) { setTimeout(() => poll(tries + 1), 800); return; }
    S.store.busy = false;
    if (r.ok) S.store.notice = r.data; else S.store.error = errorText((r.data && r.data.error) || "network");
    render();
  };
  setTimeout(() => poll(0), 800);
}

function storeCard() {
  return card(t("storeTitle"),
    el("div", { class: "actions" }, el("button", { class: "b", disabled: !isAdmin() || S.store.busy, onclick: storeCheck }, S.store.busy ? t("storeAsking") : t("storeAsk"))),
    storeLine(),
    note(t("storeNote"), "info"));
}

function brokerPage() {
  const cfg = S.cfg, mq = cfg.mqtt;
  return el("div", { class: "grid wide" },
    card(t("brokerTitle"), field("brokerEnable", "mqtt.enabled", { type: "checkbox", rerender: true }),
      mq.enabled ? [field("brokerUri", "mqtt.uri", { placeholder: mq.tls ? "mqtts://192.168.0.180:8883" : "mqtt://192.168.0.180:18883" }),
        el("div", { class: "row" }, field("brokerUser", "mqtt.username"), field("brokerPassword", "mqtt.password", { type: "password", hint: t("passwordHostBound") })),
        el("div", { class: "row" }, field("heartbeat", "mqtt.heartbeat_s", { type: "number", min: 2, max: 300 })),
        field("brokerTls", "mqtt.tls", { type: "checkbox", rerender: true }),
        mq.tls ? [field("brokerCa", "mqtt.ca_pem", { type: "textarea", rows: 8, max: 2048, placeholder: "-----BEGIN CERTIFICATE-----" }),
          isAdmin() ? el("div", { class: "actions" }, el("label", { class: "b", tip: "brokerCaUpload" }, t("brokerCaUpload"), el("input", { type: "file", accept: ".pem,.crt,.cer,.txt,text/plain", hidden: true, onchange: e => { if (e.target.files[0]) loadCaFile(e.target.files[0]); e.target.value = ""; } }))) : null,
          note(t("brokerTlsNote"), "info")] : null,
        backupBrokers()] : null,
      note(t("brokerNote"), "info")),
    storeSettingsCard());
}

// ---- the link to the server, the screen, the sound and the voice -----------------------------------------------------------------------------

// Reads the fingerprint of the certificate the server presents, so the person can compare it with the one the server shows and save it. Nothing is trusted until it is saved.
async function readServerFingerprint() {
  S.busy = true; S.message = { kind: "warn", text: t("working") }; refreshBar();
  const sv = S.cfg.server;
  const r = await api("POST", "server/fingerprint", { host: sv.host, port: sv.port });
  S.busy = false;
  if (r.ok && r.data.cert_sha256) {
    setValue("server.cert_sha256", r.data.cert_sha256);
    S.message = { kind: "warn", text: t("serverFingerprintCheck") };
  } else S.message = { kind: "bad", text: errorText((r.data && r.data.error) || "network") };
  render();
}

function serverPage() {
  const sv = S.cfg.server;
  return el("div", { class: "grid wide" },
    card(t("serverTitle"), field("serverEnable", "server.enabled", { type: "checkbox", rerender: true }),
      sv.enabled ? [
        el("div", { class: "row" }, field("serverHost", "server.host", { max: 64, placeholder: "192.168.0.180" }), field("serverPort", "server.port", { type: "number", min: 1, max: 65535 })),
        field("serverTls", "server.tls", { type: "checkbox", rerender: true }),
        sv.tls ? [field("serverFingerprint", "server.cert_sha256", { max: 95, placeholder: "ab:cd:ef:..." }),
          isAdmin() ? el("div", { class: "actions" }, el("button", { class: "b", tip: "serverFingerprintRead", disabled: S.busy, onclick: readServerFingerprint }, t("serverFingerprintRead"))) : null,
          !sv.cert_sha256 && !sv.cert_pem ? note(t("serverNoPin"), "warn") : null,
          field("serverCert", "server.cert_pem", { type: "textarea", max: 4000, placeholder: "-----BEGIN CERTIFICATE-----" })] : null,
        el("div", { class: "row" }, field("serverUser", "server.user", { max: 48 }), field("serverPassword", "server.password", { type: "password", hint: t("passwordHostBound") })),
        field("serverPoll", "server.poll_s", { type: "number", min: 1, max: 60 }),
        field("serverLive", "server.live_events", { type: "checkbox" }),
        field("publicEnabled", "server.public.enabled", { type: "checkbox", rerender: true }),
        getValue("server.public.enabled") ? [el("div", { class: "row" }, field("publicHost", "server.public.host", { max: 64 }), field("serverPort", "server.public.port", { type: "number", min: 1, max: 65535 })),
          field("serverFingerprint", "server.public.cert_sha256", { max: 95, placeholder: "ab:cd:ef:..." }), field("publicPassword", "server.public.password", { type: "password", hint: t("passwordHostBound") }),
          note(t("publicNote"), "info")] : null] : null,
      S.screen ? linkPill(S.screen.link.state) : null,
      note(t("serverNote"), "info")),
    card(t("controlsTitle"), field("controlsAck", "controls.ack", { type: "select", options: [["pin", t("controlsAckPin")], ["confirm", t("controlsAckConfirm")], ["off", t("controlsAckOff")]] }),
      field("controlsPreflight", "controls.preflight", { type: "checkbox" }), field("controlsBeeps", "controls.countdown_beeps", { type: "checkbox" }),
      field("pinMinutes", "controls.pin_unlock_min", { type: "select", number: true, options: [[1, "1 min"], [5, "5 min"], [60, "60 min"]] }),
      field("pinAttempts", "controls.pin_attempts", { type: "number", min: 3, max: 10 }),
      el("div", { class: "row" }, field("pinLockSeconds", "controls.pin_lock_s", { type: "number", min: 10, max: 3600 }), field("pinLockMaxSeconds", "controls.pin_lock_max_s", { type: "number", min: 10, max: 86400 })),
      note(t("controlsNote"), "info")),
    card(t("panelBatteryTitle"), field("panelBattery", "power.enabled", { type: "checkbox", rerender: true }),
      getValue("power.enabled") ? [el("div", { class: "row" }, field("batteryLow", "power.low_percent", { type: "number", min: 5, max: 50 }), field("batteryCapacity", "power.capacity_mah", { type: "number", min: 100, max: 50000 })),
        field("batteryCalibration", "power.calibration", { type: "number", min: 800, max: 1200 }), field("batteryCurve", "power.curve", { max: 160 })] : null,
      note(t("panelBatteryNote"), "info")),
    card(t("sdTitle"), field("sdEnabled", "card.enabled", { type: "checkbox" }), field("sdPasswords", "card.passwords", { type: "checkbox" }), note(t("sdNote"), "info")),
    card(t("storageTitle"), field("storageEnabled", "storage.enabled", { type: "checkbox", rerender: true }),
      getValue("storage.enabled") ? [field("storageSize", "storage.max_kb", { type: "number", min: 16, max: 4096 }), field("storageKeep", "storage.keep", { type: "number", min: 2, max: 10 }),
        el("div", { class: "actions" }, el("a", { class: "b", href: "api/v1/events-log", download: "panel_events.log" }, t("storageDownload")))] : null,
      note(t("storageNote"), "info")),
    card(t("cameraTitle"), field("cameraEnabled", "camera.enabled", { type: "checkbox", rerender: true }),
      getValue("camera.enabled") ? [field("cameraId", "camera.id", { max: 48, placeholder: "gate-camera" }), field("cameraRefresh", "camera.refresh_s", { type: "number", min: 2, max: 60 })] : null,
      note(t("cameraNote"), "info")));
}

function screenPage() {
  const toneSelect = { type: "select", options: [["auto", t("toneAuto")], ["notice", t("toneNotice")], ["alarm", t("toneAlarm")], ["siren", t("toneSiren")], ["off", t("toneOff")], ["spoken", t("toneSpoken")], ["custom", t("toneCustom")]] };   // the same seven choices for every origin of an alarm
  return el("div", { class: "grid wide" },
    card(t("screenTitle"), el("div", { class: "row" }, field("brightness", "display.brightness", { type: "number", min: 5, max: 100 }), field("sleepAfter", "display.sleep_s", { type: "number", min: 0, max: 3600 })),
      el("div", { class: "row" }, field("nightBrightness", "display.night_brightness", { type: "number", min: 1, max: 100 }), field("nightFrom", "display.night_from", { type: "number", min: 0, max: 23 }), field("nightTo", "display.night_to", { type: "number", min: 0, max: 23 })),
      note(t("screenNote"), "info")),
    card(t("soundTitle"), field("volume", "audio.volume", { type: "number", min: 0, max: 100 }), field("alarmSound", "audio.alarm_sound", { type: "checkbox" }), field("alarmFloor", "audio.min_severity", { type: "select", options: [["warning", t("floorWarning")], ["high", t("floorHigh")], ["critical", t("floorCritical")]] }),
      field("criticalMinVolume", "audio.critical_min_volume", { type: "number", min: 0, max: 100 }), field("micSilentLevel", "audio.mic_silent_level", { type: "number", min: 0, max: 30 }), field("micLoudLevel", "audio.mic_loud_level", { type: "number", min: 50, max: 100 }), field("sirenRepeat", "audio.siren_repeat_s", { type: "number", min: 0, max: 600 }), field("sirenMaxRepeats", "audio.siren_max_repeats", { type: "number", min: 1, max: 100 }),
      field("toneDevice", "audio.tone_by_source.device", toneSelect),
      field("toneSolar", "audio.tone_by_source.solar", toneSelect),
      field("toneElectrical", "audio.tone_by_source.electrical", toneSelect),
      field("toneNetwork", "audio.tone_by_source.network", toneSelect),
      field("toneAlarmPanel", "audio.tone_by_source.alarm", toneSelect),
      field("toneOther", "audio.tone_by_source.other", toneSelect),
      field("clipMaxBytes", "audio.clip_max_bytes", { type: "number", min: 3200, max: 262144 })));
}

function voicePage() {
  const v = S.cfg.voice;
  return el("div", { class: "grid wide" },
    card(t("voiceTitle"), field("voiceEnable", "voice.enabled", { type: "checkbox", rerender: true }),
      v.enabled ? [field("voiceUrl", "voice.url", { max: 160, placeholder: "http://192.168.0.180:18090" }),
        field("voiceToken", "voice.token", { type: "password", hint: t("passwordHostBound") }),
        el("div", { class: "row" }, field("voiceWake", "voice.wake_name", { max: 24 }), field("voiceListen", "voice.listen_s", { type: "number", min: 2, max: 15 })),
        field("voiceWakeWord", "voice.wake_word", { type: "checkbox" }),
        field("voiceWakeLocal", "voice.wake_local", { type: "checkbox" }),
        field("voiceBinary", "voice.binary_turn", { type: "checkbox" }),
        field("voiceEnd", "voice.end_of_speech", { type: "checkbox", rerender: true }),
        v.end_of_speech ? [el("div", { class: "row" }, field("voiceEndSilence", "voice.silence_ms", { type: "number", min: 300, max: 3000 }), field("voiceEndMinSpeech", "voice.min_speech_ms", { type: "number", min: 80, max: 1500 })),
          el("div", { class: "row" }, field("voiceEndLevel", "voice.level_percent", { type: "number", min: 150, max: 1000 }), field("voiceEndMinLevel", "voice.min_level", { type: "number", min: 50, max: 4000 })),
          el("div", { class: "row" }, field("voiceEndLead", "voice.lead_ms", { type: "number", min: 1000, max: 15000 }), field("voiceEndCalibrate", "voice.calibrate_ms", { type: "number", min: 100, max: 1000 })),
          note(t("voiceEndNote"), "info")] : null] : null,
      S.screen ? el("p", { class: "muted" }, t("vs_" + S.screen.voice.state)) : null,
      note(t("voiceNote"), "info")));
}

// ---- users and system ------------------------------------------------------------------------------------------------------------------

const usersMessage = { text: "", kind: "" };
async function usersAction(promise, done) {
  const r = await promise;
  usersMessage.text = r.ok ? (done || t("saved")) : errorText(r.data.error); usersMessage.kind = r.ok ? "ok" : "bad";
  const list = await api("GET", "users");
  if (list.ok) S.users = list.data;
  render();
  return r;
}

function usersPage() {
  const form = { name: "", password: "", role: "viewer" }, mine = { current: "", password: "" };
  const rows = S.users.map(u => {
    const pw = el("input", { type: "password", placeholder: t("newPassword"), autocomplete: "new-password" });
    return el("tr", {}, el("td", {}, u.name, u.name === S.session.user ? el("span", { class: "hint" }, " (" + t("you") + ")") : null),
      el("td", {}, el("select", { onchange: e => usersAction(api("PUT", "users/" + u.name, { role: e.target.value })) },
        [["admin", t("roleAdmin")], ["viewer", t("roleViewer")]].map(([v, text]) => el("option", { value: v, selected: u.role === v }, text)))),
      el("td", {}, eyeRow(pw)), el("td", { class: "actions" }, el("button", { class: "b", onclick: () => usersAction(api("PUT", "users/" + u.name, { password: pw.value })) }, t("setPassword")),
        el("button", { class: "b danger", onclick: () => confirm(t("confirmAsk")) && usersAction(api("DELETE", "users/" + u.name)) }, t("delete"))));
  });
  return el("div", { class: "grid wide" },
    isAdmin() ? card(t("usersTitle"), el("div", { class: "scroll" }, el("table", {}, el("thead", {}, el("tr", {}, el("th", {}, t("user")), el("th", {}, t("role")), el("th", {}, t("newPassword")), el("th", {}))), el("tbody", {}, rows))),
      el("h3", {}, t("addUser")),
      el("div", { class: "row" }, el("label", { class: "field" }, el("span", {}, t("user")), el("input", { oninput: e => { form.name = e.target.value; } })),
        el("label", { class: "field" }, el("span", {}, t("newPassword")), eyeRow(el("input", { type: "password", autocomplete: "new-password", oninput: e => { form.password = e.target.value; } }))),
        el("label", { class: "field" }, el("span", {}, t("role")), el("select", { onchange: e => { form.role = e.target.value; } }, [["viewer", t("roleViewer")], ["admin", t("roleAdmin")]].map(([v, text]) => el("option", { value: v }, text))))),
      el("div", { class: "actions" }, el("button", { class: "b primary", onclick: () => usersAction(api("POST", "users", form)) }, t("add"))),
      usersMessage.text ? el("p", { class: usersMessage.kind === "ok" ? "hint" : "err" }, usersMessage.text) : null) : null,
    card(t("myAccount"),
      el("label", { class: "field" }, el("span", {}, t("currentPassword")), eyeRow(el("input", { type: "password", autocomplete: "current-password", oninput: e => { mine.current = e.target.value; } }))),
      el("label", { class: "field" }, el("span", {}, t("newPassword")), eyeRow(el("input", { type: "password", autocomplete: "new-password", oninput: e => { mine.password = e.target.value; } }))),
      el("div", { class: "actions" }, el("button", { class: "b primary", onclick: async () => {
        const r = await api("PUT", "account", mine);
        if (r.ok) { alert(t("passwordChanged")); S.session.authenticated = false; start(); } else { usersMessage.text = errorText(r.data.error); usersMessage.kind = "bad"; render(); }
      } }, t("changePassword"))), !isAdmin() && usersMessage.text ? el("p", { class: "err" }, usersMessage.text) : null));
}

async function uploadFirmware(file, signatureFile, progressBar, label, done) {
  const security = (S.cfg && S.cfg.security) || {};
  let password = "", signature = "";
  if (signatureFile) signature = (await signatureFile.text()).trim();
  else if (security.ota_require_sig !== false) { done({ ok: false, error: "signature_needed" }); return; }
  if (security.sensitive_lock !== false) {
    if (location.protocol !== "https:") { done({ ok: false, error: "https_required" }); return; }
    password = await askPassword();
    if (!password) { done({ ok: false, error: "password_required" }); return; }
  }
  const request = new XMLHttpRequest();
  request.open("POST", "api/v1/ota");
  request.setRequestHeader("X-Requested-With", "armor");
  if (password) request.setRequestHeader("X-Armor-Password", encodeURIComponent(password));
  if (signature) request.setRequestHeader("X-Armor-Signature", signature);
  request.upload.onprogress = e => { if (e.lengthComputable) { const pct = Math.round(e.loaded * 100 / e.total); progressBar.style.width = pct + "%"; label.textContent = t("uploading", pct); } };
  request.onload = () => {
    let data = {};
    try { data = JSON.parse(request.responseText); } catch (error) { /* keep {} */ }
    done(request.status === 200 ? { ok: true, version: data.version } : { ok: false, error: data.error || "network" });
  };
  request.onerror = () => done({ ok: false, error: "network" });
  request.send(file);
}

async function githubCheck() {
  S.github.busy = true; S.github.error = ""; render();
  // The look for a release is done by the node in a task of its own: it is started, and asked about every second or so.
  const start = await api("POST", "ota/check", {});
  if (!start.ok) { S.github.busy = false; S.github.checked = true; S.github.available = false; S.github.error = errorText((start.data && start.data.error) || "network"); render(); return; }
  const poll = async (tries) => {
    const r = await api("GET", "ota/check");
    if (r.ok && r.data.state === "checking" && tries < 40) { setTimeout(() => poll(tries + 1), 800); return; }
    S.github.busy = false;
    if (r.ok && r.data.ok) { S.github.checked = true; S.github.available = r.data.update_available; S.github.latest = r.data.latest_version; }
    else { S.github.checked = true; S.github.available = false; S.github.error = errorText((r.data && r.data.error) || "network"); }
    render();
  };
  setTimeout(() => poll(0), 800);
}
// The install runs in the node (a task of its own): this starts it and asks, twice a second, how far it is - the bar of the file upload, for the download.
async function githubInstall() {
  S.github.installing = true; S.github.error = ""; S.github.state = "downloading"; S.github.pct = 0; render();
  const r = await api("POST", "ota/install");
  if (!r.ok) { S.github.installing = false; S.github.error = errorText(r.data.error); render(); return; }
  const restarted = () => { S.rebooting = true; render(); setTimeout(() => { const wait = async () => { const q = await api("GET", "session"); if (q.ok) location.reload(); else setTimeout(wait, 2000); }; wait(); }, 6000); };
  const poll = async () => {
    const q = await api("GET", "ota/progress");
    if (!q.ok) { restarted(); return; }   // the node is already restarting into the new version
    const d = q.data;
    S.github.state = d.state;
    S.github.pct = d.total ? Math.round(d.got * 100 / d.total) : 0;
    if (d.state === "done") { restarted(); return; }
    if (d.state === "failed") { S.github.installing = false; S.github.error = errorText(d.error); render(); return; }
    render(); setTimeout(poll, 500);
  };
  setTimeout(poll, 500);
}

// The emblem of the family, as on the screen and on the banners: built node by node.
function emblem(size) {
  const make = (tag, attributes) => {
    const node = document.createElementNS ? document.createElementNS("http://www.w3.org/2000/svg", tag) : document.createElement(tag);
    for (const [name, value] of Object.entries(attributes)) node.setAttribute(name, value);
    return node;
  };
  const green = "#00FF88";
  const svg = make("svg", { viewBox: "-96 -96 192 192", width: String(size), height: String(size), role: "img", "aria-label": "A.R.M.O.R." });
  svg.append(make("circle", { r: "92", fill: "none", stroke: green, "stroke-opacity": ".4", "stroke-width": "3", "stroke-dasharray": "14,9" }),
    make("circle", { r: "82", fill: "none", stroke: "#00E5FF", "stroke-opacity": ".45", "stroke-width": "2", "stroke-dasharray": "6,8" }),
    make("circle", { r: "70", fill: "#141A22", stroke: green, "stroke-width": "3" }),
    make("polygon", { points: "0,-58 50,-29 50,29 0,58 -50,29 -50,-29", fill: "none", stroke: "#00E5FF", "stroke-opacity": ".6", "stroke-width": "2", "stroke-dasharray": "12,6" }),
    make("path", { d: "M0,-48 L38,-30 V10 L33,24 L22,36 L0,48 L-22,36 L-33,24 L-38,10 V-30 Z", fill: "#07090C", stroke: green, "stroke-width": "4", "stroke-linejoin": "round" }),
    make("path", { d: "M0,0 L0,-30 A30,30 0 0 1 23.6,-18.5 Z", fill: green, "fill-opacity": ".4" }),
    make("path", { d: "M-50,0 H-26 M26,0 H50 M0,-50 V-26 M0,26 V50", stroke: green, "stroke-width": "3" }),
    make("circle", { r: "4", fill: "#FFFFFF" }));
  return svg;
}

function aboutPage() {
  const s = S.status;
  return el("div", { class: "grid wide" },
    card(null,
      el("p", { class: "eyebrow" }, "AUTONOMOUS RADAR & MULTIMODAL OBSERVATION RANGE"),
      emblem(160),
      el("h2", {}, "A.R.M.O.R. HMI"),
      el("p", {}, t("aboutDescription")),
      kv([[t("nodeId"), s ? s.node_id : "—"], [t("nodeName"), s ? s.name : "—"], [t("firmware"), s ? s.version : "—"],
        [t("author"), "JuanenRac · Electro Hobby 3D"], [t("license"), "GPL-3.0-or-later"]]),
      el("p", { class: "muted mono" }, "github.com/JuanenRac/ARMOR-NODE-HMI")));
}

const HELP_TOPICS = ["overview", "server", "screen", "voice", "network", "setup", "wifi", "broker", "users", "update"];
let helpTopic = "overview";
function helpPage() {
  const paragraphs = t("help_" + helpTopic + "_text").split("\n\n");
  return el("div", { class: "help" },
    el("div", { class: "help-nav" }, HELP_TOPICS.map(topic => el("button", { class: topic === helpTopic ? "active" : "", onclick: () => { helpTopic = topic; render(); } }, t("navHelpTab_" + topic)))),
    card(t("help_" + helpTopic + "_title"), ...paragraphs.map(p => el("p", {}, p))));
}

// The two firmware slots and the switch between them: the node boots the other one at the next restart.
function slotCard() {
  const parts = ((S.status && S.status.flash && S.status.flash.partitions) || []).filter(p => p.app);
  const other = parts.find(p => !p.running);
  const running = parts.find(p => p.running);
  const usable = !!(other && other.used);
  const result = el("p", { class: "muted" });
  return card(t("slotsTitle"), el("p", { class: "muted" }, t("slotsHelp")),
    kv(parts.map(p => [p.label, p.used ? "v" + p.version + (p.running ? " · " + t("slotRunning") : p.next_boot ? " · " + t("slotNextBoot") : "") : t("slotEmpty")])), result,
    el("div", { class: "actions" }, el("button", { class: "b danger", disabled: !isAdmin() || !usable, onclick: async () => {
      if (!usable || !confirm(t("switchAsk", other.label, other.version))) return;
      const r = await api("POST", "ota/switch", {});
      if (!r.ok) { result.textContent = errorText(r.data.error); result.className = "err"; return; }
      S.rebooting = true; render();
      const wait = async () => { const q = await api("GET", "session"); if (q.ok) location.reload(); else setTimeout(wait, 2000); };
      setTimeout(wait, 4000);
    } }, usable ? t("switchSlot", other.label) : t("switchSlotNone")),
    el("button", { class: "b", disabled: !isAdmin() || !running, onclick: async () => {
      if (!running || !confirm(t("copyAsk", running.label, running.version, other ? other.label : ""))) return;
      const start = await api("POST", "ota/copy", {});
      if (!start.ok) { result.textContent = errorText(start.data.error); result.className = "err"; return; }
      result.className = "muted";
      const follow = async () => {
        const q = await api("GET", "ota/copy");
        if (!q.ok) { result.textContent = errorText(q.data.error); result.className = "err"; return; }
        const d = q.data;
        if (d.state === "copying") { result.textContent = t("copyRunning", d.total ? Math.round(d.done * 100 / d.total) : 0); setTimeout(follow, 700); return; }
        if (d.state === "done") { result.textContent = t("copyDone", d.version || ""); await refreshLive(); render(); return; }
        result.textContent = errorText(d.error || "unknown"); result.className = "err";
      };
      result.textContent = t("copyRunning", 0);
      setTimeout(follow, 700);
    } }, t("copySlot", running ? running.label : "", other ? other.label : ""))));
}

// Copies text to the clipboard. navigator.clipboard only exists on a secure page (HTTPS), and the panel is often opened over plain HTTP, so
// there is a fallback through a hidden text area. The button says what happened for a moment.
function copyText(text, button) {
  const done = ok => {
    const note = button.querySelector(".copy-note");
    if (note) { note.textContent = ok ? t("copied") : t("copyFailed"); button.classList.toggle("bad", !ok); setTimeout(() => { note.textContent = ""; button.classList.remove("bad"); }, 1800); return; }
    const label = button.textContent; button.textContent = ok ? t("copied") : t("copyFailed"); setTimeout(() => { button.textContent = label; }, 1500);
  };
  const fallback = () => {
    const area = el("textarea", { style: "position:fixed;left:-1000px;top:0" }); area.value = text;
    document.body.appendChild(area); area.select();
    let ok = false;
    try { ok = document.execCommand("copy"); } catch (error) { ok = false; }
    area.remove(); done(ok);
  };
  if (navigator.clipboard && window.isSecureContext) navigator.clipboard.writeText(text).then(() => done(true), fallback); else fallback();
}

// The copy button of a log: a small icon (no words), "Copied" next to it for a moment.
function copyButton(getText) {
  const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
  svg.setAttribute("viewBox", "0 0 24 24"); svg.setAttribute("width", "16"); svg.setAttribute("height", "16"); svg.setAttribute("aria-hidden", "true");
  svg.setAttribute("fill", "none"); svg.setAttribute("stroke", "currentColor"); svg.setAttribute("stroke-width", "1.8"); svg.setAttribute("stroke-linecap", "round"); svg.setAttribute("stroke-linejoin", "round");
  svg.innerHTML = '<rect x="8" y="8" width="12" height="12" rx="2"></rect><path d="M16 8V6a2 2 0 0 0-2-2H6a2 2 0 0 0-2 2v8a2 2 0 0 0 2 2h2"></path>';
  const note = el("span", { class: "copy-note", role: "status" });
  const button = el("button", { class: "b copy-btn", type: "button", tip: "copyLog", "aria-label": t("copyLog"), onclick: e => copyText(getText(), e.currentTarget) }, svg, note);
  return button;
}

// The core dump of the last crash: an administrator looks for it, downloads it or erases it (the node refuses anyone else).
function coredumpCard() {
  const result = el("p", { class: "muted", role: "status" });
  const actions = el("div", { class: "actions" });
  const look = async () => {
    const r = await api("GET", "coredump/info");
    actions.textContent = "";
    actions.appendChild(el("button", { class: "b", disabled: !isAdmin(), onclick: look }, t("coredumpCheck")));
    if (!r.ok) { result.textContent = errorText(r.data.error); result.className = "err"; return; }
    if (!r.data.present) { result.textContent = t("coredumpNone"); result.className = "muted"; return; }
    const sum = r.data.summary || {};
    result.textContent = t("coredumpFound", r.data.size, sum.task || "?", sum.pc || "?"); result.className = "muted";
    actions.appendChild(el("a", { class: "b", href: "api/v1/coredump", download: "coredump.bin" }, t("coredumpDownload")));
    actions.appendChild(el("button", { class: "b danger", onclick: async () => {
      if (!confirm(t("confirmAsk"))) return;
      const e = await api("POST", "coredump/erase", {});
      result.textContent = e.ok ? t("coredumpErased") : errorText(e.data.error); result.className = e.ok ? "muted" : "err";
      if (e.ok) actions.textContent = "";
    } }, t("coredumpErase")));
  };
  actions.appendChild(el("button", { class: "b", disabled: !isAdmin(), onclick: look }, t("coredumpCheck")));
  return card(t("coredumpTitle"), el("p", { class: "muted" }, t("coredumpHelp")), actions, result);
}

function updatePage() {
  const s = S.status;
  const progress = el("i"), label = el("p", { class: "muted" }), file = el("input", { type: "file", accept: ".bin" }), signature = el("input", { type: "file", accept: ".sig2" });
  const logBox = el("pre", { class: "log", id: "log-box" }, S.log.text);
  const confirmBox = el("input", { placeholder: "RESET" });
  const result = el("p", { class: "muted" });
  return el("div", { class: "grid wide" },
    card(t("updateTitle"), s ? kv([[t("firmware"), s.version], [t("slot"), s.partition]]) : null, el("p", { class: "muted" }, t("updateHelp")),
      el("label", { class: "field" }, el("span", {}, t("chooseFile")), file), el("label", { class: "field" }, el("span", {}, t("signatureFile")), signature), el("div", { class: "progress" }, progress), label, result,
      el("div", { class: "actions" }, el("button", { class: "b primary", disabled: !isAdmin(), onclick: () => {
        if (!file.files[0]) return;
        uploadFirmware(file.files[0], signature.files[0], progress, label, r => {
          if (r.ok) { result.textContent = t("updateDone", r.version); S.rebooting = true; render(); setTimeout(() => { const wait = async () => { const q = await api("GET", "session"); if (q.ok) location.reload(); else setTimeout(wait, 2000); }; wait(); }, 6000); }
          else { result.textContent = errorText(r.error); result.className = "err"; }
        });
      } }, t("upload")))),
    slotCard(),
    storeCard(),
    card(t("githubUpdateTitle"),
      el("div", { class: "actions" }, el("button", { class: "b", tip: "checkGithub", disabled: !isAdmin() || S.github.busy, onclick: githubCheck }, S.github.busy ? t("checking") : t("checkGithub"))),
      S.github.checked && !S.github.error ? el("p", { class: "muted" }, S.github.available ? t("githubAvailable", S.github.latest) : t("githubUpToDate")) : null,
      S.github.error ? el("p", { class: "err" }, S.github.error) : null,
      S.github.available ? el("div", { class: "actions" }, el("button", { class: "b danger", disabled: !isAdmin() || S.github.installing, onclick: githubInstall }, S.github.installing ? t("installing") : t("installUpdate"))) : null,
      S.github.installing ? el("div", { class: "progress" }, el("i", { style: "width:" + S.github.pct + "%" })) : null,
      S.github.installing ? el("p", { class: "muted" }, S.github.state === "verifying" ? t("githubVerifying") : t("githubDownloading", S.github.pct)) : null,
      note(t("githubUpdateNote"), "info")),
    card(t("maintenance"), el("div", { class: "actions" }, el("button", { class: "b", tip: "rebootNode", disabled: !isAdmin(), onclick: () => confirm(t("confirmAsk")) && reboot() }, t("rebootNode"))),
      el("h3", {}, t("factoryTitle")), el("p", { class: "muted" }, t("factoryHelp")),
      el("div", { class: "actions" }, confirmBox, el("button", { class: "b danger", disabled: !isAdmin(), onclick: async () => {
        const r = await api("POST", "factory-reset", { confirm: confirmBox.value });
        if (r.ok) { S.rebooting = true; render(); setTimeout(() => location.reload(), 6000); } else alert(errorText(r.data.error));
      } }, t("factoryTitle")))),
    coredumpCard(),
    card(t("logTitle"), logBox, el("div", { class: "actions" }, el("button", { class: "b", onclick: async () => { S.log = { next: 0, text: "" }; await refreshLog(); } }, t("refresh")),
      copyButton(() => S.log.text))));
}

// ---- data, polling and the shell -------------------------------------------------------------------------------------------------------

async function setClockFromBrowser() {
  const r = await api("POST", "time", { epoch: Math.floor(Date.now() / 1000) });
  S.message = r.ok ? { kind: "ok", text: t("timeSetOk") } : { kind: "err", text: errorText(r.data.error) };
  await refreshLive(); render();
}

async function refreshLive() {
  const [status, screen] = await Promise.all([api("GET", "status"), api("GET", "screen")]);
  if (status.ok) S.status = status.data;
  if (screen.ok) S.screen = screen.data;
  // two reads in a row without an answer: what the page shows is old, and it says so
  S.misses = status.ok && screen.ok ? 0 : (S.misses || 0) + 1;
}

async function refreshLog() {
  const r = await api("GET", "log?from=" + S.log.next);
  if (!r.ok) return;
  S.log.text = (S.log.text + r.data.text).slice(-24000); S.log.next = r.data.next;
  const box = document.getElementById("log-box");
  if (box) { const bottom = box.scrollTop + box.clientHeight >= box.scrollHeight - 30; box.textContent = S.log.text; if (bottom) box.scrollTop = box.scrollHeight; }
}

let pollTimer = null;
async function poll() {
  if (!S.session || !S.session.authenticated || S.rebooting) return;
  await refreshLive();
  if (S.page === "overview") render(false);
  else if (S.page === "update") await refreshLog();
  updatePills();
}

function updatePills() {
  const box = document.getElementById("pills");
  if (!box || !S.status) return;
  const s = S.status, n = s.network;
  box.replaceChildren(...[
    S.misses >= 2 ? el("span", { class: "pill bad" }, t("staleData")) : null,
    el("span", { class: "pill " + (n.has_ip ? "ok" : "bad") }, n.has_ip ? n.ip : t("linkDown")),
    s.mqtt.enabled ? el("span", { class: "pill " + (s.mqtt.connected ? "ok" : "warn") }, "MQTT " + (s.mqtt.connected ? t("connected") : t("notConnected"))) : null,
    n.ap_active ? el("span", { class: "pill" }, "AP " + n.ap_clients) : null,
    el("span", { class: "pill" }, "v" + s.version)].filter(Boolean));
}

function shell(content) {
  const groups = [...new Set(PAGES.map(p => p.group))];
  const nav = el("nav", { class: "nav" }, groups.map(g => [el("div", { class: "nav-title" }, t(g)),
    PAGES.filter(p => p.group === g).map(p => el("button", { class: p.id === S.page ? "active" : "", tip: p.label, onclick: () => go(p.id) }, el("span", { class: "ico" }, p.icon), t(p.label)))]));
  const langSelect = el("select", { "aria-label": t("language"), onchange: e => { lang = Number(e.target.value); try { localStorage.setItem("armor_lang", LANGS[lang][0]); } catch (error) { /* ignore */ } document.documentElement.lang = LANGS[lang][0]; persistLanguage(); render(); } },
    LANGS.map((l, i) => el("option", { value: String(i), selected: i === lang }, l[1])));
  const page = PAGES.find(p => p.id === S.page);
  barNode = el("div", { class: "bar", hidden: true });
  const view = el("div", { class: "shell" },
    el("aside", { class: "side" }, el("div", { class: "brand" }, emblem(40), el("div", {}, el("strong", {}, "A.R.M.O.R."), el("small", {}, S.session.node_id))), nav,
      el("div", { class: "side-foot" }, el("div", {}, el("span", { class: "dot " + (S.status && S.status.network.has_ip ? "ok" : "bad") }), S.session.user + " · " + (S.session.role === "admin" ? t("roleAdmin") : t("roleViewer"))),
        langSelect, el("button", { class: "b", tip: "signOut", onclick: async () => { await api("POST", "logout", {}); S.session.authenticated = false; start(); } }, t("signOut")))),
    el("main", {}, el("header", { class: "top" }, el("div", {}, el("p", { class: "eyebrow" }, t(page.group)), el("h1", {}, t(page.label))), el("div", { class: "pills", id: "pills" })), S.session.edit === false ? el("p", { class: "note" }, t("readOnly")) : null, content),
    barNode);
  return view;
}

function go(id) { S.page = id; S.message = S.message && S.message.kind === "ok" ? null : S.message; location.hash = "#/" + id; }

function render(full = true) {
  if (S.rebooting) { $app.replaceChildren(el("div", { class: "center" }, el("div", { class: "login" }, el("h1", {}, t("restarting")), el("p", { class: "muted" }, t("loading"))))); return; }
  if (!S.session || S.session.setup) { $app.replaceChildren(S.session && S.session.setup_on_screen ? setupOnScreen() : setupScreen()); return; }
  if (!S.session.authenticated) { $app.replaceChildren(loginScreen()); return; }
  if (!S.cfg) { $app.replaceChildren(el("p", { class: "muted" }, t("loading"))); return; }
  const focus = document.activeElement && document.activeElement.tagName === "INPUT" && !full;
  if (focus) return;
  let content;
  switch (S.page) {
    case "network": content = networkPage(); break;
    case "setup": content = setupPage(); break;
    case "wifi": content = wifiPage(); break;
    case "broker": content = brokerPage(); break;
    case "server": content = serverPage(); break;
    case "screen": content = screenPage(); break;
    case "voice": content = voicePage(); break;
    case "users": content = usersPage(); break;
    case "update": content = updatePage(); break;
    case "help": content = helpPage(); break;
    case "about": content = aboutPage(); break;
    default: content = overviewPage();
  }
  $app.replaceChildren(shell(content));
  updatePills();
  refreshBar();
}

// ---- login and set-up screens -----------------------------------------------------------------------------------------------------------


// An eye beside a password input: it shows what was typed and hides it again, and its label always says what the next press does. Every password, token and key
// field of the panel goes through it (tools/check_password_eye.py fails the build when one does not).
function eyeRow(input) {
  const toggle = el("button", { type: "button", class: "eye-toggle", "aria-label": t("showPassword"), title: t("showPassword"), "aria-pressed": "false" }, "👁");
  toggle.addEventListener("click", () => {
    const hidden = input.type === "password";
    const label = t(hidden ? "hidePassword" : "showPassword");
    input.type = hidden ? "text" : "password";
    toggle.textContent = hidden ? "🙈" : "👁";
    toggle.setAttribute("aria-label", label);
    toggle.setAttribute("aria-pressed", hidden ? "true" : "false");
    toggle.title = label;
  });
  return el("div", { class: "password-row" }, input, toggle);
}

// A password field with an eye to show what was typed - the login and set-up screens are the one place a mistyped password locks
// someone out with no other field to cross-check it against.
function passwordField(labelKey, inputAttrs) {
  const input = el("input", Object.assign({ type: "password" }, inputAttrs));
  return el("label", { class: "field" }, el("span", {}, t(labelKey)), eyeRow(input));
}

function langPicker() {
  return el("select", { "aria-label": t("language"), onchange: e => { lang = Number(e.target.value); try { localStorage.setItem("armor_lang", LANGS[lang][0]); } catch (error) { /* ignore */ } render(); } },
    LANGS.map((l, i) => el("option", { value: String(i), selected: i === lang }, l[1])));
}

// The panel remembers, if asked, only the user name of the person (never the password: that belongs to the browser's own password manager).
const REMEMBER_USER_KEY = "armor_remember_user";
function rememberedUser() { try { return localStorage.getItem(REMEMBER_USER_KEY) || ""; } catch (error) { return ""; } }
function rememberUserName(on, user) { try { if (on && user) localStorage.setItem(REMEMBER_USER_KEY, user); else localStorage.removeItem(REMEMBER_USER_KEY); } catch (error) { /* storage may be blocked: the panel works without it */ } }

// What is typed on the sign-in and set-up screens lives outside the screens: choosing another language draws them again, and nothing typed may be lost.
// It is only in memory, and it is emptied as soon as the node has taken it.
const LOGIN = { user: null, password: "", remember: false, keepUser: false };
const SETUP = { code: "", user: "admin", password: "", language: "", wifi_ssid: "", wifi_password: "", ip: { dhcp: true, address: "", netmask: "255.255.255.0", gateway: "", dns1: "", dns2: "" } };

function loginScreen() {
  if (LOGIN.user === null) { LOGIN.user = rememberedUser(); LOGIN.keepUser = LOGIN.user !== ""; }
  const form = LOGIN;
  const message = el("p", { class: "err" });
  const submit = async e => {
    e.preventDefault();
    const r = await api("POST", "login", { user: form.user, password: form.password, remember: form.remember });
    if (r.ok) { rememberUserName(form.keepUser, form.user.trim()); form.user = null; form.password = ""; form.remember = false; await start(); return; }
    message.textContent = r.data.error === "too_many_attempts" && r.data.wait_s ? errorText("too_many_attempts") + " (" + r.data.wait_s + " s)" : errorText(r.data.error);
  };
  return el("div", { class: "center" }, el("form", { class: "login", id: "login-form", name: "login", method: "post", action: "#", onsubmit: submit },
    el("div", { class: "brand" }, emblem(40), el("div", {}, el("strong", {}, "A.R.M.O.R."), el("small", {}, S.session.node_id))), el("h1", {}, t("signIn")),
    el("label", { class: "field" }, el("span", {}, t("user")), el("input", { id: "login-user", name: "username", value: form.user, autocomplete: "username", autocapitalize: "none", spellcheck: false, autofocus: true, required: true, oninput: e => { form.user = e.target.value; } })),
    passwordField("password", { id: "login-password", name: "password", value: form.password, autocomplete: "current-password", required: true, oninput: e => { form.password = e.target.value; } }),
    el("label", { class: "check" }, el("input", { type: "checkbox", id: "login-remember-user", name: "remember_user", checked: form.keepUser, onchange: e => { form.keepUser = e.target.checked; if (!form.keepUser) rememberUserName(false, ""); } }), t("rememberUser")),
    el("label", { class: "check" }, el("input", { type: "checkbox", id: "login-remember", name: "remember", checked: form.remember, onchange: e => { form.remember = e.target.checked; } }), t("rememberMe")),
    el("small", { class: "muted" }, t("loginNote")),
    message, el("button", { class: "b primary", type: "submit" }, t("signIn")), langPicker()));
}

// The address the node takes on the connection it will use: automatic unless the person types a fixed one here, on the first screen.
function setupAddress(form) {
  const ip = form.ip;
  const input = name => el("label", { class: "field" }, el("span", {}, t(name)), el("input", { id: "setup-ip-" + name, value: ip[name], autocomplete: "off", maxLength: 15, oninput: e => { ip[name] = e.target.value.trim(); } }));
  return [el("h3", {}, t("addressTitle")), el("p", { class: "hint" }, t("setupIpHelp")),
    el("label", { class: "check" }, el("input", { id: "setup-dhcp", type: "checkbox", checked: ip.dhcp, onchange: e => { ip.dhcp = e.target.checked; render(); } }), t("dhcp")),
    ip.dhcp ? null : ["address", "netmask", "gateway", "dns1", "dns2"].map(input)];
}

// A panel with no user yet: the account is made on its screen, not here.
function setupOnScreen() {
  return el("div", { class: "center" }, el("div", { class: "login" },
    el("div", { class: "brand" }, emblem(40), el("div", {}, el("strong", {}, "A.R.M.O.R."), el("small", {}, S.session.node_id))), el("h1", {}, t("setupTitle")),
    el("p", { class: "muted" }, t("setupOnScreen")), langPicker()));
}

function setupScreen() {
  const form = SETUP;
  const message = el("p", { class: "err" });
  const submit = async e => {
    e.preventDefault();
    form.language = LANGS[lang][0];
    const r = await api("POST", "setup", form);
    if (r.ok) { form.password = ""; form.wifi_password = ""; S.rebooting = true; render(); setTimeout(() => { const wait = async () => { const q = await api("GET", "session"); if (q.ok) location.reload(); else setTimeout(wait, 2000); }; wait(); }, 6000); return; }
    const refused = (r.data.problems || []).map(p => p.path.startsWith("ip.") ? t(p.path.slice(3)) : p.path);
    message.textContent = errorText(r.data.error) + (refused.length ? " (" + refused.join(", ") + ")" : "");
  };
  return el("div", { class: "center" }, el("form", { class: "login", onsubmit: submit },
    el("div", { class: "brand" }, emblem(40), el("div", {}, el("strong", {}, "A.R.M.O.R."), el("small", {}, S.session.node_id))), el("h1", {}, t("setupTitle")),
    el("p", { class: "muted" }, t("setupIntro")), S.session.setup_ssid ? el("p", { class: "hint" }, t("setupWifi") + ": " + S.session.setup_ssid) : null,
    S.session.mac ? el("p", { class: "hint mono" }, t("mac") + ": " + S.session.mac) : null,
    el("label", { class: "field" }, el("span", {}, t("setupCode")), el("input", { id: "setup-code", value: form.code, autocomplete: "off", autocapitalize: "characters", oninput: e => { form.code = e.target.value.trim().toUpperCase(); } })),
    el("label", { class: "field" }, el("span", {}, t("adminName")), el("input", { id: "setup-user", name: "username", value: form.user, autocomplete: "username", oninput: e => { form.user = e.target.value; } })),
    passwordField("newPassword", { id: "setup-password", name: "password", value: form.password, autocomplete: "new-password", oninput: e => { form.password = e.target.value; } }),
    ...([
      el("h3", {}, t(hasEthernet() ? "setupWifiOptionalTitle" : "setupWifiTitle")), el("p", { class: "hint" }, t(hasEthernet() ? "setupWifiOptionalHelp" : "setupWifiHelp")),
      el("label", { class: "field" }, el("span", {}, t("ssid")), el("input", { id: "setup-ssid", value: form.wifi_ssid, autocomplete: "off", maxLength: 32, oninput: e => { form.wifi_ssid = e.target.value; } })),
      passwordField("wifiPassword", { id: "setup-wifi-password", value: form.wifi_password, autocomplete: "off", oninput: e => { form.wifi_password = e.target.value; } })]),
    ...setupAddress(form),
    message, el("button", { class: "b primary", type: "submit" }, t("createAdmin")), langPicker()));
}

// ---- start ---------------------------------------------------------------------------------------------------------------------------------

async function start() {
  const r = await api("GET", "session");
  if (!r.ok) { $app.replaceChildren(el("div", { class: "center" }, el("p", { class: "note bad" }, t("unreachable")))); setTimeout(start, 3000); return; }
  S.session = r.data;
  pickLanguage(S.session.language);
  if (S.session.authenticated) {
    await loadConfig();
    await refreshLive();
    const users = isAdmin() ? await api("GET", "users") : null;
    if (users && users.ok) S.users = users.data;
    S.page = (location.hash.replace("#/", "") || "overview");
    if (!PAGES.some(p => p.id === S.page)) S.page = "overview";
    if (S.page === "update") await refreshLog();
  }
  render();
  clearInterval(pollTimer);
  pollTimer = setInterval(poll, 3000);
}

window.addEventListener("hashchange", () => {
  const id = location.hash.replace("#/", "");
  if (PAGES.some(p => p.id === id) && S.session && S.session.authenticated) { S.page = id; if (id === "update") refreshLog(); render(); }
});
start();
