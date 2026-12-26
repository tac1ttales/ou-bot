// Brings the bot's knowledge of the game up to date: what each Pokemon, move and item is, and what
// the format allows today. Prints what changed since the last time.
//
//   node scripts/update_rules.js <pokemon-showdown folder> [format]
//
// Update Showdown first; scripts/weekly.sh does both. Files written:
//   data/gen9/*.json                   what everything is and does (stats, power, types...)
//   data/meta/<format>/legal.json      what the format bans today, and what this generation doesn't have
//   data/meta/<format>/changes.txt     every change this script has seen, newest first
//
// A new version replaces the old one only after a check, because a bot without its data can't play.
'use strict';
const {execFileSync} = require('child_process');
const fs = require('fs');
const path = require('path');

if (!process.argv[2]) throw new Error('usage: node scripts/update_rules.js <pokemon-showdown folder> [format]');
const showdown = path.resolve(process.argv[2]);
const format = process.argv[3] || 'gen9ou';
const root = path.join(__dirname, '..');
// "files" leaves out sets.json for Champions, which scripts/make_champions_sets.js makes.
const GAMES = {
    gen9ou: {mod: 'gen9', folder: 'data/gen9', files: ['species.json', 'moves.json', 'items.json', 'typechart.json', 'sets.json']},
    gen9championsou: {mod: 'champions', folder: 'data/champions', files: ['species.json', 'moves.json', 'items.json', 'typechart.json']},
};
if (!GAMES[format]) throw new Error(`unknown format ${format}; known: ${Object.keys(GAMES).join(', ')}`);
const {mod, folder, files} = GAMES[format];
const {Dex} = require(path.join(showdown, 'dist', 'sim'));

const MOST_GONE = 0.05;     // when more than this share of the old data is missing, something went wrong

const readJson = file => JSON.parse(fs.readFileSync(file, 'utf8'));
// First a new file, then its real name, so that nobody ever reads half a file.
function save(file, text) {
    fs.mkdirSync(path.dirname(file), {recursive: true});
    fs.writeFileSync(file + '.new', text);
    fs.renameSync(file + '.new', file);
}

const changes = [];
const note = (what, names) => { if (names.length) changes.push(`${what}: ${names.join(', ')}`); };

// ---------------------------------------------------------------- what everything is

const fresh = path.join(root, 'build', 'new-rules', mod), current = path.join(root, folder);
fs.rmSync(fresh, {recursive: true, force: true});
execFileSync(process.execPath, [path.join(__dirname, 'export_data.js'), showdown, mod, fresh], {stdio: 'inherit'});
for (const file of fs.readdirSync(current)) if (!files.includes(file)) fs.copyFileSync(path.join(current, file), path.join(fresh, file));

// The fields in which two entries differ, such as "bp 90 -> 80". Tiers move every month and don't matter in a battle.
function differences(before, after) {
    const short = value => (value === undefined ? 'none' : JSON.stringify(value));
    return [...new Set([...Object.keys(before), ...Object.keys(after)])]
        .filter(key => key !== 'tier' && key !== 'legal' && short(before[key]) !== short(after[key]))
        .map(key => `${key} ${short(before[key])} -> ${short(after[key])}`);
}
// The data also has what only other generations have. Such an entry has the field "absent".
for (const file of ['species.json', 'moves.json', 'items.json']) {
    const what = {'species.json': 'Pokemon', 'moves.json': 'moves', 'items.json': 'items'}[file];
    const present = folder => new Map(readJson(path.join(folder, file)).filter(x => !x.absent).map(x => [x.id, x]));
    const before = present(current), after = present(fresh);
    const gone = [...before.keys()].filter(id => !after.has(id));
    if (gone.length > MOST_GONE * before.size) throw new Error(`${gone.length} of ${before.size} ${what} are missing from the new data, so the old data stays`);
    note(`New ${what}, look whether the simulator knows what they do`, [...after.keys()].filter(id => !before.has(id)).map(id => after.get(id).name));
    note(`${what} that left the game`, gone.map(id => before.get(id).name));
    // A field that every entry gained comes from a new version of export_data.js, not from the game.
    const changed = [...after.keys()].filter(id => before.has(id)).map(id => [after.get(id).name, differences(before.get(id), after.get(id))]).filter(([, d]) => d.length);
    if (changed.length > before.size / 2) changes.push(`Nearly all ${what} are stored in a new way`);
    else note(`Changed ${what}`, changed.map(([name, d]) => `${name} (${d.join('; ')})`));
}

// Can the bot start with the new files?
const bot = path.join(root, 'build', 'oubot');
if (fs.existsSync(bot)) execFileSync(bot, ['teams', '--format', format, '--data', fresh, '--games', '20'], {stdio: ['ignore', 'ignore', 'inherit']});
for (const file of files) save(path.join(current, file), fs.readFileSync(path.join(fresh, file)));

// ---------------------------------------------------------------- what is allowed

const dex = Dex.forFormat(format), rules = dex.formats.getRuleTable(dex.formats.get(format));
const inGame = x => x.exists && (!x.isNonstandard || x.isNonstandard === 'Unobtainable');
const banned = {
    pokemon: dex.species.all().filter(s => inGame(s) && rules.isBannedSpecies(s)),
    moves: dex.moves.all().filter(m => inGame(m) && rules.isBanned(`move:${m.id}`)),
    items: dex.items.all().filter(i => inGame(i) && rules.isBanned(`item:${i.id}`)),
    abilities: dex.abilities.all().filter(a => inGame(a) && rules.isBanned(`ability:${a.id}`)),
};
const names = new Map(Object.values(banned).flat().map(x => [x.id, x.name]));
const legalFile = path.join(root, 'data', 'meta', format, 'legal.json');
const legal = {date: new Date().toISOString().slice(0, 10), banned: Object.fromEntries(Object.entries(banned).map(([kind, list]) => [kind, list.map(x => x.id).sort()]))};
if (fs.existsSync(legalFile)) {
    const before = readJson(legalFile).banned;
    for (const kind of Object.keys(legal.banned)) {
        note(`Banned ${kind}`, legal.banned[kind].filter(id => !before[kind].includes(id)).map(id => names.get(id)));
        const find = {pokemon: dex.species, moves: dex.moves, items: dex.items, abilities: dex.abilities}[kind];
        note(`Allowed again, ${kind}`, before[kind].filter(id => !legal.banned[kind].includes(id)).map(id => find.get(id).name));
    }
}
const elsewhere = all => all.filter(x => x.exists && ['Past', 'Future', 'LGPE'].includes(x.isNonstandard)).map(x => x.id).sort();
legal.absent = {pokemon: elsewhere(dex.species.all()), moves: elsewhere(dex.moves.all()), items: elsewhere(dex.items.all()), abilities: elsewhere(dex.abilities.all())};
const lines = lists => Object.entries(lists).map(([kind, ids]) => `${JSON.stringify(kind)}:${JSON.stringify(ids)}`).join(',\n');
save(legalFile, `{"date":"${legal.date}","banned":{\n${lines(legal.banned)}\n},"absent":{\n${lines(legal.absent)}\n}}\n`);

const changesFile = path.join(root, 'data', 'meta', format, 'changes.txt');
if (changes.length) {
    const older = fs.existsSync(changesFile) ? fs.readFileSync(changesFile, 'utf8') : '';
    save(changesFile, `${legal.date}\n${changes.map(c => `  ${c}\n`).join('')}${older}`);
}
console.log(`${format}: ${Object.values(legal.banned).map((ids, i) => `${ids.length} ${Object.keys(legal.banned)[i]}`).join(', ')} banned. ${changes.length ? 'Changed since the last update:' : 'Nothing changed since the last update.'}`);
for (const change of changes) console.log(`  ${change}`);
