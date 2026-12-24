// Asks Pokemon Showdown for the right answers and writes them to a text file
// that tests/test_rules.cpp reads.
//   node make_rules_fixture.js <built pokemon-showdown folder> <output file>
'use strict';
const fs = require('fs');
const path = require('path');
const [showdown, out] = process.argv.slice(2);
const {Dex, Battle, Teams} = require(path.join(path.resolve(showdown), 'dist/sim'));
const STATS = ['hp', 'atk', 'def', 'spa', 'spd', 'spe'];
const lines = [];

// Small seeded generator, so the file is identical on every run.
let seed = 12345;
const rand = n => { seed = (seed * 1103515245 + 12345) % 2147483648; return Math.floor(seed / 65536) % n; };

const mon = (species, extra = {}) => ({
	name: '', species, item: '', ability: 'No Ability', moves: ['splash'], nature: 'Serious', gender: '',
	evs: {hp: 0, atk: 0, def: 0, spa: 0, spd: 0, spe: 0},
	ivs: {hp: 31, atk: 31, def: 31, spa: 31, spd: 31, spe: 31}, level: 100, ...extra,
});

for (const [mod, format, level, cap] of [['gen9', 'gen9ou', 100, 252], ['champions', 'gen9championsou', 50, 32]]) {
	const dex = Dex.mod(mod);
	const natures = dex.natures.all().filter(n => n.exists);
	const battle = new Battle({formatid: format});

	for (const s of dex.species.all().filter(x => x.exists && !x.isNonstandard)) {
		for (let i = 0; i < 3; i++) {
			const evs = {};
			for (const k of STATS) evs[k] = [0, cap, rand(cap + 1)][rand(3)];
			const set = mon(s.name, {evs, nature: natures[rand(natures.length)].name, level});
			const got = battle.spreadModify(s.baseStats, set);
			if (s.maxHP) got.hp = s.maxHP;
			lines.push(['stat', mod, set.nature, ...STATS.map(k => s.baseStats[k]),
				...STATS.map(k => evs[k]), ...STATS.map(k => got[k])].join(' '));
		}
	}
	for (const m of dex.moves.all().filter(x => x.exists && !x.isNonstandard && !x.isZ && !x.isMax)) {
		// Trump Card is hard-coded in the simulator to get no PP boosts.
		const ups = m.noPPBoosts || m.id === 'trumpcard' ? 0 : 3;
		lines.push(['pp', mod, m.pp, ups ? 1 : 0, battle.calculatePP(m, ups)].join(' '));
	}

	// Status odds: play the turn many times and count what happened.
	const N = 20000;
	for (const status of ['par', 'slp', 'frz']) {
		const lost = [0, 0, 0, 0, 0]; // [n] = battles where exactly n turns were lost (last: that many or more)
		for (let i = 0; i < N; i++) {
			const b = new Battle({formatid: mod === 'gen9' ? 'gen9customgame' : 'gen9championscustomgame', seed: `sodium,${(i + 1).toString(16).padStart(32, '0')}`});
			b.setPlayer('p1', {team: Teams.pack([mon('Snorlax')])});
			b.setPlayer('p2', {team: Teams.pack([mon('Snorlax')])});
			b.makeChoices('team 1', 'team 1');
			const p = b.p1.active[0];
			p.setStatus(status, b.p2.active[0], null, true);
			let n = 0;
			for (; n < 4; n++) {
				const before = b.log.length;
				b.makeChoices('move 1', 'move 1');
				if (!b.log.slice(before).some(l => l.startsWith('|cant|p1a'))) break;
			}
			lost[n]++;
		}
		lines.push(['status', mod, status, N, ...lost].join(' '));
	}

	// The HP percentage shown to the opponent, for every HP value of two Pokemon.
	const b = new Battle({formatid: format});
	b.setPlayer('p1', {team: Teams.pack([mon('Snorlax', {level})])});
	const p = b.p1.pokemon[0];
	for (const maxhp of [p.maxhp, 137]) {
		p.maxhp = maxhp;
		for (p.hp = 1; p.hp <= maxhp; p.hp++) lines.push(['hp', mod, p.hp, maxhp, parseInt(p.getHealth().shared)].join(' '));
	}
}
fs.writeFileSync(out, lines.join('\n') + '\n');
console.log(`${lines.length} cases written to ${out}`);
