// The browser only sends pilot input and draws what the backend returns.
import * as THREE from './vendor/three.module.js';
import { sfx, sound } from './audio.js';
import { createLog } from './log.js';
import { createBench } from './bench.js';
import { CONTRACTS, JOBS_READY, contractById, hasJob, settle, usd } from './missions.js';

const $ = (id) => document.getElementById(id);
const log = createLog();
// Record an event in the mission log. origin: 'operator' (player or judges) or 'telemetry' (a change the flight computer reported).
function ev(origin, type, text) { if (origin === 'operator' && inMenu) return; log.event(origin, type, text, window.srState ? window.srState.t : 0, performance.now()); }
const PORT_Y = -3;                                  // same as backend/common/core.h
// backend (up, forward, right) -> screen (x right, y up, z towards the viewer)
const v3 = (p, out = new THREE.Vector3()) => out.set(p[2], p[0], -p[1]);

// ---------- link ----------
const keys = new Set();
const USED = ['KeyW', 'KeyA', 'KeyS', 'KeyD', 'KeyF', 'KeyR', 'ArrowUp', 'ArrowDown', 'ArrowLeft', 'ArrowRight', 'Space', 'Digit1', 'Digit2', 'Digit3', 'KeyK', 'KeyO', 'KeyP', 'KeyV', 'KeyT', 'KeyC', 'KeyG', 'KeyM', 'KeyN', 'KeyL', 'KeyB', 'KeyH', 'Escape'];
let ws, seq = 0, level = 1, state = null, lastMsg = 0;
let stale = false;                                   // a restart was asked for; ignore the old docked state until the world resets
let burn = false, jobDoneAt = 0, lastJob = 0, jobFailLogged = false;     // burn: ask the flight computer to run the service job
let flat = false, stressUntil = 0, stressMode = 0, restart = false, dockedAt = 0;
let repairStepPending = false, repairAuto = false;

function chaos(n) { if (ws && ws.readyState === 1) { ws.send(`X ${n}`); ev('operator', 'fault-injection', ['', 'kill camera process', 'overload CPU (20 s)', 'overload stop', 'drop comms (8 s)', 'corrupt sensor readings', 'autopilot off', 'kill flight computer', 'comms off', 'comms on', 'camera off', 'camera on', 'autopilot on', 'sensor off', 'sensor on', 'overload on', 'overload off', 'autopilot off held'][n] || `chaos ${n}`); } }
function sendCfg(key, value) {
  if (ws && ws.readyState === 1) {
    ws.send(`CFG ${key} ${Math.round(value)}`);
    ev('operator', 'test-config', `${key}=${Math.round(value)}`);
  }
}

// ---------- master control: the judges' panel, switched on and off inside the game ----------
const bench = createBench();
// One on/off switch: aria-checked drives the look, the pill shows the state in words.
function setSw(id, on, text) {
  const b = $(id);
  b.setAttribute('aria-checked', String(on));
  b.querySelector('.pill').textContent = text || (on ? 'ON' : 'OFF');
}
let masterOn = false;
try { masterOn = localStorage.getItem('satrescue-master') === '1'; } catch { /* storage unavailable */ }
// The button says ON only while the panel is actually on screen (Overlay and Game only hide it).
function showMctl() {
  const shown = masterOn && bench.mode === 'full';
  $('mctl').textContent = `M \u00b7 Master control ${shown ? 'ON' : 'OFF'}`;
  $('mctl').classList.toggle('on', shown);
  $('mctl').setAttribute('aria-pressed', String(shown));
}
function setMaster(on) {
  masterOn = on;
  $('master').hidden = !on;
  showMctl();
  try { localStorage.setItem('satrescue-master', on ? '1' : '0'); } catch { /* ignore */ }
}
// M opens the panel. From Overlay or Game only it also brings the panels back first.
function toggleMaster() {
  if (bench.mode !== 'full') { bench.setMode('full'); setMaster(true); return; }
  setMaster(!masterOn);
}
function toggleRaw() {
  if (!masterOn) setMaster(true);
  if (bench.mode !== 'full') bench.setMode('full');
  $('raw').hidden = !$('raw').hidden;
  setSw('rawbtn', !$('raw').hidden);
}
function setMuted(m) {
  sound.setMuted(m);
  setSw('mute', !m);
  if (!m) sfx.on();
}
$('mctl').onclick = (e) => { toggleMaster(); e.currentTarget.blur(); };
$('mclose').onclick = (e) => { setMaster(false); e.currentTarget.blur(); };
$('rawbtn').onclick = (e) => { toggleRaw(); e.currentTarget.blur(); };
$('mute').onclick = (e) => { setMuted(!sound.muted); e.currentTarget.blur(); };
setMuted(sound.muted);
setMaster(masterOn);
function toggleFlat() {
  flat = !flat;
  setSw('flat', !flat, flat ? 'OFF' : 'ON');
  ev('operator', 'priority', flat ? 'flight priority set FLAT (same as the CPU hogs)' : 'flight priority set PROTECTED');
  (flat ? sfx.off : sfx.on)();
}
$('kill').onclick = (e) => { chaos(1); sfx.fault(); e.currentTarget.blur(); };
$('stress').onclick = (e) => { chaos(2); sfx.fault(); e.currentTarget.blur(); };
$('flat').onclick = (e) => { toggleFlat(); e.currentTarget.blur(); };
let held = { comms: true, camera: true, sensor: false, overload: false };
function toggleHeld(name) {
  let action;
  if (name === 'comms') { held.comms = !held.comms; action = held.comms ? 9 : 8; }
  if (name === 'camera') { held.camera = !held.camera; action = held.camera ? 11 : 10; }
  if (name === 'sensor') { held.sensor = !held.sensor; action = held.sensor ? 14 : 13; }
  if (name === 'overload') { held.overload = !held.overload; action = held.overload ? 15 : 16; }
  chaos(action);
  sfx.fault();
}
$('sw-comms').onclick = (e) => { toggleHeld('comms'); e.currentTarget.blur(); };
$('sw-camera').onclick = (e) => { toggleHeld('camera'); e.currentTarget.blur(); };
$('sw-sensor').onclick = (e) => { toggleHeld('sensor'); e.currentTarget.blur(); };
$('sw-overload').onclick = (e) => { toggleHeld('overload'); e.currentTarget.blur(); };

const cfgInputs = [
  ['cfg-sensor-noise', 'sensor_noise_pct', 'cfg-sensor-noise-v', '%'],
  ['cfg-comms-loss', 'comms_loss_pct', 'cfg-comms-loss-v', '%'],
  ['cfg-hog-count', 'hog_count', 'cfg-hog-count-v', ''],
  ['cfg-overload-seconds', 'overload_seconds', 'cfg-overload-seconds-v', ' s'],
  ['cfg-camera-restart', 'camera_restart_ms', 'cfg-camera-restart-v', ' ms'],
];
function setCfgValue(id, key, vid, unit, value) {
  $(id).value = String(value);
  $(vid).textContent = `${value}${unit}`;
  sendCfg(key, value);
}
for (const [id, key, vid, unit] of cfgInputs) {
  $(id).oninput = () => { $(vid).textContent = `${$(id).value}${unit}`; };
  $(id).onchange = () => setCfgValue(id, key, vid, unit, $(id).value);
}
const presets = {
  easy: [0, 0, 8, 20, 1500],
  standard: [25, 5, 8, 20, 1500],
  hostile: [75, 30, 16, 30, 3000],
  demo: [50, 10, 16, 20, 1000],
};
for (const b of document.querySelectorAll('[data-preset]')) b.onclick = (e) => {
  const values = presets[b.dataset.preset];
  document.querySelectorAll('[data-preset]').forEach((x) => x.classList.toggle('on', x === b));
  cfgInputs.forEach((cfg, i) => setCfgValue(cfg[0], cfg[1], cfg[2], cfg[3], values[i]));
  e.currentTarget.blur();
};
$('scenario-load').onchange = (e) => {
  const file = e.target.files && e.target.files[0];
  if (!file) return;
  file.text().then((text) => {
    const scenario = JSON.parse(text);
    if (scenario.format !== 'satrescue-scenario-v1' || !scenario.parameters) throw new Error('invalid scenario');
    cfgInputs.forEach(([id, key, vid, unit]) => {
      if (typeof scenario.parameters[key] === 'number') setCfgValue(id, key, vid, unit, scenario.parameters[key]);
    });
    $('log').textContent = 'QNX: scenario loaded and parameters sent';
  }).catch(() => { $('log').textContent = 'QNX: scenario refused (invalid JSON or format)'; sfx.fault(); });
};
for (const [id, n] of [['x-drop', 4], ['x-upset', 5], ['x-auto', 6], ['x-kill', 7]]) $(id).onclick = (e) => { chaos(n); sfx.fault(); e.currentTarget.blur(); };
$('repair-step').onclick = (e) => { repairStepPending = true; ev('operator', 'repair', 'advance repair step'); e.currentTarget.blur(); };
$('repair-auto').onclick = (e) => { repairAuto = !repairAuto; e.currentTarget.classList.toggle('on', repairAuto); ev('operator', 'repair', repairAuto ? 'repair autonomous ON' : 'repair autonomous OFF'); e.currentTarget.blur(); };
// What QNX did about each judge fault, and how long recovery took (times are browser clock; the events come from the flight computer's own reports).
const fx = { drop: 0, upset: 0, rej0: 0, down: 0 };

function setLevel(n) {
  if (n !== level) ev('operator', 'scenario-faults', `fault level ${n} (master control override or contract start)`);
  level = n;
  document.querySelectorAll('button[data-l]').forEach((b) => b.classList.toggle('on', +b.dataset.l === n));
}
document.querySelectorAll('button[data-l]').forEach((b) => b.addEventListener('click', () => { setLevel(+b.dataset.l); b.blur(); }));
addEventListener('keydown', (e) => {
  if (!USED.includes(e.code)) return;
  if (e.code === 'Escape') { if (inMenu && wheelBack) wheelBack(); else openMenu(); return; }
  if (inMenu) return;                                // menu uses normal Tab / Enter
  if (e.code === 'KeyV') { if (!e.repeat) toggleRaw(); return; }
  if (e.code === 'KeyM') { if (!e.repeat) toggleMaster(); return; }
  if (e.code === 'KeyH') { if (!e.repeat) { bench.cycle(); sfx.click(); } return; }
  if (e.code === 'KeyN') { if (!e.repeat) setMuted(!sound.muted); return; }
  if (e.code === 'KeyL') { if (!e.repeat) downloadLog(); return; }
  e.preventDefault();
  keys.add(e.code);
  if (e.code.startsWith('Digit')) setLevel(+e.code.slice(5));
  if (e.repeat) return;
  if (e.code === 'KeyK') { chaos(1); sfx.fault(); }
  if (e.code === 'KeyO') { chaos(2); sfx.fault(); }
  if (e.code === 'KeyP') toggleFlat();
  if (e.code === 'KeyR') { resetJob(); restart = true; stale = true; autoUsed = auto; hideComplete(); log.start(curContract, assist, performance.now()); }
  if (e.code === 'KeyT') { setAuto(!auto); (auto ? sfx.on : sfx.off)(); }
  if (e.code === 'KeyB') toggleBurn();
  if (e.code === 'KeyC') { nextView(); sfx.click(); }
  if (e.code === 'KeyG') { toggleGuide(); sfx.click(); }
  if (MOVES.includes(e.code)) setAuto(false);       // any thrust key takes control back
});
addEventListener('keyup', (e) => keys.delete(e.code));

// Autopilot runs in the flight computer; this only asks for it.
const MOVES = ['KeyW', 'KeyA', 'KeyS', 'KeyD', 'ArrowUp', 'ArrowDown', 'ArrowLeft', 'ArrowRight', 'Space'];
// Service job (contract 1: deorbit). The burn itself runs in the QNX flight computer; this only asks for it.
function resetJob() { burn = false; jobDoneAt = 0; jobFailLogged = false; }
function toggleBurn() {
  if (inMenu || completeOn || stale || !state || state.outcome !== 1 || !hasJob(curContract)) return;
  if (state.job < 1 || state.job > 2) return;                 // only when READY or BURNING
  burn = !burn;
  (burn ? sfx.on : sfx.off)();
  ev('operator', 'job', burn ? 'deorbit burn START' : 'deorbit burn PAUSE');
}
let auto = false, autoUsed = false, auto0 = false;
function setAuto(on, sync = false) {
  auto = on;
  if (on) autoUsed = true;
  if (on !== auto0) {
    ev('operator', 'autopilot', on ? 'autopilot ON' : 'autopilot OFF');
    if (!sync) chaos(on ? 12 : 17);
  }
  auto0 = on;
  $('auto').textContent = `T \u00b7 Autopilot ${on ? 'ON' : 'OFF'}`;
  $('auto').classList.toggle('on', on);
  setSw('sw-auto', on);
}
$('sw-auto').onclick = (e) => { setAuto(!auto); (auto ? sfx.on : sfx.off)(); e.currentTarget.blur(); };
const VIEWS = ['Follow', 'Orbital', 'Cockpit', 'Inspection'];
let view = 0;
function nextView() {
  view = (view + 1) % VIEWS.length;
  $('view').textContent = `C \u00b7 View: ${VIEWS[view]}`;
}
$('auto').onclick = (e) => { setAuto(!auto); e.target.blur(); };
$('view').onclick = (e) => { nextView(); e.target.blur(); };
addEventListener('blur', () => keys.clear());

// ---------- menu, progress, achievements ----------
let inMenu = true, wheelBack = null, mission = 1, assist = true;
const DIFFS = ['', 'Cadet', 'Pilot', 'Emergency'];
const NAMES = ['', 'Training Buddy', 'Grandpa Scope', 'Naija Eagle'];
const AWARDS = { first: 'First contact: dock once', noise: 'Signal from noise: finish on Pilot', calm: 'Cool head: finish on Emergency',
  saver: 'Fuel saver: dock with over 60% fuel', blind: 'Flying blind: dock after losing the camera', nonet: 'No safety net: dock with assist off' };
let save = { last: { c: 1, a: true }, awards: [], times: {}, cash: 0, pay: {} };
try { save = { ...save, ...JSON.parse(localStorage.getItem('satrescue') || '{}') }; } catch { /* storage unavailable */ }
const store = () => { try { localStorage.setItem('satrescue', JSON.stringify(save)); } catch { /* ignore */ } };

function entry(label, note, action) {
  const b = document.createElement('button');
  b.textContent = label;
  if (note) b.appendChild(Object.assign(document.createElement('small'), { textContent: note }));
  b.onclick = action;
  b.onmouseenter = () => b.focus();
  return b;
}
function showMenu(list, first = 0) {
  $('menu').classList.remove('wheeled');
  $('wheel').hidden = true;
  wheelBack = null;
  $('sheet').hidden = true;
  $('items').hidden = false;
  $('items').replaceChildren(...list);
  list[first].focus();
}
// Ring-shaped screen for picking a mission, then a difficulty. Arrow keys jump straight to a side.
function showWheel(slots, back, focus = 'top') {
  $('menu').classList.add('wheeled');
  $('wheel').hidden = false;
  wheelBack = back;
  $('wheel').replaceChildren(...slots.map(([pos, label, note, action]) => {
    const b = entry(label, note, action);
    b.className = pos;
    return b;
  }));
  $('wheel').querySelector(`.${focus}`).focus();
}
if (!save.last || !save.last.c) save.last = { c: 1, a: true };      // older saves used mission + difficulty
let curContract = contractById(save.last.c);
const tag = () => `${contractById(save.last.c).name}${save.last.a ? '' : ' \u00b7 assist off'}`;
function mainMenu() {
  showMenu([
    entry('Play', '', contractMenu),
    entry('Continue', tag(), () => start(save.last.c, save.last.a)),
    entry('Contracts', usd(save.cash || 0) + ' earned', contractMenu),
    entry('Achievements', '', awardsMenu),
  ]);
}
function contractMenu() {
  showMenu([
    ...CONTRACTS.map((c) => entry(`${c.id}  ${c.name}`, usd(c.payout), () => briefing(c.id))),
    entry('Return', '', mainMenu),
  ]);
  wheelBack = mainMenu;
}
// Contract briefing: what the client wants, what it pays, what is going to fail.
function briefing(id, focus = 0) {
  const c = contractById(id);
  const best = save.pay[id] ? usd(save.pay[id]) : '-';
  const row = (a, b) => `<div><span>${a}</span><span>${b}</span></div>`;
  showMenu([
    entry('Accept contract', usd(c.payout), () => start(id, assist)),
    entry(`Assist ${assist ? 'ON' : 'OFF'}`, assist ? 'QNX collision guard' : 'no collision guard', () => { assist = !assist; briefing(id, 1); }),
    entry('Return', '', contractMenu),
  ], focus);
  wheelBack = contractMenu;
  $('sheet').hidden = false;
  $('sheet').innerHTML = `<h3>CONTRACT ${c.id}: ${c.name.toUpperCase()}</h3>${row('Client', c.client)}${row('Target', NAMES[c.sat])}`
    + `<h3>OBJECTIVES</h3>${row('1', c.objective)}${row('2', c.job)}`
    + (JOBS_READY || hasJob(c) ? '' : '<small>Service jobs are still being built: for now this contract completes when you dock.</small>')
    + `<h3>CONDITIONS</h3>${row('Faults', ['', 'none', 'noisy sensors', 'noise, radiation, stuck thruster'][c.level])}`
    + row('Time limit', c.timeLimit ? `${c.timeLimit} s` : 'none') + row('Payout', usd(c.payout)) + row('Your best', best);
}
function awardsMenu() {
  const rows = (title, list) => `<h3>${title}</h3>${list.map(([a, b]) => `<div><span>${a}</span><span>${b}</span></div>`).join('')}`;
  showMenu([entry('Return', '', mainMenu)]);
  $('sheet').hidden = false;
  const time = (m, d) => {                           // fastest of both, * marks assist off
    const on = save.times[`${m}-${d}-1`], off = save.times[`${m}-${d}-0`];
    const t = off && !(on <= off) ? off : on;
    return t ? `${t.toFixed(1)} s${t === off && off !== on ? ' *' : ''}` : '-';
  };
  $('sheet').innerHTML = rows('EARNINGS', [['Total earned', usd(save.cash || 0)]]) + rows('ACHIEVEMENTS', Object.entries(AWARDS).map(([k, t]) => [t, save.awards.includes(k) ? '\u2605' : '\u2606']))
    + '<h3>BEST TIMES ON THIS COMPUTER</h3><table><tr><th></th>' + [1, 2, 3].map((d) => `<th>${DIFFS[d]}</th>`).join('') + '</tr>'
    + [1, 2, 3].map((m) => `<tr><td>${NAMES[m]}</td>${[1, 2, 3].map((d) => `<td>${time(m, d)}</td>`).join('')}</tr>`).join('')
    + '</table><small>* assist off</small>';
}
addEventListener('keydown', (e) => {
  if (!inMenu || !e.code.startsWith('Arrow')) return;
  if (!$('wheel').hidden) {
    const pos = { ArrowUp: 'top', ArrowDown: 'bottom', ArrowLeft: 'left', ArrowRight: 'right' }[e.code];
    const here = document.activeElement.className;
    const back = $('wheel').querySelector('.back');
    if (back && e.code === 'ArrowDown' && here === 'bottom') back.focus();
    else if (here === 'back' && e.code === 'ArrowUp') $('wheel').querySelector('.bottom').focus();
    else $('wheel').querySelector(`.${pos}`).focus();
    return;
  }
  if (e.code !== 'ArrowUp' && e.code !== 'ArrowDown') return;
  const list = [...$('items').children];
  const i = Math.max(0, list.indexOf(document.activeElement));
  list[(i + (e.code === 'ArrowDown' ? 1 : list.length - 1)) % list.length].focus();
});
function openMenu() {
  hideComplete();
  inMenu = true;
  document.body.classList.add('menu');
  keys.clear();
  $('menu').hidden = false;
  mainMenu();
}
function start(cid, a) {
  curContract = contractById(cid);
  mission = curContract.sat;
  assist = a;
  hideComplete();
  resetJob();
  setLevel(curContract.level);
  save.last = { c: cid, a };
  store();
  restart = true; stale = true;
  log.start(curContract, assist, performance.now());
  setAuto(false);
  autoUsed = false;
  inMenu = false;
  document.body.classList.remove('menu');
  $('menu').hidden = true;
  document.activeElement.blur();
}

function recordDock(s) {
  if (autoUsed) return;                             // autopilot docks do not count as yours
  const got = ['first', s.level === 2 && 'noise', s.level === 3 && 'calm', s.fuel > 60 && 'saver', s.camera_crashes > 0 && 'blind', !assist && 'nonet'];
  for (const x of got) if (x && !save.awards.includes(x)) save.awards.push(x);
  const key = `${mission}-${s.level}-${assist ? 1 : 0}`;
  if (!save.times[key] || s.t < save.times[key]) save.times[key] = s.t;
  store();
}

// ---------- mission log download ----------
function downloadLog() {
  const data = log.toJSON();
  if (!data) { sfx.fault(); return; }
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([JSON.stringify(data, null, 1)], { type: 'application/json' }));
  a.download = log.filename();
  document.body.appendChild(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(a.href), 1000);
}
function downloadBlob(name, text, type) {
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([text], { type }));
  a.download = name;
  document.body.appendChild(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(a.href), 1000);
}
function downloadCsv() {
  const data = log.toJSON();
  if (!data) { sfx.fault(); return; }
  const cols = ['t_s','wall_ms','source','dist_m','closing_m_s','outcome','fuel_pct','priority','misses','jitter_us','jitter_max_us','camera_ok','rejected'];
  const esc = (v) => `"${String(v ?? '').replaceAll('"','""')}"`;
  const rows = data.samples.map((s) => cols.map((c) => esc(s[c])).join(','));
  downloadBlob(`satrescue-${curContract.id}-telemetry.csv`, [cols.join(','), ...rows].join('\n'), 'text/csv');
}
function downloadReport() {
  const data = log.toJSON();
  if (!data) { sfx.fault(); return; }
  const report = {
    format: 'satrescue-test-report-v1',
    source: data.source,
    scenario: curContract,
    thresholds: { protected_max_misses: 0, camera_recovery_ms: 3000, flight_recovery_ms: 3000 },
    measurements: {
      misses: state ? state.misses : null,
      jitter_max_us: state ? state.jitter_max_us : null,
      camera_down_ms: state ? state.camera_down_ms : null,
    },
    pass_fail: {
      protected_mode: state && state.flat === 0 ? 'not measured in this run' : 'not measured',
      camera_recovery: state && state.camera_crashes ? 'not measured' : 'not measured',
      flight_recovery: 'not measured',
    },
    note: data.note,
  };
  downloadBlob(`satrescue-${curContract.id}-test-report.json`, JSON.stringify(report, null, 2), 'application/json');
}
function downloadScenario() {
  const scenario = {
    format: 'satrescue-scenario-v1',
    preset: 'current',
    parameters: Object.fromEntries(cfgInputs.map(([id,key]) => [key, Number($(id).value)])),
  };
  downloadBlob(`satrescue-${curContract.id}-scenario.json`, JSON.stringify(scenario, null, 2), 'application/json');
}
$('c-log').onclick = (e) => { downloadLog(); e.currentTarget.blur(); };
$('logbtn').onclick = (e) => { downloadLog(); e.currentTarget.blur(); };
$('csvbtn').onclick = (e) => { downloadCsv(); e.currentTarget.blur(); };
$('reportbtn').onclick = (e) => { downloadReport(); e.currentTarget.blur(); };
$('scenariobtn').onclick = (e) => { downloadScenario(); e.currentTarget.blur(); };

// ---------- contract complete screen ----------
let completeOn = false;
function hideComplete() { completeOn = false; $('complete').hidden = true; }
function showComplete(s) {
  completeOn = true;
  const c = curContract, r = settle(c, { fuelLeft: s.fuel, time: s.t });
  save.cash = (save.cash || 0) + r.total;
  save.pay[c.id] = Math.max(save.pay[c.id] || 0, r.total);
  save.last = { c: Math.min(CONTRACTS.length, c.id + 1), a: assist };
  store();
  const live = s.source === 'qnx';
  log.finish({ outcome: 'docked', sim_time_s: Math.round(s.t * 10) / 10, fuel_left_pct: Math.round(s.fuel * 10) / 10,
    payout_lines: r.lines.map(([label, amount]) => ({ label, usd: amount })), payout_total_usd: r.total,
    source: s.source, deadline_misses: live ? s.misses : null, jitter_max_us: live ? s.jitter_max_us : null,
    rejected_readings: s.rejected, camera_crashes: s.camera_crashes, autopilot_used: autoUsed, assist, job: hasJob(c) ? { kind: c.jobKind, phase: 'done', fuel_after_job_pct: Math.round(s.fuel * 10) / 10 } : null });
  const row = (a, b, cls = '') => `<div class="row"><b>${a}</b><b class="${cls}">${b}</b></div>`;
  $('c-name').textContent = c.name;
  $('c-client').textContent = `${c.client} \u00b7 ${NAMES[c.sat]} \u00b7 ${s.t.toFixed(1)} s`;
  $('c-lines').innerHTML = r.lines.map(([a, v]) => row(a, usd(v), v < 0 ? 'neg' : '')).join('');
  $('c-total').textContent = usd(r.total);
  $('c-src').textContent = live ? 'LIVE: QNX 8.0' : 'TEST SERVER: NOT QNX';
  $('c-qnx').innerHTML = (live
    ? row('Deadline misses', s.misses, s.misses ? 'bad' : 'good') + row('Max jitter', `${s.jitter_max_us} \u00b5s`)
    : row('Deadline misses', 'n/a (no QNX)') + row('Max jitter', 'n/a (no QNX)'))
    + row('Bad readings rejected', s.rejected) + row('Camera crashes', s.camera_crashes);
  $('c-next').hidden = c.id >= CONTRACTS.length;
  $('c-next').textContent = `Next: ${contractById(Math.min(CONTRACTS.length, c.id + 1)).name}`;
  $('complete').hidden = false;
  (c.id >= CONTRACTS.length ? $('c-menu') : $('c-next')).focus();
}
$('jobbtn').onclick = (e) => { toggleBurn(); e.currentTarget.blur(); };
$('c-next').onclick = () => start(Math.min(CONTRACTS.length, curContract.id + 1), assist);
$('c-retry').onclick = () => { hideComplete(); resetJob(); restart = true; stale = true; autoUsed = auto; log.start(curContract, assist, performance.now()); document.activeElement.blur(); };
$('c-menu').onclick = () => { openMenu(); contractMenu(); };

function connect() {
  ws = new WebSocket(`ws://${location.host}/ws`);
  ws.onmessage = (e) => {
    const m = JSON.parse(e.data);
    if (m.error) {                                   // flight computer is not answering (killed, restarting)
      if (!fx.down) { fx.down = performance.now(); $('log').textContent = 'QNX: flight computer not answering, supervisor is restarting it'; ev('telemetry', 'flight', 'flight computer not answering'); }
      state = null; return;
    }
    if (fx.down) {
      const ms = Math.round(performance.now() - fx.down);
      $('log').textContent = `QNX: flight computer back after ${ms} ms (restarted by the supervisor, includes a deliberate 1 s delay)`;
      ev('telemetry', 'flight', `flight computer restarted, outage ${ms} ms`);
      fx.down = 0;
    }
    if (m.event) {                                   // answer from the QNX supervisor, bridge or flight computer
      const what = ['', 'camera killed', 'overload', 'overload stopped', 'comms dropped', 'sensor readings corrupted', 'autopilot dropped', 'flight computer killed', 'comms off', 'comms on', 'camera off', 'camera on', 'autopilot on', 'sensor off', 'sensor on', 'overload on', 'overload off', 'autopilot off held'][m.event];
      $('log').textContent = `QNX: ${what} ${m.ok ? 'OK' : (m.event === 6 ? 'refused (autopilot was not on)' : 'refused')}${m.event === 2 && m.ok ? `, ${m.hogs} hog processes` : ''}`;
      if (m.ok && m.event === 4) { fx.drop = performance.now(); $('log').textContent = `QNX: comms dropped for ${m.secs} s: commands are not getting through`; }
      if (m.ok && m.event === 5) { fx.upset = performance.now(); fx.rej0 = state ? state.rejected : 0; }
      ev('telemetry', 'fault-injection-result', $('log').textContent);
      if (m.event === 2 && m.ok) { stressMode = flat ? 1 : 0; stressUntil = performance.now() + 20000; restartCounters(); }
      return;
    }
    state = window.srState = m;
    if (typeof m.link_up === 'number') { held.comms = m.link_up === 1; setSw('sw-comms', held.comms); }
    if (typeof m.camera_on === 'number') { held.camera = m.camera_on === 1; setSw('sw-camera', held.camera); }
    if (typeof m.sensor_fault_on === 'number') { held.sensor = m.sensor_fault_on === 1; setSw('sw-sensor', held.sensor); }
    if (typeof m.overload_on === 'number') { held.overload = m.overload_on === 1; setSw('sw-overload', held.overload); }
    if (typeof m.autopilot_on === 'number' && m.autopilot_on !== (auto ? 1 : 0)) setAuto(m.autopilot_on === 1, true);
    if (m.cfg) {
      const cfgMap = [
        ['cfg-sensor-noise', m.cfg.sensor_noise_pct, 'cfg-sensor-noise-v', '%'],
        ['cfg-comms-loss', m.cfg.comms_loss_pct, 'cfg-comms-loss-v', '%'],
        ['cfg-hog-count', m.cfg.hog_count, 'cfg-hog-count-v', ''],
        ['cfg-overload-seconds', m.cfg.overload_seconds, 'cfg-overload-seconds-v', ' s'],
        ['cfg-camera-restart', m.cfg.camera_restart_ms, 'cfg-camera-restart-v', ' ms'],
      ];
      for (const [id, value, vid, unit] of cfgMap) {
        if (typeof value === 'number') { $(id).value = String(value); $(vid).textContent = `${value}${unit}`; }
      }
    }
    lastMsg = performance.now();
  };
  ws.onclose = () => { state = null; setTimeout(connect, 1000); };
}
// Peak figures for the current overload run, taken from the flight computer.
let base = 0, peak = 0;
function restartCounters() { base = state ? state.misses : 0; peak = 0; }
const axis = (pos, neg) => (pos.some((k) => keys.has(k)) ? 1 : 0) - (neg.some((k) => keys.has(k)) ? 1 : 0);
setInterval(() => {
  if (!ws || ws.readyState !== 1) return;
  if (inMenu) { ws.send(`P ${++seq} 0 0 0 ${1 | (flat ? 8 : 0)} ${level}`); return; }
  const up = axis(['ArrowUp'], ['ArrowDown']);
  const fwd = axis(['KeyW'], ['KeyS']);
  const right = axis(['KeyD', 'ArrowRight'], ['KeyA', 'ArrowLeft']);
  let repairFlags = 0;
  if (repairStepPending) { repairFlags |= 128; repairStepPending = false; }
  if (repairAuto) repairFlags |= 256;
  const flags = (keys.has('Space') ? 1 : 0) | (keys.has('KeyF') ? 2 : 0) | (restart ? 4 : 0) | (flat ? 8 : 0) | (assist ? 0 : 16) | (auto ? 32 : 0) | (burn ? 64 : 0) | repairFlags;
  restart = false;
  ws.send(`P ${++seq} ${up} ${fwd} ${right} ${flags} ${level}`);
}, 1000 / 30);

// ---------- scene ----------
const renderer = new THREE.WebGLRenderer({ antialias: true });
renderer.setPixelRatio(Math.min(devicePixelRatio, 2));
renderer.toneMapping = THREE.ACESFilmicToneMapping;
document.body.prepend(renderer.domElement);
const scene = new THREE.Scene();
const camera = new THREE.PerspectiveCamera(55, 1, 0.1, 6000);
function resize() { renderer.setSize(innerWidth, innerHeight); camera.aspect = innerWidth / innerHeight; camera.updateProjectionMatrix(); }
addEventListener('resize', resize);
resize();

scene.add(new THREE.AmbientLight(0x35507a, 0.9));
const sun = new THREE.DirectionalLight(0xfff1dd, 3.2);
sun.position.set(40, 30, 25);
scene.add(sun);
const fill = new THREE.DirectionalLight(0xcfe4ff, 1.8);    // lights the robot's face and front
fill.position.set(25, 18, -40);
scene.add(fill);

let seed = 7;
const rand = () => ((seed = (seed * 16807) % 2147483647) / 2147483647);

const stars = [];
for (let i = 0; i < 2500; i++) {
  const u = rand() * 2 - 1, a = rand() * Math.PI * 2, s = Math.sqrt(1 - u * u);
  stars.push(3000 * s * Math.cos(a), 3000 * u, 3000 * s * Math.sin(a));
}
const starGeo = new THREE.BufferGeometry();
starGeo.setAttribute('position', new THREE.Float32BufferAttribute(stars, 3));
scene.add(new THREE.Points(starGeo, new THREE.PointsMaterial({ color: 0xcfe0ff, size: 1.6, sizeAttenuation: false })));

// Earth: painted here so no third-party image is needed
const cv = document.createElement('canvas');
cv.width = 2048; cv.height = 1024;
const g = cv.getContext('2d');
g.fillStyle = '#0d3f7a'; g.fillRect(0, 0, 2048, 1024);
function blobs(n, color, spread, size) {
  g.fillStyle = color;
  for (let i = 0; i < n; i++) {
    const cx = rand() * 2048, cy = 150 + rand() * 724;
    for (let j = 0; j < 90; j++) {
      g.beginPath();
      g.arc(cx + (rand() - 0.5) * spread, cy + (rand() - 0.5) * spread * 0.55, rand() * size, 0, 7);
      g.fill();
    }
  }
}
blobs(26, '#2f6b45', 260, 28);
blobs(18, '#8a7a4f', 150, 16);
blobs(70, 'rgba(255,255,255,0.11)', 340, 24);
const tex = new THREE.CanvasTexture(cv);
tex.colorSpace = THREE.SRGBColorSpace;
const earth = new THREE.Mesh(new THREE.SphereGeometry(900, 96, 64), new THREE.MeshStandardMaterial({ map: tex, roughness: 1 }));
earth.position.set(0, -1010, -420);
scene.add(earth);
const air = new THREE.Mesh(new THREE.SphereGeometry(914, 96, 64), new THREE.MeshBasicMaterial({ color: 0x4aa8ff, transparent: true, opacity: 0.14, side: THREE.BackSide }));
air.position.copy(earth.position);
scene.add(air);

const mat = (color, metalness = 0.6, roughness = 0.4, emissive = 0) => new THREE.MeshStandardMaterial({ color, metalness, roughness, emissive });
function add(parent, geo, material, x = 0, y = 0, z = 0) {
  const m = new THREE.Mesh(geo, material);
  m.position.set(x, y, z);
  parent.add(m);
  return m;
}
const gold = mat(0xd9a441, 0.85, 0.35), white = mat(0xd8dee8, 0.3, 0.5), dark = mat(0x20242e, 0.7, 0.45);
const cell = mat(0x14286b, 0.7, 0.25, 0x04081c);

// broken satellite: port faces the pilot (+z on screen)
const target = new THREE.Group();
add(target, new THREE.BoxGeometry(2.4, 2.4, 3.6), gold);
add(target, new THREE.CylinderGeometry(0.9, 0.9, 1.8, 32), white, 0, 1.9, -0.4);
for (const side of [-1, 1]) {
  add(target, new THREE.CylinderGeometry(0.08, 0.08, 1.4), dark, side * 1.8, 0, 0).rotation.z = Math.PI / 2;
  const wing = new THREE.Group();
  wing.position.x = side * 5.6;
  wing.rotation.x = side > 0 ? 0.12 : -0.55;          // one panel is stuck askew
  for (let i = 0; i < 4; i++) add(wing, new THREE.BoxGeometry(1.45, 2.2, 0.08), cell, (i - 1.5) * 1.55);
  add(wing, new THREE.BoxGeometry(6.3, 0.1, 0.12), dark);
  target.add(wing);
}
const reentry = glow(6, [[0, 'rgba(255,200,120,0.95)'], [0.35, 'rgba(255,110,30,0.55)'], [1, 'rgba(255,60,0,0)']]);
reentry.material.opacity = 0;
reentry.position.set(0, 0, 1.5);
target.add(reentry);
add(target, new THREE.TorusGeometry(0.7, 0.12, 12, 40), mat(0x39d98a, 0.2, 0.4, 0x1f8f57), 0, 0, -PORT_Y);
add(target, new THREE.CylinderGeometry(0.45, 0.45, 1.2, 24), dark, 0, 0, 2.3).rotation.x = Math.PI / 2;
const lamp = add(target, new THREE.SphereGeometry(0.16), mat(0xff4d5e, 0, 1, 0xff2a3d), 0, 1.3, 1.6);
scene.add(target);

// Grandpa Scope: a long silver telescope
const scope = new THREE.Group();
const silver = mat(0xc3cbd6, 0.85, 0.28);
add(scope, new THREE.CylinderGeometry(1.45, 1.45, 5.2, 40), silver, 0, 0, -0.4).rotation.x = Math.PI / 2;
add(scope, new THREE.TorusGeometry(1.45, 0.14, 12, 48), gold, 0, 0, 2.2);
add(scope, new THREE.CylinderGeometry(1.7, 1.7, 1.4, 40), gold, 0, 0, -2.4).rotation.x = Math.PI / 2;
add(scope, new THREE.BoxGeometry(1.4, 0.08, 2.6), silver, 0, 2.1, -3.4).rotation.x = 0.7;     // open lid
for (const side of [-1, 1]) {
  add(scope, new THREE.BoxGeometry(5.6, 0.1, 0.12), dark, side * 4.2, 0, -0.4);
  add(scope, new THREE.BoxGeometry(4.6, 2.3, 0.08), mat(0x7a3b16, 0.7, 0.3, 0x1c0b02), side * 5.4, 0, -0.4);
}

// Naija Eagle: gold comms satellite with big dishes and green trim
const eagle = new THREE.Group();
add(eagle, new THREE.BoxGeometry(3, 3, 3.4), mat(0xe2ab3c, 0.9, 0.3));
add(eagle, new THREE.BoxGeometry(3.06, 0.35, 3.46), mat(0x12a05a, 0.4, 0.4, 0x04351c), 0, -1.0, 0);
for (const side of [-1, 1]) {
  const dish = add(eagle, new THREE.SphereGeometry(1.3, 32, 16, 0, Math.PI * 2, 0, 0.9), mat(0xeef2f7, 0.3, 0.4), side * 1.9, 1.9, 0.3);
  dish.material.side = THREE.DoubleSide;
  dish.rotation.z = Math.PI + side * 0.6;
  add(eagle, new THREE.BoxGeometry(6.6, 2.4, 0.08), cell, side * 5.4, 0, -0.3);
}
add(eagle, new THREE.CylinderGeometry(0.04, 0.04, 2.4), dark, 0, 2.6, -0.8);

// every target has the same docking port, and a face that cheers up when rescued
const faces = [];
for (const g of [scope, eagle]) {
  add(g, new THREE.TorusGeometry(0.7, 0.12, 12, 40), mat(0x39d98a, 0.2, 0.4, 0x1f8f57), 0, 0, 3);
  add(g, new THREE.CylinderGeometry(0.45, 0.45, 1.2, 24), dark, 0, 0, 2.3).rotation.x = Math.PI / 2;
  scene.add(g);
}
for (const g of [target, scope, eagle]) {
  for (const side of [-1, 1]) {
    const eye = new THREE.Group();
    add(eye, new THREE.SphereGeometry(0.32, 24, 16), mat(0xffffff, 0, 0.4, 0x555555));
    add(eye, new THREE.SphereGeometry(0.15, 16, 12), mat(0x0a1630, 0.1, 0.3), 0, -0.04, 0.25);
    eye.position.set(side * 0.75, 0.95, 2.1);
    g.add(eye);
    faces.push(eye);
  }
}

// sun
function glow(size, stops) {
  const c = document.createElement('canvas');
  c.width = c.height = 256;
  const x = c.getContext('2d'), gr = x.createRadialGradient(128, 128, 0, 128, 128, 128);
  for (const [at, col] of stops) gr.addColorStop(at, col);
  x.fillStyle = gr;
  x.fillRect(0, 0, 256, 256);
  const s = new THREE.Sprite(new THREE.SpriteMaterial({ map: new THREE.CanvasTexture(c), blending: THREE.AdditiveBlending, depthWrite: false }));
  s.scale.setScalar(size);
  return s;
}
const sunBall = glow(760, [[0, '#ffffff'], [0.12, '#fff3c4'], [0.2, 'rgba(255,180,80,.55)'], [1, 'rgba(255,120,30,0)']]);
sunBall.position.set(900, 420, -2100);
scene.add(sunBall);

// moon
const mc = document.createElement('canvas');
mc.width = 512; mc.height = 256;
const mg = mc.getContext('2d');
mg.fillStyle = '#9a9ca3'; mg.fillRect(0, 0, 512, 256);
for (let i = 0; i < 260; i++) {
  mg.fillStyle = rand() > 0.5 ? 'rgba(60,62,70,.35)' : 'rgba(210,212,220,.25)';
  mg.beginPath(); mg.arc(rand() * 512, rand() * 256, 2 + rand() * rand() * 26, 0, 7); mg.fill();
}
const moon = new THREE.Mesh(new THREE.SphereGeometry(95, 48, 32), new THREE.MeshStandardMaterial({ map: new THREE.CanvasTexture(mc), roughness: 1 }));
moon.position.set(-850, 380, -1700);
scene.add(moon);

// shooting stars
const meteors = Array.from({ length: 3 }, (_, i) => {
  const geo = new THREE.BufferGeometry().setFromPoints([new THREE.Vector3(), new THREE.Vector3(60, 22, 0)]);
  const line = new THREE.Line(geo, new THREE.LineBasicMaterial({ color: 0xdff6ff, transparent: true }));
  scene.add(line);
  return { line, wait: 1 + i * 2.5, life: 0 };
});
function moveMeteors(dt) {
  for (const m of meteors) {
    if (m.life <= 0) {
      m.line.visible = false;
      if ((m.wait -= dt) > 0) continue;
      m.wait = 2 + Math.random() * 6;
      m.life = 1.1;
      m.line.position.set(-500 + Math.random() * 1100, 80 + Math.random() * 350, -900);
    }
    m.life -= dt;
    m.line.visible = true;
    m.line.material.opacity = Math.max(0, m.life);
    m.line.position.x -= 520 * dt;
    m.line.position.y -= 190 * dt;
  }
}

// repair robot: foil-wrapped bus, sensor head, two jointed arms with grippers,
// docking probe, four thruster pods, solar wings and a dish. Nose points to -z.
function rbox(w, h, d, r) {
  const s = new THREE.Shape(), x = w / 2 - r, y = h / 2 - r;
  s.absarc(x, y, r, 0, Math.PI / 2); s.absarc(-x, y, r, Math.PI / 2, Math.PI);
  s.absarc(-x, -y, r, Math.PI, Math.PI * 1.5); s.absarc(x, -y, r, Math.PI * 1.5, Math.PI * 2);
  const bevel = r * 0.6;
  const geo = new THREE.ExtrudeGeometry(s, { depth: d - bevel * 2, bevelThickness: bevel, bevelSize: bevel, bevelOffset: -bevel, bevelSegments: 4, curveSegments: 10 });
  geo.translate(0, 0, -(d - bevel * 2) / 2);
  return geo;
}
function rod(parent, from, to, radius, material) {
  const a = new THREE.Vector3(...from), b = new THREE.Vector3(...to), dir = b.clone().sub(a);
  const m = add(parent, new THREE.CylinderGeometry(radius, radius, dir.length(), 16), material);
  m.position.copy(a).addScaledVector(dir, 0.5);
  m.quaternion.setFromUnitVectors(new THREE.Vector3(0, 1, 0), dir.normalize());
  return m;
}
const ball = (parent, at, r, material) => add(parent, new THREE.SphereGeometry(r, 24, 18), material, ...at);
const shell = mat(0xe9eef5, 0.35, 0.32), foil = mat(0xc99532, 0.95, 0.28), graphite = mat(0x2a303c, 0.8, 0.38);
const lit = mat(0x6ff6ff, 0, 0.3, 0x35d6e6), accent = mat(0xe8792b, 0.4, 0.4, 0x3a1704);

const bot = new THREE.Group();
add(bot, rbox(1.3, 1.05, 1.45, 0.2), shell);
add(bot, rbox(1.36, 0.5, 0.85, 0.08), foil, 0, -0.18, 0.1);
add(bot, new THREE.BoxGeometry(1.32, 0.05, 1.1), accent, 0, 0.22, 0);

// sensor head with a dark visor and two lit lenses
const head = new THREE.Group();
head.position.set(0, 0.86, -0.3);
add(head, rbox(0.82, 0.46, 0.55, 0.17), shell);
add(head, rbox(0.66, 0.27, 0.1, 0.11), mat(0x050b16, 0.9, 0.12), 0, 0, -0.28);
const eye = new THREE.Group();
for (const x of [-0.16, 0.16]) add(eye, new THREE.CircleGeometry(0.075, 24), lit, x, 0, 0).rotation.y = Math.PI;
eye.position.set(0, 0, -0.34);
head.add(eye);
rod(head, [0.3, 0.2, 0.1], [0.42, 0.55, 0.15], 0.018, graphite);
ball(head, [0.42, 0.57, 0.15], 0.045, accent);
bot.add(head);
rod(bot, [0, 0.5, -0.3], [0, 0.66, -0.3], 0.12, graphite);

// arms: shoulder, elbow, wrist, three-finger gripper
for (const side of [-1, 1]) {
  const shoulder = [side * 0.72, -0.12, -0.3], elbow = [side * 1.32, -0.48, -0.72], wrist = [side * 0.9, -0.28, -1.45];
  ball(bot, shoulder, 0.17, graphite);
  rod(bot, shoulder, elbow, 0.085, shell);
  ball(bot, elbow, 0.125, accent);
  rod(bot, elbow, wrist, 0.07, shell);
  ball(bot, wrist, 0.095, graphite);
  for (let k = 0; k < 3; k++) {
    const a = (k / 3) * Math.PI * 2 + Math.PI / 2;
    const at = (r, z) => [wrist[0] + Math.cos(a) * r, wrist[1] + Math.sin(a) * r, wrist[2] + z];
    rod(bot, wrist, at(0.17, -0.14), 0.028, graphite);
    rod(bot, at(0.17, -0.14), at(0.09, -0.34), 0.022, foil);
  }
}

// docking probe, rear engine and dish
rod(bot, [0, -0.1, -0.7], [0, -0.1, -1.2], 0.09, graphite);
add(bot, new THREE.TorusGeometry(0.19, 0.045, 12, 32), accent, 0, -0.1, -1.2);
add(bot, new THREE.CylinderGeometry(0.19, 0.31, 0.3, 24, 1, true), graphite, 0, -0.05, 0.86).rotation.x = -Math.PI / 2;
const dishMat = mat(0xf2f5fa, 0.4, 0.35);
dishMat.side = THREE.DoubleSide;
add(bot, new THREE.SphereGeometry(0.34, 32, 12, 0, Math.PI * 2, 0, 0.8), dishMat, -0.42, 0.92, 0.45).rotation.x = Math.PI * 0.85;
rod(bot, [-0.42, 0.5, 0.45], [-0.42, 0.62, 0.45], 0.035, graphite);

// solar wings: framed cells on a short boom
for (const side of [-1, 1]) {
  rod(bot, [side * 0.65, 0.05, 0.3], [side * 1.05, 0.05, 0.3], 0.04, graphite);
  for (let i = 0; i < 3; i++) {
    const x = side * (1.3 + i * 0.52);
    add(bot, new THREE.BoxGeometry(0.5, 0.045, 0.92), graphite, x, 0.05, 0.3);
    add(bot, new THREE.BoxGeometry(0.45, 0.06, 0.86), cell, x, 0.05, 0.3);
  }
}

// thruster pods at the four corners
for (const x of [-0.68, 0.68]) for (const y of [-0.45, 0.42]) {
  add(bot, rbox(0.2, 0.2, 0.24, 0.05), graphite, x, y, 0.58);
  add(bot, new THREE.ConeGeometry(0.075, 0.14, 16, 1, true), foil, x, y, 0.75).rotation.x = -Math.PI / 2;
}

const flame = new THREE.MeshBasicMaterial({ color: 0x9fd8ff, transparent: true, opacity: 0.8, blending: THREE.AdditiveBlending, depthWrite: false });
// each jet sits on the side opposite to the push it gives (backend axis, sign)
const jets = [[0, 1, 0, -0.72, 0.3], [0, -1, 0, 0.72, 0.3], [1, 1, 0, -0.05, 1.12], [1, -1, 0, -0.1, -1.4], [2, 1, -0.88, 0.02, 0.6], [2, -1, 0.88, 0.02, 0.6]]
  .map(([i, sign, x, y, z]) => ({ i, sign, mesh: add(bot, new THREE.SphereGeometry(0.15, 12, 12), flame, x, y, z) }));
scene.add(bot);

// ---------- draw ----------
const aim = $('aim').getContext('2d');
function drawAim(p) {
  aim.clearRect(0, 0, 150, 150);
  aim.strokeStyle = '#3a4a6b';
  for (const r of [8, 35, 65]) { aim.beginPath(); aim.arc(75, 75, r, 0, 7); aim.stroke(); }
  aim.beginPath(); aim.moveTo(75, 5); aim.lineTo(75, 145); aim.moveTo(5, 75); aim.lineTo(145, 75); aim.stroke();
  const x = Math.max(-68, Math.min(68, p[2] * 8)), y = Math.max(-68, Math.min(68, -p[0] * 8));
  aim.fillStyle = Math.hypot(p[0], p[2]) < 0.8 ? '#39d98a' : '#ffb23f';
  aim.beginPath(); aim.arc(75 + x, 75 + y, 6, 0, 7); aim.fill();
  aim.fillStyle = '#8b9ab8'; aim.fillText('YOU vs PORT', 4, 12);
}

// ---------- guide path: a halo corridor along the recommended approach ----------
// Display only: it traces the same approach rule the autopilot uses. Nothing here steers.
let guideOn = true;
function toggleGuide() {
  guideOn = !guideOn;
  $('guide').classList.toggle('on', guideOn);
  $('guide').setAttribute('aria-pressed', String(guideOn));
  setSw('sw-guide', guideOn);
}
$('sw-guide').onclick = (e) => { toggleGuide(); sfx.click(); e.currentTarget.blur(); };
$('guide').onclick = (e) => { toggleGuide(); e.currentTarget.blur(); };
const guidePts = (() => {
  const p = [9, -80, -11], pts = [];               // same start as the backend
  for (let i = 0; i < 4000; i++) {
    if (i % 5 === 0) pts.push([...p]);
    const dist = Math.hypot(p[0], p[1] - PORT_Y, p[2]);
    if (dist < 0.9) break;
    const off = Math.hypot(p[0], p[2]);
    let aimY = off > 0.5 && p[1] > -14 ? -10 : PORT_Y;
    if (off > 1.5 && p[1] > -25) aimY = -20;
    const want = [-0.15 * p[0], Math.min(0.9, 0.06 * (aimY - p[1])), -0.15 * p[2]];
    if (aimY === PORT_Y && p[1] > -8) want[1] = 0.14;
    const cap = Math.min(1, 0.8 * (0.18 + 0.03 * dist) / Math.hypot(...want));
    for (let k = 0; k < 3; k++) p[k] += want[k] * cap * 0.2;
  }
  pts.push([0, PORT_Y, 0]);
  return pts;
})();
const corridor = (p) => 1 + 0.085 * Math.hypot(p[0], p[1] - PORT_Y, p[2]);   // wide far out, tight at the port

const halo = new THREE.Group();
scene.add(halo);
const glowMat = (opacity) => new THREE.MeshBasicMaterial({ color: 0x3fb8ff, transparent: true, opacity, blending: THREE.AdditiveBlending, depthWrite: false });
const coreMat = glowMat(0.55), softMat = glowMat(0.13);
const railMat = new THREE.LineBasicMaterial({ color: 0x3fb8ff, transparent: true, opacity: 0.22, blending: THREE.AdditiveBlending, depthWrite: false });
const rings = [], rails = [[], [], [], []], ahead = new THREE.Vector3(0, 0, 1);
let run = 3;
for (let i = 1; i < guidePts.length; i++) {
  const a = v3(guidePts[i - 1]), b = v3(guidePts[i]);
  run += a.distanceTo(b);
  if (run < 4) continue;
  run = 0;
  const r = corridor(guidePts[i]), along = b.clone().sub(a).normalize();
  const ring = new THREE.Group();
  ring.add(new THREE.Mesh(new THREE.TorusGeometry(r, 0.025 + r * 0.004, 8, 64), coreMat),
    new THREE.Mesh(new THREE.TorusGeometry(r, 0.12 + r * 0.02, 8, 64), softMat));
  ring.position.copy(b);
  ring.quaternion.setFromUnitVectors(ahead, along);
  ring.userData.at = i;
  halo.add(ring);
  rings.push(ring);
  [[1, 0], [0, 1], [-1, 0], [0, -1]].forEach(([x, y], k) => rails[k].push(new THREE.Vector3(x * r, y * r, 0).applyQuaternion(ring.quaternion).add(b)));
}
for (const pts of rails) halo.add(new THREE.Line(new THREE.BufferGeometry().setFromPoints(pts), railMat));

// how far the robot is from the path, compared with the corridor width there
const seg = new THREE.Line3(), here = new THREE.Vector3(), near = new THREE.Vector3(), wa = new THREE.Vector3(), wb = new THREE.Vector3();
function offPath(p) {
  v3(p, here);
  let best = Infinity, at = 0;
  for (let i = 1; i < guidePts.length; i++) {
    seg.set(v3(guidePts[i - 1], wa), v3(guidePts[i], wb));
    const d = seg.closestPointToPoint(here, true, near).distanceTo(here);
    if (d < best) { best = d; at = i; }
  }
  return { d: best, ratio: best / corridor(guidePts[at]), at };
}
function updateGuide(now) {
  halo.visible = guideOn && !inMenu;
  if (!state) return;
  const { d, ratio, at } = offPath(state.p);
  const color = ratio < 0.7 ? 0x3fb8ff : ratio < 1 ? 0xffb23f : 0xff4d5e;
  for (const m of [coreMat, softMat, railMat]) m.color.setHex(color);
  coreMat.opacity = 0.5 + 0.12 * Math.sin(now / 350);
  for (const r of rings) r.visible = r.userData.at > at;          // only the way still ahead
  $('path').textContent = `${d.toFixed(1)} m \u00b7 ${ratio < 0.7 ? 'ON PATH' : ratio < 1 ? 'DRIFTING' : 'OFF PATH'}`;
  $('path').style.color = `#${color.toString(16).padStart(6, '0')}`;
}

const err = (a, b) => `${Math.hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]).toFixed(2)} m`;
const goal = new THREE.Vector3(), look = new THREE.Vector3();
let prev = performance.now(), shown = 0, lastOutcome = 0, lastAlarms = 0, lastFaults = 0, lastCam = 1, lastFlat = 0;
function draw(now) {
  requestAnimationFrame(draw);
  const dt = Math.min((now - prev) / 1000, 0.1);
  prev = now;
  const fresh = state && now - lastMsg < 500;
  const badge = !fresh ? ['DISCONNECTED', '#ff4d5e'] : state.source === 'qnx' ? ['LIVE: QNX 8.0', '#4fe0d0'] : ['TEST SERVER: NOT QNX', '#ffb23f'];
  $('badge').textContent = badge[0];
  $('badge').style.color = badge[1];
  if (inMenu) $('link').textContent = badge[0];
  $('mlink').textContent = badge[0];
  $('mlink').style.color = badge[1];

  if (fresh) {
    v3(state.p, goal);
    const fall = Math.pow(state.job_progress || 0, 1.5) * 85;       // deorbit: the docked pair sinks towards Earth
    goal.y -= fall;
    target.position.y = -fall;
    reentry.material.opacity = Math.min(1, (state.job_progress || 0) * 1.6) * (0.7 + 0.3 * Math.random());
    reentry.scale.setScalar(5 + (state.job_progress || 0) * 14);
    bot.position.lerp(goal, bot.position.distanceTo(goal) > 20 ? 1 : 1 - Math.exp(-20 * dt));
    for (const j of jets) {
      j.mesh.visible = state.u[j.i] * j.sign > 0.05;
      j.mesh.scale.setScalar(0.7 + Math.random() * 0.6);
    }
  }
  camera.position.set(bot.position.x + 0.9, bot.position.y + 2.5, bot.position.z + 7.5);
  camera.lookAt(look.set(bot.position.x * 0.8, bot.position.y * 0.8, bot.position.z - 14));
  lamp.visible = now % 900 < 450;
  eye.scale.y = now % 3200 < 130 ? 0.1 : 1;                     // blink
  head.rotation.y = 0.14 * Math.sin(now / 1400);
  earth.rotation.y += dt * 0.006;
    target.visible = mission === 1;
  scope.visible = mission === 2;
  eagle.visible = mission === 3;
  const happy = state && state.outcome === 1;
  for (const f of faces) f.scale.y = happy ? 0.25 : (now % 4100 < 150 ? 0.12 : 0.75);   // sleepy until rescued
  moveMeteors(dt);
  moon.rotation.y += dt * 0.01;
  if (inMenu) {                                      // hero shot of the robot behind the menu
    const a = Math.sin(now / 5200) * 0.5, b = bot.position;
    camera.position.set(b.x + 1.0 + a, b.y + 0.55, b.z - 4.4);
    camera.lookAt(b.x + 1.45, b.y + 0.12, b.z);
  }
  // chosen view; the two onboard ones go dark when the camera process on QNX is down
  let fov = 55;
  const onboard = !inMenu && view >= 2;
  if (!inMenu && view === 1) {
    const a = 0.9 + 0.25 * Math.sin(now / 9000), r = Math.max(30, bot.position.length() * 0.9);
    camera.position.set(bot.position.x * 0.5 + r * Math.sin(a), bot.position.y * 0.5 + r * 0.45, bot.position.z * 0.5 + r * Math.cos(a));
    camera.lookAt(look.set(bot.position.x * 0.5, bot.position.y * 0.5, bot.position.z * 0.5));
  } else if (onboard) {
    camera.position.set(bot.position.x, bot.position.y + 1.25, bot.position.z - 0.9);
    if (view === 2) camera.lookAt(look.set(bot.position.x, bot.position.y + 0.6, bot.position.z - 20));
    else {                                           // zoom so the satellite fills the frame
      camera.lookAt(look.set(0, 0, 0));
      fov = Math.min(55, Math.max(12, 2 * Math.atan(11 / camera.position.length()) * 180 / Math.PI));
    }
  }
  if (camera.fov !== fov) { camera.fov = fov; camera.updateProjectionMatrix(); }
  bot.visible = !onboard;
  $('nosig').hidden = !(onboard && state && (state.camera_ok !== 1 || (state.alarms & 16)));
  updateGuide(now);
  renderer.render(scene, camera);

  if (!fresh || now - shown < 100) return;
  shown = now;
  const { p, v, outcome, alarms, faults, level: lv } = state;
  const to = [p[0], p[1] - PORT_Y, p[2]], dist = Math.hypot(...to);
  const closing = dist > 0.01 ? -(to[0] * v[0] + to[1] * v[1] + to[2] * v[2]) / dist : 0;
  $('dist').textContent = `${dist.toFixed(1)} m`;
  $('closing').textContent = `${closing.toFixed(2)} m/s`;
  $('limit').textContent = assist ? `${(0.18 + 0.03 * dist).toFixed(2)} m/s` : 'ASSIST OFF';
  $('fuel').textContent = `${state.fuel.toFixed(0)} %`;
  $('serr').textContent = err(state.sensed, p);
  $('ferr').textContent = err(state.est, p);
  $('rej').textContent = state.rejected;
  if (!$('raw').hidden) $('raw').textContent = `RAW FLIGHT DATA (${state.source})\n${Object.entries(state).map(([k, v]) => `${k.padEnd(16)} ${Array.isArray(v) ? v.join(', ') : v}`).join('\n')}`;
  if (!inMenu && !stale) log.sample(state, { dist, closing, auto }, now);
  drawAim(p);
  const camOk = state.camera_ok === 1;
  $('cam').textContent = camOk ? `CAMERA OK \u00b7 frame ${state.camera_frames}` : 'CAMERA OFFLINE: fly on instruments';
  $('cam').classList.toggle('off', !camOk);
  if (!camOk) { aim.fillStyle = '#000'; aim.fillRect(0, 0, 150, 150); aim.fillStyle = '#ff4d5e'; aim.fillText('NO SIGNAL', 45, 78); }
  else if (state.camera_crashes) $('cam').textContent += ` \u00b7 back after ${state.camera_down_ms} ms`;
  if (state.source === 'qnx' && now < stressUntil) {
    peak = Math.max(peak, state.jitter_us);
    $(`m${stressMode}`).textContent = state.misses - base;
    $(`j${stressMode}`).textContent = `${peak} \u00b5s`;
  }
  // next level a few seconds after a successful dock
  if (outcome !== 1) { dockedAt = 0; stale = false; burn = false; jobDoneAt = 0; jobFailLogged = false; if (completeOn) hideComplete(); }
  else if (stale) dockedAt = 0;
  else if (!inMenu && !dockedAt) { dockedAt = now; recordDock(state); }
  else if (!inMenu && !completeOn && hasJob(curContract)) {
    if (state.job === 3) { if (!jobDoneAt) jobDoneAt = now; else if (now - jobDoneAt > 2500) showComplete(state); }
    else jobDoneAt = 0;
  }
  else if (!inMenu && !completeOn && now - dockedAt > 1800) showComplete(state);
  const jobbed = hasJob(curContract) && outcome === 1 && !stale && !inMenu && !completeOn;
  $('job').hidden = !jobbed;
  if (jobbed) {
    if (auto) setAuto(false);                        // docking is done; the autopilot has nothing left to fly
    const names = ['', 'READY: ' + curContract.job, 'BURNING: pushing the pair out of orbit', 'DEORBIT COMPLETE', 'OUT OF FUEL: job failed'];
    $('job-name').textContent = names[state.job] || '';
    $('job-fill').style.width = `${Math.round(state.job_progress * 100)}%`;
    $('job-pct').textContent = `${Math.round(state.job_progress * 100)} %`;
    $('job-fuel').textContent = `${state.fuel.toFixed(0)} %`;
    $('job').classList.toggle('done', state.job === 3);
    $('job').classList.toggle('failed', state.job === 4);
    $('jobbtn').hidden = state.job === 3 || state.job === 4;
    $('jobbtn').textContent = state.job === 2 ? 'B \u00b7 Pause burn' : 'B \u00b7 Start burn';
    if (state.job === 4 && !jobFailLogged) {
      jobFailLogged = true;
      log.finish({ outcome: 'job-failed', sim_time_s: Math.round(state.t * 10) / 10, fuel_left_pct: 0, source: state.source, payout_total_usd: 0 });
    }
  }
  const live = state.source === 'qnx';
  for (const id of ['priority', 'exec_us', 'jitter_us', 'jitter_max_us', 'misses', 'world_ipc_us', 'ipc_us']) {
    $(id).textContent = live ? Number(state[id]).toLocaleString('en-US') + (id.endsWith('_us') ? ' \u00b5s' : '') : 'n/a';
  }
  $('misses').classList.toggle('bad', live && state.misses > 0);
  $('misses').classList.toggle('good', live && state.misses === 0);
  bench.updateStrip({ link: [badge[0], badge[1], !fresh ? 'bad' : live ? 'good' : 'warn'], cmdOk: !(alarms & 16), auto, camOk, live, misses: state.misses,
    jitterMax: state.jitter_max_us, fuel: state.fuel, job: jobbed ? state.job_progress : null });
  if (!inMenu) {                                     // sounds for events the flight computer reports
    if (outcome !== lastOutcome) { if (outcome === 1) { sfx.success(); sfx.cash(); } else if (outcome > 1) sfx.failure(); }
    if ((alarms & 1) && !(lastAlarms & 1)) sfx.warn();
    if ((faults & 4) && !(lastFaults & 4)) sfx.fault();
    if (!stale) {                                    // events for the mission log, from what the flight computer reported
      if (outcome !== lastOutcome) {
        ev('telemetry', 'outcome', ['flying', 'docked', 'collision', 'lost'][outcome] || String(outcome));
        if (outcome > 1) log.finish({ outcome: outcome === 2 ? 'crashed' : 'lost', sim_time_s: Math.round(state.t * 10) / 10, fuel_left_pct: Math.round(state.fuel * 10) / 10, source: state.source, payout_total_usd: 0 });
      }
      for (const [bit, name] of [[1, 'thruster fault detected'], [2, 'collision guard took control'], [4, 'world link lost'], [8, 'autopilot flying'], [16, 'command link lost, holding position']]) {
        if ((alarms & bit) !== (lastAlarms & bit)) ev('telemetry', 'alarm', `${name}: ${alarms & bit ? 'ON' : 'OFF'}`);
      }
      for (const [bit, name] of [[1, 'sensor noise'], [2, 'thruster stuck'], [4, 'radiation upset']]) {
        if ((faults & bit) !== (lastFaults & bit)) ev('telemetry', 'fault', `${name}: ${faults & bit ? 'ON' : 'OFF'}`);
      }
      if (state.job !== lastJob) ev('telemetry', 'job', ['', 'ready', 'burning', 'done', 'failed: out of fuel'][state.job] || String(state.job));
      if (state.camera_ok !== lastCam) ev('telemetry', 'camera', state.camera_ok ? `camera OK (crashes ${state.camera_crashes}, down ${state.camera_down_ms} ms)` : 'camera lost');
      if (state.flat !== lastFlat) ev('telemetry', 'priority', `flight priority now ${state.priority} (${state.flat ? 'flat' : 'protected'})`);
    }
  }
  if (!inMenu) {                                     // recovery messages for the judge faults
    if ((alarms & 16) !== (lastAlarms & 16) && fx.drop) {
      if (alarms & 16) $('log').textContent = 'QNX: command link lost, flight computer is holding position';
      else { $('log').textContent = `QNX: link restored, control returned after ${Math.round(now - fx.drop)} ms`; fx.drop = 0; }
    }
    if ((faults & 4) !== (lastFaults & 4) && fx.upset) {
      if (faults & 4) $('log').textContent = 'QNX: sensor readings corrupted, flight computer is rejecting them';
      else { $('log').textContent = `QNX: readings clean again after ${Math.round(now - fx.upset)} ms, ${state.rejected - fx.rej0} bad readings rejected`; fx.upset = 0; }
    }
    if (auto && (lastAlarms & 8) && !(alarms & 8) && !(alarms & 16)) {   // the flight computer dropped the autopilot (judge fault): hand over to the pilot
      setAuto(false);
      $('log').textContent = 'QNX: autopilot dropped out. Fly by hand, or press T to re-engage';
      sfx.warn();
    }
  }
  lastCam = state.camera_ok; lastFlat = state.flat; lastJob = state.job;
  lastOutcome = outcome; lastAlarms = alarms; lastFaults = faults;
  $('alert').textContent = [
    alarms & 16 ? 'COMMAND LINK LOST: QNX FLIGHT COMPUTER HOLDING POSITION' : '',
    alarms & 4 ? 'WORLD LINK LOST' : '',
    alarms & 8 ? `AUTOPILOT: ${live ? 'QNX FLIGHT COMPUTER' : 'TEST SERVER'} IS FLYING` : '',
    alarms & 2 ? 'COLLISION GUARD HAS CONTROL: TOO FAST' : '',
    alarms & 1 ? (alarms & 8 ? 'THRUSTER FAULT: AUTOPILOT IS CLOSING THE VALVE' : 'THRUSTER FAULT: PRESS F TO CLOSE THE VALVE') : '',
    faults & 4 ? 'RADIATION: SENSOR READING CORRUPTED' : '',
  ].filter(Boolean).join('\n');
  $('result').textContent = ['',
    `DOCKED. ${NAMES[mission]} secured.\nFuel left ${state.fuel.toFixed(0)}%.`,
    'COLLISION. Mission lost.\nPress R to retry.',
    'DRIFTED OUT OF RANGE.\nPress R to retry.'][outcome];
  if (inMenu || completeOn) { $('result').textContent = ''; $('alert').textContent = ''; }
  if (outcome === 1 && hasJob(curContract) && !stale && !inMenu && !completeOn) {
    $('result').textContent = ['', 'DOCKED.\nPress B to start the deorbit burn.', '', 'DEORBIT COMPLETE.\nThe satellite is falling to reentry.', 'OUT OF FUEL.\nThe satellite is still in orbit. Press R to retry.'][state.job] || '';
  }
  $('result').style.color = outcome === 1 && state.job !== 4 ? '#39d98a' : '#ff4d5e';
}
bench.init(showMctl);
openMenu();
connect();
requestAnimationFrame(draw);
