// What good ladder players brought in the last days, from the battles that update_replays.js saved.
//
//   node scripts/update_recent.js <pokemon-showdown folder> [format]
//
// Smogon publishes its statistics once a month, so they are always about a month that is over. This
// closes the gap. It writes data/meta/<format>/recent.json, with
//   usage   on how many teams each Pokemon is. A battle from a week ago counts half as much as one
//           from today, one from two weeks ago a quarter. See docs/meta-teams.md for why a week.
//   teams   the newest teams of strong players, to practice against.
'use strict';
const fs = require('fs');
const path = require('path');
const readline = require('readline');
const {toId, readLog, completeTeam, teamChecker} = require('./replay_teams.js');

if (!process.argv[2]) throw new Error('usage: node scripts/update_recent.js <pokemon-showdown folder> [format]');
const {Dex, TeamValidator} = require(path.resolve(process.argv[2], 'dist', 'sim'));
const format = process.argv[3] || 'gen9ou';

const DAY = 86400;
const HALF_LIFE = 7, USAGE_DAYS = 28;      // after 28 days a battle counts for a sixteenth
const GOOD = 1500;                         // rating of the players whose Pokemon we count
const STRONG = 1600, TEAM_DAYS = 14;       // rating of the players whose teams we keep, and for how long
const MOST_TEAMS = 300, MOST_PER_PLAYER = 3;
const MOST_BATTLES = 5;                    // one player with one team; somebody who plays all day is not a trend

const root = path.join(__dirname, '..');
const metaDir = path.join(root, 'data', 'meta', format);
const replayDir = path.join(root, 'build', 'replays', format);
const readJson = file => JSON.parse(fs.readFileSync(file, 'utf8'));
const dayOf = seconds => new Date(seconds * 1000).toISOString().slice(0, 10);

// Both teams as far as the first lines of the log tell: who, which rating, which six Pokemon.
function previews(log) {
    const sides = {p1: {player: '', rating: 0, pokemon: []}, p2: {player: '', rating: 0, pokemon: []}};
    for (const line of log.split('\n', 200)) {
        const [, type, side, what, , rating] = line.split('|');
        if (type === 'player' && what && !sides[side].player) Object.assign(sides[side], {player: toId(what), rating: Number(rating) || 0});
        else if (type === 'poke') sides[side].pokemon.push(toId(what.split(',')[0]));
        else if (type === 'start') break;
    }
    return sides;
}

async function main() {
    // The files are named after months, so the newest ones come last. 28 days are in at most two of them.
    const files = fs.existsSync(replayDir) ? fs.readdirSync(replayDir).filter(f => f.endsWith('.jsonl')).sort().slice(-2) : [];
    const battles = [];
    for (const file of files)
        for await (const line of readline.createInterface({input: fs.createReadStream(path.join(replayDir, file))}))
            try { battles.push(JSON.parse(line)); } catch { /* the download was stopped halfway through this line */ }
    if (!battles.length) { console.log(`${format}: no saved battles, so recent.json stays as it is. scripts/update_replays.js downloads some.`); return; }
    battles.sort((a, b) => b.uploadtime - a.uploadtime);
    const newest = battles[0].uploadtime;
    // Old saved battles must not pass for the metagame of today.
    if (Date.now() / 1000 - newest > TEAM_DAYS * DAY) { console.log(`${format}: the newest saved battle is from ${dayOf(newest)}, too old to say anything about today.`); return; }

    // --- which Pokemon ---
    const usage = {}, played = {}, strong = [];
    let sides = 0, weightSum = 0, oldest = newest;
    for (const battle of battles) {
        const age = (newest - battle.uploadtime) / DAY;
        if (age > USAGE_DAYS) break;
        for (const [name, side] of Object.entries(previews(battle.log))) {
            if (side.pokemon.length !== 6 || side.rating < GOOD) continue;
            const key = side.pokemon.slice().sort().join();
            const times = played[`${side.player}:${key}`] = (played[`${side.player}:${key}`] || 0) + 1;
            if (times > MOST_BATTLES) continue;
            const weight = 0.5 ** (age / HALF_LIFE);
            for (const id of side.pokemon) usage[id] = (usage[id] || 0) + weight;
            sides++; weightSum += weight; oldest = battle.uploadtime;
            if (times === 1 && age <= TEAM_DAYS && side.rating >= STRONG) strong.push({battle, name, key, ...side});
        }
    }

    // --- which teams ---
    // The same six Pokemon count once, from the newest battle.
    const sets = readJson(path.join(metaDir, 'sets.json')), stats = readJson(path.join(metaDir, 'latest.json')).pokemon;
    const dex = Dex.forFormat(format), validator = TeamValidator.get(format);
    const rules = dex.formats.getRuleTable(dex.formats.get(format));
    const problemsOf = teamChecker(dex, validator, format);
    const teams = [], seen = new Set(), perPlayer = {};
    let leftOut = 0;
    for (const {battle, name, key, player, rating} of strong) {
        if (teams.length === MOST_TEAMS) break;
        if (seen.has(key) || perPlayer[player] === MOST_PER_PLAYER) continue;
        const side = readLog(battle.log, dex)[name];
        const team = side.pokemon.length === 6 && completeTeam(side.pokemon, sets, stats, dex, rules.has('itemclause'));
        if (!team || problemsOf(team)) { leftOut++; continue; }
        seen.add(key);
        perPlayer[player] = (perPlayer[player] || 0) + 1;
        teams.push({event: `ladder, rated ${rating}`, player: '', date: dayOf(battle.uploadtime), link: `https://replay.pokemonshowdown.com/${battle.id}`, exact: false, pokemon: team});
    }

    const share = Object.entries(usage).map(([id, n]) => [id, Number((n / weightSum).toFixed(4))]).filter(([, s]) => s >= 0.0005).sort((a, b) => b[1] - a[1]);
    // First a new file, then its real name, so that a bot that starts right now never reads half of it.
    const file = path.join(metaDir, 'recent.json');
    fs.writeFileSync(file + '.new', `{"from":"${dayOf(oldest)}","to":"${dayOf(newest)}","sides":${sides},"weight":${weightSum.toFixed(1)},\n`
        + `"usage":${JSON.stringify(Object.fromEntries(share))},\n"teams":[\n${teams.map(t => JSON.stringify(t)).join(',\n')}\n]}\n`);
    fs.renameSync(file + '.new', file);
    console.log(`${format}: ${sides} teams of players rated ${GOOD} or higher, ${dayOf(oldest)} to ${dayOf(newest)}`);
    console.log(`${teams.length} different teams of players rated ${STRONG} or higher saved, ${leftOut} left out (banned since, or too little known).`);
}
main();
