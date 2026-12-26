// Short battles about one question: does this Pokemon touch the ground? Roost, Levitate, Air Balloon and everything else
// that decides it, against everything that asks for it. make_turn_cases.js --ground plays them in the real Showdown.
//
// A scene is { name, teams, turns, way }. A Pokemon is written "species|item|ability|moves|extras", where the extras are
// "tera=Ground" or "slow" and "fast" for its speed. A turn is a pair of choices: "roost", "roost tera", "switch 1".
'use strict';

const scenes = [];
const idle = 'splash';
const bench = ['Blissey||naturalcure|softboiled,splash', 'Dondozo||unaware|rest,splash'];
const add = (name, a, b, turns, way = 'quiet') => scenes.push({ name, teams: [[].concat(a), [].concat(b)], turns, way });

// ---------------------------------------------------------------- who stands on the ground?
// Each of these is a Pokemon and what happens before the question is asked: pairs of its own choice and the opponent's.

const mon = (species, item, ability, extras = '') => ({ species, item, ability, extras });
const states = [
  ['plain', mon('Garganacl', '', 'purifyingsalt'), []],
  ['Flying', mon('Corviknight', '', 'pressure'), []],
  ['pure Flying', mon('Tornadus', '', 'defiant'), []],
  ['Levitate', mon('Rotom-Wash', '', 'levitate'), []],
  ['Levitate, Ability Shield', mon('Rotom-Wash', 'abilityshield', 'levitate'), []],
  ['Levitate and Iron Ball', mon('Rotom-Wash', 'ironball', 'levitate'), []],
  ['Levitate and Ring Target', mon('Rotom-Wash', 'ringtarget', 'levitate'), []],
  ['Air Balloon', mon('Gholdengo', 'airballoon', 'goodasgold'), []],
  ['Air Balloon on Heatran', mon('Heatran', 'airballoon', 'flashfire'), []],
  ['Air Balloon and Klutz', mon('Golurk', 'airballoon', 'klutz'), []],
  ['Iron Ball and Klutz', mon('Golurk', 'ironball', 'klutz'), []],
  ['Iron Ball and Klutz, Flying', mon('Corviknight', 'ironball', 'klutz'), []],
  ['Flying and Iron Ball', mon('Corviknight', 'ironball', 'pressure'), []],
  ['Fire/Flying and Iron Ball', mon('Moltres', 'ironball', 'flamebody'), []],
  ['Bug/Flying and Iron Ball', mon('Scyther', 'ironball', 'technician'), []],
  ['Flying and Ring Target', mon('Moltres', 'ringtarget', 'flamebody'), []],
  ['Flying into Tera Steel', mon('Corviknight', '', 'pressure', 'tera=Steel'), [['splash tera', idle]]],
  ['Steel into Tera Flying', mon('Gholdengo', '', 'goodasgold', 'tera=Flying'), [['splash tera', idle]]],
  ['Levitate into Tera Ghost', mon('Rotom-Wash', '', 'levitate', 'tera=Ghost'), [['splash tera', idle]]],
  ['Flying into Tera Stellar', mon('Dragonite', '', 'innerfocus', 'tera=Stellar'), [['splash tera', idle]]],
  ['Magnet Rise', mon('Magnezone', '', 'sturdy'), [['magnetrise', idle]]],
  ['Magnet Rise and Ring Target', mon('Magnezone', 'ringtarget', 'sturdy'), [['magnetrise', idle]]],
  ['Magnet Rise and Iron Ball', mon('Magnezone', 'ironball', 'sturdy'), [['magnetrise', idle]]],
  ['Magnet Rise after Smack Down on Flying', mon('Corviknight', '', 'pressure'), [[idle, 'smackdown'], ['magnetrise', idle]]],
  ['Ingrain, Flying', mon('Corviknight', '', 'pressure'), [['ingrain', idle]]],
  ['Ingrain, Levitate', mon('Rotom-Wash', '', 'levitate'), [['ingrain', idle]]],
  ['Ingrain, then Magnet Rise', mon('Corviknight', '', 'pressure'), [['ingrain', idle], ['magnetrise', idle]]],
  ['Ingrain, Air Balloon', mon('Gholdengo', 'airballoon', 'goodasgold'), [['ingrain', idle]]],
  ['Smack Down, Flying', mon('Moltres', '', 'flamebody'), [[idle, 'smackdown']]],
  ['Smack Down, Levitate', mon('Rotom-Wash', '', 'levitate'), [[idle, 'smackdown']]],
  ['Smack Down, Air Balloon', mon('Gholdengo', 'airballoon', 'goodasgold'), [[idle, 'smackdown']]],
  ['Smack Down, Air Balloon and Flying', mon('Corviknight', 'airballoon', 'pressure'), [[idle, 'smackdown']]],
  ['Smack Down, Magnet Rise', mon('Magnezone', '', 'sturdy'), [['magnetrise', idle], [idle, 'smackdown']]],
  ['Smack Down on the ground', mon('Garganacl', '', 'purifyingsalt'), [[idle, 'smackdown']]],
  ['Smack Down, then Roost', mon('Corviknight', '', 'pressure'), [[idle, 'smackdown'], ['roost', idle]]],
  ['Gastro Acid, Levitate', mon('Rotom-Wash', '', 'levitate'), [[idle, 'gastroacid']]],
  ['Gastro Acid, Ability Shield', mon('Rotom-Wash', 'abilityshield', 'levitate'), [[idle, 'gastroacid']]],
  ['Worry Seed, Levitate', mon('Rotom-Wash', '', 'levitate'), [[idle, 'worryseed']]],
  ['Simple Beam, Levitate', mon('Rotom-Wash', '', 'levitate'), [[idle, 'simplebeam']]],
  ['Skill Swap gives Levitate away', mon('Rotom-Wash', '', 'levitate'), [['skillswap', idle]]],
  ['Skill Swap receives Levitate', mon('Garganacl', '', 'levitate'), [[idle, 'skillswap'], [idle, 'skillswap']]],
  ['Soak, Flying', mon('Corviknight', '', 'pressure'), [[idle, 'soak']]],
  ['Air Balloon popped', mon('Heatran', 'airballoon', 'flashfire'), [[idle, 'falseswipe']]],
  ['Air Balloon knocked off', mon('Heatran', 'airballoon', 'flashfire'), [[idle, 'knockoff']]],
  ['Air Balloon after a hit on the Substitute', mon('Heatran', 'airballoon', 'flashfire'), [['substitute', idle], [idle, 'falseswipe']]],
  ['Air Balloon behind a Substitute, sound move', mon('Heatran', 'airballoon', 'flashfire'), [['substitute', idle], [idle, 'snarl']]],
  ['Air Balloon after Toxic', mon('Clefable', 'airballoon', 'unaware'), [[idle, 'toxic']]],
  ['Air Balloon after Leech Seed and Salt Cure', mon('Heatran', 'airballoon', 'flashfire'), [[idle, 'leechseed']]],
  ['Air Balloon given away', mon('Heatran', 'airballoon', 'flashfire'), [[idle, 'trick']]],
  ['Iron Ball received', mon('Corviknight', '', 'pressure'), [[idle, 'trick']], 'ironball'],
  ['Air Balloon received', mon('Garganacl', '', 'purifyingsalt'), [[idle, 'trick']], 'airballoon'],
  ['Gravity, Flying', mon('Moltres', '', 'flamebody'), [[idle, 'gravity']]],
  ['Gravity, pure Flying', mon('Tornadus', '', 'defiant'), [[idle, 'gravity']]],
  ['Gravity, Levitate', mon('Rotom-Wash', '', 'levitate'), [[idle, 'gravity']]],
  ['Gravity, Air Balloon', mon('Heatran', 'airballoon', 'flashfire'), [[idle, 'gravity']]],
  ['Gravity, Magnet Rise', mon('Magnezone', '', 'sturdy'), [['magnetrise', idle], [idle, 'gravity']]],
  ['Gravity, Iron Ball', mon('Moltres', 'ironball', 'flamebody'), [[idle, 'gravity']]],
  ['Magic Room, Air Balloon', mon('Heatran', 'airballoon', 'flashfire'), [[idle, 'magicroom']]],
  ['Magic Room, Iron Ball', mon('Corviknight', 'ironball', 'pressure'), [[idle, 'magicroom']]],
  ['Magic Room, Ring Target', mon('Moltres', 'ringtarget', 'flamebody'), [[idle, 'magicroom']]],
  ['Roost turn before', mon('Corviknight', '', 'pressure'), [[idle, 'superfang'], ['roost', idle]]],
  ['Eelevate', mon('Eelektross', '', 'eelevate'), []],
  ['Earth Eater', mon('Orthworm', '', 'eartheater'), []],
];

// ---------------------------------------------------------------- what asks for it
// The opponent's ability, its move, what our Pokemon does meanwhile, and what is set up first.

const probes = [
  ['Earthquake', '', 'earthquake', idle],
  ['Earth Power', '', 'earthpower', idle],
  ['Earthquake with Mold Breaker', 'moldbreaker', 'earthquake', idle],
  ['Mud Shot with Teravolt', 'teravolt', 'mudshot', idle],
  ['Earthquake in Neutralizing Gas', 'neutralizinggas', 'earthquake', idle],
  ['Sand Tomb', '', 'sandtomb', idle],
  ['Rock Slide', '', 'rockslide', idle],
  ['Thunderbolt', '', 'thunderbolt', idle],
  ['Earthquake in Grassy Terrain', '', 'earthquake', idle, 'grassyterrain'],
  ['healing in Grassy Terrain', '', idle, 'bellydrum', 'grassyterrain'],
  ['Seed Bomb and Leaf Storm in Grassy Terrain', '', 'seedbomb', 'energyball', 'grassyterrain'],
  ['Grassy Glide in Grassy Terrain', '', idle, 'grassyglide', 'grassyterrain'],
  ['Spore in Electric Terrain', '', 'spore', idle, 'electricterrain'],
  ['Rest in Electric Terrain', '', 'superfang', 'rest', 'electricterrain'],
  ['Yawn in Electric Terrain', '', 'yawn', idle, 'electricterrain'],
  ['Rising Voltage in Electric Terrain', '', 'risingvoltage', 'shockwave', 'electricterrain'],
  ['Will-O-Wisp in Misty Terrain', '', 'willowisp', idle, 'mistyterrain'],
  ['Confuse Ray in Misty Terrain', '', 'confuseray', idle, 'mistyterrain'],
  ['Dragon Pulse in Misty Terrain', '', 'dragonpulse', 'mistyexplosion', 'mistyterrain'],
  ['Shadow Sneak in Psychic Terrain', '', 'shadowsneak', idle, 'psychicterrain'],
  ['Expanding Force in Psychic Terrain', '', idle, 'expandingforce', 'psychicterrain'],
  ['Terrain Pulse in Psychic Terrain', '', idle, 'terrainpulse', 'psychicterrain'],
  ['Arena Trap', 'arenatrap', idle, idle],
  ['Smack Down', '', 'smackdown', idle],
];

// Our Pokemon and the opponent know every move that a scene needs; Showdown's simulator does not mind more than four,
// but our bot's slots do, so each scene lists only its own.
const movesOf = turns => [0, 1].map(i => [...new Set(turns.map(t => t[i].replace(' tera', '')).filter(m => m && !m.startsWith('switch')))]);
function scene(name, us, ourBench, themAbility, themItem, turns, way) {
  const [ours, theirs] = movesOf(turns);
  if (ours.length > 4 || theirs.length > 4) throw new Error('too many moves: ' + name);
  add(name, [`${us.species}|${us.item}|${us.ability}|${ours}|${us.extras}`, ...ourBench], [`Mew|${themItem}|${themAbility || 'synchronize'}|${theirs}|`, ...bench], turns, way);
}
for (const [stateName, us, before, theirItem = ''] of states)
  for (const [probe, ability, theirs, ours, terrain] of probes) {
    const turns = [...before, ...(terrain ? [[idle, terrain]] : []), [ours, theirs]];
    for (const way of ['quiet', 'wild']) scene(`${stateName}: ${probe}`, us, bench, ability, theirItem, turns, way);
  }

// ---------------------------------------------------------------- Roost in the same turn

const roosters = [
  ['Corviknight', mon('Corviknight', '', 'pressure')], ['Moltres', mon('Moltres', '', 'flamebody')], ['Tornadus, pure Flying', mon('Tornadus', '', 'defiant')],
  ['Dragonite', mon('Dragonite', '', 'multiscale')], ['Landorus', mon('Landorus-Therian', '', 'intimidate')], ['Zapdos', mon('Zapdos', '', 'static')],
  ['Gliscor', mon('Gliscor', 'toxicorb', 'poisonheal')], ['Scizor, not Flying', mon('Scizor', '', 'technician')],
  ['Latias with Levitate', mon('Latias', '', 'levitate')], ['Hydreigon with Levitate', mon('Hydreigon', '', 'levitate')],
  ['Moltres with Air Balloon', mon('Moltres', 'airballoon', 'flamebody')], ['Moltres with Iron Ball', mon('Moltres', 'ironball', 'flamebody')],
  ['Moltres with Ring Target', mon('Moltres', 'ringtarget', 'flamebody')], ['Moltres with Boots', mon('Moltres', 'heavydutyboots', 'flamebody')],
  ['Tornadus, Protean', mon('Tornadus', '', 'protean')], ['Corviknight, Protean', mon('Corviknight', '', 'protean')],
];
const answers = ['earthquake', 'earthpower', 'thunderbolt', 'icebeam', 'closecombat', 'shadowball', 'rockslide', 'energyball', 'thunderwave', 'uturn', 'voltswitch', 'smackdown', 'psychicnoise', 'taunt', 'doubleedge', 'stoneedge', 'gravity', 'soak', 'trick', 'knockoff', 'sandtomb', 'dragontail'];
for (const [name, us] of roosters)
  for (const answer of answers)
    for (const speed of ['fast', 'slow'])
      for (const extra of ['', 'full', 'tera=Flying', 'tera=Ground']) {
        const hurtFirst = extra === 'full' ? [] : [[idle, 'superfang']];
        const pivot = answer === 'uturn' || answer === 'voltswitch';
        scene(`Roost, ${speed}${extra ? ', ' + extra : ''}: ${name} against ${answer}`, { ...us, extras: speed + (extra.startsWith('tera') ? ',' + extra : '') }, bench, '', '',
          [...hurtFirst, ['roost' + (extra.startsWith('tera') ? ' tera' : ''), answer], [idle, pivot || answer === 'trick' ? idle : answer]].map(([a, b], i, all) => i === all.length - 1 && pivot ? [a, null] : [a, b]).filter(t => t[1]));
      }
// Roost and everything that happens at the end of the same turn, or on the ground.
for (const [name, us] of roosters) {
  for (const terrain of ['grassyterrain', 'electricterrain', 'mistyterrain', 'psychicterrain'])
    for (const answer of ['earthquake', 'spore', 'quickattack', 'dragonpulse', 'thunderbolt']) scene(`Roost in ${terrain}: ${name} against ${answer}`, { ...us, extras: 'fast' }, bench, '', '', [[idle, 'superfang'], [idle, terrain], ['roost', answer], [idle, answer]]);
  scene(`Roost in sand: ${name}`, us, bench, '', '', [[idle, 'superfang'], [idle, 'sandstorm'], ['roost', idle], [idle, 'earthquake']]);
  scene(`Roost under Heal Block: ${name}`, { ...us, extras: 'slow' }, bench, '', '', [[idle, 'superfang'], ['roost', 'psychicnoise'], [idle, 'earthquake']]);
  scene(`Roost against Mold Breaker: ${name}`, { ...us, extras: 'fast' }, bench, 'moldbreaker', '', [[idle, 'superfang'], ['roost', 'earthquake'], [idle, 'earthquake']]);
  scene(`Roost against Arena Trap: ${name}`, { ...us, extras: 'fast' }, bench, 'arenatrap', '', [[idle, 'superfang'], ['roost', idle], [idle, idle]]);
  scene(`Roost twice: ${name}`, { ...us, extras: 'fast' }, bench, '', '', [[idle, 'superfang'], ['roost', 'earthquake'], ['roost', 'earthquake'], ['switch 1', 'earthquake']]);
  scene(`Roost, then leave and return: ${name}`, { ...us, extras: 'slow' }, bench, '', '', [[idle, 'superfang'], ['roost', 'spikes'], ['switch 1', idle], ['switch 0', idle]]);
}

// ---------------------------------------------------------------- coming in on hazards

const arrivals = [
  ...states.filter(s => !s[2].length).map(([name, us]) => [name, us]),
  ['Poison type', mon('Toxapex', '', 'regenerator')], ['Poison type with Levitate', mon('Weezing', '', 'levitate')], 
  ['Poison type with Levitate and Iron Ball', mon('Weezing', 'ironball', 'levitate')], ['Poison type with Air Balloon', mon('Toxapex', 'airballoon', 'regenerator')],
  ['Poison type with Boots', mon('Toxapex', 'heavydutyboots', 'regenerator')], ['Poison type with Boots and Levitate', mon('Weezing', 'heavydutyboots', 'levitate')],
  ['Magic Guard', mon('Clefable', '', 'magicguard')], ['Boots', mon('Garganacl', 'heavydutyboots', 'purifyingsalt')], ['Boots, Flying', mon('Moltres', 'heavydutyboots', 'flamebody')],
  ['Heatran with Boots', mon('Heatran', 'heavydutyboots', 'flashfire')],
];
const setups = [
  ['', []], ['Gravity', ['gravity']], ['Magic Room', ['magicroom']],
];
for (const [name, us] of arrivals)
  for (const hazards of [['spikes'], ['toxicspikes', 'toxicspikes'], ['stickyweb'], ['stealthrock', 'spikes']])
    for (const [setup, first] of setups)
      for (const ability of ['', 'moldbreaker', 'neutralizinggas']) {
        if (ability && setup) continue;
        const turns = [...hazards, ...first].map(m => [idle, m]);
        // It comes in by itself, and then once more, dragged in by Dragon Tail: Mold Breaker works during that.
        const team = [`Blissey||naturalcure|softboiled,splash`, `${us.species}|${us.item}|${us.ability}|splash|${us.extras}`];
        add(`coming in on ${hazards.join(' and ')}${setup ? ' in ' + setup : ''}${ability ? ' against ' + ability : ''}: ${name}`, team, [`Mew||${ability || 'synchronize'}|${[...new Set([...hazards, ...first, idle])]}|`, ...bench], [...turns, ['switch 1', idle], ['splash', idle]]);
        add(`dragged in on ${hazards.join(' and ')}${setup ? ' in ' + setup : ''}${ability ? ' against ' + ability : ''}: ${name}`, team, [`Mew||${ability || 'synchronize'}|${[...new Set([...hazards, ...first, 'dragontail'])]}|`, ...bench], [...turns, [idle, 'dragontail'], ['splash', 'dragontail']]);
      }

// ---------------------------------------------------------------- Gravity itself

const gravity = (name, us, turns, ability = '', way = 'quiet') => scene('Gravity: ' + name, us, bench, ability, '', turns, way);
for (const way of ['quiet', 'wild', 'unlucky']) {
  for (const move of ['fly', 'bounce', 'highjumpkick', 'magnetrise', 'splash', 'stoneedge', 'thunder', 'sleeppowder', 'hurricane'])
    gravity(`${move} (${way})`, mon('Talonflame', '', 'flamebody'), [['roost', 'gravity'], [move === 'splash' ? 'splash' : 'roost', 'calmmind'], ['roost', 'splash']].concat(['fly', 'bounce', 'highjumpkick', 'magnetrise', 'splash'].includes(move) ? [] : [[move, 'calmmind'], [move, 'calmmind']]), '', way);
  gravity(`it ends (${way})`, mon('Moltres', '', 'flamebody'), [['roost', 'gravity'], ['roost', 'calmmind'], ['roost', 'calmmind'], ['roost', 'calmmind'], ['roost', 'earthquake'], ['roost', 'earthquake']], '', way);
}
for (const move of ['fly', 'bounce', 'dig', 'dive', 'phantomforce']) {
  for (const answer of ['gravity', 'smackdown', 'earthquake', 'thunder', 'hurricane', 'surf', 'earthpower', 'twister']) {
    for (const speed of ['fast', 'slow']) scene(`${move}, ${speed}, and ${answer}`, mon('Moltres', '', 'flamebody', speed), bench, '', '', [[move, answer], ['', answer], [idle, 'earthquake']]);
  }
}
scene('Gravity used the turn Fly is chosen', mon('Moltres', '', 'flamebody', 'slow'), bench, '', '', [['fly', 'gravity'], [idle, 'earthquake']]);
scene('Gravity used the turn Magnet Rise is chosen', mon('Magnezone', '', 'sturdy', 'slow'), bench, '', '', [['magnetrise', 'gravity'], [idle, 'earthquake']]);
scene('Gravity twice', mon('Moltres', '', 'flamebody'), bench, '', '', [[idle, 'gravity'], [idle, 'gravity'], [idle, 'earthquake']]);
scene('Magnet Rise runs out', mon('Magnezone', '', 'sturdy'), bench, '', '', [['magnetrise', idle], [idle, 'earthquake'], [idle, 'earthquake'], [idle, 'earthquake'], [idle, 'falseswipe'], [idle, 'earthquake']]);
scene('Magnet Rise twice', mon('Magnezone', '', 'sturdy'), bench, '', '', [['magnetrise', idle], ['magnetrise', idle], [idle, 'earthquake']]);
scene('Magnet Rise when the ground is lost by switching', mon('Magnezone', '', 'sturdy'), bench, '', '', [['magnetrise', idle], ['switch 1', idle], ['switch 0', idle], [idle, 'earthquake']]);
scene('Ingrain blocks Dragon Tail', mon('Corviknight', '', 'pressure'), bench, '', '', [['ingrain', 'dragontail'], [idle, 'dragontail']]);
scene('Smack Down ends when it leaves', mon('Moltres', '', 'flamebody'), bench, '', '', [[idle, 'smackdown'], ['switch 1', idle], ['switch 0', idle], [idle, 'earthquake']]);
scene('Smack Down on a Substitute', mon('Moltres', '', 'flamebody'), bench, '', '', [['substitute', idle], [idle, 'smackdown'], [idle, 'earthquake']]);
for (const [name, team] of [['Levitate leaves', ['Rotom-Wash||levitate|voltswitch,splash', 'Garganacl||purifyingsalt|splash']], ['Air Balloon arrives', ['Garganacl||purifyingsalt|splash', 'Heatran|airballoon|flashfire|splash']],
  ['Levitate arrives', ['Garganacl||purifyingsalt|splash', 'Rotom-Wash||levitate|splash']], ['Flying arrives', ['Garganacl||purifyingsalt|splash', 'Moltres||flamebody|splash']]])
  for (const ability of ['', 'moldbreaker', 'arenatrap', 'neutralizinggas']) add(`${name} as Earthquake comes${ability ? ', ' + ability : ''}`, team, [`Mew||${ability || 'synchronize'}|earthquake,splash`, ...bench], ability === 'arenatrap' ? [['splash', 'earthquake']] : [['switch 1', 'earthquake'], ['splash', 'earthquake']]);
for (const [move, item, ability] of [['bulletseed', '', ''], ['bulletseed', 'loadeddice', ''], ['nightshade', '', ''], ['falseswipe', '', ''], ['superfang', '', ''], ['willowisp', '', ''], ['stealthrock', '', ''], ['futuresight', '', ''], ['bugbite', '', ''], ['incinerate', '', ''], ['corrosivegas', '', ''], ['thief', '', ''], ['uturn', '', ''], ['dragontail', '', '']])
  for (const holder of ['Gholdengo|airballoon|goodasgold', 'Heatran|airballoon|flashfire', 'Klefki|airballoon|prankster', 'Mimikyu|airballoon|disguise', 'Hawlucha|airballoon|unburden', 'Heatran|airballoon|stickyhold'])
    add(`Air Balloon: ${holder.split('|').filter((x, i) => i !== 1).join(' with ')} hit by ${move}${item ? ' with Loaded Dice' : ''}`, [holder + '|splash,substitute', ...bench], [`Mew|${item}|synchronize|${move},splash,earthquake`, ...bench], move === 'uturn' ? [['splash', move]] : move === 'futuresight' ? [['splash', move], ['splash', 'splash'], ['splash', 'splash'], ['splash', 'earthquake']] : move === 'dragontail' ? [['splash', move], ['splash', 'splash']] : [['splash', move], ['splash', 'earthquake']]);

module.exports = scenes;
