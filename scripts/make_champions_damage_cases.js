#!/usr/bin/env node
// Writes damage test cases for Champions OU to tests/champions_damage_cases.txt.
// Each case plays one real turn in Pokemon Showdown's own simulator, with the
// damage roll fixed to its lowest and then its highest value.
//   node scripts/make_champions_damage_cases.js <built pokemon-showdown folder> [count]
'use strict';
const fs = require('fs');
const path = require('path');
const [, , showdown, count = '4000'] = process.argv;
const { Dex, Battle, Teams } = require(path.join(path.resolve(showdown), 'dist/sim'));
const dex = Dex.mod('champions');
const sets = JSON.parse(fs.readFileSync(path.join(__dirname, '../data/champions/sets.json')));
const STATS = ['hp', 'atk', 'def', 'spa', 'spd', 'spe'];
let seed = 2026;                           // fixed seed, so the cases are reproducible
const rnd = n => {                         // mulberry32
  seed = (seed + 0x6D2B79F5) | 0;
  let t = Math.imul(seed ^ (seed >>> 15), 1 | seed);
  t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
  return Math.floor(((t ^ (t >>> 14)) >>> 0) / 4294967296 * n);
};
const pick = a => a[rnd(a.length)];
const pool = Object.values(sets).flat();
// Moves whose result depends on battle history the test does not describe, fixed
// damage moves that skip the formula, and moves that hit on a later turn.
const skip = new Set(['counter', 'mirrorcoat', 'metalburst', 'comeuppance', 'finalgambit', 'endeavor', 'ragefist', 'lastrespects',
  'superfang', 'boltbeak', 'fishiousrend', 'payback', 'assurance', 'avalanche', 'temperflare', 'stompingtantrum', 'futuresight',
  'focuspunch', 'suckerpunch', 'upperhand', 'poltergeist', 'copycat', 'metronome', 'sleeptalk', 'beatup', 'fling', 'fickle beam', 'ficklebeam',
  'seismictoss', 'nightshade', 'steelroller', 'snore', 'dreameater', 'lastresort', 'belch', 'spitup', 'magnitude', 'naturalgift', 'electroshot']);
const skipAbility = new Set(['imposter', 'illusion', 'trace', 'disguise', 'neutralizinggas', 'wonderguard', 'parentalbond', 'supremeoverlord']);

function build() {
  const s = pick(pool);
  const item = pick(s.items.length ? s.items : ['']), ability = pick(s.abilities);
  const stone = item && dex.items.get(item).megaStone;
  const mega = stone && stone[dex.species.get(s.species).name];
  const boosts = STATS.slice(1).map(() => rnd(4) === 0 ? rnd(5) - 2 : 0);
  const names = s.moves.flat().concat(s.pool || []);
  const attacks = names.filter(m => { const x = dex.moves.get(m); return x.category !== 'Status' && !skip.has(m) && !x.flags.charge; });
  return { s, item, ability, mega, boosts, attacks, nature: pick(s.natures), status: pick(['', '', '', '', 'brn', 'par']), hpPart: rnd(3) === 0 ? 1 + rnd(99) : 100 };
}
const toSet = b => ({
  name: '', species: dex.species.get(b.s.species).name, item: b.item, ability: b.ability, nature: b.nature, level: 50, gender: 'N',
  moves: ['trickroom'], evs: Object.fromEntries(STATS.map((k, i) => [k, b.s.evs[i]])), ivs: Object.fromEntries(STATS.map(k => [k, 31])),
});

function play(a, d, move, field, roll) {
  const battle = new Battle({ formatid: 'gen9championscustomgame', seed: 'sodium,00000000000000000000000000000001' });
  battle.setPlayer('p1', { team: Teams.pack([{ ...toSet(a), moves: [move] }]) });
  battle.setPlayer('p2', { team: Teams.pack([toSet(d)]) });
  battle.makeChoices('team 1', 'team 1');
  const [me, foe] = [battle.p1.active[0], battle.p2.active[0]];
  // The set-up is written straight into the battle, after any Mega Evolution.
  // (Both formes change first, because one may have Intimidate or bring weather.)
  for (const [p, b] of [[me, a], [foe, d]]) if (b.mega) { p.formeChange(b.mega, p.getItem(), true); p.canMegaEvo = false; }
  for (const [p, b] of [[me, a], [foe, d]]) {
    p.boosts = { atk: b.boosts[0], def: b.boosts[1], spa: b.boosts[2], spd: b.boosts[3], spe: b.boosts[4], accuracy: 0, evasion: 0 };
    p.hp = b.hp = Math.max(1, Math.floor(p.maxhp * b.hpPart / 100));
    p.status = b.status;
    p.statusState = { id: b.status, target: p };
  }
  battle.field.weather = field.weather;
  battle.field.weatherState = { id: field.weather, duration: 5 };
  battle.field.terrain = field.terrain;
  battle.field.terrainState = { id: field.terrain, duration: 5 };
  for (const screen of field.screens) foe.side.sideConditions[screen] = { id: screen, target: foe.side, duration: 5 };
  // The defender's Trick Room has the lowest priority, so the attacker always moves first.
  // No luck: moves always hit, never crit, and nobody is fully paralysed.
  battle.randomizer = n => battle.trunc(battle.trunc(n * roll) / 100);
  battle.randomChance = (n, of) => of === 100;
  let first = null;
  const formula = battle.actions.modifyDamage;
  battle.actions.modifyDamage = function (base, user, target, active, quiet) {
    const result = formula.call(this, base, user, target, active, quiet);
    if (user === me && first === null) first = result;
    return result;
  };
  // Items and forme as the attack sees them.
  const before = { me: me.species.id, foe: foe.species.id };
  battle.makeChoices('move 1', 'move 1');
  if (battle.log.some(l => l.startsWith('|cant|p1a'))) return null;
  const immune = battle.log.some(l => l.startsWith('|-immune|p2a'));
  return { damage: first ?? (immune ? 0 : null), before, me, foe };
}

const describe = (b, id, ability) => [id, b.item || '-', ability || b.ability, '-', b.status || '-', b.hp, b.nature, b.s.evs.join('/'), '31/31/31/31/31/31', b.boosts.join('/')].join(' ');
const lines = [];
while (lines.length < +count) {
  const a = build(), d = build();
  const finalAbility = b => b.mega ? dex.abilities.get(dex.species.get(b.mega).abilities[0]).id : b.ability;
  if (!a.attacks.length || skipAbility.has(finalAbility(a)) || skipAbility.has(finalAbility(d)) || a.s.species === 'ditto' || d.s.species === 'ditto') continue;
  const move = pick(a.attacks);
  // Berries that would be eaten before the hit lands, and an item the bot does not model.
  if ([a, d].some(b => (b.item === 'lumberry' && b.status) || (b.item === 'sitrusberry' && b.hpPart <= 55) || b.item === 'normalgem')) continue;
  if (finalAbility(a) === 'unnerve') continue;
  if ([a, d].some(b => b.status === 'brn' && ['waterbubble', 'waterveil', 'thermalexchange'].includes(finalAbility(b)))) continue;   // cannot be burned
  // Protean changes the user's type before it attacks, which the simulator does, not the formula.
  if (['protean', 'libero'].includes(finalAbility(a))) continue;
  // Seeds and similar items are used up when the terrain appears, before the hit.
  if ([a, d].some(b => /seed$/.test(b.item) && b.item !== 'miracleseed')) continue;
  const field = {
    weather: pick(['', '', '', 'sunnyday', 'raindance', 'sandstorm', 'snowscape']),
    terrain: pick(['', '', '', 'electricterrain', 'grassyterrain', 'psychicterrain', 'mistyterrain']),
    screens: rnd(6) === 0 ? [pick(['reflect', 'lightscreen'])] : [],
  };
  if (field.terrain === 'psychicterrain' && dex.moves.get(move).priority > 0) continue;
  if (field.weather === 'sunnyday' && [a, d].some(b => b.status === 'frz')) continue;
  const low = play(a, d, move, field, 85), high = play(a, d, move, field, 100);
  if (!low || !high || low.damage === null || high.damage === null) continue;
  // Aegislash attacks in Blade Forme.
  const attacker = a.s.species === 'aegislash' ? 'aegislashblade' : low.before.me;
  const weather = { sunnyday: 'Sun', raindance: 'Rain', sandstorm: 'Sand', snowscape: 'Snow' }[field.weather] || '-';
  const terrain = field.terrain ? field.terrain[0].toUpperCase() + field.terrain.slice(1).replace('terrain', '') : '-';
  lines.push([describe(a, attacker, finalAbility(a)), describe(d, low.before.foe, finalAbility(d)), move, 0, weather, terrain,
    +field.screens.includes('reflect'), +field.screens.includes('lightscreen'), low.damage, high.damage].join(' | '));
}
fs.writeFileSync(path.join(__dirname, '../tests/champions_damage_cases.txt'), lines.join('\n') + '\n');
console.log(`${lines.length} cases written`);
