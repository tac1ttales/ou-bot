// Downloads the current metagame into data/meta/<format>/.
//
//   node scripts/update_meta.js <pokemon-showdown folder> [format] [months]
//   node scripts/update_meta.js ../pokemon-showdown gen9ou 12
//
// Needs git, Node.js, and a built copy of Pokemon Showdown (the same one that
// runs the local server). Update Showdown first: its rules tell us what is
// banned today, while the statistics describe last month.
//
// Smogon publishes ladder statistics on the first days of each month. The
// project github.com/pkmn/smogon (MIT licence) turns them into JSON and keeps
// every month in its git history, so git is all we need: the newest version is
// this month's metagame, and older versions show what is rising and falling.
//
// Files written:
//   usage.json   how often each Pokemon was used, month by month
//   latest.json  details for the newest month: moves, items, partners, counters; also what was
//                banned since ("banned") and what is allowed but wasn't used then ("back")
//   sets.json    hand-written sets, from this tier and the ones below it
//   teams.json   Smogon's sample teams, used as practice opponents
'use strict';
const {execFileSync} = require('child_process');
const fs = require('fs');
const path = require('path');

const SOURCE = 'https://github.com/pkmn/smogon.git';
const root = path.join(__dirname, '..');
if (!process.argv[2]) throw new Error('usage: node scripts/update_meta.js <pokemon-showdown folder> [format] [months]');
const {Dex, TeamValidator} = require(path.resolve(process.argv[2], 'dist', 'sim'));
const format = process.argv[3] || 'gen9ou';
const monthsWanted = Number(process.argv[4] || 12);

// Where hand-written sets come from, best source first. Everything legal in a
// lower tier is also legal in OU, and that is where the unusual picks live.
const SET_SOURCES = {
    // Ubers comes last: it helps on the day when something from there is allowed in OU again.
    gen9ou: ['gen9ou', 'gen9uu', 'gen9ru', 'gen9nu', 'gen9pu', 'gen9zu', 'gen9ubers'],
    gen9championsou: ['championsou'],
};
// Last month's statistics can't know a Pokemon that has been allowed only since then. Until next month,
// the ones from the tier it comes from say what it holds and which moves it uses.
const HIGHER_TIER = {gen9ou: 'gen9ubers'};
if (!SET_SOURCES[format]) throw new Error(`unknown format ${format}; known: ${Object.keys(SET_SOURCES).join(', ')}`);

// ---------------------------------------------------------------- git

const cache = path.join(root, 'build', 'smogon-data.git');
const git = (...args) => execFileSync('git', args, {encoding: 'utf8', maxBuffer: 1 << 28, stdio: ['ignore', 'pipe', 'inherit']});
if (fs.existsSync(cache)) {
    git('-C', cache, 'fetch', '--quiet', '--filter=blob:none', 'origin', '+main:main');
} else {
    // "blob:none" skips the contents of old files until we ask for one.
    git('clone', '--quiet', '--bare', '--filter=blob:none', '--single-branch', '--branch', 'main', SOURCE, cache);
}
const readJson = (commit, file) => JSON.parse(git('-C', cache, 'show', `${commit}:data/${file}`));

// ---------------------------------------------------------------- helpers

const toId = text => String(text).toLowerCase().replace(/[^a-z0-9]+/g, '');
const asList = x => (Array.isArray(x) ? x : x === undefined ? [] : [x]);
const spread = (stats, fallback) => ['hp', 'atk', 'def', 'spa', 'spd', 'spe'].map(s => (stats || {})[s] ?? fallback);

// {"Great Tusk": 0.31, ...} -> {"greattusk": 0.31, ...}, without the rare tail
function table(values, limit, smallest = 0.005) {
    const rows = Object.entries(values || {}).filter(([, share]) => share >= smallest);
    rows.sort((a, b) => b[1] - a[1]);
    return Object.fromEntries(rows.slice(0, limit).map(([name, share]) => [toId(name), share]));
}

function save(name, value) {
    const dir = path.join(root, 'data', 'meta', format);
    fs.mkdirSync(dir, {recursive: true});
    // One line per top-level entry keeps the files readable and easy to compare.
    const lines = Object.entries(value).map(([k, v]) => `${JSON.stringify(k)}:${JSON.stringify(v)}`);
    const file = path.join(dir, name);
    fs.writeFileSync(file + '.new', Array.isArray(value) ? `[\n${value.map(v => JSON.stringify(v)).join(',\n')}\n]\n` : `{\n${lines.join(',\n')}\n}\n`);
    fs.renameSync(file + '.new', file);      // so that nobody ever reads half a file
}

// ---------------------------------------------------------------- what is legal today

const dex = Dex.forFormat(format);
const rules = dex.formats.getRuleTable(dex.formats.get(format));
const validator = TeamValidator.get(format);
const speciesAllowed = id => {
    const species = dex.species.get(id);
    return species.exists && !rules.isBannedSpecies(species);
};
// Drops banned options from a set. Returns null when what is left is not legal.
function legalSet(id, set) {
    if (!speciesAllowed(id)) return null;
    const allowed = (type, list) => list.filter(x => !rules.isBanned(`${type}:${x}`));
    const out = {...set, moves: set.moves.map(slot => allowed('move', slot)), abilities: allowed('ability', set.abilities), items: allowed('item', set.items)};
    if (!out.abilities.length) out.abilities = [toId(dex.species.get(id).abilities['0'])];
    if (out.moves.some(slot => !slot.length) || !out.items.length) return null;
    // Ask Showdown about one concrete version of the set.
    const moves = [];
    for (const slot of out.moves) moves.push(slot.find(m => !moves.includes(m)) || slot[0]);
    const asStats = list => Object.fromEntries(['hp', 'atk', 'def', 'spa', 'spd', 'spe'].map((s, i) => [s, list[i]]));
    const problems = validator.validateSet({
        name: '', species: dex.species.get(id).name, moves, ability: out.abilities[0], item: out.items[0], nature: out.natures[0] || 'serious',
        evs: asStats(out.evs[0]), ivs: asStats(out.ivs), teraType: out.tera[0], level: rules.adjustLevel || 100, gender: '',
    }, {});
    if (problems) { rejected.push(`${id} (${set.label}): ${problems[0]}`); return null; }
    return out;
}
const rejected = [];

// ---------------------------------------------------------------- usage

// Each monthly update is a commit titled "Stats (2026-11)".
const history = git('-C', cache, 'log', 'main', '--format=%H %s', '--', `data/stats/${format}.json`)
    .split('\n').map(line => line.match(/^(\w+) Stats \((\d{4}-\d\d)\)$/)).filter(Boolean)
    .filter((m, i, all) => all.findIndex(other => other[2] === m[2]) === i)   // a corrected month appears twice; keep the newer
    .slice(0, monthsWanted).reverse();
if (!history.length) throw new Error(`no monthly statistics found for ${format}`);

const usage = {};
let latest;
for (const [, commit, month] of history) {
    latest = readJson(commit, `stats/${format}.json`);
    usage[month] = {};
    // "weighted" counts strong players' games for more than weak players' games.
    for (const [name, p] of Object.entries(latest.pokemon))
        if (p.usage.weighted >= 0.0005) usage[month][toId(name)] = p.usage.weighted;
}
save('usage.json', usage);

// Last month's favorites can be banned today, and the bot makes up new sets from these lists.
const legalOnly = (type, values) => Object.fromEntries(Object.entries(values || {}).filter(([name]) => !rules.isBanned(`${type}:${toId(name)}`)));
const newestMonth = history[history.length - 1][2];
const details = {month: newestMonth, battles: latest.battles, banned: [], back: [], pokemon: {}};
const describe = (name, p, usage) => ({
    name,
    usage,
    abilities: table(legalOnly('ability', p.abilities), 3),
    items: table(legalOnly('item', p.items), 12),
    tera: table(p.teraTypes, 8),
    moves: table(legalOnly('move', p.moves), 16),
    spreads: Object.fromEntries(Object.entries(p.spreads).sort((a, b) => b[1] - a[1]).slice(0, 5)),
    teammates: table(p.teammates, 40, 0.002),
    // counters: how often the other Pokemon knocked this one out or forced
    // it to leave, and in how many (weighted) meetings that was seen
    counters: Object.fromEntries(Object.entries(p.counters || {}).filter(([, c]) => c[0] >= 20)
        .map(([other, [meetings, fainted, left]]) => [toId(other), [Math.round(meetings), Number((fainted + left).toFixed(3))]])),
});
for (const [name, p] of Object.entries(latest.pokemon)) {
    if (p.usage.weighted < 0.0005) continue;
    if (!speciesAllowed(toId(name))) details.banned.push(toId(name));   // banned since that month
    else details.pokemon[toId(name)] = describe(name, p, p.usage.weighted);
}
if (HIGHER_TIER[format]) {
    for (const [name, p] of Object.entries(readJson('main', `stats/${HIGHER_TIER[format]}.json`).pokemon)) {
        const id = toId(name);
        if (p.usage.weighted < 0.005 || details.pokemon[id] || !speciesAllowed(id)) continue;
        // Nobody knows yet how popular it will be here, so its usage is 0 until recent.json has seen it.
        details.pokemon[id] = {...describe(name, p, 0), teammates: {}, counters: {}};
        details.back.push(id);
    }
}
// Display names, so that exported teams read "Good as Gold" and not "goodasgold".
details.abilityNames = Object.fromEntries(dex.abilities.all().map(a => [a.id, a.name]));
save('latest.json', details);

// ---------------------------------------------------------------- sets

const sampleTeams = readJson('main', `teams/${format}.json`);
const sets = {};
const add = (name, set) => {
    const legal = legalSet(toId(name), set);
    if (legal) (sets[toId(name)] ||= []).push(legal);
};
const toSet = (label, source, s) => ({
    label, source,
    moves: s.moves.map(slot => asList(slot).map(toId)),
    // Smogon leaves the ability out when there is only one sensible choice.
    abilities: asList(s.ability).map(toId),
    items: asList(s.item).map(toId),
    natures: asList(s.nature).map(toId),
    evs: asList(s.evs).map(e => spread(e, 0)),
    ivs: spread(asList(s.ivs)[0], 31),
    tera: asList(s.teratypes || s.teraType),
});

for (const source of SET_SOURCES[format]) {
    const known = new Set(Object.keys(sets));   // a Pokemon's highest tier describes it best
    for (const [name, list] of Object.entries(readJson('main', `sets/${source}.json`)))
        if (!known.has(toId(name))) for (const [label, s] of Object.entries(list)) add(name, toSet(label, source, s));
}
for (const team of sampleTeams)
    for (const s of team.data) add(s.species, toSet(`from ${team.name}`, 'sample team', s));

for (const [id, p] of Object.entries(details.pokemon)) {
    const name = p.name;
    // Used often, but nobody has written a set yet: take the most common choices.
    if (!sets[id] && p.usage >= 0.005 && Object.keys(p.spreads).length) {
        const first = t => Object.keys(t)[0];
        const [nature, numbers] = first(p.spreads).split(':');
        add(name, {
            label: 'most common on ladder', source: 'usage', moves: Object.keys(p.moves).slice(0, 4).map(m => [m]),
            abilities: [first(p.abilities)], items: [first(p.items)], natures: [toId(nature)],
            evs: [numbers.split('/').map(Number)], ivs: spread({}, 31), tera: first(p.tera) === 'nothing' ? [] : [first(p.tera)],
        });
    }
}
save('sets.json', sets);

// A sample team can be out of date too, so ask Showdown about each one.
const showdownTeam = t => t.data.map(s => ({name: '', level: rules.adjustLevel || 100, gender: '', ...s, ivs: {hp: 31, atk: 31, def: 31, spa: 31, spd: 31, spe: 31, ...s.ivs}, evs: {hp: 0, atk: 0, def: 0, spa: 0, spd: 0, spe: 0, ...s.evs}}));
const goodTeams = sampleTeams.filter(t => !validator.validateTeam(showdownTeam(t)));
save('teams.json', goodTeams.map(t => ({
    name: t.name, author: t.author || '',
    pokemon: t.data.map(s => ({species: toId(s.species), ...toSet('', 'sample team', s)})),
})));

console.log(`${format}: ${history.length} months up to ${newestMonth}, ${latest.battles} battles in the newest`);
console.log(`${Object.keys(details.pokemon).length} Pokemon, sets for ${Object.keys(sets).length}, ${goodTeams.length} of ${sampleTeams.length} sample teams still legal`);
console.log(`banned since ${newestMonth}: ${details.banned.join(', ') || 'nothing'}`);
if (details.back.length) console.log(`allowed, but not used in ${newestMonth}: ${details.back.join(', ')}`);
if (rejected.length) console.log(`${rejected.length} sets left out because Showdown rejects them, for example:\n  ${rejected.slice(0, 5).join('\n  ')}`);
