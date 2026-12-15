// Run: node tests/test_log.mjs   (pure logic of web/log.js)
import assert from 'node:assert/strict';
import { createLog, LOG_FORMAT } from '../web/log.js';

const log = createLog();
assert.equal(log.active, false);
assert.equal(log.toJSON(), null);
log.sample({ t: 1, source: 'qnx', p: [1, 2, 3], v: [0, 0, 0], fuel: 99, outcome: 0 }, { dist: 5, closing: 0.1 }, 100);   // ignored: not started
assert.equal(log.toJSON(), null);

const c = { id: 2, name: 'Single repair', client: 'X', payout: 200000, timeLimit: null };
log.start(c, true, 1000, '2026-12-15T10:20:30.123Z');
assert.ok(log.active && !log.finished);
const s = { t: 1.234, source: 'qnx', p: [1.111, 2.222, 3.333], v: [0.0004, 0, 0], fuel: 98.76, outcome: 0, level: 2, alarms: 1, faults: 4,
  camera_ok: 1, priority: 40, flat: 0, misses: 0, jitter_us: 12, jitter_max_us: 90, exec_us: 40, rejected: 3 };
log.sample(s, { dist: 4.5678, closing: 0.1234, auto: true }, 1100);
log.sample(s, { dist: 4, closing: 0.1, auto: true }, 1300);       // inside 500 ms: skipped
log.sample(s, { dist: 3, closing: 0.1, auto: false }, 1700);
log.event('operator', 'fault-injection', 'kill camera process', 2.5, 1800);
log.finish({ outcome: 'docked', payout_total_usd: 199000 });
log.sample(s, { dist: 1, closing: 0.1 }, 3000);                   // ignored: finished
log.event('telemetry', 'x', 'y', 3, 3100);
const out = log.toJSON();
assert.equal(out.format, LOG_FORMAT);
assert.equal(out.sample_count, 2);
assert.equal(out.event_count, 2);
assert.equal(out.samples[0].dist_m, 4.57);
assert.equal(out.samples[0].source, 'qnx');
assert.equal(out.samples[0].fuel_pct, 98.8);
assert.equal(out.events[0].origin, 'operator');
assert.equal(out.events[0].wall_ms, 800);
assert.equal(out.summary.payout_total_usd, 199000);
assert.match(out.note, /NOT QNX/);
assert.equal(out.wall0, undefined);
assert.equal(log.filename(), 'satrescue-2-single-repair-2026-12-15T10-20-30.json');
JSON.parse(JSON.stringify(out));                                   // serialisable
console.log('log tests passed');
