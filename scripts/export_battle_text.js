#!/usr/bin/env node
// Exports the sentences of Showdown's battle log, so src/log_reader.cpp can read them back.
//   node scripts/export_battle_text.js <folder with default.ts, moves.ts, abilities.ts, items.ts> > data/battle_text.txt
// The folder is data/text in https://github.com/smogon/pokemon-showdown (MIT). Use a current copy:
// the public website shows the newest sentences, and older downloads differ in a few of them.
// Output: kind <tab> which move, ability, item or condition <tab> sentence. {POKEMON} and similar are gaps.
'use strict';
const fs = require('fs');
const path = require('path');
const dir = process.argv[2];
if (!dir) { console.error('usage: export_battle_text.js <pokemon-showdown/data/text>'); process.exit(1); }

const load = name => {
  const source = fs.readFileSync(path.join(dir, name + '.ts'), 'utf8');
  return new Function('return ' + source.slice(source.indexOf('= {') + 2).replace(/;\s*$/, ''))();
};
const lines = new Set();
const tables = ['default', 'moves', 'abilities', 'items'].map(load);
for (const table of tables) {
  for (const [id, entry] of Object.entries(table)) {
    if (id === 'ui') continue;
    for (const [kind, sentence] of Object.entries(entry)) {
      if (typeof sentence !== 'string' || /desc$|^name$|^weatherName$|gen\d|zeffect|dynamax|zpower|zbroken|^mega|primal|^(pokemon|opposingPokemon|team|opposingTeam|party|opposingParty|fullName)$/i.test(kind)) continue;
      if (/^gmax|^max|^zeffect/.test(id) || /^#/.test(sentence)) continue;     // "#other" repeats another sentence
      const text = sentence.split('\n').pop().trim().replace(/\*\*|==/g, '').trim();
      // Words that change with the grammar: {INFLECT:STAT:s=was:p=were}
      const forms = text.match(/\{INFLECT:[A-Z]+:([^}]*)\}/);
      for (const form of forms ? forms[1].split(':').map(x => x.split('=')[1]) : [''])
        lines.add([kind, id, text.replace(/\{INFLECT:[^}]*\}/, form)].join('\t'));
    }
  }
}
console.log([...lines].join('\n'));
