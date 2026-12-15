// Procedural sound: every effect is synthesised with the Web Audio API, so there are no audio
// files, no licences and nothing to download. Browser only; it never touches the flight loop.
// Usage: import { sfx, sound } from './audio.js';  sfx.click();  sound.setMuted(true);

let ctx = null, master = null, muted = false, volume = 0.5;
try { muted = localStorage.getItem('satrescue-muted') === '1'; } catch { /* storage unavailable */ }

function ensure() {
  if (ctx) return ctx;
  const AC = window.AudioContext || window.webkitAudioContext;
  if (!AC) return null;
  ctx = new AC();
  master = ctx.createGain();
  master.gain.value = muted ? 0 : volume;
  master.connect(ctx.destination);
  return ctx;
}
// Browsers only start audio after a click or key press.
for (const ev of ['pointerdown', 'keydown']) {
  addEventListener(ev, () => { const c = ensure(); if (c && c.state === 'suspended') c.resume(); }, { passive: true });
}

// One enveloped oscillator. freq may be [from, to] for a sweep.
function tone({ type = 'sine', freq = 440, dur = 0.1, gain = 0.2, at = 0, attack = 0.005 }) {
  const c = ensure();
  if (!c || muted) return;
  const t0 = c.currentTime + at, o = c.createOscillator(), g = c.createGain();
  o.type = type;
  if (Array.isArray(freq)) { o.frequency.setValueAtTime(freq[0], t0); o.frequency.exponentialRampToValueAtTime(freq[1], t0 + dur); }
  else o.frequency.setValueAtTime(freq, t0);
  g.gain.setValueAtTime(0.0001, t0);
  g.gain.exponentialRampToValueAtTime(gain, t0 + attack);
  g.gain.exponentialRampToValueAtTime(0.0001, t0 + dur);
  o.connect(g).connect(master);
  o.start(t0);
  o.stop(t0 + dur + 0.02);
}
function noise({ dur = 0.2, gain = 0.1, at = 0, lowpass = 3000 }) {
  const c = ensure();
  if (!c || muted) return;
  const t0 = c.currentTime + at, len = Math.floor(c.sampleRate * dur), buf = c.createBuffer(1, len, c.sampleRate);
  const d = buf.getChannelData(0);
  for (let i = 0; i < len; i++) d[i] = (Math.random() * 2 - 1) * (1 - i / len);
  const s = c.createBufferSource(), f = c.createBiquadFilter(), g = c.createGain();
  s.buffer = buf;
  f.type = 'lowpass';
  f.frequency.value = lowpass;
  g.gain.value = gain;
  s.connect(f).connect(g).connect(master);
  s.start(t0);
}

export const sfx = {
  hover:   () => tone({ type: 'sine', freq: 1500, dur: 0.035, gain: 0.04 }),
  click:   () => { tone({ type: 'square', freq: [900, 520], dur: 0.06, gain: 0.07 }); tone({ type: 'sine', freq: 1800, dur: 0.04, gain: 0.05, at: 0.012 }); },
  back:    () => tone({ type: 'triangle', freq: [700, 380], dur: 0.09, gain: 0.09 }),
  on:      () => { tone({ type: 'triangle', freq: 520, dur: 0.07, gain: 0.1 }); tone({ type: 'triangle', freq: 780, dur: 0.09, gain: 0.1, at: 0.07 }); },
  off:     () => { tone({ type: 'triangle', freq: 780, dur: 0.07, gain: 0.1 }); tone({ type: 'triangle', freq: 520, dur: 0.09, gain: 0.1, at: 0.07 }); },
  warn:    () => { for (let i = 0; i < 2; i++) tone({ type: 'sawtooth', freq: 440, dur: 0.12, gain: 0.08, at: i * 0.17 }); },
  fault:   () => { noise({ dur: 0.35, gain: 0.12, lowpass: 1800 }); tone({ type: 'sawtooth', freq: [300, 90], dur: 0.35, gain: 0.1 }); },
  lock:    () => { noise({ dur: 0.05, gain: 0.12, lowpass: 5000 }); tone({ type: 'square', freq: 140, dur: 0.08, gain: 0.12 }); tone({ type: 'sine', freq: 880, dur: 0.12, gain: 0.08, at: 0.06 }); },
  success: () => [523, 659, 784, 1047].forEach((f, i) => tone({ type: 'triangle', freq: f, dur: 0.28, gain: 0.11, at: i * 0.11 })),
  failure: () => [392, 330, 262].forEach((f, i) => tone({ type: 'sawtooth', freq: f, dur: 0.35, gain: 0.09, at: i * 0.18 })),
  cash:    () => { tone({ type: 'sine', freq: 1568, dur: 0.1, gain: 0.1 }); tone({ type: 'sine', freq: 2093, dur: 0.22, gain: 0.1, at: 0.08 }); },
};

export const sound = {
  get muted() { return muted; },
  setMuted(m) {
    muted = m;
    try { localStorage.setItem('satrescue-muted', m ? '1' : '0'); } catch { /* ignore */ }
    if (master) master.gain.value = m ? 0 : volume;
  },
  setVolume(v) { volume = Math.max(0, Math.min(1, v)); if (master && !muted) master.gain.value = volume; },
};

// Every <button> in the page gets a click sound and every menu button a hover tick, with no
// per-button wiring. A button can opt out with data-silent, or pick another sound with data-sfx.
document.addEventListener('pointerdown', (e) => {
  const b = e.target.closest && e.target.closest('button');
  if (!b || b.dataset.silent !== undefined) return;
  (sfx[b.dataset.sfx] || sfx.click)();
}, true);
// Menu buttons take focus on hover and on arrow keys, so one focus tick covers both.
document.addEventListener('focusin', (e) => {
  if (e.target.matches && e.target.matches('#menu button')) sfx.hover();
});
// Enter or Space on a focused button has no pointer event, so give it the click sound here.
document.addEventListener('keydown', (e) => {
  if (e.repeat || (e.code !== 'Enter' && e.code !== 'Space')) return;
  const b = document.activeElement;
  if (b && b.tagName === 'BUTTON' && b.dataset.silent === undefined) (sfx[b.dataset.sfx] || sfx.click)();
}, true);
