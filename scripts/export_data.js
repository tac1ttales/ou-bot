#!/usr/bin/env node
// Exports the game data the bot needs from an installed Pokemon Showdown.
//   node scripts/export_data.js <path to pokemon-showdown> <mod> <output folder>
// Example: node scripts/export_data.js server/node_modules/pokemon-showdown gen9 data/gen9
'use strict';
const fs = require('fs');
const path = require('path');

const [, , psPath, mod = 'gen9', outDir = 'data/' + mod] = process.argv;
if (!psPath) {
  console.error('usage: export_data.js <path to pokemon-showdown> <mod> <output folder>');
  process.exit(1);
}
const root = path.resolve(psPath);
const { Dex } = require(path.join(root, 'dist', 'sim'));
const dex = Dex.mod(mod);
const toID = s => ('' + (s ?? '')).toLowerCase().replace(/[^a-z0-9]/g, '');

// Everything that exists in the games, whatever is legal at the moment: what is allowed changes often, and the
// weekly update looks that up by itself. Only things made up by fans are left out. `absent` marks what this
// generation doesn't have ("Past", or "Future" for what was announced for a later game).
const usable = x => x.exists && !['CAP', 'Custom', 'Gigantamax'].includes(x.isNonstandard);
const absent = x => ['Past', 'Future', 'LGPE'].includes(x.isNonstandard) ? x.isNonstandard : undefined;

const giant = s => /(gmax|eternamax)$/.test(s.id);       // formes of the giant battles in Gen 8
const species = dex.species.all().filter(s => usable(s) && !giant(s)).map(s => ({
  id: s.id, name: s.name, base: toID(s.baseSpecies), maxHP: s.maxHP, types: s.types,
  stats: ['hp', 'atk', 'def', 'spa', 'spd', 'spe'].map(k => s.baseStats[k]),
  weight: s.weightkg, abilities: Object.values(s.abilities).map(toID),
  tier: s.tier, nfe: !!s.nfe, requiredItem: toID(s.requiredItem), battleOnly: !!s.battleOnly,
  requiredTera: s.requiredTeraType || '', isMega: !!s.isMega, gender: s.gender || undefined, absent: absent(s),
}));

// Every move that each species of this generation can have, in one line of text per species.
const learnsets = {};
for (const s of dex.species.all().filter(s => usable(s) && !absent(s))) {
  const moves = [...dex.species.getMovePool(s.id)].filter(id => usable(dex.moves.get(id)));
  if (moves.length) learnsets[s.id] = moves.sort().join(' ');
}

const effect = e => e && ({
  chance: e.chance || 100, status: e.status, volatile: e.volatileStatus, boosts: e.boosts,
  selfBoosts: e.self && e.self.boosts, special: e.onHit ? 1 : undefined,
});
const moves = dex.moves.all().filter(m => usable(m) && !m.isZ && !m.isMax).map(m => ({
  id: m.id === 'hiddenpower' ? toID(m.name) : m.id, name: m.name, type: m.type, category: m.category, bp: m.basePower,
  acc: m.accuracy === true ? 0 : m.accuracy, pp: m.pp, noPPBoosts: m.noPPBoosts || undefined,
  prio: m.priority, target: m.target, crit: m.critRatio, willCrit: m.willCrit,
  flags: Object.keys(m.flags), drain: m.drain, recoil: m.recoil, heal: m.heal,
  hits: m.multihit, multiacc: m.multiaccuracy, selfSwitch: m.selfSwitch, forceSwitch: m.forceSwitch,
  status: m.status, volatile: m.volatileStatus, side: m.sideCondition && toID(m.sideCondition),
  slot: m.slotCondition && toID(m.slotCondition), weather: m.weather && toID(m.weather),
  terrain: m.terrain, pseudoWeather: m.pseudoWeather, boosts: m.boosts,
  selfBoosts: (m.self && m.self.boosts) || (m.selfBoost && m.selfBoost.boosts),
  selfVolatile: m.self && m.self.volatileStatus,
  secondaries: m.secondaries ? m.secondaries.map(effect) : undefined,
  offStat: m.overrideOffensiveStat, offMon: m.overrideOffensivePokemon, defStat: m.overrideDefensiveStat,
  ignoreDef: m.ignoreDefensive, ignoreAbility: m.ignoreAbility, ignoreImmunity: m.ignoreImmunity,
  selfdestruct: m.selfdestruct, crash: m.hasCrashDamage, mindBlown: m.mindBlownRecoil,
  damage: m.damage, stalling: m.stallingMove, breaksProtect: m.breaksProtect,
  sheerForce: m.hasSheerForce || undefined, thaws: m.thawsTarget, sleepUsable: m.sleepUsable, absent: absent(m),
}));

const items = dex.items.all().filter(usable).map(i => ({
  id: i.id, name: i.name, fling: i.fling && i.fling.basePower, berry: i.isBerry || undefined,
  choice: i.isChoice || undefined,
  forme: i.forcedForme && toID(i.forcedForme),
  // Items their owner can never lose (masks, Booster Energy...). Soul Dew has users but can be lost.
  users: i.onTakeItem && i.itemUser ? i.itemUser.map(toID) : undefined,
  megaStone: i.megaStone || undefined, absent: absent(i),
}));

const typeNames = dex.types.all().map(t => t.name);
const chart = {};
for (const def of dex.types.all()) {
  // Showdown codes: 0 neutral, 1 weak, 2 resists, 3 immune.
  chart[def.name] = Object.fromEntries(typeNames.map(a => [a, [1, 2, 0.5, 0][def.damageTaken[a] || 0]]));
}

// Opponent set guesses: Battle Factory sets (real competitive sets) first, Random Battle sets as a fallback.
const rb = path.join(root, 'dist', 'data', 'random-battles', 'gen9');
const list = x => (Array.isArray(x) ? x : [x]).map(toID);
const sets = {};
// Banned Pokemon and moves stay in here. data/meta/<format>/legal.json says what a format allows today, and the bot leaves out the rest.
if (mod === 'gen9' && fs.existsSync(path.join(rb, 'factory-sets.json'))) {
  const factory = JSON.parse(fs.readFileSync(path.join(rb, 'factory-sets.json')));
  for (const tier of ['OU', 'UU', 'RU', 'NU', 'PU']) {
    for (const [id, entry] of Object.entries(factory[tier] || {})) {
      const key = toID(id);
      if (sets[key]) continue; // the highest tier wins
      sets[key] = entry.sets.map(s => ({
        source: 'factory-' + tier, species: toID(s.species), weight: s.weight, items: list(s.item), abilities: list(s.ability),
        natures: list(s.nature), tera: Array.isArray(s.teraType) ? s.teraType : [s.teraType],
        evs: ['hp', 'atk', 'def', 'spa', 'spd', 'spe'].map(k => (s.evs || {})[k] || 0),
        ivs: ['hp', 'atk', 'def', 'spa', 'spd', 'spe'].map(k => (s.ivs || {})[k] ?? 31),
        moves: s.moves.map(list),
      }));
    }
  }
  const random = JSON.parse(fs.readFileSync(path.join(rb, 'sets.json')));
  for (const [id, entry] of Object.entries(random)) {
    if (sets[toID(id)]) continue;
    sets[toID(id)] = entry.sets.map(s => ({
      source: 'random', species: toID(id), role: s.role, weight: 10, abilities: list(s.abilities),
      tera: s.teraTypes, pool: list(s.movepool),
    }));
  }
  // Pokemon that this generation doesn't have: how they were played in the last one that had them.
  const known = new Set(moves.map(m => m.id)), away = new Set(species.filter(s => s.absent).map(s => s.id));
  for (const generation of [8, 7, 6, 5, 4]) {
    const file = path.join(rb, '..', 'gen' + generation, 'sets.json');
    if (!fs.existsSync(file)) continue;
    for (const [id, entry] of Object.entries(JSON.parse(fs.readFileSync(file)))) {
      if (sets[id] || !away.has(id)) continue;
      sets[id] = entry.sets.map(s => ({
        source: 'gen' + generation, species: id, role: s.role, weight: 10, abilities: list(s.abilities),
        tera: dex.species.get(id).types, pool: list(s.movepool).filter(m => known.has(m)),
      }));
    }
  }
}

fs.mkdirSync(outDir, { recursive: true });
const write = (name, data) => {
  // One entry per line keeps the files readable and gives small diffs.
  const text = Array.isArray(data) ?
    '[\n' + data.map(x => JSON.stringify(x)).join(',\n') + '\n]\n' :
    '{\n' + Object.entries(data).map(([k, v]) => JSON.stringify(k) + ':' + JSON.stringify(v)).join(',\n') + '\n}\n';
  fs.writeFileSync(path.join(outDir, name), text);
};
write('species.json', species);
write('moves.json', moves);
write('items.json', items);
write('typechart.json', chart);
write('learnsets.json', learnsets);
write('sets.json', sets);
console.log(`${mod}: ${species.length} species, ${moves.length} moves, ${items.length} items, ${Object.keys(sets).length} species with sets`);
