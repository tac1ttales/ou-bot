#!/usr/bin/env node
// Builds data/champions/sets.json, the opponent set guesses for Champions OU, from
// Smogon's published sets and ladder statistics (github.com/pkmn/smogon, MIT licence).
//   node scripts/make_champions_sets.js <championsou sets json> <gen9championsou stats json>
// Run export_data.js for the champions mod first.
'use strict';
const fs = require('fs');
const path = require('path');
const [, , setsPath, statsPath] = process.argv;
if (!statsPath) {
  console.error('usage: make_champions_sets.js <sets/championsou.json> <stats/gen9championsou.json>');
  process.exit(1);
}
const dir = path.join(__dirname, '../data/champions');
const read = f => JSON.parse(fs.readFileSync(f));
const species = Object.fromEntries(read(path.join(dir, 'species.json')).map(s => [s.id, s]));
const items = Object.fromEntries(read(path.join(dir, 'items.json')).map(i => [i.id, i]));
const moves = new Set(read(path.join(dir, 'moves.json')).map(m => m.id));
const curated = read(setsPath);
const stats = read(statsPath).pokemon;

const toID = s => ('' + (s ?? '')).toLowerCase().replace(/[^a-z0-9]/g, '');
const list = x => (Array.isArray(x) ? x : [x]).map(toID);
const STATS = ['hp', 'atk', 'def', 'spa', 'spd', 'spe'];
const stoneOf = {};   // Mega forme id -> { item, from }
for (const item of Object.values(items))
  for (const [from, to] of Object.entries(item.megaStone || {})) stoneOf[toID(to)] = { item: item.id, from: toID(from) };

// The bot picks evenly from a list, so an option used by 40% of players appears
// four times as often as one used by 10%. Options below 3% are left out.
const repeat = table => Object.entries(table || {}).filter(([k, v]) => v >= 0.03 && toID(k) !== 'nothing')
  .flatMap(([k, v]) => Array(Math.max(1, Math.round(v * 20))).fill(toID(k)));

const out = {};
const add = (id, set) => (out[id] = out[id] || []).push(set);
const usage = {};     // share of teams, Mega formes counted under the Pokemon that evolves
for (const [name, s] of Object.entries(stats)) {
  const id = toID(name), base = stoneOf[id] ? stoneOf[id].from : id;
  usage[base] = (usage[base] || 0) + s.usage.weighted;
}

// Half of the weight goes to Smogon's sets, which come first in each list...
for (const [name, sets] of Object.entries(curated)) {
  const id = toID(name), base = stoneOf[id] ? stoneOf[id].from : id;
  if (!species[base]) continue;
  const all = Object.values(sets);
  const seen = new Set(Object.entries(stats).filter(([n]) => toID(n) === base || (stoneOf[toID(n)] || {}).from === base)
    .flatMap(([, x]) => Object.keys(x.moves)).map(toID));
  for (const s of all) {
    add(base, {
      source: 'smogon', species: base, weight: Math.max(1, Math.round(5000 * (usage[base] || 0) / all.length)),
      items: s.item ? list(s.item) : stoneOf[id] ? [stoneOf[id].item] : [],
      // A Mega's listed ability is the one after evolving; the set needs the one before.
      abilities: s.ability && species[base].abilities.includes(toID(s.ability)) ? list(s.ability) : [species[base].abilities[0]],
      natures: list(s.nature), evs: STATS.map(k => (Array.isArray(s.evs) ? s.evs[0] : s.evs)[k] || 0),
      // Published sets can be out of date: keep only moves that ladder players do use.
      moves: s.moves.map(slot => list(slot).filter(m => !seen.size || seen.has(m))).filter(slot => slot.length),
    });
  }
}
// ...and half to what players on the ladder actually use.
for (const [name, s] of Object.entries(stats)) {
  const id = toID(name), mega = stoneOf[id], base = mega ? mega.from : id;
  if (!species[base]) continue;
  const spreads = Object.entries(s.spreads).slice(0, 6);
  const total = spreads.reduce((n, [, v]) => n + v, 0) || 1;
  const own = stats[species[base].name];
  const abilities = repeat(mega ? own && own.abilities : s.abilities);
  for (const [spread, share] of spreads) {
    const [nature, points] = spread.split(':');
    add(base, {
      source: 'usage', species: base, weight: Math.max(1, Math.round(5000 * s.usage.weighted * share / total)),
      items: mega ? [mega.item] : repeat(s.items), abilities: abilities.length ? abilities : species[base].abilities,
      natures: [toID(nature)], evs: points.split('/').map(Number), moves: [],
      pool: repeat(s.moves).filter(m => moves.has(m)),
    });
  }
}
const lines = Object.entries(out).sort(([a], [b]) => (a < b ? -1 : 1)).map(([k, v]) => JSON.stringify(k) + ':' + JSON.stringify(v));
fs.writeFileSync(path.join(dir, 'sets.json'), '{\n' + lines.join(',\n') + '\n}\n');
console.log(`${lines.length} species with sets, ${Object.values(out).filter(s => s[0].source === 'smogon').length} of them with Smogon's own`);
