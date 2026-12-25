// Collects the teams that strong players bring to tournaments and to the top of the ladder.
//
//   node scripts/update_tournaments.js <pokemon-showdown folder> [format] [days]
//
// How it finds them:
//   1. data/meta/tournaments.json lists some tournament battles, complete teams
//      and forum threads to start from. Add your own there.
//   2. Everyone who played in those battles is a strong player. The script looks
//      up their other public replays from the last [days] days (90 by default),
//      and does the same for the opponents it meets that way.
//   3. It keeps tournament battles (their names start with "smogtours-") and
//      ladder battles above minRating.
//   4. Where data/meta/tournaments.json sets savedMinRating, it also takes the battles rated that
//      high among those that update_replays.js has downloaded.
// The result is data/meta/<format>/tournament.json. Downloads are kept in
// build/tournaments, so a second run only fetches what is new.
'use strict';
const {execFile} = require('child_process');
const fs = require('fs');
const path = require('path');
const run = require('util').promisify(execFile);
const {toId, readLog, completeTeam} = require('./replay_teams.js');

if (!process.argv[2]) throw new Error('usage: node scripts/update_tournaments.js <pokemon-showdown folder> [format]');
const {Dex, Teams, TeamValidator} = require(path.resolve(process.argv[2], 'dist', 'sim'));
const format = process.argv[3] || 'gen9ou';
const days = Number(process.argv[4] || 90);
const MAX_PLAYERS = 120, MAX_BATTLES = 500;   // enough to learn from, without hammering the website
const root = path.join(__dirname, '..');
const metaDir = path.join(root, 'data', 'meta', format);
const cacheDir = path.join(root, 'build', 'tournaments');
const savedDir = path.join(root, 'build', 'replays', format);
const dex = Dex.forFormat(format);
const validator = TeamValidator.get(format);
const oneOfEachItem = dex.formats.getRuleTable(dex.formats.get(format)).has('itemclause');
const readJson = file => JSON.parse(fs.readFileSync(file, 'utf8'));

// ---------------------------------------------------------------- downloading

const day = new Date().toISOString().slice(0, 10);
const pause = ms => new Promise(done => setTimeout(done, ms));
async function download(url, cacheName) {
    const file = path.join(cacheDir, cacheName);
    if (fs.existsSync(file)) return fs.readFileSync(file, 'utf8');
    await pause(300);                                   // be gentle with other people's servers
    // curl, because it follows the computer's proxy settings by itself
    let text;
    try {
        text = (await run('curl', ['-sSfL', '--compressed', '--max-time', '15', url], {encoding: 'utf8', maxBuffer: 1 << 26})).stdout;
    } catch (error) {
        console.log(`  could not download ${url}: ${String(error.stderr || error.message).trim().split('\n').pop()}`);
        return null;
    }
    fs.mkdirSync(cacheDir, {recursive: true});
    fs.writeFileSync(file, text);
    return text;
}

// All pages of a forum thread. Pages can still grow, so they are kept for one day only.
async function readThread(url) {
    const id = url.match(/\.(\d+)\/?$/)[1];
    const first = await download(url, `thread-${id}-1-${day}.html`);
    if (!first) return '';
    const pages = Math.max(1, ...[...first.matchAll(/\/page-(\d+)/g)].map(m => Number(m[1])));
    let all = first;
    for (let page = 2; page <= pages; page++) all += await download(`${url.replace(/\/$/, '')}/page-${page}`, `thread-${id}-${page}-${day}.html`) || '';
    return all;
}

// ---------------------------------------------------------------- teams

const sets = readJson(path.join(metaDir, 'sets.json'));
const stats = readJson(path.join(metaDir, 'latest.json')).pokemon;
const spread = (values, fallback) => ['hp', 'atk', 'def', 'spa', 'spd', 'spe'].map(s => (values || {})[s] ?? fallback);

// The same shape as the entries of teams.json, from a complete Showdown team
const fromExport = team => team.map(s => ({
    species: toId(s.species || s.name), label: '', source: 'tournament', moves: s.moves.map(m => [toId(m)]), abilities: [toId(s.ability)], items: [toId(s.item)],
    natures: [toId(s.nature || 'serious')], evs: [spread(s.evs, 0)], ivs: spread(s.ivs, 31), tera: s.teraType ? [s.teraType] : [], guessed: [],
}));
const toShowdown = team => team.map(s => ({
    name: '', species: dex.species.get(s.species).name, moves: s.moves.map(m => m[0]), ability: s.abilities[0], item: s.items[0], nature: s.natures[0], gender: '',
    evs: Object.fromEntries(['hp', 'atk', 'def', 'spa', 'spd', 'spe'].map((k, i) => [k, s.evs[0][i]])),
    ivs: Object.fromEntries(['hp', 'atk', 'def', 'spa', 'spd', 'spe'].map((k, i) => [k, s.ivs[i]])),
    teraType: s.tera[0], level: dex.formats.getRuleTable(dex.formats.get(format)).adjustLevel || 100,
}));
const problemsOf = team => validator.validateTeam(toShowdown(team));

const isTournament = id => id.startsWith('smogtours-');   // played on Smogon's tournament server

async function main() {
    const start = readJson(path.join(root, 'data', 'meta', 'tournaments.json'))[format];
    if (!start) throw new Error(`data/meta/tournaments.json has no entry for ${format}`);
    let html = '';
    for (const url of start.threads) html += await readThread(url);
    const linked = [...html.matchAll(new RegExp(`replay\\.pokemonshowdown\\.com/(smogtours-${format}-\\d+(?:-\\w+pw)?)`, 'g'))].map(m => m[1]);
    const pasteIds = new Set([...start.pastes, ...[...html.matchAll(/pokepast\.es\/([0-9a-f]{16})/g)].map(m => m[1])]);

    // --- find battles ---
    const oldest = Date.now() / 1000 - days * 86400;
    const search = async (query, name) => JSON.parse(await download(`https://replay.pokemonshowdown.com/search.json?format=${format}&${query}`, `search-${format}-${name}-${day}.json`) || '[]');
    const read = async id => JSON.parse(await download(`https://replay.pokemonshowdown.com/${id}.json`, `${id}.json`) || 'null');
    const good = r => r.uploadtime >= oldest && !r.private && (isTournament(r.id) || r.rating >= start.minRating);

    const players = new Map(), found = new Map();       // id -> name, battle id -> when it was played
    const addPlayer = name => { if (players.size < MAX_PLAYERS && !players.has(toId(name))) players.set(toId(name), name); };
    for (const id of new Set([...start.replays, ...linked])) {
        const replay = await read(id);
        if (!replay) continue;
        replay.players.forEach(addPlayer);
        if (good(replay)) found.set(id, replay.uploadtime);
    }
    if (!players.size) for (const r of await search('sort=rating', 'top')) if (good(r)) r.players.forEach(addPlayer);
    for (const [id, name] of players) {   // the map grows while we walk through it, which is what we want
        for (const r of (await search(`user=${encodeURIComponent(name)}`, id)).filter(good)) {
            found.set(r.id, r.uploadtime);
            // Opponents from a tournament are strong players too. On the ladder that is less certain.
            if (isTournament(r.id)) r.players.forEach(addPlayer);
        }
    }
    const newest = [...found].sort((a, b) => b[1] - a[1]).slice(0, MAX_BATTLES).map(([id]) => id);
    const battles = (await Promise.all([0, 1, 2].map(async lane => {     // three downloads at a time
        const out = [];
        for (let i = lane; i < newest.length; i += 3) out.push(await read(newest[i]));
        return out;
    }))).flat().filter(Boolean);
    // Battles that update_replays.js already downloaded cost the website nothing. With few tournament battles
    // to learn from, as in Champions, they are the main source.
    if (start.savedMinRating && fs.existsSync(savedDir)) {
        const have = new Set(newest);
        for (const file of fs.readdirSync(savedDir).filter(f => f.endsWith('.jsonl')))
            for (const line of fs.readFileSync(path.join(savedDir, file), 'utf8').split('\n')) {
                if (!line.endsWith('}')) continue;           // cut off by a stop
                const replay = JSON.parse(line);
                if (replay.rating >= start.savedMinRating && replay.uploadtime >= oldest && !have.has(replay.id)) battles.push(replay);
            }
    }

    // --- read teams ---
    // The same player with the same six Pokemon counts once, however many battles they played.
    const entries = new Map();
    for (const replay of battles) {
        for (const side of Object.values(readLog(replay.log, dex))) {
            if (side.pokemon.length !== 6) continue;
            const key = `${toId(side.player)}:${side.pokemon.map(p => p.base).sort().join()}`;
            if (!entries.has(key)) entries.set(key, {side, replay, battles: 0, wins: 0});
            const entry = entries.get(key);
            entry.battles++;
            entry.wins += side.won ? 1 : 0;
            // Keep the battle that shows the most.
            const shown = s => s.pokemon.reduce((sum, p) => sum + p.moves.length + (p.item ? 1 : 0), 0);
            if (shown(side) > shown(entry.side)) Object.assign(entry, {side, replay});
        }
    }
    const usage = {}, teams = [];
    let leftOut = 0;
    for (const {side, replay, battles: played, wins} of entries.values()) {
        for (const p of side.pokemon) {
            const count = usage[toId(p.species)] ||= {teams: 0, battles: 0, wins: 0};
            count.teams++; count.battles += played; count.wins += wins;
        }
        const team = completeTeam(side.pokemon, sets, stats, dex, oneOfEachItem);
        const problems = !team ? ['no known set for one of them'] : problemsOf(team);
        if (problems) { leftOut++; if (process.env.VERBOSE) console.log(`  left out: ${side.player}, ${problems[0]}`); continue; }
        // Ladder players did not sign up to be named, so only tournament teams keep their player.
        teams.push({event: isTournament(replay.id) ? 'Smogon tournament' : `ladder, rated ${replay.rating}`, player: isTournament(replay.id) ? side.player : '', battles: played, wins, date: new Date(replay.uploadtime * 1000).toISOString().slice(0, 10),
            link: `https://replay.pokemonshowdown.com/${replay.id}`, exact: false, pokemon: team});
    }
    let complete6 = 0;
    for (const id of pasteIds) {
        const text = await download(`https://pokepast.es/${id}/json`, `paste-${id}.json`);
        if (!text) continue;
        const paste = JSON.parse(text);
        const team = fromExport(Teams.import(paste.paste) || []);
        if (team.length !== 6 || problemsOf(team)) { leftOut++; continue; }
        complete6++;
        teams.push({event: 'posted by its player', player: paste.author || '', battles: 0, wins: 0, date: '', link: `https://pokepast.es/${id}`, exact: true, pokemon: team});
    }

    const table = Object.fromEntries(Object.entries(usage).sort((a, b) => b[1].teams - a[1].teams));
    const lines = list => '[\n' + list.map(x => JSON.stringify(x)).join(',\n') + '\n]';
    fs.writeFileSync(path.join(metaDir, 'tournament.json'),
        `{"updated":"${day}","days":${days},"battles":${battles.length},"sides":${entries.size},\n"usage":${JSON.stringify(table)},\n"teams":${lines(teams)}}\n`);
    const since = new Date(1000 * Math.min(...battles.map(b => b.uploadtime))).toISOString().slice(0, 10);
    const tour = battles.filter(b => isTournament(b.id)).length;
    console.log(`${format}: ${tour} tournament battles and ${battles.length - tour} high ladder battles, the newest of ${found.size} by ${players.size} players since ${since}`);
    console.log(`${entries.size} different teams seen. ${teams.length} saved: ${complete6} complete, ${teams.length - complete6} partly guessed. ${leftOut} left out (banned since, or too little known).`);
}
main();
