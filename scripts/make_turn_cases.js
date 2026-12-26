#!/usr/bin/env node
// Plays battles in the real Pokemon Showdown and writes down single turns: the position before,
// what both players chose, and the position after. tests/test_turns.cpp plays the same turns in
// our simulator and compares.
//   node scripts/make_turn_cases.js <path to pokemon-showdown> <turns> <seed> > turns.jsonl
//   node scripts/make_turn_cases.js <path to pokemon-showdown> <battles> <seed> --views > views.jsonl
//
// With --views it writes whole battles with fair dice: the messages that player 1 gets, and before
// each decision the true position. tests/test_views.cpp checks that the bot reads them correctly.
//
// With --all-items, most Pokemon hold an item drawn from every item of the game, not only from what
// people use. That tests the rare ones, such as Blunder Policy.
//
// With --ground it plays the scenes of ground_cases.js instead of random battles: who touches the ground, and what that changes.
// Together with --views, it writes the messages of those scenes.
//
// With --mostly-ground, random battles use the moves, abilities and items of that subject much more often than people do.
//
// --abilities and --mostly-abilities do the same for the abilities of ability_cases.js, such as those that work in stages (Gulp
// Missile, Harvest, Moody). In the random battles, those Pokemon and abilities appear much more often than people use them.
//
// Luck would make the two differ, so the dice are loaded. A turn is played in one of three ways:
//   quiet    unlikely things never happen, and damage is as high as it can be
//   wild     everything that can happen does (critical hits, burns, flinches), with the lowest damage
//   unlucky  like quiet, but every move that can miss does
// OUBOT_FIXED_DICE in include/state.h loads the dice of our simulator in the same way.
'use strict';
const fs = require('fs');
const path = require('path');

const args = process.argv.slice(2).filter(x => !['--all-items', '--ground', '--mostly-ground', '--abilities', '--mostly-abilities'].includes(x));
const ground = process.argv.includes('--ground'), mostlyGround = process.argv.includes('--mostly-ground');
const abilities = process.argv.includes('--abilities'), mostlyAbilities = process.argv.includes('--mostly-abilities');
const allItems = process.argv.includes('--all-items');
const [psPath, turnsWanted = '1000', seedText = '1', only = ''] = args;
if (!psPath) {
  console.error('usage: make_turn_cases.js <path to pokemon-showdown> <turns> <seed> [part of a move, ability or item id]');
  process.exit(1);
}
const { Battle, extractChannelMessages } = require(path.join(path.resolve(psPath), 'dist', 'sim', 'battle'));
const { Dex: AllDex } = require(path.join(path.resolve(psPath), 'dist', 'sim'));
const dex = AllDex.mod('gen9');
const toID = s => ('' + (s ?? '')).toLowerCase().replace(/[^a-z0-9]/g, '');
const usage = JSON.parse(fs.readFileSync(path.join(__dirname, '../data/meta/gen9ou/latest.json'))).pokemon;

// ---------------------------------------------------------------- our own dice, for teams and choices

let state = Number(seedText) * 2654435761 >>> 0;
function unit() {
  state = state + 0x6D2B79F5 | 0;
  let t = Math.imul(state ^ state >>> 15, 1 | state);
  t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t;
  return ((t ^ t >>> 14) >>> 0) / 4294967296;
}
const below = n => Math.floor(unit() * n);
// Draws a key by its share. The square root gives rare things a better chance than on the ladder.
function draw(shares, usable = () => true) {
  const list = Object.entries(shares).filter(([k]) => usable(k)).map(([k, v]) => [k, Math.sqrt(v)]);
  let left = unit() * list.reduce((a, [, v]) => a + v, 0);
  for (const [k, v] of list) if ((left -= v) <= 0) return k;
  return list.length ? list[list.length - 1][0] : '';
}

// Our simulator does not play these at all: they copy or call other Pokemon and moves.
const skipped = new Set(['illusion', 'imposter', 'transform', 'copycat', 'revivalblessing', 'commander', 'nothing', 'assist', 'mefirst']);

// ---------------------------------------------------------------- teams

const everyItem = dex.items.all().filter(i => !i.isNonstandard && !i.isPokeball && !i.onTakeItem && !i.itemUser && Object.keys(i).some(k => k.startsWith('on') || k === 'isBerry' || k === 'fling')).map(i => i.id);
const groundMoves = ('roost,roost,roost,earthquake,earthquake,earthpower,highhorsepower,scorchingsands,mudshot,bulldoze,sandtomb,smackdown,gravity,magnetrise,ingrain,gastroacid,' +
  'worryseed,simplebeam,entrainment,doodle,skillswap,soak,magicpowder,magicroom,knockoff,trick,corrosivegas,spikes,toxicspikes,stickyweb,stealthrock,rapidspin,courtchange,' +
  'electricterrain,grassyterrain,mistyterrain,psychicterrain,grassyglide,risingvoltage,expandingforce,mistyexplosion,terrainpulse,uturn,voltswitch,flipturn,fly,bounce,dig,highjumpkick,' +
  'substitute,rest,thunderwave,toxic,confuseray,block,dragontail,whirlwind,icespinner,steelroller,quickattack,suckerpunch,hurricane,thunderbolt,closecombat,shadowball,icebeam,' +
  'energyball,sunsteelstrike,superfang,willowisp,thief,acrobatics,poltergeist,fling').split(',');
const groundAbilities = ('levitate,levitate,levitate,moldbreaker,teravolt,neutralizinggas,arenatrap,eartheater,klutz,electricsurge,grassysurge,mistysurge,psychicsurge,protean,libero,trace,' +
  'galewings,regenerator,magicguard,stickyhold,unburden,simple,contrary,magicbounce,prankster,intimidate,poisonheal,surgesurfer').split(',');
const groundItems = ('airballoon,airballoon,airballoon,ironball,ironball,ringtarget,abilityshield,heavydutyboots,leftovers,electricseed,grassyseed,mistyseed,psychicseed,terrainextender,' +
  'covertcloak,choicescarf,choicespecs,sitrusberry,shucaberry,lifeorb,shedshell,assaultvest,ejectbutton,redcard,blacksludge,rockyhelmet').split(',');
const drawItem = shares => mostlyAbilities && unit() < 0.4 ? stages.items[below(stages.items.length)] : mostlyGround && unit() < 0.6 ? groundItems[below(groundItems.length)] : allItems && unit() < 0.7 ? everyItem[below(everyItem.length)] : draw(shares, k => !skipped.has(k));

const stages = mostlyAbilities ? require('./ability_cases.js').pool : null;
const speciesPool = Object.fromEntries(Object.entries(usage).filter(([id]) => dex.species.get(id).exists).map(([id, p]) => [id, p.usage]));
// One of the Pokemon that have these abilities, with moves that make them work.
function drawStageSet() {
  const [species, own] = stages.pokemon[below(stages.pokemon.length)].split(':');
  const moves = [];
  while (moves.length < 4) { const m = own && unit() < 0.5 && !moves.length ? own.split(',')[0] : stages.moves[below(stages.moves.length)]; if (!moves.includes(m)) moves.push(m); }
  const s = dex.species.get(species), names = ['hp', 'atk', 'def', 'spa', 'spd', 'spe'], list = Object.values(s.abilities);
  const swapped = !dex.abilities.get(list[0]).flags.failskillswap && unit() < 0.5;
  return {
    name: s.name, species: s.name, ability: swapped ? stages.abilities[below(stages.abilities.length)] : toID(list[below(list.length)]), moves, nature: 'Serious', level: 100,
    gender: s.gender || (below(2) ? 'M' : 'F'), item: s.requiredItem ? toID(s.requiredItem) : stages.items[below(stages.items.length)],
    evs: Object.fromEntries(names.map(n => [n, 4 * below(22)])), ivs: Object.fromEntries(names.map(n => [n, 31])), teraType: s.requiredTeraType || dex.types.all()[below(18)].name,
  };
}
function drawSet(id) {
  const p = usage[id];
  const fine = k => !skipped.has(k);
  const ability = mostlyGround && unit() < 0.4 ? groundAbilities[below(groundAbilities.length)] : draw(p.abilities, fine);
  if (!ability) return null;
  const moves = [];
  while (moves.length < 4) {
    const move = mostlyGround && unit() < 0.6 ? groundMoves[below(groundMoves.length)] : draw(p.moves, k => fine(k) && !moves.includes(k) && dex.moves.get(k).exists);
    if (!move) break;
    if (!moves.includes(move)) moves.push(move);
  }
  if (!moves.length) return null;
  const species = dex.species.get(id);
  const spread = draw(p.spreads || {}) || 'Serious:84/84/84/84/84/84';
  const [nature, evs] = spread.split(':');
  const names = ['hp', 'atk', 'def', 'spa', 'spd', 'spe'];
  return {
    name: species.name, species: species.name, ability, moves, nature, level: 100, gender: species.gender || 'M',
    item: species.requiredItem ? toID(species.requiredItem) : drawItem(p.items),
    evs: Object.fromEntries(evs.split('/').map((x, i) => [names[i], Number(x)])),
    ivs: { hp: 31, atk: 31, def: 31, spa: 31, spd: 31, spe: 31 },
    // Tera Stellar has rules of its own, so it gets a share here although people hardly use it.
    teraType: species.requiredTeraType || (below(20) === 0 ? 'Stellar' : dex.types.get(draw(p.tera || {}) || species.types[0]).name),
  };
}
function drawTeam() {
  const team = [];
  while (team.length < 6) {
    const id = draw(speciesPool, k => !team.some(s => dex.species.get(s.species).baseSpecies === dex.species.get(k).baseSpecies));
    const set = mostlyAbilities && unit() < 0.6 ? drawStageSet() : drawSet(id);
    if (set && team.some(s => s.name === set.name)) continue;
    if (set) team.push(set);
  }
  return team;
}

// ---------------------------------------------------------------- loaded dice

function loadDice(battle) {
  battle.way = 'quiet';
  battle.random = (m, n) => {
    if (m === undefined) return battle.way === 'wild' ? 0 : 0.999;
    if (n === undefined) {
      if (m === 100) return battle.way === 'wild' ? 0 : 89;
      if (m === 2 || m === 7) return battle.way === 'wild' ? m - 1 : 0;   // Loaded Dice counts down from the most hits
      return battle.way === 'wild' ? 0 : m - 1;
    }
    return battle.way === 'wild' ? m : n - 1;
  };
  battle.randomChance = (a, b) => battle.way === 'wild' || (battle.way === 'quiet' ? a / b > 0.5 : a >= b);
  battle.sample = list => battle.way === 'wild' ? list[0] : list[list.length - 1];
  battle.randomizer = damage => Math.trunc(Math.trunc(damage * (battle.way === 'wild' ? 85 : 100)) / 100);
  battle.getRandomSwitchable = side => {
    const bench = side.pokemon.filter(p => !p.isActive && !p.fainted).sort((a, b) => a.slotInTeam - b.slotInTeam);
    return bench.length ? battle.sample(bench) : null;
  };
}

// ---------------------------------------------------------------- writing down a position

const boostNames = ['atk', 'def', 'spa', 'spd', 'spe', 'accuracy', 'evasion'];
// A bad poisoning starts over after a switch. We do that when the Pokemon leaves, Showdown when it returns.
const statusTurns = p => p.status === 'tox' ? (p.isActive ? p.statusState.stage : 0) : p.status === 'slp' ? p.statusState.startTime - p.statusState.time : 0;
// Showdown keeps these for itself: they are over by the next turn, or our State has a field for them.
const internal = new Set(['stall', 'choicelock', 'fallen', 'typechange', 'gem', 'metronome', 'trapper', 'furycutter', 'commanded', 'stockpile', 'truant', 'zenmode']);

// Rest always sleeps for 3 (it wakes on the third try). With loaded dice, other sleep never does.
const sameStats = { cramorantgulping: 'cramorant', cramorantgorging: 'cramorant', morpekohangry: 'morpeko', castformsunny: 'castform', castformrainy: 'castform', castformsnowy: 'castform', cherrimsunshine: 'cherrim' };
const stageOf = p => p.species.id === 'cramorantgulping' || p.species.id === 'morpekohangry' || p.volatiles.truant ? 1 : p.species.id === 'cramorantgorging' ? 2 : 0;
function writeMon(p) {
  const s = p.baseSpecies;
  return {
    stage: stageOf(p), gender: p.gender, lastItem: p.lastItem,
    species: sameStats[p.species.id] || toID(p.species.name), base: toID(s.name), hp: p.hp, maxhp: p.maxhp, types: p.types, tera: p.teraType, terastallized: !!p.terastallized, stellarUsed: p.stellarBoostedTypes.slice(),
    ability: toID(p.ability), ownAbility: toID(p.baseAbility), item: toID(p.item), status: p.status, statusTurns: statusTurns(p), resting: p.status === 'slp' && p.statusState.startTime === 3 && p.statusState.source === p,
    timesHit: Math.min(6, p.timesAttacked), stats: boostNames.slice(0, 5).map(k => p.storedStats[k]),
    abilityUsed: !!(p.bondTriggered || p.swordBoost || p.shieldBoost || p.syrupTriggered || p.volatiles.protosynthesis?.fromBooster || p.volatiles.quarkdrive?.fromBooster || ['mimikyubusted', 'eiscuenoice'].includes(p.species.id)),
    pp: p.set.moves.map(m => p.baseMoveSlots.find(x => x.id === toID(m))?.pp ?? 0),
  };
}
function writeSide(side, battle) {
  const p = side.active[0], v = p.volatiles, c = side.sideConditions;
  const slotOf = move => move ? p.set.moves.findIndex(m => toID(m) === toID(move)) : -1;
  const turns = id => c[id] ? c[id].duration : 0;
  const slotTurns = id => { const x = side.slotConditions[0][id]; return x ? x.endingTurn !== undefined ? x.endingTurn - battle.turn + 2 : x.startingTurn !== undefined ? x.startingTurn - battle.turn + 3 : x.duration : 0; };
  const vols = Object.keys(v).filter(k => !internal.has(k) && !(v.twoturnmove && v.twoturnmove.move === k) && k !== 'trapped' || k === 'trapped' && !v.noretreat);
  if (p.abilityState.protean || p.abilityState.libero) vols.push('proteanused');
  return {
    usedItem: !!p.usedItemThisTurn, cudBerry: p.ability === 'cudchew' && p.abilityState.berry ? p.abilityState.berry.id : '', cudTurns: p.ability === 'cudchew' && p.abilityState.counter || 0,
    active: p.slotInTeam, mons: side.team6.map(writeMon), boosts: boostNames.map(k => p.boosts[k]), vols, subHp: v.substitute?.hp || 0,
    confusionTurns: v.confusion?.time || 0, tauntTurns: v.taunt?.duration || 0, encoreTurns: v.encore?.duration || 0, encoreMove: slotOf(v.encore?.move),
    disableTurns: v.disable?.duration || 0, disabledMove: slotOf(v.disable?.move), yawnTurns: v.yawn?.duration || 0, lockedTurns: v.lockedmove?.trueDuration || 0,
    trapTurns: v.partiallytrapped?.duration || 0, perishTurns: v.perishsong?.duration || 0, healBlockTurns: v.healblock?.duration || 0,
    throatChopTurns: v.throatchop?.duration || 0, magnetRiseTurns: v.magnetrise?.duration || 0, syrupTurns: v.syrupbomb?.duration || 0,
    lastMove: slotOf(p.lastMove?.id), choiceLock: slotOf(v.choicelock?.move || (p.ability === 'gorillatactics' && p.abilityState.choiceLock) || ''), paradoxStat: boostNames.indexOf((v.protosynthesis || v.quarkdrive)?.bestStat ?? '-'),
    protectStreak: v.stall ? Math.round(Math.log(v.stall.counter) / Math.log(3)) : 0, turnsActive: p.activeTurns, actions: p.activeMoveActions,
    fallen: p.abilityState.fallen || 0, sameMoves: Math.min(5, v.metronome?.numConsecutive || 0), lastMoveFailed: p.moveLastTurnResult === false,
    stealthRock: c.stealthrock ? 1 : 0, spikes: c.spikes?.layers || 0, toxicSpikes: c.toxicspikes?.layers || 0, stickyWeb: c.stickyweb ? 1 : 0,
    reflect: turns('reflect'), lightScreen: turns('lightscreen'), auroraVeil: turns('auroraveil'), tailwind: turns('tailwind'), safeguard: turns('safeguard'), mist: turns('mist'),
    futureTurns: slotTurns('futuremove'), futureSource: side.slotConditions[0].futuremove?.source?.slotInTeam ?? -1, wishTurns: slotTurns('wish'), wishHp: Math.floor(side.slotConditions[0].wish?.hp || 0),
    healingWish: !!(side.slotConditions[0].healingwish || side.slotConditions[0].lunardance), teraUsed: side.pokemon.some(x => x.terastallized),
  };
}
const write = battle => ({
  sides: battle.sides.map(s => writeSide(s, battle)), weather: battle.field.weather, weatherTurns: battle.field.weatherState.duration || 0,
  terrain: battle.field.terrain, terrainTurns: battle.field.terrainState.duration || 0, trickRoom: battle.field.pseudoWeather.trickroom?.duration || 0,
  gravity: battle.field.pseudoWeather.gravity?.duration || 0, magicRoom: battle.field.pseudoWeather.magicroom?.duration || 0,
  otherField: Object.keys(battle.field.pseudoWeather).filter(x => !['trickroom', 'gravity', 'magicroom'].includes(x)),
});

// What Showdown lets this side choose now: "move 0", "switch 3" and so on, by our own slot numbers.
function legal(side) {
  const p = side.active[0], request = side.activeRequest.active[0], out = [];
  for (const m of request.moves) {
    if (m.disabled) continue;
    if (m.id === 'recharge' || m.id === 'struggle') { out.push(m.id); continue; }
    const slot = p.set.moves.findIndex(x => toID(x) === m.id);
    if (slot >= 0) out.push('move ' + slot);
  }
  if (!request.trapped && !p.trapped) for (const m of side.pokemon) if (!m.isActive && !m.fainted) out.push('switch ' + m.slotInTeam);
  return { choices: out, tera: !!request.canTerastallize };
}
function toShowdown(side, choice) {
  if (choice.startsWith('switch')) return 'switch ' + (side.pokemon.indexOf(side.team6[Number(choice.split(' ')[1])]) + 1);
  if (choice === 'recharge' || choice === 'struggle') return 'move 1';
  const [, slot, tera] = choice.split(' ');
  return 'move ' + toID(side.active[0].set.moves[slot]) + (tera ? ' terastallize' : '');
}

// ---------------------------------------------------------------- whole battles, for the reader

const describeSet = p => ({ species: toID(p.set.species), item: toID(p.set.item), ability: toID(p.set.ability), nature: toID(p.set.nature), tera: p.teraType, evs: Object.values(p.set.evs), ivs: Object.values(p.set.ivs), moves: p.set.moves.map(toID) });
function writeViews(count) {
  for (let k = 0; k < count; k++) {
    const battle = new Battle({ formatid: 'gen9ou', seed: [below(60000), below(60000), below(60000), below(60000)], p1: { name: 'a', team: drawTeam() }, p2: { name: 'b', team: drawTeam() } });
    for (const side of battle.sides) { side.team6 = side.pokemon.slice(); side.team6.forEach((p, i) => { p.slotInTeam = i; }); }
    const steps = [];
    let read = 0;
    const note = () => {
      const lines = extractChannelMessages(battle.log.slice(read).join('\n'), [1])[1].filter(x => x && !x.startsWith('|t:'));
      read = battle.log.length;
      steps.push({ lines, request: battle.p1.activeRequest, state: battle.requestState === 'teampreview' ? null : write(battle) });
    };
    note();
    battle.makeChoices('default', 'default');
    while (!battle.ended && battle.turn < 60) {
      note();
      if (battle.requestState === 'switch') {
        battle.makeChoices(...battle.sides.map(s => {
          const bench = s.pokemon.filter(p => !p.isActive && !p.fainted);
          return s.activeRequest.forceSwitch?.[0] && bench.length ? 'switch ' + (s.pokemon.indexOf(bench[below(bench.length)]) + 1) : '';
        }));
        continue;
      }
      battle.makeChoices(...battle.sides.map(s => {
        const { choices: list, tera } = legal(s);
        const moves = list.filter(x => !x.startsWith('switch')), switches = list.filter(x => x.startsWith('switch'));
        if (switches.length && unit() < 0.2) return toShowdown(s, switches[below(switches.length)]);
        const move = moves[below(moves.length)];
        return toShowdown(s, move + (tera && move.startsWith('move') && unit() < 0.15 ? ' tera' : ''));
      }));
    }
    fs.writeSync(1, JSON.stringify({ sets: battle.sides.map(s => s.team6.map(describeSet)), steps }) + '\n');
    battle.destroy();
  }
}

// ---------------------------------------------------------------- playing

// Plays one turn and returns what the test needs to play it too.
function playTurn(battle, choices, way) {
  const before = write(battle), options = battle.sides.map(legal);
  battle.way = way;
  const speeds = battle.sides.map(s => s.active[0].getStat('spe'));
  const logStart = battle.log.length, replacements = [];
  battle.makeChoices(...battle.sides.map((s, i) => toShowdown(s, choices[i])));
  while (!battle.ended && battle.requestState === 'switch') {
    const picks = battle.sides.map(s => {
      const bench = s.pokemon.filter(p => !p.isActive && !p.fainted);
      return s.activeRequest.forceSwitch?.[0] && bench.length ? bench[below(bench.length)].slotInTeam : -1;
    });
    replacements.push(picks);
    battle.makeChoices(...battle.sides.map((s, i) => picks[i] < 0 ? '' : 'switch ' + (s.pokemon.indexOf(s.team6[picks[i]]) + 1)));
  }
  const log = battle.log.slice(logStart).filter(x => x && !x.startsWith('|t:') && !x.startsWith('|debug') && x !== '|');
  return { way, choices, replacements, options, before, after: write(battle), ended: battle.ended, speeds, log, sets: battle.sides.map(s => s.team6.map(describeSet)) };
}

// The scenes of ground_cases.js or ability_cases.js. Every turn of a scene becomes a case with the scene's name.
function playScenes(views) {
  const wantedMove = (side, text) => {
    const [name, extra] = text.split(' ');
    if (name === 'switch') return text;
    const p = side.active[0], { choices: list } = legal(side);
    if (!name) return list[0];                                   // it has no choice, such as in the middle of Fly
    const slot = 'move ' + p.set.moves.indexOf(name);
    // A move that is not allowed now is itself a case: "options" shows it. Do something else.
    return list.includes(slot) ? slot + (extra === 'tera' && legal(side).tera ? ' tera' : '') : list[0];
  };
  const teamOf = list => list.map(text => {
    const [species, item, ability, moves, extras = ''] = text.split('|');
    const speed = extras.includes('fast') ? 252 : extras.includes('slow') ? 0 : 100;
    const nature = extras.includes('fast') ? 'Jolly' : extras.includes('slow') ? 'Brave' : 'Serious';
    return { name: species, species, item, ability, moves: moves.split(','), nature, level: 100, gender: dex.species.get(species).gender || (/gender=(\w)/.exec(extras) || [])[1] || 'M',
      evs: { hp: 252, atk: 0, def: 0, spa: 0, spd: 0, spe: speed }, ivs: { hp: 31, atk: 31, def: 31, spa: 31, spd: 31, spe: extras.includes('slow') ? 0 : 31 }, teraType: (/tera=(\w+)/.exec(extras) || [])[1] || 'Normal' };
  });
  (abilities ? require('./ability_cases.js').scenes : require('./ground_cases.js')).forEach((scene, number) => {
    // For the messages, every other scene is seen from the other side: there, the bot has to work out who stands on the ground.
    const turned = views && number % 2 === 1, order = list => turned ? [list[1], list[0]] : list;
    const team = order(scene.teams).map(teamOf);
    const battle = new Battle({ formatid: 'gen9ou', seed: [1, 2, 3, 4], p1: { name: 'a', team: team[0] }, p2: { name: 'b', team: team[1] } });
    loadDice(battle);
    for (const side of battle.sides) { side.team6 = side.pokemon.slice(); side.team6.forEach((p, i) => { p.slotInTeam = i; }); }
    const steps = [];
    let read = 0;
    const note = () => {
      const said = extractChannelMessages(battle.log.slice(read).join('\n'), [1])[1].filter(x => x && !x.startsWith('|t:'));
      read = battle.log.length;
      steps.push({ lines: said, request: battle.p1.activeRequest, state: battle.requestState === 'teampreview' ? null : write(battle) });
    };
    if (views) note();
    battle.makeChoices('default', 'default');
    if (views) note();
    for (const turn of scene.turns.map(order)) {
      if (battle.ended) break;
      const choices = battle.sides.map((s, i) => { const c = wantedMove(s, turn[i]); return c.startsWith('switch') && !legal(s).choices.includes(c) ? legal(s).choices[0] : c; });
      const record = playTurn(battle, choices, scene.way);
      if (views) { if (!battle.ended) note(); continue; }
      if (record.speeds[0] === record.speeds[1]) continue;
      lines.push(JSON.stringify({ name: scene.name, ...record }));
      if (lines.length >= 200) fs.writeSync(1, lines.splice(0).join('\n') + '\n');
    }
    if (views) fs.writeSync(1, JSON.stringify({ name: scene.name, sets: battle.sides.map(s => s.team6.map(describeSet)), steps }) + '\n');
    battle.destroy();
  });
  if (lines.length) fs.writeSync(1, lines.join('\n') + '\n');
}

let written = 0;
const wanted = Number(turnsWanted);
const lines = [];
if (only === '--views' && !ground && !abilities) { writeViews(wanted); process.exit(0); }
if (ground || abilities) { playScenes(only === '--views'); process.exit(0); }
while (written < wanted) {
  const battle = new Battle({ formatid: 'gen9ou', seed: [1, 2, 3, below(60000)], p1: { name: 'a', team: drawTeam() }, p2: { name: 'b', team: drawTeam() } });
  loadDice(battle);
  for (const side of battle.sides) { side.team6 = side.pokemon.slice(); side.team6.forEach((p, i) => { p.slotInTeam = i; }); }
  battle.makeChoices('default', 'default');
  for (let turn = 0; turn < 40 && !battle.ended && battle.requestState === 'move'; turn++) {
    const before = write(battle), options = battle.sides.map(legal);
    const choices = options.map(({ choices: list, tera }) => {
      const moves = list.filter(x => !x.startsWith('switch')), switches = list.filter(x => x.startsWith('switch'));
      if (switches.length && unit() < 0.2) return switches[below(switches.length)];
      const move = moves[below(moves.length)];
      return move + (tera && move.startsWith('move') && unit() < 0.15 ? ' tera' : '');
    });
    const record = playTurn(battle, choices, ['quiet', 'quiet', 'wild', 'unlucky'][below(4)]);
    if (record.speeds[0] !== record.speeds[1] && (!only || JSON.stringify([record.sets, record.log]).includes(only))) { lines.push(JSON.stringify(record)); written++; }
    if (lines.length >= 200) fs.writeSync(1, lines.splice(0).join('\n') + '\n');
  }
  battle.destroy();
}
if (lines.length) fs.writeSync(1, lines.join('\n') + '\n');
