import { describe, it, expect, vi } from 'vitest';
import { roundTarget, seriesWinner } from '../server/modes/TeamShowdown.js';
import { holdingTeam, WIN_COINS, timeUpWinner, maxVaults } from '../server/modes/RelicRush.js';
import { PropHunt, PROP_HIT_DAMAGE, DECOY_PENALTY } from '../server/modes/PropHunt.js';
import { readyTimer } from '../server/Room.js';
import { generateCode } from '../server/RoomManager.js';
import { TEAM, SELECT_TIME, SELECT_READY_TIME, ROOM_CODE_LEN, ROOM_CODE_CHARS } from '../shared/constants.js';

describe('Team Showdown round rule', () => {
  it('first to 4 normally', () => {
    expect(roundTarget([0, 0])).toBe(4);
    expect(roundTarget([3, 2])).toBe(4);
    expect(seriesWinner([4, 2])).toBe(TEAM.A);
    expect(seriesWinner([1, 4])).toBe(TEAM.B);
    expect(seriesWinner([3, 2])).toBe(-1);
  });
  it('becomes first to 5 at 3-3', () => {
    expect(roundTarget([3, 3])).toBe(5);
    expect(seriesWinner([4, 3])).toBe(-1); // 3-3 -> 4-3 is not a win any more
    expect(seriesWinner([5, 3])).toBe(TEAM.A);
    expect(seriesWinner([4, 5])).toBe(TEAM.B);
  });
});

describe('select ready timer', () => {
  it('drops to 3s when everyone is ready', () => {
    expect(readyTimer(SELECT_TIME, true)).toBe(SELECT_READY_TIME);
    expect(readyTimer(17.4, true)).toBe(SELECT_READY_TIME);
  });
  it('never raises the timer', () => {
    expect(readyTimer(2.1, true)).toBe(2.1);
    expect(readyTimer(SELECT_READY_TIME, true)).toBe(SELECT_READY_TIME);
  });
  it('does nothing until everyone is ready', () => {
    expect(readyTimer(22, false)).toBe(22);
  });
});

describe('Relic Rush holding rule', () => {
  it(`needs ${WIN_COINS}+ coins and the lead`, () => {
    expect(holdingTeam(WIN_COINS, 0)).toBe(TEAM.A);
    expect(holdingTeam(WIN_COINS - 1, 0)).toBe(-1);
    expect(holdingTeam(7, 7)).toBe(-1);
    expect(holdingTeam(6, 8)).toBe(TEAM.B);
    expect(holdingTeam(9, 6)).toBe(TEAM.A);
  });
});

describe('Prop Hunt damage rules', () => {
  const mode = () => {
    const m = Object.create(PropHunt.prototype);
    m.phase = 'seek';
    m.emit = vi.fn();
    m.match = { damage: vi.fn() };
    return m;
  };
  const prop = { id: 2, role: 'prop', sim: { m: { x: 0, y: 0, z: 0 } } };
  const hunter = { id: 1, role: 'hunter', alive: true };

  it('kills a prop in exactly 2 hits, whatever the weapon damage', () => {
    const m = mode();
    const hit1 = m.modifyDamage(prop, 7, hunter, { w: 'thumper' });
    const hit2 = m.modifyDamage(prop, 105, hunter, { w: 'longshot' });
    expect(hit1).toBe(PROP_HIT_DAMAGE);
    expect(hit1 + hit2).toBeGreaterThanOrEqual(100);
    expect(hit1).toBeLessThan(100);
    expect(m.emit).toHaveBeenCalledTimes(2); // a yelp per hit
  });
  it('no damage during the hide phase', () => {
    const m = mode();
    m.phase = 'hide';
    expect(m.modifyDamage(prop, 30, hunter, { w: 'striker' })).toBe(0);
  });
  it(`shooting a decoy costs the hunter ${DECOY_PENALTY} HP`, () => {
    const m = mode();
    m.onDecoyShot(hunter);
    expect(m.match.damage).toHaveBeenCalledWith(hunter, DECOY_PENALTY, hunter, expect.objectContaining({ w: 'guilt' }));
    // and the penalty itself goes through the damage filter untouched
    expect(m.modifyDamage(hunter, DECOY_PENALTY, hunter, { w: 'guilt' })).toBe(DECOY_PENALTY);
  });
  it('props cannot be penalised', () => {
    const m = mode();
    m.onDecoyShot({ ...prop, alive: true });
    expect(m.match.damage).not.toHaveBeenCalled();
  });
});

describe('room codes', () => {
  it('uses the unambiguous alphabet', () => {
    for (const ch of '0O1I') expect(ROOM_CODE_CHARS).not.toContain(ch);
    const code = generateCode(() => false);
    expect(code).toHaveLength(ROOM_CODE_LEN);
    for (const ch of code) expect(ROOM_CODE_CHARS).toContain(ch);
  });
  it('never returns a code that is already in use', () => {
    const used = new Set();
    for (let i = 0; i < 3000; i++) {
      const c = generateCode((x) => used.has(x));
      expect(used.has(c)).toBe(false);
      used.add(c);
    }
  });
  it('retries past collisions', () => {
    // rng that produces "AAAAA" first, then "BBBBB"
    let n = 0;
    const rand = () => (n++ < ROOM_CODE_LEN ? 0 : 1 / ROOM_CODE_CHARS.length);
    const code = generateCode((c) => c === 'AAAAA', rand);
    expect(code).toBe('BBBBB');
  });
});

describe('Relic Rush time-up and vaults', () => {
  it('most relics wins at time-up whatever the count, ties go to sudden death', () => {
    expect(timeUpWinner(1, 0)).toBe(TEAM.A);
    expect(timeUpWinner(2, 5)).toBe(TEAM.B);
    expect(timeUpWinner(0, 0)).toBe(-1);
    expect(timeUpWinner(4, 4)).toBe(-1);
  });
  it('keeps 3-5 vaults open depending on player count', () => {
    expect(maxVaults(1)).toBe(3);
    expect(maxVaults(4)).toBe(4);
    expect(maxVaults(6)).toBe(5);
  });
});
