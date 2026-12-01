// The caller supplies a persistent encounter-slot seed, independent of visit count.
export function visitorDistrict(roster, district, position) {
  if (!Number.isInteger(district) || !roster.floors[district]) throw new RangeError('Unknown district');
  if (position === 'interior') return null;
  if (position !== 'entrance' && position !== 'exit') throw new RangeError('Unknown room position');
  const next = district + (position === 'entrance' ? -1 : 1);
  return roster.floors[next] ? next : null;
}

function mix32(value) {
  value = Math.imul(value ^ (value >>> 16), 0x85ebca6b);
  value = Math.imul(value ^ (value >>> 13), 0xc2b2ae35);
  return (value ^ (value >>> 16)) >>> 0;
}

export function sampleOrdinary(roster, district, position, seed) {
  const away = visitorDistrict(roster, district, position);
  if (!Number.isInteger(seed) || seed < 0 || seed > 0xffffffff) throw new RangeError('Expected unsigned encounter seed');
  const floor = roster.floors[district];
  const rule = roster.encounter_rules.ordinary_draw;
  const draw = mix32(seed ^ Math.imul(district + 1, 0x9e3779b9));
  let origin = 'local', home = district, candidates = floor.enemies;
  if (away !== null && draw % rule.visitor_one_in === 0) {
    origin = 'visitor'; home = away;
    const neighbour = roster.floors[away];
    candidates = neighbour.enemies.filter(entry => entry.id !== neighbour.signature);
  } else if (mix32(draw ^ 0x243f6a88) % rule.roamer_one_in_after_visitor === 0) {
    origin = 'universal'; home = null; candidates = roster.universal_denizens;
  }
  const picked = mix32(draw ^ 0xb7e15162) % candidates.length;
  return { entry: candidates[picked], origin, home };
}
