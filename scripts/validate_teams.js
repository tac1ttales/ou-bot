// Asks Showdown itself whether team files are legal.
//
//   node scripts/validate_teams.js <pokemon-showdown folder> <format> <team files...>
'use strict';
const fs = require('fs');
const path = require('path');
const [showdown, format, ...files] = process.argv.slice(2);
if (!files.length) throw new Error('usage: node scripts/validate_teams.js <pokemon-showdown folder> <format> <team files...>');
const {Teams, TeamValidator} = require(path.resolve(showdown, 'dist', 'sim'));

const validator = TeamValidator.get(format);
let illegal = 0;
for (const file of files) {
    const problems = validator.validateTeam(Teams.import(fs.readFileSync(file, 'utf8')));
    if (problems) illegal++;
    console.log(`${problems ? 'ILLEGAL' : 'legal  '} ${file}${problems ? '\n    ' + problems.join('\n    ') : ''}`);
}
process.exit(illegal ? 1 : 0);
