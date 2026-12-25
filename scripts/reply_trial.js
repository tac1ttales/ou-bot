// Compares the two halves of a --reply-trial: games with the prediction of the opponent, and without.
//   node scripts/reply_trial.js logs/ladder/games.jsonl [more files]
'use strict';
const fs = require('fs');

const files = process.argv.slice(2);
if (!files.length) { console.error('which file? For example logs/ladder/games.jsonl'); process.exit(1); }
const games = files.flatMap(file => fs.readFileSync(file, 'utf8').split('\n').filter(Boolean).map(line => JSON.parse(line)))
	.filter(game => game.reply_trial > 0 && game.source.endsWith('ladder'));

// What the two ratings predict: the usual Elo formula, where 400 points more means winning 10 of 11 games.
const expected = game => 1 / (1 + 10 ** ((game.opponent_rating - game.rating_before) / 400));

const halves = [['with the prediction', games.filter(g => g.reply > 0)], ['without it', games.filter(g => !g.reply)]].map(([name, list]) => {
	const count = result => list.filter(g => g.result === result).length;
	const share = list.length ? list.reduce((sum, g) => sum + g.result, 0) / list.length : 0.5;
	const rated = list.filter(g => g.opponent_rating && g.rating_before);
	const extra = rated.reduce((sum, g) => sum + g.result - expected(g), 0) / Math.max(1, rated.length);
	console.log(`${name}: ${count(1)} won, ${count(0)} lost, ${count(0.5)} tied (${(100 * share).toFixed(1)}%), ` +
		`${Math.abs(100 * extra).toFixed(1)} points ${extra < 0 ? 'less' : 'more'} than the ratings predict`);
	return {share, n: list.length};
});

const [a, b] = halves;
if (a.n < 20 || b.n < 20) {
	console.log('Too few games to compare: each half needs at least 20.');
} else {
	// Two standard errors: the real difference is inside this range about 19 times out of 20.
	const range = 200 * Math.sqrt(a.share * (1 - a.share) / a.n + b.share * (1 - b.share) / b.n);
	const difference = 100 * (a.share - b.share);
	console.log(`difference: ${difference.toFixed(1)} points, give or take ${range.toFixed(1)}`);
	console.log(Math.abs(difference) > range ? `The prediction ${difference > 0 ? 'helps' : 'hurts'}.` : 'That can still be luck. More games narrow the range: four times as many halve it.');
}
