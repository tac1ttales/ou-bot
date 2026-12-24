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
// Luck would make the two differ, so the dice are loaded. A turn is played in one of three ways:
//   quiet    unlikely things never happen, and damage is as high as it can be
//   wild     everything that can happen does (critical hits, burns, flinches), with the lowest damage
//   unlucky  like quiet, but every move that can miss does
// OUBOT_FIXED_DICE in include/state.h loads the dice of our simulator in the same way.
'use strict';
const fs = require('fs');
const path = require('path');

const [, , psPath, turnsWanted = '1000', seedText = '1', only = ''] = process.argv;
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
const skipped = new Set(['illusion', 'imposter', 'transform', 'metronome', 'copycat', 'revivalblessing', 'commander', 'nothing', 'assist', 'mefirst']);

// ---------------------------------------------------------------- teams

const speciesPool = Object.fromEntries(Object.entries(usage).filter(([id]) => dex.species.get(id).exists).map(([id, p]) => [id, p.usage]));
function drawSet(id) {
  const p = usage[id];
  const fine = k => !skipped.has(k);
  const ability = draw(p.abilities, fine);
  if (!ability) return null;
  const moves = [];
  while (moves.length < 4) {
    const move = draw(p.moves, k => fine(k) && !moves.includes(k) && dex.moves.get(k).exists);
    if (!move) break;
    moves.push(move);
  }
  if (!moves.length) return null;
  const species = dex.species.get(id);
  const spread = draw(p.spreads || {}) || 'Serious:84/84/84/84/84/84';
  const [nature, evs] = spread.split(':');
  const names = ['hp', 'atk', 'def', 'spa', 'spd', 'spe'];
  return {
    name: species.name, species: species.name, ability, moves, nature, level: 100, gender: species.gender || 'M',
    item: species.requiredItem ? toID(species.requiredItem) : draw(p.items, fine),
    evs: Object.fromEntries(evs.split('/').map((x, i) => [names[i], Number(x)])),
    ivs: { hp: 31, atk: 31, def: 31, spa: 31, spd: 31, spe: 31 },
    teraType: species.requiredTeraType || dex.types.get(draw(p.tera || {}) || species.types[0]).name,
  };
}
function drawTeam() {
  const team = [];
  while (team.length < 6) {
    const id = draw(speciesPool, k => !team.some(s => dex.species.get(s.species).baseSpecies === dex.species.get(k).baseSpecies));
    const set = drawSet(id);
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
const internal = new Set(['stall', 'choicelock', 'fallen', 'typechange', 'gem', 'trapper', 'furycutter', 'commanded', 'stockpile']);

// Rest always sleeps for 3 (it wakes on the third try). With loaded dice, other sleep never does.
function writeMon(p) {
  const s = p.baseSpecies;
  return {
    species: toID(p.species.name), base: toID(s.name), hp: p.hp, maxhp: p.maxhp, types: p.types, tera: p.teraType, terastallized: !!p.terastallized,
    ability: toID(p.ability), ownAbility: toID(p.baseAbility), item: toID(p.item), status: p.status, statusTurns: statusTurns(p), resting: p.status === 'slp' && p.statusState.startTime === 3,
    timesHit: Math.min(6, p.timesAttacked), stats: boostNames.slice(0, 5).map(k => p.storedStats[k]),
    abilityUsed: !!(p.bondTriggered || p.swordBoost || p.shieldBoost || p.volatiles.protosynthesis?.fromBooster || p.volatiles.quarkdrive?.fromBooster || ['mimikyubusted', 'eiscuenoice'].includes(p.species.id)),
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
    active: p.slotInTeam, mons: side.team6.map(writeMon), boosts: boostNames.map(k => p.boosts[k]), vols, subHp: v.substitute?.hp || 0,
    confusionTurns: v.confusion?.time || 0, tauntTurns: v.taunt?.duration || 0, encoreTurns: v.encore?.duration || 0, encoreMove: slotOf(v.encore?.move),
    disableTurns: v.disable?.duration || 0, disabledMove: slotOf(v.disable?.move), yawnTurns: v.yawn?.duration || 0, lockedTurns: v.lockedmove?.trueDuration || 0,
    trapTurns: v.partiallytrapped?.duration || 0, perishTurns: v.perishsong?.duration || 0, healBlockTurns: v.healblock?.duration || 0,
    throatChopTurns: v.throatchop?.duration || 0, magnetRiseTurns: v.magnetrise?.duration || 0, syrupTurns: v.syrupbomb?.duration || 0,
    lastMove: slotOf(p.lastMove?.id), choiceLock: slotOf(v.choicelock?.move), paradoxStat: boostNames.indexOf((v.protosynthesis || v.quarkdrive)?.bestStat ?? '-'),
    protectStreak: v.stall ? Math.round(Math.log(v.stall.counter) / Math.log(3)) : 0, turnsActive: p.activeTurns, actions: p.activeMoveActions,
    fallen: p.abilityState.fallen || 0, lastMoveFailed: p.moveLastTurnResult === false,
    stealthRock: c.stealthrock ? 1 : 0, spikes: c.spikes?.layers || 0, toxicSpikes: c.toxicspikes?.layers || 0, stickyWeb: c.stickyweb ? 1 : 0,
    reflect: turns('reflect'), lightScreen: turns('lightscreen'), auroraVeil: turns('auroraveil'), tailwind: turns('tailwind'), safeguard: turns('safeguard'), mist: turns('mist'),
    futureTurns: slotTurns('futuremove'), futureSource: side.slotConditions[0].futuremove?.source?.slotInTeam ?? -1, wishTurns: slotTurns('wish'), wishHp: Math.floor(side.slotConditions[0].wish?.hp || 0),
    healingWish: !!(side.slotConditions[0].healingwish || side.slotConditions[0].lunardance), teraUsed: side.pokemon.some(x => x.terastallized),
  };
}
const write = battle => ({
  sides: battle.sides.map(s => writeSide(s, battle)), weather: battle.field.weather, weatherTurns: battle.field.weatherState.duration || 0,
  terrain: battle.field.terrain, terrainTurns: battle.field.terrainState.duration || 0, trickRoom: battle.field.pseudoWeather.trickroom?.duration || 0,
  otherField: Object.keys(battle.field.pseudoWeather).filter(x => x !== 'trickroom'),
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

const describeSet = p => ({ species: toID(p.set.species), item: toID(p.set.item), ability: toID(p.set.ability), nature: toID(p.set.nature), tera: p.teraType, evs: Object.values(p.set.evs), moves: p.set.moves.map(toID) });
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
if (only === '--views') {
  writeViews(Number(turnsWanted));
  process.exit(0);
}

// ---------------------------------------------------------------- playing

let written = 0;
const wanted = Number(turnsWanted);
const lines = [];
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
    battle.way = ['quiet', 'quiet', 'wild', 'unlucky'][below(4)];
    const speeds = battle.sides.map(s => s.active[0].getStat('spe'));
    const logStart = battle.log.length, way = battle.way, replacements = [];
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
    const record = { way, choices, replacements, options, before, after: write(battle), ended: battle.ended, speeds, log };
    record.sets = battle.sides.map(s => s.team6.map(describeSet));
    if (speeds[0] !== speeds[1] && (!only || JSON.stringify([record.sets, log]).includes(only))) { lines.push(JSON.stringify(record)); written++; }
    if (lines.length >= 200) fs.writeSync(1, lines.splice(0).join('\n') + '\n');
  }
  battle.destroy();
}
if (lines.length) fs.writeSync(1, lines.join('\n') + '\n');
