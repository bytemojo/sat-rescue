// Mission log: records what the flight computer reported during one contract attempt.
// Pure logic (no DOM) so tests/test_log.mjs can run it under Node.
//
// Honesty rules baked into the file:
//  * every sample says where it came from ("qnx" = live QNX 8.0 flight computer, "mock" = Linux test server);
//  * events say who caused them: "operator" (the player or the judges' Master Control) or
//    "telemetry" (the browser noticed a change in what the flight computer reported);
//  * payout, distance and closing speed are computed in the browser from the telemetry;
//  * it is a game log from one run in a virtual machine, not flight data and not a performance validation.

export const LOG_FORMAT = 'satrescue-log-1';
export const LOG_NOTE = 'Game log. Fields in "samples" come from the flight computer state message; the "source" field '
  + 'says whether that was live QNX 8.0 or the Linux test server (NOT QNX). dist_m, closing_ms and the payout are '
  + 'computed in the browser. Payouts are game dollars. Not flight data; one run in a virtual machine proves nothing about hardware.';

const SAMPLE_EVERY_MS = 500;
const MAX_SAMPLES = 6000;
const MAX_EVENTS = 800;

export function createLog() {
  let L = null, lastSampleWall = -Infinity;

  const api = {
    get active() { return L !== null; },
    get finished() { return L !== null && L.summary !== null; },

    // Begin a new attempt. wall is performance.now() in ms.
    start(contract, assist, wall, isoNow = new Date().toISOString()) {
      L = {
        format: LOG_FORMAT, note: LOG_NOTE,
        contract: { id: contract.id, name: contract.name, client: contract.client, payout_usd: contract.payout, time_limit_s: contract.timeLimit },
        assist, started_at: isoNow, wall0: wall,
        events: [], samples: [], summary: null,
      };
      lastSampleWall = -Infinity;
    },

    event(origin, type, text, simT, wall) {
      if (!L || L.events.length >= MAX_EVENTS) return;
      L.events.push({ sim_t: round(simT, 2), wall_ms: Math.round(wall - L.wall0), origin, type, text });
    },

    // s: the state message from the bridge, plus extras computed by the browser.
    sample(s, extra, wall) {
      if (!L || L.summary || L.samples.length >= MAX_SAMPLES) return;
      if (wall - lastSampleWall < SAMPLE_EVERY_MS) return;
      lastSampleWall = wall;
      L.samples.push({
        sim_t: round(s.t, 2), wall_ms: Math.round(wall - L.wall0), source: s.source,
        p: s.p.map((x) => round(x, 2)), v: s.v.map((x) => round(x, 3)),
        fuel_pct: round(s.fuel, 1), outcome: s.outcome, level: s.level, alarms: s.alarms, faults: s.faults,
        camera_ok: s.camera_ok, priority: s.priority, flat: s.flat,
        deadline_misses: s.misses, jitter_us: s.jitter_us, jitter_max_us: s.jitter_max_us, exec_us: s.exec_us,
        rejected_readings: s.rejected, dist_m: round(extra.dist, 2), closing_ms: round(extra.closing, 3), autopilot: extra.auto ? 1 : 0,
      });
    },

    finish(summary) {
      if (!L || L.summary) return;
      L.summary = summary;
      L.finished_note = 'summary.payout_lines and total are computed in the browser from missions.js rates';
    },

    toJSON() { return L ? { ...L, wall0: undefined, sample_count: L.samples.length, event_count: L.events.length } : null; },

    filename() {
      if (!L) return 'satrescue-log.json';
      const stamp = L.started_at.replace(/[:.]/g, '-').slice(0, 19);
      return `satrescue-${L.contract.id}-${L.contract.name.toLowerCase().replace(/[^a-z0-9]+/g, '-')}-${stamp}.json`;
    },
  };
  return api;
}

function round(x, n) { const k = 10 ** n; return Math.round(x * k) / k; }
