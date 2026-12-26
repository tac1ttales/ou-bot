// How often did each team win in arena games?
//
//   node scripts/team_results.js <pokemon-showdown folder> <folder of teams> <folder with logs> [more folders...]
//
// Prints one line per team, the best first: "strong_1 77 100" is 77 wins in 100 games (a tie is half a win).
// It doesn't matter on which side a team played. Two sets with the same Pokemon, item and moves count as the same.
'use strict';
const fs = require('fs');
const path = require('path');
const [showdown, folder, ...logs] = process.argv.slice(2);
if (!logs.length) throw new Error('usage: node scripts/team_results.js <pokemon-showdown folder> <folder of teams> <folder with logs> [more folders...]');
const {Dex, Teams} = require(path.resolve(showdown, 'dist', 'sim'));

// The same text for the same team, in whatever order its Pokemon and moves are.
const toID = Dex.toID;
const nameOf = team => team.map(p => [toID(p.species || p.name), toID(p.item), ...p.moves.map(toID).sort()].join(' ')).sort().join(', ');

const results = new Map();
for (const file of fs.readdirSync(folder).filter(f => f.endsWith('.txt'))) {
    const team = Teams.import(fs.readFileSync(path.join(folder, file), 'utf8'));
    if (team && team.length) results.set(nameOf(team), {name: file.slice(0, -4), wins: 0, games: 0});
}

const count = (packed, result) => {
    const found = results.get(nameOf(Teams.unpack(packed)));
    if (!found) return;
    found.games++;
    found.wins += result;
};
for (const log of logs) {
    for (const line of fs.readFileSync(path.join(log, 'games.jsonl'), 'utf8').split('\n')) {
        if (!line) continue;
        const game = JSON.parse(line);
        if (typeof game.result !== 'number') continue;      // the game broke off
        count(game.team, game.result);
        count(game.opponent_team, 1 - game.result);
    }
}
const rate = r => (r.games ? r.wins / r.games : 0);
for (const r of [...results.values()].sort((a, b) => rate(b) - rate(a))) console.log(r.name, r.wins, r.games);
