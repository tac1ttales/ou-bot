// The teams that the bot met on the public ladder, for the team builder to practice against.
//
//   node scripts/update_faced.js <pokemon-showdown folder> [format] [folder with the saved games]
//
// recent.json knows what good players bring. This is about who we really meet, which depends on our
// own rating and on the hour we play. It reads every games.jsonl in the folder [logs] and the logs
// next to it, and writes data/meta/<format>/faced.json. Names of opponents are left out.
//
// For each team: how often we met it and beat it, the highest rating it had, and its six sets. A log
// only shows part of a set, so when we met a player's team several times, what each game showed is
// put together. "guessed" lists the rest, which comes from the sets and statistics people use.
'use strict';
const fs = require('fs');
const path = require('path');
const {toId, readLog, completeTeam, teamChecker} = require('./replay_teams.js');

if (!process.argv[2]) throw new Error('usage: node scripts/update_faced.js <pokemon-showdown folder> [format] [folder with the saved games]');
const {Dex, TeamValidator} = require(path.resolve(process.argv[2], 'dist', 'sim'));
const format = process.argv[3] || 'gen9ou';
const root = path.join(__dirname, '..');
const logs = path.resolve(process.argv[4] || path.join(root, 'logs'));
const metaDir = path.join(root, 'data', 'meta', format);

const DAYS = 60;            // older games say little about today
const GOOD = 1400;          // weaker opponents are only met on the way up

const readJson = file => JSON.parse(fs.readFileSync(file, 'utf8'));
const dex = Dex.forFormat(format), rules = dex.formats.getRuleTable(dex.formats.get(format));
const problemsOf = teamChecker(dex, TeamValidator.get(format), format);

// ---------------------------------------------------------------- the games

function* gameLists(folder) {
    if (!fs.existsSync(folder)) return;
    for (const entry of fs.readdirSync(folder, {withFileTypes: true}).sort((a, b) => a.name.localeCompare(b.name))) {
        const file = path.join(folder, entry.name);
        if (entry.isDirectory()) yield* gameLists(file);
        else if (entry.name === 'games.jsonl') yield file;
    }
}

const games = new Map();    // by battle, because a folder may have been copied
for (const list of gameLists(logs)) {
    for (const line of fs.readFileSync(list, 'utf8').split('\n')) {
        let game;
        try { game = JSON.parse(line); } catch { continue; }      // empty, or cut off when the bot was stopped
        const log = path.join(path.dirname(list), `${game.battle}.log`);
        if (game.format === format && game.source === 'public ladder' && game.opponent_rating >= GOOD && fs.existsSync(log)) games.set(game.battle, {...game, log});
    }
}
const newest = Math.max(0, ...[...games.values()].map(g => Date.parse(g.date)));

// ---------------------------------------------------------------- the teams

// Adds what one game showed to what we already knew of the same player's team.
function addSeen(known, seen) {
    for (const p of seen) {
        const mine = known.find(k => k.species === p.species);
        const moves = [...new Set([...mine.moves, ...p.moves])];
        if (moves.length <= 4) mine.moves = moves;      // more than four: the set has changed since
        for (const what of ['item', 'ability', 'tera']) mine[what] = mine[what] || p[what];
        for (const what of ['notBoots', 'notChoice', 'notVest']) mine[what] = mine[what] || p[what];
    }
}

const teams = new Map();    // by player and six Pokemon
for (const game of [...games.values()].sort((a, b) => Date.parse(b.date) - Date.parse(a.date))) {
    if (newest - Date.parse(game.date) > DAYS * 86400e3) break;
    const seen = readLog(fs.readFileSync(game.log, 'utf8'), dex)[game.side === 'p1' ? 'p2' : 'p1'].pokemon;
    if (seen.length !== 6) continue;
    const six = seen.map(p => toId(p.species)).sort().join(), key = `${toId(game.opponent)}:${six}`;
    const team = teams.get(key);
    if (team) addSeen(team.pokemon, seen);
    else teams.set(key, {six, date: game.date.slice(0, 10), rating: 0, met: 0, won: 0, pokemon: seen});
    const t = teams.get(key);
    t.met++;
    t.won += game.result;
    t.rating = Math.max(t.rating, Math.round(game.opponent_rating));
}

const sets = readJson(path.join(metaDir, 'sets.json')), stats = readJson(path.join(metaDir, 'latest.json')).pokemon;
const out = new Map();      // by the six Pokemon: players copy each other
let leftOut = 0;
for (const team of teams.values()) {
    const pokemon = completeTeam(team.pokemon, sets, stats, dex, rules.has('itemclause'));
    if (!pokemon || problemsOf(pokemon)) { leftOut++; continue; }
    const same = out.get(team.six);
    if (!same) { out.set(team.six, {event: 'met on the ladder', player: '', date: team.date, exact: false, rating: team.rating, met: team.met, won: team.won, pokemon}); continue; }
    same.met += team.met;
    same.won += team.won;
    same.rating = Math.max(same.rating, team.rating);
}
const all = [...out.values()].sort((a, b) => b.met - a.met || b.rating - a.rating);
if (!all.length) { console.log(`${format}: no public ladder games in ${logs}, so faced.json stays as it is.`); process.exit(0); }

const file = path.join(metaDir, 'faced.json');
fs.writeFileSync(file + '.new', `{"to":"${new Date(newest).toISOString().slice(0, 10)}","teams":[\n${all.map(t => JSON.stringify(t)).join(',\n')}\n]}\n`);
fs.renameSync(file + '.new', file);
console.log(`${format}: ${all.length} different teams met in ${all.reduce((n, t) => n + t.met, 0)} ladder games, ${leftOut} left out (too little known).`);
