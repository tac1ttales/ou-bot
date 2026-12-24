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
function teamsOf(file, log) {
	const csv = path.join(path.dirname(file), 'battles.csv');
	if (fs.existsSync(csv)) {
		const row = fs.readFileSync(csv, 'utf8').split('\n').find(l => l.startsWith(path.basename(file, '.log') + ','));
		if (row) return [...row.matchAll(/"([^"]*)"/g)].map(m => unpackTeam(m[1]));   // our bot is always player 1 there
	}
	return ['p1', 'p2'].map(side => knownTeams.get(speciesKey([...log.matchAll(new RegExp(`^\\|poke\\|${side}\\|([^,|\\n]+)`, 'gm'))].map(m => m[1]))) || null);
}

// ---- The log, with the bot's thoughts turned into chat messages.

function forShowdown(log) {
	const players = [...log.matchAll(/^\|player\|p[12]\|([^|]+)/gm)].map(m => m[1]);
	const bot = players.find(n => id(n).startsWith('playboiconnie')) || players[0];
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
	const log = fs.readFileSync(file, 'utf8');
	const players = [...log.matchAll(/^\|player\|p[12]\|([^|]+)/gm)].map(m => m[1]);
	const winner = (log.match(/^\|win\|(.*)$/m) || [])[1];
	return {
		name: path.basename(file, '.log'),
		title: `${players.join(' vs. ')}: ${winner ? winner + ' wins' : 'tie'}, ${(log.match(/^\|turn\|/gm) || []).length} turns`,
		players, log: simple ? log : forShowdown(log), teams: teamsOf(file, log),
	};
});
const template = fs.readFileSync(path.join(__dirname, simple ? 'replay_simple.html' : 'replay_showdown.html'), 'utf8');
// "<" is escaped so that nothing in a log can end the script tag early.
const json = JSON.stringify(battles).replace(/</g, '\\u003c');
fs.writeFileSync(out, template.replace('/*BATTLES*/[]', () => json));
console.log(`${out}: ${battles.length} battle(s)`);
