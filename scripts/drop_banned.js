// Takes the bot's own teams out of play when something on them is no longer allowed.
//
//   node scripts/drop_banned.js <pokemon-showdown folder> [format] [folder of teams] [folder for the others]
//
// Without the last two it looks at teams/pool/<format>, and illegal teams move to the folder "retired" inside it. When only its usual version is illegal, for example because of one item, and
// another version ("name_b.txt") still is allowed, that one becomes the usual version.
// "oubot grow" fills the empty places.
'use strict';
const fs = require('fs');
const path = require('path');
if (!process.argv[2]) throw new Error('usage: node scripts/drop_banned.js <pokemon-showdown folder> [format] [folder of teams] [folder for the others]');
const {Teams, TeamValidator} = require(path.resolve(process.argv[2], 'dist', 'sim'));
const format = process.argv[3] || 'gen9ou';
const folder = path.resolve(process.argv[4] || path.join(__dirname, '..', 'teams', 'pool', format));

const validator = TeamValidator.get(format);
const teamsIn = dir => (fs.existsSync(dir) ? fs.readdirSync(dir).filter(f => f.endsWith('.txt')).sort() : []);
const retired = path.resolve(process.argv[5] || path.join(folder, 'retired'));
let left = 0;
for (const dir of [folder, path.join(folder, 'ideas')]) {
    for (const file of teamsIn(dir)) {
        const problems = validator.validateTeam(Teams.import(fs.readFileSync(path.join(dir, file), 'utf8')));
        if (!problems) { if (dir === folder) left++; continue; }
        console.log(`${path.join(path.basename(dir), file)} is not allowed any more: ${problems[0]}`);
        fs.mkdirSync(retired, {recursive: true});
        fs.renameSync(path.join(dir, file), path.join(retired, file));
    }
}
// "name_b" without "name": the bot looks for "name" first.
for (const file of teamsIn(folder)) {
    const [, name] = file.match(/^(.+)_[b-d]\.txt$/) || [];
    if (name && !fs.existsSync(path.join(folder, `${name}.txt`))) fs.renameSync(path.join(folder, file), path.join(folder, `${name}.txt`));
}
console.log(`${format}: ${left} team files in ${path.relative(process.cwd(), folder)} are allowed.`);
