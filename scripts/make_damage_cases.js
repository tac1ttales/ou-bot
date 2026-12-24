#!/usr/bin/env node
// Writes damage test cases, computed by Smogon's own calculator, to tests/damage_cases.txt.
//   npm install @smogon/calc && node scripts/make_damage_cases.js <folder with node_modules> [count]
'use strict';
const fs = require('fs');
const path = require('path');
const [, , modules, count = '4000'] = process.argv;
const { calculate, Pokemon, Move, Field, Generations } = require(path.resolve(modules, 'node_modules/@smogon/calc'));
const gen = Generations.get(9);
const dataDir = path.join(__dirname, '../data/gen9');
const sets = JSON.parse(fs.readFileSync(path.join(dataDir, 'sets.json')));
const species = Object.fromEntries(JSON.parse(fs.readFileSync(path.join(dataDir, 'species.json'))).map(s => [s.id, s]));
const moves = Object.fromEntries(JSON.parse(fs.readFileSync(path.join(dataDir, 'moves.json'))).map(s => [s.id, s]));
const items = Object.fromEntries(JSON.parse(fs.readFileSync(path.join(dataDir, 'items.json'))).map(s => [s.id, s]));
let seed = 12345;                          // fixed seed, so the cases are reproducible
const rnd = n => {                         // mulberry32
  seed = (seed + 0x6D2B79F5) | 0;
  let t = Math.imul(seed ^ (seed >>> 15), 1 | seed);
  t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
  return Math.floor(((t ^ (t >>> 14)) >>> 0) / 4294967296 * n);
};
const pick = a => a[rnd(a.length)];
const abilityNames = {};
for (const a of gen.abilities) abilityNames[a.id] = a.name;
const pool = Object.entries(sets).filter(([, v]) => v[0].items).flatMap(([, v]) => v);
// Moves whose result depends on battle history the test does not describe.
const skip = new Set(['beatup', 'counter', 'mirrorcoat', 'metalburst', 'comeuppance', 'finalgambit', 'endeavor', 'ragefist', 'lastrespects',
  'superfang', 'ruination', 'boltbeak', 'fishiousrend', 'payback', 'assurance', 'avalanche', 'temperflare', 'stompingtantrum', 'tripleaxel', 'populationbomb',
  'meteorbeam']);

function build() {
  const s = pick(pool), sp = species[s.species];
  const tera = rnd(3) === 0 ? pick(s.tera) : undefined;
  const boosts = {};
  for (const k of ['atk', 'def', 'spa', 'spd', 'spe']) boosts[k] = rnd(4) === 0 ? rnd(5) - 2 : 0;
  const nature = pick(s.natures);
  const item = pick(s.items), ability = pick(s.abilities);
  const status = pick(['', '', '', '', 'brn', 'par']);
  const evs = Object.fromEntries(['hp', 'atk', 'def', 'spa', 'spd', 'spe'].map((k, i) => [k, s.evs[i]]));
  const ivs = Object.fromEntries(['hp', 'atk', 'def', 'spa', 'spd', 'spe'].map((k, i) => [k, s.ivs[i]]));
  const mon = new Pokemon(gen, sp.name, {
    level: 100, nature: nature[0].toUpperCase() + nature.slice(1), evs, ivs, item: item ? items[item].name : undefined,
    ability: abilityNames[ability], teraType: tera, boosts, status,
  });
  if (rnd(3) === 0) mon.originalCurHP = Math.max(1, Math.floor(mon.maxHP() * (1 + rnd(99)) / 100));
  return { s, mon, tera, item, ability, status, boosts, nature };
}
const line = p => [p.s.species, p.item || '-', p.ability, p.tera || '-', p.status || '-', p.mon.originalCurHP, p.nature,
  p.s.evs.join('/'), p.s.ivs.join('/'), ['atk', 'def', 'spa', 'spd', 'spe'].map(k => p.boosts[k]).join('/')].join(' ');

const out = [];
while (out.length < +count) {
  const a = build(), d = build();
  const id = pick(a.s.moves.flat());
  const m = moves[id];
  if (!m || m.category === 'Status' || skip.has(id) || Array.isArray(m.hits)) continue;
  // The calculator activates these itself in ways that depend on the full field.
  if ([a, d].some(p => ['protosynthesis', 'quarkdrive', 'intimidate', 'download', 'neutralizinggas',
    'analytic', 'libero', 'protean'].includes(p.ability))) continue;
  const weather = pick([undefined, undefined, 'Sun', 'Rain', 'Sand', 'Snow']);
  const terrain = pick([undefined, undefined, undefined, 'Electric', 'Grassy', 'Psychic', 'Misty']);
  const reflect = rnd(6) === 0, screen = rnd(6) === 0, crit = rnd(8) === 0;
  const move = new Move(gen, m.name, { isCrit: crit, ability: abilityNames[a.ability], item: a.item ? items[a.item].name : undefined });
  if (a.tera === 'Stellar') continue;   // depends on which boosts were already used
  let res;
  try {
    res = calculate(gen, a.mon, d.mon, move, new Field({ weather, terrain, defenderSide: { isReflect: reflect, isLightScreen: screen } }));
  } catch (e) { continue; }
  let dmg = res.damage;
  if (Array.isArray(dmg) && Array.isArray(dmg[0])) dmg = dmg[0];         // multi-hit: compare the first hit
  if (!Array.isArray(dmg)) dmg = Array(16).fill(dmg);
  out.push([line(a), line(d), id, crit ? 1 : 0, weather || '-', terrain || '-', reflect ? 1 : 0, screen ? 1 : 0, dmg[0], dmg[15]].join(' | '));
}
fs.writeFileSync(path.join(__dirname, '../tests/damage_cases.txt'), out.join('\n') + '\n');
console.log(out.length + ' cases');
