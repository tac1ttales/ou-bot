// Short battles about abilities that work in stages (Gulp Missile, Harvest, Moody, Truant and so on) and about the other ones that
// people rarely use. make_turn_cases.js --abilities plays them in the real Showdown.
//
// A Pokemon is written "species|item|ability|moves|extras", where the extras are "tera=Ground", "gender=F", and "slow" or "fast" for
// its speed. A turn is a pair of choices: "surf", "surf tera", "switch 1".
'use strict';

const scenes = [];
const idle = 'splash';
const bench = ['Blissey||naturalcure|splash,softboiled', 'Dondozo||oblivious|splash,rest'];
const movesOf = turns => [0, 1].map(i => [...new Set(turns.map(t => t[i].replace(' tera', '')).filter(m => m && !m.startsWith('switch')))]);

// us and them: "species|item|ability|extras". The moves come from the turns.
function scene(name, us, them, turns, ways = ['quiet', 'wild'], benches = [bench, bench]) {
  const moves = movesOf(turns);
  if (moves.some(m => m.length > 4)) throw new Error('too many moves: ' + name);
  const teams = [us, them].map((text, i) => {
    const [species, item, ability, extras = ''] = text.split('|');
    return [`${species}|${item}|${ability}|${moves[i].length ? moves[i] : idle}|${extras}`, ...benches[i]];
  });
  for (const way of ways) scenes.push({ name, teams, turns, way });
}
const foe = (ability = 'synchronize', item = '', species = 'Mew', extras = '') => `${species}|${item}|${ability}|${extras}`;
const all = ['quiet', 'wild', 'unlucky'];

// ---------------------------------------------------------------- Gulp Missile
const bird = (extras = 'fast', item = '', species = 'Cramorant') => `${species}|${item}|gulpmissile|${extras}`;
const half = [idle, 'superfang'];
for (const speed of ['fast', 'slow'])
  for (const [state, before] of [['a small fish', []], ['a Pikachu', [half]]]) {
    const name = `Gulp Missile, ${state}, ${speed}: `;
    for (const hit of ['falseswipe', 'icebeam', 'thunderbolt', 'nightshade', 'bulletseed', 'uturn', 'dragontail', 'willowisp', 'toxic', 'seismictoss', 'superfang', 'doubleedge', 'earthquake', 'knockoff', 'gigadrain'])
      scene(name + hit, bird(speed), foe(), [...before, ['surf', hit], [idle, hit]], all);
    scene(name + 'both forms in a row', bird(speed), foe(), [...before, ['surf', 'falseswipe'], ['surf', 'falseswipe'], ['surf', 'falseswipe']]);
    scene(name + 'the fish stays the same when Surf is used again', bird(speed), foe(), [['surf', idle], [idle, 'superfang'], ['surf', idle], ['surf', idle], [idle, 'falseswipe']]);
    scene(name + 'Dive', bird(speed), foe(), [...before, ['dive', 'falseswipe'], ['', 'falseswipe'], [idle, 'falseswipe']], all);
    scene(name + 'Dive, hit by Surf below the water', bird(speed), foe(), [...before, ['dive', 'surf'], ['', 'surf'], [idle, 'surf']], all);
    scene(name + 'Dive with Power Herb', bird(speed, 'powerherb'), foe(), [...before, ['dive', 'falseswipe'], [idle, 'falseswipe']]);
    scene(name + 'it leaves with the fish', bird(speed), foe(), [...before, ['surf', idle], ['switch 1', idle], ['switch 0', 'falseswipe'], [idle, 'falseswipe']]);
    scene(name + 'dragged out with the fish', bird(speed), foe(), [...before, ['surf', 'dragontail'], [idle, idle]]);
    scene(name + 'Substitute of the target', bird(speed), foe(), [...before, [idle, 'substitute'], ['surf', idle], [idle, 'falseswipe']]);
    scene(name + 'its own Substitute', bird(speed), foe(), [...before, ['substitute', idle], ['surf', 'falseswipe'], [idle, 'falseswipe'], [idle, 'psychicnoise']]);
    scene(name + 'Protect', bird(speed), foe(), [...before, ['surf', 'protect'], [idle, 'falseswipe']]);
    scene(name + 'it faints and still spits', bird(speed), foe('synchronize', 'choicespecs', 'Regieleki', 'tera=Electric'), [...before, ['surf', idle], [idle, 'thunderbolt tera']]);
    scene(name + 'Terastallized', bird(speed + ',tera=Fire'), foe(), [...before, ['surf tera', 'falseswipe'], ['surf', 'falseswipe']]);
    scene(name + 'after Soak', bird(speed), foe('synchronize'), [...before, [idle, 'soak'], ['surf', 'falseswipe'], [idle, 'soak'], [idle, idle]]);
    scene(name + 'paralyzed already', bird(speed), foe('synchronize', '', 'Mew'), [...before, ['thunderwave', idle], ['surf', 'falseswipe'], [idle, 'falseswipe']], ['quiet']);
    for (const ability of ['waterabsorb', 'stormdrain', 'dryskin', 'magicguard', 'neutralizinggas', 'moldbreaker', 'clearbody', 'mirrorarmor', 'contrary', 'defiant', 'limber', 'purifyingsalt', 'rockhead', 'skilllink', 'sturdy', 'noguard', 'wonderguard', 'guarddog'])
      scene(name + 'against ' + ability, bird(speed), foe(ability), [...before, ['surf', 'bodyslam'], [idle, 'bodyslam']]);
    for (const item of ['clearamulet', 'covertcloak', 'protectivepads', 'whiteherb', 'cheriberry', 'lumberry', 'sitrusberry', 'ejectpack', 'lifeorb', 'mirrorherb', 'shellbell'])
      scene(name + 'against ' + item, bird(speed), foe('synchronize', item), [...before, ['surf', 'bodyslam'], [idle, 'bodyslam']]);
    for (const type of ['Electric', 'Ground', 'Water', 'Ghost']) scene(name + 'against Tera ' + type, bird(speed), foe('synchronize', '', 'Mew', 'tera=' + type), [...before, ['surf', 'bodyslam tera'], [idle, 'bodyslam']]);
    for (const move of ['gastroacid', 'worryseed', 'simplebeam', 'entrainment', 'skillswap', 'roleplay', 'doodle']) scene(name + move, bird(speed), foe(), [...before, ['surf', move], [idle, 'falseswipe'], ['surf', 'falseswipe']]);
    scene(name + 'Eject Button', bird(speed, 'ejectbutton'), foe(), [...before, ['surf', 'falseswipe'], [idle, 'falseswipe']]);
    scene(name + 'Red Card', bird(speed, 'redcard'), foe(), [...before, ['surf', 'falseswipe'], [idle, 'falseswipe']]);
    scene(name + 'the attacker leaves with U-turn', bird('slow'), foe('synchronize', '', 'Mew', 'fast'), [...before, ['surf', idle], [idle, 'uturn'], [idle, idle]]);
    scene(name + 'Surf misses its mark: Fly', bird(speed), foe('synchronize', '', 'Dragonite', speed === 'fast' ? 'slow' : 'fast'), [...before, ['surf', 'fly'], ['surf', ''], [idle, 'falseswipe']]);
    scene(name + 'Future Sight is no attack to answer', bird(speed), foe(), [...before, ['surf', 'futuresight'], [idle, idle], [idle, idle], [idle, idle]]);
  }
scene('Gulp Missile on another Pokemon', 'Pelipper||gulpmissile', foe(), [['surf', 'falseswipe'], ['dive', 'falseswipe'], ['', 'falseswipe']]);

// ---------------------------------------------------------------- Harvest, Cud Chew, Pickup, Cheek Pouch, Ripen, Gluttony, Unnerve
const berries = ['sitrusberry', 'figyberry', 'oranberry', 'lumberry', 'chestoberry', 'cheriberry', 'rawstberry', 'pechaberry', 'persimberry', 'liechiberry', 'ganlonberry', 'salacberry', 'petayaberry', 'apicotberry', 'keeberry', 'marangaberry',
  'enigmaberry', 'jabocaberry', 'rowapberry', 'custapberry', 'micleberry', 'lansatberry', 'occaberry', 'chilanberry', 'colburberry'];
const triggers = {
  lumberry: 'willowisp', chestoberry: 'spore', cheriberry: 'thunderwave', rawstberry: 'willowisp', pechaberry: 'toxic', persimberry: 'confuseray', keeberry: 'falseswipe', marangaberry: 'psychicnoise', enigmaberry: 'shadowball',
  jabocaberry: 'falseswipe', rowapberry: 'hiddenpower', occaberry: 'mysticalfire', chilanberry: 'falseswipe', colburberry: 'snarl',
};
for (const ability of ['harvest', 'cudchew', 'cheekpouch', 'ripen', 'gluttony', 'pickup', 'synchronize'])
  for (const berry of berries) {
    const hits = triggers[berry] ? [[idle, triggers[berry]], [idle, idle], [idle, triggers[berry]], [idle, idle]] : [half, half, half, [idle, idle], half];
    const species = berry === 'enigmaberry' || berry === 'colburberry' ? 'Slowking' : berry === 'occaberry' ? 'Exeggutor' : 'Tauros';
    if (berry === 'rowapberry') hits.forEach(h => { if (h[1] === 'hiddenpower') h[1] = 'swift'; });
    for (const other of ['synchronize', 'unnerve']) scene(`${ability} with ${berry} against ${other}`, `${species}|${berry}|${ability}|slow`, foe(other, '', 'Mew', 'fast'), hits);
    if (['harvest', 'cudchew'].includes(ability)) {
      scene(`${ability} with ${berry} in sun`, `${species}|${berry}|${ability}|slow`, foe('drought', '', 'Mew', 'fast'), hits);
      scene(`${ability} with ${berry}, it leaves`, `${species}|${berry}|${ability}|slow`, foe('drought', '', 'Mew', 'fast'), [...hits.slice(0, 1), ['switch 1', idle], ['switch 0', idle], [idle, idle], [idle, idle]]);
    }
    if (ability !== 'synchronize') scene(`${ability} opposite a Pokemon that eats ${berry}`, `Tauros||${ability}|fast`, foe('synchronize', berry), hits.map(([a, b]) => [b, a]));
  }
for (const [name, item, turns] of [
  ['knocked off', 'sitrusberry', [[idle, 'knockoff'], [idle, idle], [idle, idle]]], ['flung', 'sitrusberry', [['fling', idle], [idle, idle], [idle, idle]]],
  ['tricked away', 'sitrusberry', [[idle, 'trick'], [idle, idle], [idle, idle]]], ['corroded', 'sitrusberry', [[idle, 'corrosivegas'], [idle, idle]]],
  ['a Focus Sash is no berry', 'focussash', [[idle, 'sheercold'], [idle, idle], [idle, idle]]], ['Magic Room', 'sitrusberry', [[idle, 'magicroom'], half, half, [idle, idle], [idle, idle], [idle, idle], [idle, idle]]],
  ['Heal Block', 'sitrusberry', [half, [idle, 'psychicnoise'], half, [idle, idle], [idle, idle]]],
  ['Rest', 'chestoberry', [half, ['rest', idle], [idle, idle], [idle, 'superfang'], ['rest', idle]]], ['Belly Drum', 'sitrusberry', [['bellydrum', idle], [idle, idle], [idle, idle]]],
  ['Substitute', 'sitrusberry', [['substitute', idle], [idle, 'falseswipe'], [idle, 'psychicnoise'], [idle, 'falseswipe']]], ['Leppa Berry', 'leppaberry', [[idle, idle], [idle, idle]]],
  ['Gastro Acid', 'sitrusberry', [half, [idle, 'gastroacid'], [idle, idle], half]], ['poisoned', 'sitrusberry', [[idle, 'toxic'], half, [idle, idle], [idle, idle], [idle, idle]]],
]) for (const ability of ['harvest', 'cudchew', 'cheekpouch', 'pickup', 'ripen', 'gluttony']) for (const other of ['synchronize', 'drought']) scene(`${ability}, ${name}, ${other}`, `Snorlax|${item}|${ability}`, foe(other), turns);
for (const ability of ['harvest', 'cudchew', 'pickup']) for (const item of ['airballoon', 'weaknesspolicy', 'whiteherb', 'redcard', 'normalgem', 'powerherb', 'electricseed'])
  scene(`Pickup against ${item} used by ${ability}`, `Linoone||pickup`, foe(ability, item, 'Tauros'), [['closecombat', 'doubleedge'], ['electricterrain', 'solarbeam'], [idle, idle], [idle, 'solarbeam']]);
scene('Pickup when both used something', 'Linoone|sitrusberry|pickup', foe('pickup', 'sitrusberry'), [['superfang', 'superfang'], ['superfang', 'superfang'], [idle, idle], [idle, idle]]);
for (const berry of ['sitrusberry', 'lumberry', 'salacberry', 'leppaberry']) {
  scene(`Unnerve leaves, ${berry}`, `Tauros|${berry}|sheerforce`, foe('unnerve', '', 'Mew'), [half, half, [idle, 'willowisp'], [idle, 'switch 1'], [idle, idle]]);
  scene(`Unnerve comes in, ${berry}`, `Tauros|${berry}|sheerforce`, foe('synchronize'), [half, [idle, 'switch 1'], [idle, 'superfang'], [idle, 'willowisp']], ['quiet'], [bench, ['Tyranitar||unnerve|splash,superfang,willowisp', ...bench.slice(0, 1)]]);
  scene(`Unnerve is taken away, ${berry}`, `Tauros|${berry}|sheerforce`, foe('unnerve'), [half, half, ['gastroacid', 'willowisp'], [idle, idle]]);
  scene(`Unnerve is swapped, ${berry}`, `Tauros|${berry}|sheerforce`, foe('unnerve', 'sitrusberry'), [half, ['superfang', 'willowisp'], ['skillswap', idle], [idle, idle]]);
  scene(`Unnerve and Neutralizing Gas, ${berry}`, `Tauros|${berry}|neutralizinggas`, foe('unnerve'), [half, half, [idle, 'willowisp'], [idle, idle]]);
  for (const horse of ['Calyrex-Ice||asoneglastrier', 'Calyrex-Shadow||asonespectrier']) scene(`${horse} against ${berry}`, horse, foe('synchronize', berry), [['superfang', idle], ['superfang', idle], ['willowisp', idle], ['closecombat', 'gastroacid'], ['closecombat', idle], ['closecombat', idle]]);
}

// ---------------------------------------------------------------- Truant, Moody, Hunger Switch
for (const [name, turns] of [
  ['every other turn', [['bodyslam', idle], ['bodyslam', idle], ['bodyslam', idle], ['bodyslam', idle]]], ['it leaves', [['bodyslam', idle], ['switch 1', idle], ['switch 0', idle], ['bodyslam', idle]]],
  ['asleep', [['bodyslam', 'spore'], ['bodyslam', idle], ['bodyslam', idle], ['bodyslam', idle]]], ['paralyzed', [['bodyslam', 'thunderwave'], ['bodyslam', idle], ['bodyslam', idle], ['bodyslam', idle]]],
  ['flinching', [['bodyslam', 'fakeout'], ['bodyslam', idle], ['bodyslam', 'ironhead'], ['bodyslam', 'ironhead']]], ['confused', [['bodyslam', 'confuseray'], ['bodyslam', idle], ['bodyslam', idle]]],
  ['recharging', [['hyperbeam', idle], ['', idle], ['hyperbeam', idle], ['', idle]]], ['Protect', [['protect', 'bodyslam'], ['protect', 'bodyslam'], ['protect', 'bodyslam']]], ['Outrage', [['outrage', idle], ['', idle], ['', idle], ['outrage', idle]]],
  ['Solar Beam', [['solarbeam', idle], ['', idle], ['solarbeam', idle], ['', idle]]], ['Gastro Acid', [['bodyslam', 'gastroacid'], ['bodyslam', idle], ['bodyslam', idle]]], ['Worry Seed fails', [['bodyslam', 'worryseed'], ['bodyslam', idle]]],
  ['Entrainment fails', [['bodyslam', 'entrainment'], ['bodyslam', idle]]], ['given away', [['skillswap', 'bodyslam'], ['skillswap', 'bodyslam'], [idle, 'bodyslam'], [idle, 'bodyslam']]], ['taken', [['bodyslam', 'skillswap'], ['bodyslam', idle], ['bodyslam', idle], ['bodyslam', idle]]],
  ['taunted', [['protect', 'taunt'], ['bodyslam', idle], ['bodyslam', idle]]],
]) for (const speed of ['fast', 'slow']) {
  scene(`Truant, ${speed}: ${name}`, `Slaking||truant|${speed}`, foe(), turns);
  scene(`Entrainment gives Truant, ${speed}`, `Durant||truant|${speed}`, foe(), [['entrainment', 'bodyslam'], ['protect', 'bodyslam'], ['protect', 'bodyslam'], ['protect', 'bodyslam']]);
}
for (const extra of ['', '|', 'whiteherb', 'ejectpack', 'mirrorherb']) scene(`Moody ${extra}`, `Glalie|${extra.replace('|', '')}|moody`, foe('synchronize', extra === 'mirrorherb' ? extra : ''), Array(16).fill([idle, idle]));
scene('Moody and Substitute', 'Glalie||moody', foe(), [['substitute', 'falseswipe'], ['protect', 'falseswipe'], ['haze', idle], [idle, idle]]);
scene('Moody traded to Contrary and Simple', 'Glalie||moody', foe('contrary'), [['skillswap', idle], [idle, idle], ['skillswap', idle], [idle, idle]]);
scene('Moody against Opportunist', 'Glalie||moody', foe('opportunist'), [[idle, idle], [idle, idle], [idle, idle]]);
for (const speed of ['fast', 'slow']) for (const [name, turns] of [
  ['Aura Wheel', [['aurawheel', 'falseswipe'], ['aurawheel', 'falseswipe'], ['aurawheel', 'falseswipe']]], ['Terastallizes full', [['aurawheel tera', idle], ['aurawheel', idle], ['aurawheel', idle]]], ['Terastallizes hungry', [['aurawheel', idle], ['aurawheel tera', idle], ['aurawheel', idle]]],
  ['leaves hungry', [[idle, idle], ['switch 1', idle], ['switch 0', idle], ['aurawheel', idle]]], ['Terastallizes hungry and leaves', [[idle, idle], ['aurawheel tera', idle], ['switch 1', idle], ['switch 0', idle], ['aurawheel', idle]]],
  ['Gastro Acid', [['aurawheel', 'gastroacid'], ['aurawheel', idle], ['aurawheel', idle]]], ['Soak', [[idle, 'soak'], ['aurawheel', idle], ['aurawheel', idle]]], ['Skill Swap fails', [['aurawheel', 'skillswap'], ['aurawheel', idle]]],
]) for (const ability of ['synchronize', 'voltabsorb', 'justified', 'neutralizinggas']) scene(`Hunger Switch, ${speed}, ${name}, against ${ability}`, `Morpeko||hungerswitch|${speed},tera=Fire`, foe(ability), turns);
scene('Aura Wheel by another Pokemon', 'Pikachu||static', foe(), [['aurawheel', idle]]);

// ---------------------------------------------------------------- abilities that look at the HP
for (const [who, ability] of [['Minior', 'shieldsdown'], ['Minior-Orange', 'shieldsdown'], ['Wishiwashi', 'schooling'], ['Darmanitan', 'zenmode'], ['Darmanitan-Galar', 'zenmode'], ['Zygarde', 'powerconstruct'], ['Zygarde-10%', 'powerconstruct'], ['Eiscue', 'iceface'], ['Mimikyu', 'disguise'], ['Aegislash', 'stancechange'], ['Palafin', 'zerotohero'], ['Ditto', 'limber']]) {
  const us = `${who}||${ability}`;
  scene(`${who}: down and up`, us, foe(), [half, ['recover', idle], half, half, ['recover', idle], ['recover', idle], ['bodyslam', 'falseswipe']]);
  scene(`${who}: slow Super Fang`, us + '|slow', foe(), [['bodyslam', 'superfang'], ['bodyslam', 'superfang'], ['bodyslam', 'falseswipe']], all);
  for (const status of ['willowisp', 'toxic', 'thunderwave', 'spore', 'yawn', 'confuseray']) scene(`${who}: ${status}`, us, foe(), [[idle, status], [idle, idle], half, [idle, status], [idle, idle], ['recover', idle], [idle, idle]], ['quiet']);
  scene(`${who}: Rest`, us, foe(), [half, ['rest', idle], [idle, idle], [idle, idle]]);
  scene(`${who}: it leaves`, us, foe(), [half, ['switch 1', idle], ['switch 0', 'bodyslam'], ['bodyslam', 'bodyslam'], ['switch 1', idle], ['switch 0', idle], ['bodyslam', idle]]);
  scene(`${who}: U-turn`, us, foe(), [['uturn', idle], [idle, idle], ['switch 0', idle], ['bodyslam', 'bodyslam']]);
  scene(`${who}: Dragon Tail`, us, foe(), [[idle, 'dragontail'], ['switch 0', idle], ['switch 1', idle], ['bodyslam', 'bodyslam']]);
  scene(`${who}: Terastallizes`, us + '|tera=Water', foe(), [half, ['bodyslam tera', 'bodyslam'], ['recover', 'energyball'], ['bodyslam', 'energyball']]);
  scene(`${who}: Soak`, us, foe(), [[idle, 'soak'], half, [idle, 'soak'], ['recover', idle], ['recover', idle]]);
  scene(`${who}: Knock Out on the way`, us, foe('synchronize', 'lifeorb'), [half, [idle, 'earthquake'], [idle, 'earthquake'], [idle, 'earthquake']]);
  for (const move of ['gastroacid', 'worryseed', 'skillswap', 'entrainment']) scene(`${who}: ${move}`, us, foe(), [['bodyslam', move], half, ['bodyslam', 'bodyslam']]);
  for (const other of ['neutralizinggas', 'moldbreaker']) scene(`${who}: against ${other}`, us, foe(other), [['bodyslam', 'bodyslam'], half, ['bodyslam', 'bodyslam'], ['recover', idle]]);
  scene(`${who}: hazards on arrival`, us, foe(), [['switch 1', 'stealthrock'], [idle, 'spikes'], ['switch 0', idle], half, ['switch 1', idle], ['switch 0', idle], [idle, idle]]);
  scene(`${who}: weather`, us, foe(), [['bodyslam', 'tackle'], [idle, 'snowscape'], [idle, 'tackle'], [idle, 'tackle'], ['switch 1', idle], ['switch 0', idle], [idle, 'tackle']]);
}
scene('Ice Face comes back in snow on arrival', 'Eiscue||iceface', foe(), [[idle, 'tackle'], ['switch 1', 'snowscape'], ['switch 0', idle], [idle, 'tackle']]);
scene('Ice Face and special attacks', 'Eiscue||iceface', foe(), [[idle, 'icebeam'], [idle, 'bulletseed'], [idle, 'icebeam']], all);
scene('Primal Groudon and Kyogre', 'Groudon|redorb|drought', 'Kyogre|blueorb|drizzle', [['earthquake', 'surf'], ['fireblast', 'surf'], [idle, 'switch 1'], ['earthquake', 'switch 0'], ['switch 1', 'surf'], ['switch 0', idle]]);
scene('Terapagos', 'Terapagos||terashift', foe('drizzle'), [['bodyslam', 'electricterrain'], ['bodyslam tera', 'bodyslam'], ['bodyslam', 'bodyslam']]);

// ---------------------------------------------------------------- weather and terrain
for (const weather of ['drought', 'drizzle', 'sandstream', 'snowwarning', 'cloudnine', 'desolateland', 'primordialsea', 'deltastream']) {
  for (const [who, ability] of [['Castform', 'forecast'], ['Cherrim', 'flowergift'], ['Froslass', 'snowcloak'], ['Gliscor', 'sandveil'], ['Moltres', 'pressure'], ['Pelipper', 'drizzle'], ['Rayquaza', 'deltastream']])
    scene(`${who} with ${ability} in ${weather}`, `${who}||${ability}`, foe(weather), [['weatherball', 'bodyslam'], ['rocktomb', 'thunderbolt'], ['weatherball', 'switch 1'], ['weatherball', idle], ['sunnyday', idle], ['weatherball', 'switch 0'], ['weatherball', 'icebeam']], all);
  scene(`${weather} ends when its Pokemon faints or changes`, foe('synchronize'), foe(weather), [['raindance', 'flamethrower'], ['skillswap', 'surf'], [idle, 'gastroacid'], [idle, 'flamethrower']]);
}
for (const [who, ability] of [['Stunfisk-Galar', 'mimicry'], ['Gogoat', 'grasspelt'], ['Arboliva', 'seedsower'], ['Sandaconda', 'sandspit']]) for (const terrain of ['grassyterrain', 'electricterrain', 'mistyterrain', 'psychicterrain'])
  scene(`${ability} in ${terrain}`, `${who}||${ability}`, foe(), [[idle, terrain], [idle, 'bodyslam'], ['switch 1', 'icespinner'], ['switch 0', terrain], [idle, 'icespinner'], ['bodyslam', 'bodyslam']], all);

// ---------------------------------------------------------------- abilities that answer to a hit
const hits = ['falseswipe', 'bodyslam', 'uturn', 'surf', 'flamethrower', 'snarl', 'shadowball', 'thunderbolt', 'icywind', 'bulletseed', 'hurricane', 'dragontail', 'knockoff', 'frostbreath', 'quickattack', 'willowisp', 'explosion'];
for (const ability of ['electromorphosis', 'windpower', 'steamengine', 'rattled', 'aftermath', 'angerpoint', 'effectspore', 'sandspit', 'seedsower', 'cottondown', 'innardsout', 'cutecharm', 'perishbody', 'mummy', 'lingeringaroma', 'wanderingspirit',
  'colorchange', 'emergencyexit', 'wimpout', 'steadfast', 'damp', 'magmaarmor', 'tangledfeet', 'wonderskin', 'flowerveil', 'illuminate', 'telepathy', 'dancer', 'gulpmissile'])
  for (const hit of hits) {
    const us = `Bellibolt||${ability}|gender=F`;
    scene(`${ability} hit by ${hit}`, us, foe('synchronize', '', 'Garchomp'), [['thunderbolt', hit], ['thunderbolt', hit], ['switch 1', hit]], all);
    scene(`${ability} knocked out by ${hit}`, `Pichu||${ability}|gender=F`, foe('synchronize', '', 'Garchomp'), [[idle, hit], [idle, hit]], ['quiet', 'wild']);
    if (['falseswipe', 'uturn', 'icywind', 'explosion'].includes(hit)) {
      scene(`${ability} hit by ${hit} behind a Substitute`, us, foe('synchronize', '', 'Garchomp'), [['substitute', idle], [idle, hit], [idle, hit]]);
      for (const other of ['moldbreaker', 'neutralizinggas', 'magicguard', 'longreach', 'sheerforce', 'damp', 'overcoat', 'protean', 'truant']) scene(`${ability} hit by ${hit} from ${other}`, `Pichu||${ability}|gender=F`, foe(other, '', 'Garchomp'), [['protect', idle], [idle, hit], [idle, hit]]);
      for (const item of ['protectivepads', 'safetygoggles', 'abilityshield', 'punchingglove', 'choiceband']) scene(`${ability} hit by ${hit} with ${item}`, us, foe('synchronize', item, 'Garchomp'), [['thunderbolt', hit], ['thunderbolt', hit]]);
    }
  }
for (const [a, b] of [['M', 'F'], ['F', 'M'], ['M', 'M'], ['F', 'F']]) for (const move of ['attract', 'bodyslam', 'swift']) for (const [ability, item] of [['cutecharm', ''], ['oblivious', ''], ['aromaveil', ''], ['rivalry', ''], ['synchronize', 'mentalherb']])
  scene(`${move} between ${a} and ${b}, ${ability} ${item}`, `Milotic|${item}|${ability}|gender=${a}`, foe('cutecharm', '', 'Garchomp', `gender=${b}`), [['bodyslam', move], ['bodyslam', 'bodyslam'], ['bodyslam', 'switch 1'], ['bodyslam', idle]], all);
scene('Rivalry without a gender', 'Luxray||rivalry|gender=M', foe(), [['bodyslam', idle]]);

// ---------------------------------------------------------------- abilities of the attacker, and the rest
for (const [ability, item, moves] of [['compoundeyes', '', ['sleeppowder', 'hurricane', 'stoneedge']], ['victorystar', '', ['sleeppowder', 'hurricane', 'stoneedge']], ['superluck', '', ['stoneedge', 'bodyslam', 'psychocut']], ['superluck', 'scopelens', ['stoneedge', 'bodyslam']], ['superluck', 'razorclaw', ['stoneedge', 'bodyslam']],
  ['merciless', '', ['toxic', 'bodyslam', 'icebeam']], ['stakeout', '', ['bodyslam', 'icebeam']], ['stench', '', ['bodyslam', 'airslash', 'bulletseed']], ['stench', 'kingsrock', ['bodyslam', 'airslash']], ['quickdraw', '', ['bodyslam', 'willowisp', 'quickattack']], ['stall', '', ['bodyslam', 'willowisp', 'quickattack']],
  ['stall', 'quickclaw', ['bodyslam', 'willowisp']], ['stall', 'laggingtail', ['bodyslam', 'willowisp']], ['myceliummight', '', ['bodyslam', 'willowisp', 'spore']], ['myceliummight', 'quickclaw', ['bodyslam', 'willowisp']], ['normalize', '', ['shadowball', 'bodyslam', 'weatherball', 'thunderwave']],
  ['gorillatactics', '', ['bodyslam', 'icebeam', 'earthquake']], ['gorillatactics', 'choiceband', ['bodyslam', 'earthquake']], ['flareboost', '', ['shadowball', 'bodyslam']], ['darkaura', '', ['snarl', 'crunch']], ['fairyaura', '', ['moonblast', 'bodyslam']], ['aurabreak', '', ['snarl', 'moonblast']], ['damp', '', ['explosion', 'mindblown', 'mistyexplosion', 'steelbeam']],
  ['heavymetal', '', ['heavyslam', 'bodyslam']], ['lightmetal', '', ['heavyslam', 'bodyslam']], ['supersweetsyrup', '', ['stoneedge', 'bodyslam']], ['screencleaner', '', ['reflect', 'bodyslam']], ['frisk', '', ['bodyslam']], ['anticipation', '', ['bodyslam']], ['earlybird', '', ['rest', 'bodyslam']], ['soulheart', '', ['closecombat', 'explosion']], ['dancer', '', ['swordsdance', 'bodyslam']]]) {
  const turns = moves.map((m, i) => [m, ['bodyslam', 'grassknot', idle, 'willowisp'][i]]);
  for (const speed of ['fast', 'slow']) for (const other of ['synchronize', 'aurabreak', 'moldbreaker', 'neutralizinggas', 'fairyaura', 'darkaura']) scene(`${ability} ${item}, ${speed}, against ${other}`, `Vileplume|${item}|${ability}|${speed}`, foe(other), [...turns, ['switch 1', idle], ['switch 0', 'switch 1'], turns[0]], all);
}
for (const speed of ['fast', 'slow']) for (const answer of ['stealthrock', 'bodyslam', 'quickattack']) scene(`Stall on both sides, ${speed}, ${answer}`, `Sableye||stall|${speed}`, foe('stall'), [['bodyslam', answer], ['quickattack', answer]]);
for (const dance of ['swordsdance', 'dragondance', 'quiverdance', 'teeterdance', 'featherdance', 'petaldance', 'fierydance', 'aquastep', 'victorydance', 'clangoroussoul', 'lunardance', 'revelationdance'])
  for (const [name, item, before] of [['', '', []], ['asleep', '', [['spore', idle]]], ['with a Choice Band', 'choiceband', []], ['behind Protect', '', [['', '']]], ['taunted', '', [['taunt', idle]]]])
    scene(`Dancer copies ${dance} ${name}`, foe('synchronize', '', 'Volcarona', 'slow'), `Oricorio|${item}|dancer|fast`, name === 'behind Protect' ? [[dance, 'protect'], [dance, 'tackle']] : [...before, [dance, 'tackle'], [dance, 'tackle'], ['splash', 'tackle']], all);
scene('Dancer copies while it digs', foe('synchronize', '', 'Volcarona', 'slow'), 'Oricorio||dancer|fast', [['quiverdance', 'dig'], ['quiverdance', '']]);
scene('Dancer against Dancer', 'Oricorio||dancer|fast', 'Oricorio-Sensu||dancer|slow', [['swordsdance', 'quiverdance'], ['revelationdance', 'revelationdance']]);
for (const powder of ['sleeppowder', 'leechseed', 'thunderwave', 'toxic', 'willowisp', 'yawn', 'leer', 'partingshot', 'icywind', 'thunderbolt', 'strengthsap', 'sweetscent']) for (const [who, ability] of [['Florges', 'flowerveil'], ['Rillaboom', 'flowerveil'], ['Vivillon', 'wonderskin'], ['Magcargo', 'magmaarmor'], ['Slowbro', 'tangledfeet'], ['Staryu', 'illuminate']])
  for (const other of ['synchronize', 'moldbreaker']) scene(`${powder} against ${who} with ${ability}, ${other}`, `${who}||${ability}`, foe(other), [[idle, powder], [idle, 'confuseray'], [idle, powder]], all);
for (const move of ['icebeam', 'powdersnow', 'triattack', 'sandattack', 'flash', 'muddywater']) for (const [who, ability] of [['Magcargo', 'magmaarmor'], ['Staryu', 'illuminate'], ['Staryu', 'keeneye']]) scene(`${move} against ${ability}`, `${who}||${ability}`, foe(), [[idle, move], ['bodyslam', 'doubleteam'], ['bodyslam', idle]], all);

// ---------------------------------------------------------------- abilities that profit from a status, or stop one
// The Pokemon gets the status from its own orb, from the foe or from Rest, then both attack. Breloom is slower than Mew until Quick Feet.
const statusAbilities = ['guts', 'quickfeet', 'marvelscale', 'toxicboost', 'flareboost', 'poisonheal', 'magicguard', 'synchronize', 'shedskin', 'hydration', 'leafguard', 'naturalcure', 'comatose', 'earlybird', 'overcoat'];
const attacks = [['facade', 'bodyslam'], ['shadowball', 'surf']];
for (const ability of statusAbilities) {
  for (const orb of ['flameorb', 'toxicorb']) {
    scene(`${ability} with its own ${orb}`, `Breloom|${orb}|${ability}`, foe('innerfocus'), [['protect', idle], ...attacks, ['machpunch', idle]], all);
    scene(`${ability} loses its ${orb} and is cured`, `Breloom|${orb}|${ability}`, foe('innerfocus'), [[idle, 'knockoff'], attacks[0], ['healbell', idle], attacks[0]], all);
    scene(`${ability} hands its ${orb} over with Trick`, `Breloom|${orb}|${ability}`, foe('innerfocus', 'leftovers'), [['trick', idle], attacks[0], attacks[0]], all);
    scene(`${ability} comes in again with its ${orb}`, `Breloom|${orb}|${ability}`, foe('innerfocus'), [['protect', idle], ['switch 1', idle], ['switch 0', 'stealthrock'], attacks[0]]);
  }
  for (const status of ['willowisp', 'thunderwave', 'toxic', 'poisonpowder', 'spore', 'icebeam', 'yawn'])
    for (const [who, item] of [['Snorlax', ''], ['Miltank', 'leftovers'], ['Hitmontop', 'lifeorb']]) {
      scene(`${ability} of ${who}, ${status}`, `${who}|${item}|${ability}`, foe('innerfocus', '', 'Mew'), [[idle, status], ...attacks, ['bodypress', 'grassknot']], all);
      if (who === 'Snorlax') scene(`${ability}, ${status}, in sun and rain`, `${who}||${ability}`, foe('innerfocus'), [['sunnyday', status], attacks[0], ['raindance', status], attacks[0]], all);
    }
  scene(`${ability} and Rest`, `Snorlax||${ability}`, foe('innerfocus'), [[idle, 'bodyslam'], ['rest', 'bodyslam'], ['sleeptalk', 'bodyslam'], ['facade', 'surf'], ['facade', 'surf'], ['facade', 'surf']], all);
  for (const other of ['neutralizinggas', 'moldbreaker', 'synchronize', 'poisonpuppeteer', 'corrosion', 'merciless', 'baddreams', 'poisontouch'])
    scene(`${ability} against ${other}`, `Snorlax||${ability}`, foe(other), [[idle, 'toxic'], attacks[0], ['shadowball', 'surf'], ['facade', 'gastroacid'], attacks[0]], all);
  for (const move of ['hex', 'venoshock', 'barbbarrage', 'infernalparade', 'smellingsalts', 'wakeupslap', 'psychoshift', 'purify', 'sparklingaria', 'dreameater'])
    scene(`${move} against ${ability}`, `Snorlax||${ability}`, foe('innerfocus'), [[idle, move === 'wakeupslap' || move === 'dreameater' ? 'spore' : move === 'sparklingaria' ? 'willowisp' : 'toxic'], ['facade', move], ['facade', move]], all);
}

module.exports = {
  scenes,
  // For random battles that are full of these abilities.
  pool: {
    pokemon: ['Cramorant:surf', 'Cramorant:dive', 'Morpeko:aurawheel', 'Minior', 'Slaking', 'Glalie', 'Exeggutor', 'Farigiraf', 'Tauros-Paldea-Combat', 'Palafin', 'Eiscue', 'Mimikyu', 'Wishiwashi', 'Darmanitan', 'Oricorio:revelationdance', 'Castform:weatherball', 'Bellibolt', 'Kilowattrel',
      'Coalossal', 'Gumshoos', 'Dedenne', 'Appletun', 'Snorlax', 'Tyranitar', 'Dipplin', 'Hydrapple', 'Primeape', 'Muk', 'Vileplume', 'Toxapex', 'Honchkrow', 'Sableye', 'Slowbro-Galar', 'Golisopod', 'Cofagrigus', 'Runerigus', 'Darmanitan-Galar', 'Lucario', 'Gallade', 'Ursaring:facade', 'Zangoose:facade', 'Drifblim', 'Gliscor:facade', 'Milotic', 'Conkeldurr:facade', 'Clefable'],
    abilities: ('harvest,cudchew,cheekpouch,ripen,gluttony,unnerve,pickup,truant,moody,electromorphosis,windpower,steamengine,rattled,aftermath,angerpoint,effectspore,sandspit,seedsower,cottondown,innardsout,cutecharm,perishbody,mummy,lingeringaroma,wanderingspirit,' +
      'colorchange,emergencyexit,wimpout,steadfast,damp,magmaarmor,tangledfeet,wonderskin,flowerveil,illuminate,dancer,compoundeyes,victorystar,superluck,merciless,stakeout,stench,quickdraw,stall,myceliummight,normalize,gorillatactics,flareboost,darkaura,fairyaura,' +
      'aurabreak,lightmetal,supersweetsyrup,screencleaner,earlybird,rivalry,soulheart,mimicry,grasspelt,snowcloak,sandveil,deltastream,desolateland,primordialsea,neutralizinggas,moldbreaker,magicguard,guts,quickfeet,marvelscale,toxicboost,flareboost,poisonheal,synchronize,shedskin,hydration').split(','),
    items: ('sitrusberry,sitrusberry,figyberry,lumberry,lumberry,salacberry,liechiberry,chestoberry,custapberry,leppaberry,jabocaberry,keeberry,marangaberry,colburberry,shucaberry,occaberry,focussash,weaknesspolicy,whiteherb,redcard,ejectbutton,airballoon,leftovers,' +
      'lifeorb,rockyhelmet,choiceband,protectivepads,flameorb,flameorb,toxicorb,toxicorb,safetygoggles,abilityshield,mentalherb,quickclaw,powerherb,heavydutyboots').split(','),
    moves: ('surf,dive,aurawheel,superfang,superfang,recover,rest,protect,substitute,uturn,bodyslam,falseswipe,willowisp,toxic,spore,thunderwave,confuseray,knockoff,trick,corrosivegas,fling,skillswap,gastroacid,worryseed,entrainment,simplebeam,sunnyday,raindance,snowscape,' +
      'sandstorm,grassyterrain,electricterrain,swordsdance,dragondance,quiverdance,fierydance,teeterdance,explosion,earthquake,icebeam,thunderbolt,flamethrower,shadowball,snarl,icywind,closecombat,bulletseed,dragontail,stealthrock,spikes,haze,magicroom,attract,' +
      'grassknot,heavyslam,hyperbeam,solarbeam,outrage,fakeout,quickattack,weatherball,stoneedge,partingshot,bellydrum,soak,facade,facade,hex').split(','),
  },
};
