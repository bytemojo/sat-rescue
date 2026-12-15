// Run: node tests/test_contracts.mjs   (pure logic of web/missions.js, no browser needed)
import assert from 'node:assert/strict';
import { CONTRACTS, RATES, settle, usd, contractById } from '../web/missions.js';

assert.equal(CONTRACTS.length, 5);
assert.equal(new Set(CONTRACTS.map((c) => c.id)).size, 5);
for (const c of CONTRACTS) { assert.ok([1, 2, 3].includes(c.sat)); assert.ok([1, 2, 3].includes(c.level)); assert.ok(c.payout > 0); }
assert.equal(usd(150000), '$150,000');
assert.equal(usd(-2500), '-$2,500');
assert.equal(contractById(999).id, 1);

let r = settle(contractById(1), { fuelLeft: 76, time: 132 });          // untimed contract: no late fee
assert.equal(r.total, 150000 - 24 * RATES.fuelPerPercent);
assert.equal(r.late, 0);

r = settle(contractById(4), { fuelLeft: 90, time: 160 });              // limit 150 s: 10 s late
assert.equal(r.late, 10);
assert.equal(r.total, 275000 - 10 * RATES.fuelPerPercent - 10 * RATES.latePerSecond);

r = settle(contractById(2), { fuelLeft: 100, time: 50, damage: 1, wrongParts: 2 });
assert.equal(r.total, 200000 - RATES.perDamage - 2 * RATES.perWrongPart);

r = settle(contractById(1), { fuelLeft: 0, time: 0, damage: 99 });     // never negative
assert.equal(r.total, 0);
console.log('contract tests passed');
