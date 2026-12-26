// Picks strong teams that the bot has never seen, for the match that every new version plays.
//
//   node scripts/unseen_teams.js <pokemon-showdown folder> <recent.json> <output folder> [options]
//
// recent.json comes from scripts/update_recent.js. For an honest test it must be newer than the data in
// the versions that will play. A team is left out when five of its six Pokemon are together on a team we know.
//
//   --known FOLDER     team files or .json files with teams we know (may be given more than once)
//   --rating 1700      only teams of players rated at least this
//   --max 40           at most this many teams, the highest rated first
'use strict';
const fs = require('fs');
const path = require('path');

const args = process.argv.slice(2);
const known = [], options = {rating: 1700, max: 40}, plain = [];
for (let i = 0; i < args.length; i++) {
    if (args[i] === '--known') known.push(args[++i]);
    else if (args[i].startsWith('--')) {
        if (!(args[i].slice(2) in options)) throw new Error(`unknown option ${args[i]}`);
        options[args[i].slice(2)] = Number(args[++i]);
    } else plain.push(args[i]);
}
const [showdown, source, output] = plain;
if (!output) throw new Error('usage: node scripts/unseen_teams.js <pokemon-showdown folder> <recent.json> <output folder> [--known FOLDER] [--rating 1700] [--max 40]');
const {Dex, Teams, TeamValidator} = require(path.resolve(showdown, 'dist', 'sim'));
const validator = TeamValidator.get('gen9ou');
const SHARED = 5;
const STATS = ['hp', 'atk', 'def', 'spa', 'spd', 'spe'];

const baseOf = name => Dex.species.get(name).id;
const jsonTeams = file => (JSON.parse(fs.readFileSync(file, 'utf8')).teams || []).filter(t => t.pokemon).map(t => t.pokemon.map(p => baseOf(p.species)));

function teamsIn(place) {
    if (!fs.statSync(place).isDirectory()) {
        if (place.endsWith('.json')) return jsonTeams(place);
        if (!place.endsWith('.txt')) return [];
        // A file may hold several teams, each under a line like "=== name ===".
        return fs.readFileSync(place, 'utf8').split(/^===.*===\s*$/m)
            .map(text => (Teams.import(text) || []).map(p => baseOf(p.species))).filter(t => t.length === 6);
    }
    return fs.readdirSync(place).flatMap(f => teamsIn(path.join(place, f)));
}

const seen = known.flatMap(teamsIn).map(t => new Set(t));
const isKnown = six => seen.some(t => six.filter(s => t.has(s)).length >= SHARED);

const rated = JSON.parse(fs.readFileSync(source, 'utf8')).teams
    .map(t => ({...t, rating: Number((/rated (\d+)/.exec(t.event) || [0, 0])[1])}))
    .filter(t => t.pokemon.length === 6 && t.rating >= options.rating)
    .sort((a, b) => b.rating - a.rating);

fs.mkdirSync(output, {recursive: true});
let written = 0;
for (const team of rated) {
    if (written === options.max) break;
    const six = team.pokemon.map(p => baseOf(p.species));
    if (isKnown(six)) continue;
    const sets = team.pokemon.map(p => ({
        name: '', species: Dex.species.get(p.species).name, item: Dex.items.get(p.items[0]).name, ability: Dex.abilities.get(p.abilities[0]).name,
        moves: p.moves.map(m => Dex.moves.get(m[0]).name), nature: Dex.natures.get(p.natures[0]).name, teraType: p.tera[0], level: 100, gender: '',
        evs: Object.fromEntries(STATS.map((s, i) => [s, p.evs[0][i]])), ivs: Object.fromEntries(STATS.map((s, i) => [s, p.ivs[i]])),
    }));
    if (validator.validateTeam(JSON.parse(JSON.stringify(sets)))) continue;      // a wrong guess made it illegal
    seen.push(new Set(six));                                                     // no two test teams alike
    fs.writeFileSync(path.join(output, `r${team.rating}_${six.slice(0, 2).join('_')}.txt`), Teams.export(sets).trim() + '\n');
    written++;
}
console.log(`${written} strong teams that share at most ${SHARED - 1} Pokemon with ${known.length ? 'any team we know' : 'each other'}, in ${output}`);
