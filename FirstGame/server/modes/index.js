import { TeamShowdown } from './TeamShowdown.js';
import { RelicRush } from './RelicRush.js';
import { FreeForAll } from './FreeForAll.js';
import { TargetRange } from './TargetRange.js';
import { HideSeek } from './HideSeek.js';
import { PropHunt } from './PropHunt.js';

const MODES = {
  showdown: TeamShowdown,
  relic: RelicRush,
  ffa: FreeForAll,
  range: TargetRange,
  hideseek: HideSeek,
  prophunt: PropHunt,
};

export function createMode(id, match) {
  const M = MODES[id] || TeamShowdown;
  return new M(match);
}
