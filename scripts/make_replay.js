// Turns battle logs into one HTML page that plays them.
// usage: node make_replay.js [--simple] out.html battle1.log [battle2.log ...]
//
// The normal page uses Showdown's own replay player, with its pictures and animations, so
// watching needs an internet connection. The battle itself stays in the file; nothing is
// uploaded. With --simple the page is plain text and bars, and works offline.
const fs = require('fs');
const path = require('path');

const args = process.argv.slice(2);
const simple = args.includes('--simple');
const [out, ...files] = args.filter(a => a !== '--simple');
if (!out || files.length === 0) {
	console.error('usage: node make_replay.js [--simple] out.html battle1.log [battle2.log ...]');
	process.exit(2);
}
const id = text => text.toLowerCase().replace(/[^a-z0-9]/g, '');
const teamFolder = path.join(__dirname, '..', 'teams');

// ---- Full teams. The log only has what was revealed, so look for the team somewhere else.

// data/gen9 knows the proper names of moves, items and species; packed teams only have ids.
const names = {};
for (const kind of ['species', 'items', 'moves'])
	for (const x of JSON.parse(fs.readFileSync(path.join(__dirname, '..', 'data', 'gen9', kind + '.json'), 'utf8'))) names[x.id] = x.name;
const nameOf = text => names[id(text)] || text;

// "Kingambit||leftovers|..." -> [{species, item, ability, moves, tera}], the format in battles.csv
function unpackTeam(packed) {
	return packed.split(']').map(mon => {
		const p = mon.split('|');
		return {species: nameOf(p[1] || p[0]), item: nameOf(p[2]), ability: p[3], moves: p[4].split(',').map(nameOf), tera: (p[11] || '').split(',')[5] || ''};
	});
}
// The text format that Showdown's teambuilder exports.
function readExport(text) {
	return text.trim().split(/\r?\n\s*\r?\n/).filter(b => /^- /m.test(b)).map(block => {
		const head = block.split('\n')[0], find = re => (block.match(re) || ['', ''])[1].trim();
		const [name, item] = head.split(' @ ');
		return {
			species: (name.match(/\(([^()]{2,})\)/) || ['', name.replace(/\s*\([MF]\)/, '')])[1].trim(),
			item: (item || '').trim(), ability: find(/^Ability: (.*)$/m), tera: find(/^Tera Type: (.*)$/m),
			moves: [...block.matchAll(/^- (.*)$/gm)].map(m => m[1].trim()),
		};
	});
}
const speciesKey = names => names.map(n => id(n.replace(/-\*$/, ''))).sort().join();
const knownTeams = new Map();
for (const file of fs.readdirSync(teamFolder, {recursive: true}).map(String).filter(f => f.endsWith('.txt'))) {
	const team = readExport(fs.readFileSync(path.join(teamFolder, file), 'utf8'));
	knownTeams.set(speciesKey(team.map(m => m.species)), team);
}
// The battle's line in a file next to the log, or undefined.
function rowOf(file, table, start) {
	const from = path.join(path.dirname(file), table);
	return fs.existsSync(from) ? fs.readFileSync(from, 'utf8').split('\n').find(l => l.startsWith(start)) : undefined;
}
// What the bot saved about the battle: which side it was and both teams.
function savedGame(file) {
	const row = rowOf(file, 'games.jsonl', `{"battle":"${path.basename(file, '.log')}",`);
	return row && JSON.parse(row);
}
function teamsOf(file, log, game) {
	if (game) {
		// On the ladder we never learn the whole opposing team, so show what the battle revealed.
		const seen = game.opponent_seen.map(m => ({
			species: nameOf(m.species), item: m.item ? nameOf(m.item) : 'item unknown', ability: m.ability, moves: m.moves.map(nameOf), tera: m.tera,
		}));
		const teams = [unpackTeam(game.team), game.opponent_team ? unpackTeam(game.opponent_team) : seen];
		return game.side === 'p2' ? teams.reverse() : teams;
	}
	const row = rowOf(file, 'battles.csv', path.basename(file, '.log') + ',');
	// The two teams come last. Older folders have only this file, and our bot is player 1 there.
	if (row) return [...row.matchAll(/"([^"]*)"/g)].slice(-2).map(m => m[1] ? unpackTeam(m[1]) : null);
	return ['p1', 'p2'].map(side => knownTeams.get(speciesKey([...log.matchAll(new RegExp(`^\\|poke\\|${side}\\|([^,|\\n]+)`, 'gm'))].map(m => m[1]))) || null);
}

// ---- The log, with the bot's thoughts turned into chat messages.

// The names of player 1 and 2. A player who reconnects is announced again, so take the first time.
const playersOf = log => ['p1', 'p2'].map(side => (log.match(new RegExp(`^\\|player\\|${side}\\|([^|\\n]+)`, 'm')) || [])[1] || side);

function forShowdown(log, game) {
	const players = playersOf(log);
	const bot = game ? players[game.side === 'p2' ? 1 : 0] : players.find(n => id(n).startsWith('playboiconnie')) || players[0];
	const lines = [];
	for (const line of log.split('\n')) {
		if (line.startsWith('## ')) {
			const options = [...line.matchAll(/\[(.+?) \d+% of visits, win (\d+)%\]/g)].slice(0, 3);
			if (options.length) lines.push(`|c|☆${bot}|I pick ${options[0][1]} (${options[0][2]}% to win).` + (options[1] ? ` I also liked ${options.slice(1).map(o => `${o[1]} (${o[2]}%)`).join(' and ')}.` : ''));
		} else if (line && !/^\|(init|title|j|l|rule|inactive)\|/.test(line)) {
			lines.push(line);
		}
	}
	return lines.join('\n');
}

const battles = files.map(file => {
	const log = fs.readFileSync(file, 'utf8'), game = savedGame(file);
	const players = playersOf(log);
	const winner = (log.match(/^\|win\|(.*)$/m) || [])[1];
	return {
		name: path.basename(file, '.log'),
		title: `${players.join(' vs. ')}: ${winner ? winner + ' wins' : 'tie'}, ${(log.match(/^\|turn\|/gm) || []).length} turns`,
		players, log: simple ? log : forShowdown(log, game), teams: teamsOf(file, log, game),
	};
});
const template = fs.readFileSync(path.join(__dirname, simple ? 'replay_simple.html' : 'replay_showdown.html'), 'utf8');
// "<" is escaped so that nothing in a log can end the script tag early.
const json = JSON.stringify(battles).replace(/</g, '\\u003c');
fs.writeFileSync(out, template.replace('/*BATTLES*/[]', () => json));
console.log(`${out}: ${battles.length} battle(s)`);
