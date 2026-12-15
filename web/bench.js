// Test bench layout: screen modes, collapsible panels, and the slim stats strip.
// Browser only. It decides what is shown, never what the robot does.

export const MODES = ['full', 'overlay', 'clean'];
export const MODE_LABEL = { full: 'Full', overlay: 'Overlay', clean: 'Game only' };
const KEY_MODE = 'satrescue-screen', KEY_FOLDS = 'satrescue-folds';

const read = (k) => { try { return localStorage.getItem(k); } catch { return null; } };
const write = (k, v) => { try { localStorage.setItem(k, v); } catch { /* storage unavailable */ } };

export function createBench(doc = document) {
  const $ = (id) => doc.getElementById(id);
  let mode = MODES.includes(read(KEY_MODE)) ? read(KEY_MODE) : 'full';
  let folded = new Set();
  try { folded = new Set(JSON.parse(read(KEY_FOLDS) || '[]')); } catch { /* ignore bad data */ }
  const panels = () => [...doc.querySelectorAll('[data-panel]')];
  let onMode = () => {};

  function setMode(m) {
    if (!MODES.includes(m)) return;
    mode = m;
    doc.body.classList.remove(...MODES.map((x) => `mode-${x}`));
    doc.body.classList.add(`mode-${m}`);
    doc.querySelectorAll('[data-mode]').forEach((b) => {
      b.classList.toggle('on', b.dataset.mode === m);
      b.setAttribute('aria-pressed', String(b.dataset.mode === m));
    });
    const cyc = $('screenbtn');
    if (cyc) cyc.textContent = `H · Screen: ${MODE_LABEL[m]}`;
    write(KEY_MODE, m);
    onMode(m);
  }
  const cycle = () => setMode(MODES[(MODES.indexOf(mode) + 1) % MODES.length]);

  function fold(panel, collapsed) {
    panel.classList.toggle('collapsed', collapsed);
    const head = panel.querySelector(':scope > h2');
    if (head) head.setAttribute('aria-expanded', String(!collapsed));
    if (collapsed) folded.add(panel.dataset.panel); else folded.delete(panel.dataset.panel);
    write(KEY_FOLDS, JSON.stringify([...folded]));
  }
  // "Collapse all" keeps panels marked data-keep open, so the Expand all button never disappears.
  function setAllFolded(collapsed) { panels().forEach((p) => fold(p, collapsed && p.hasAttribute('data-keep') ? false : collapsed)); }

  // Every panel with data-panel gets a clickable header (mouse, or Enter when focused).
  function init(onModeChange) {
    if (onModeChange) onMode = onModeChange;
    for (const p of panels()) {
      const head = p.querySelector(':scope > h2');
      if (!head) continue;
      head.classList.add('fold');
      head.tabIndex = 0;
      head.setAttribute('role', 'button');
      head.title = 'Click to collapse or expand';
      const flip = () => fold(p, !p.classList.contains('collapsed'));
      head.addEventListener('click', () => { flip(); head.blur(); });
      head.addEventListener('keydown', (e) => { if (e.code === 'Enter') { e.preventDefault(); e.stopPropagation(); flip(); } });
      fold(p, folded.has(p.dataset.panel));
    }
    doc.querySelectorAll('[data-mode]').forEach((b) => b.addEventListener('click', () => { setMode(b.dataset.mode); b.blur(); }));
    if ($('screenbtn')) $('screenbtn').addEventListener('click', (e) => { cycle(); e.currentTarget.blur(); });
    if ($('restore')) $('restore').addEventListener('click', (e) => { setMode('full'); e.currentTarget.blur(); });
    if ($('fold-all')) $('fold-all').addEventListener('click', (e) => { setAllFolded(true); e.currentTarget.blur(); });
    if ($('unfold-all')) $('unfold-all').addEventListener('click', (e) => { setAllFolded(false); e.currentTarget.blur(); });
    setMode(mode);
  }

  // The slim stats strip shown in Overlay mode. Redrawn only when its text changes.
  let last = '';
  function updateStrip(i) {
    const chip = (label, value, cls = '') => `<span class="chip ${cls}"><i>${label}</i>${value}</span>`;
    const html = [
      chip('Link', i.link[0], i.link[2]),
      chip('Command link', i.cmdOk ? 'OK' : 'LOST', i.cmdOk ? 'good' : 'bad'),
      chip('Autopilot', i.auto ? 'ON' : 'OFF', i.auto ? 'good' : ''),
      chip('Camera', i.camOk ? 'OK' : 'OFFLINE', i.camOk ? 'good' : 'bad'),
      chip('Missed deadlines', i.live ? i.misses : 'n/a', i.live ? (i.misses ? 'bad' : 'good') : ''),
      chip('Worst lateness', i.live ? `${Number(i.jitterMax).toLocaleString('en-US')} µs` : 'n/a'),
      chip('Fuel', `${Math.round(i.fuel)} %`),
      i.job == null ? '' : chip('Service job', `${Math.round(i.job * 100)} %`),
    ].join('');
    if (html !== last) { last = html; $('strip').innerHTML = html; }
  }

  return { init, setMode, cycle, setAllFolded, updateStrip, get mode() { return mode; } };
}
