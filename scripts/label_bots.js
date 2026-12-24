// Fills in "opponent_bot" for games that were saved without it, by asking Showdown's public user
// page once per opponent. Stop the bot first: it writes to the same file.
//   node scripts/label_bots.js logs/ladder/games.jsonl
'use strict';
const fs = require('fs');

const file = process.argv[2];
const site = process.argv[3] || 'https://pokemonshowdown.com';
const BOT_GROUP = 10;

async function main() {
	if (!file) throw new Error('which file? For example logs/ladder/games.jsonl');
	const games = fs.readFileSync(file, 'utf8').split('\n').filter(Boolean).map(line => JSON.parse(line));
	const open = games.filter(g => g.source === 'public ladder' && typeof g.opponent_bot !== 'boolean');
	const known = new Map();
	for (const game of open) {
		const id = game.opponent.toLowerCase().replace(/[^a-z0-9]/g, '');
		if (!known.has(id)) {
			if (known.size) await new Promise(done => setTimeout(done, 1000));   // be gentle with the site
			const answer = await fetch(`${site}/users/${id}.json`, {signal: AbortSignal.timeout(15000)});
			if (!answer.ok) throw new Error(`${site} answered ${answer.status}; nothing was changed`);
			const page = await answer.json();
			known.set(id, page && page.group ? page.group === BOT_GROUP : null);
			console.log(`${game.opponent}: ${known.get(id) === null ? 'unknown' : known.get(id) ? 'registered bot' : 'no registered bot'}`);
		}
		game.opponent_bot = known.get(id);
	}
	// Write a new file first, so that a crash can't damage the old one.
	fs.writeFileSync(file + '.new', games.map(g => JSON.stringify(g) + '\n').join(''));
	fs.renameSync(file + '.new', file);
	console.log(`${open.length} of ${games.length} games checked`);
}
main().catch(error => { console.error(error.message); process.exit(1); });
