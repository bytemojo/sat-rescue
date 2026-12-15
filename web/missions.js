// Contracts are data, not code: adding one means adding a row here.
// Money is in game dollars. Real servicing contracts are far larger; these are scaled for play.
// Pure functions only (no DOM), so tests/test_contracts.mjs can run them under Node.

// Flip to true when the service jobs (deorbit burn, repairs) exist in the QNX flight computer.
// While false, a contract completes on docking and the briefing says so honestly.
export const JOBS_READY = false;
// Contracts whose service job already runs in the QNX flight computer (jobKind). Others still complete on docking.
export const hasJob = (c) => !!(c && c.jobKind);

// sat: which satellite model (1 Training Buddy, 2 Grandpa Scope, 3 Naija Eagle)
// level: fault level sent to the backend (1 clean, 2 noisy sensors, 3 noise + radiation + stuck thruster)
export const CONTRACTS = [
  { id: 1, name: 'Deorbit', client: 'Meridian Orbital Services', sat: 1, level: 1, payout: 150000, timeLimit: null,
    objective: 'Dock with the dead satellite', job: 'Push it out of orbit so it burns up on reentry',
    tag: 'Docking + deorbit', jobKind: 'deorbit' },
  { id: 2, name: 'Single repair', client: 'Harmattan Telecom', sat: 2, level: 2, payout: 200000, timeLimit: null,
    objective: 'Dock with the telescope', job: 'Swap one failed module for a matching spare',
    tag: 'Docking + 1 repair' },
  { id: 3, name: 'Multi repair', client: 'Harmattan Telecom', sat: 3, level: 2, payout: 250000, timeLimit: null,
    objective: 'Dock with the comms satellite', job: 'Diagnose and replace several parts from a limited spares tray',
    tag: 'Docking + several repairs' },
  { id: 4, name: 'Timed repair', client: 'Sahel Broadcast', sat: 3, level: 3, payout: 275000, timeLimit: 150,
    objective: 'Dock before the ground-contact window closes', job: 'Repair several parts against the clock',
    tag: 'Time limit + faults' },
  { id: 5, name: 'Failure drill', client: 'Meridian Orbital Services', sat: 2, level: 3, payout: 300000, timeLimit: 180,
    objective: 'Dock and keep going when systems fail', job: 'Autopilot drops out, then comms drop: the robot finishes alone',
    tag: 'Autopilot and comms loss' },
];

export const RATES = {
  fuelPerPercent: 400,    // each percent of fuel burned
  latePerSecond: 1500,    // each second beyond the contract time limit
  perDamage: 20000,       // each damage event (not used until repairs exist)
  perWrongPart: 25000,    // each wrong module tried (not used until repairs exist)
};

export const usd = (n) => `${n < 0 ? '-' : ''}$${Math.round(Math.abs(n)).toLocaleString('en-US')}`;
export const contractById = (id) => CONTRACTS.find((c) => c.id === id) || CONTRACTS[0];

// result: { fuelLeft (percent), time (seconds), damage, wrongParts }
// Returns the lines to show and the total. The total never goes below zero.
export function settle(contract, { fuelLeft = 100, time = 0, damage = 0, wrongParts = 0 } = {}) {
  const used = Math.max(0, Math.min(100, 100 - fuelLeft));
  const late = contract.timeLimit ? Math.max(0, time - contract.timeLimit) : 0;
  const lines = [
    ['Contract payout', contract.payout],
    [`Fuel used (${used.toFixed(0)}%)`, -Math.round(used * RATES.fuelPerPercent)],
  ];
  if (contract.timeLimit) lines.push([`Over time limit (${late.toFixed(0)} s late)`, -Math.round(late * RATES.latePerSecond)]);
  if (damage) lines.push([`Damage (${damage})`, -damage * RATES.perDamage]);
  if (wrongParts) lines.push([`Wrong parts (${wrongParts})`, -wrongParts * RATES.perWrongPart]);
  const sum = lines.reduce((a, [, v]) => a + v, 0);
  return { lines, total: Math.max(0, sum), late };
}
