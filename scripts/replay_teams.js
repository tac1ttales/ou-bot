// Reads the log of a finished battle and works out both teams.
//
// Team preview shows all six Pokemon, so those are certain. Moves, items and
// abilities only appear when they are used. Everything else is filled in with
// what is most common and listed under "guessed", so nobody mistakes a guess
// for something a player really brought.
'use strict';

const toId = text => String(text || '').toLowerCase().replace(/[^a-z0-9]+/g, '');

// What a log reveals: {p1: {player, won, pokemon: [...]}, p2: {...}}
function readLog(log, dex) {
    const sides = {p1: {player: '', won: false, pokemon: []}, p2: {player: '', won: false, pokemon: []}};
    const active = {};                 // "p1" -> the Pokemon now on the field
    const rocks = {p1: false, p2: false};
    const waiting = {};                // came in on Stealth Rock, and has not been hurt by it so far
    const baseOf = name => dex.species.get(name.replace('-*', '')).baseSpecies;
    const sideOf = ident => (ident || '').slice(0, 2);
    const has = (mon, ability) => mon && Object.values(dex.species.get(mon.species).abilities).map(toId).includes(ability);

    // The item it started with; later ones may come from Trick or Knock Off.
    const sawItem = (mon, item) => { if (mon && !mon.item && !mon.itemMoved) mon.item = toId(item); };
    const settleRocks = side => {      // stood on Stealth Rock and took nothing: Heavy-Duty Boots
        const mon = waiting[side];
        if (mon && !has(mon, 'magicguard') && !dex.items.get('heavydutyboots').isNonstandard) sawItem(mon, 'heavydutyboots');
        waiting[side] = null;
    };

    for (const line of log.split('\n')) {
        if (!line.startsWith('|')) continue;
        const parts = line.slice(1).split('|');
        const [type, who, what] = parts;
        const side = sideOf(who), mon = active[side];
        const note = key => (parts.find(p => p.startsWith(`[${key}]`)) || '').slice(key.length + 2).trim();
        const from = note('from'), of = active[sideOf(note('of'))];
        if (['move', 'turn', 'upkeep', 'win'].includes(type)) { settleRocks('p1'); settleRocks('p2'); }

        if (type === 'player' && what && sides[who]) sides[who].player ||= what;
        else if (type === 'poke') {
            const species = what.split(',')[0];
            sides[who].pokemon.push({species: species.replace('-*', ''), base: baseOf(species), moves: [], item: '', ability: '', tera: '', used: false});
        } else if (type === 'switch' || type === 'drag' || type === 'replace') {
            const base = baseOf(what.split(',')[0]);
            const next = sides[side].pokemon.find(p => p.base === base);
            if (type === 'replace' && mon && next) {
                // Illusion ended: what we saw since the switch was done by someone else.
                for (const m of mon.sinceSwitch) { mon.moves = mon.moves.filter(x => x !== m || mon.before.includes(m)); if (!next.moves.includes(m)) next.moves.push(m); }
            }
            if (next) Object.assign(next, {used: true, sinceSwitch: [], before: [...next.moves], copied: false});
            active[side] = next;
            waiting[side] = type !== 'replace' && rocks[side] ? next : null;
        } else if (type === '-sidestart' && /Stealth Rock/.test(what)) rocks[side] = true;
        else if (type === '-sideend' && /Stealth Rock/.test(what)) rocks[side] = false;
        else if (type === '-swapsideconditions') [rocks.p1, rocks.p2] = [rocks.p2, rocks.p1];
        else if (type === '-transform' && mon) mon.copied = true;
        else if (type === '-terastallize' && mon) mon.tera = what;
        else if (type === 'win') for (const s of Object.values(sides)) s.won = toId(s.player) === toId(who);
        else if (type === 'move' && mon && !from && !mon.copied && what !== 'Struggle') {
            const move = toId(what);
            if (!mon.moves.includes(move)) mon.moves.push(move);
            if (!mon.sinceSwitch.includes(move)) mon.sinceSwitch.push(move);
            if (!mon.itemMoved) {
                if (mon.sinceSwitch.length > 1) mon.notChoice = true;
                if (dex.moves.get(move).category === 'Status') mon.notVest = true;
            }
        } else if (type === '-item' && mon) {
            // Frisk and similar only look at the item. Trick and Knock Off change who has it.
            if (/ability: Frisk/.test(from) || !from) sawItem(mon, what); else mon.itemMoved = true;
        } else if (type === '-enditem' && mon) { sawItem(mon, what); mon.itemMoved = true; }
        else if (type === '-mega' && mon) mon.item = toId(parts[3]);     // |-mega|p1a: Golisopod|Golisopod|Golisopite
        else if (type === '-ability' && mon && !/Trace|Skill Swap/.test(from) && has(mon, toId(what))) mon.ability = toId(what);

        if (/Stealth Rock/.test(from) && type === '-damage' && mon) { waiting[side] = null; mon.notBoots = true; }
        const [, kind, name] = from.match(/^(item|ability): (.+)$/) || [];
        if (kind === 'item' && !type.endsWith('item')) sawItem(of || mon, name);
        if (kind === 'ability') {
            // "[of]" can be either Pokemon, so take the one that can have this ability.
            const [first, second] = type === '-heal' || type === '-immune' ? [mon, of] : [of, mon];
            const owner = [first, second].find(p => has(p, toId(name)));
            if (owner && !owner.copied) owner.ability ||= toId(name);
        }
    }
    return sides;
}

// A spread for a Pokemon whose attacking item is in none of the known sets: Choice Specs on the EVs of a
// wall would make no sense. Takes the most used spread that attacks, or else full attack and Speed.
const ATTACKING = new Set(['choicespecs', 'choiceband', 'choicescarf', 'lifeorb']);
function attackingSpread(moves, item, stats, dex) {
    const physical = item === 'choiceband' || (item !== 'choicespecs' && moves.filter(m => dex.moves.get(m).category === 'Physical').length * 2 > moves.length);
    const stat = physical ? 1 : 3;
    for (const spread of Object.keys((stats && stats.spreads) || {})) {     // "Jolly:0/252/4/0/0/252", most used first
        const [nature, numbers] = spread.split(':'), evs = numbers.split('/').map(Number);
        if (evs[stat] >= 200) return {nature: toId(nature), evs};
    }
    return {nature: physical ? 'jolly' : 'timid', evs: physical ? [0, 252, 4, 0, 0, 252] : [0, 0, 4, 252, 0, 252]};
}

// Completes one Pokemon with the known set that fits best.
// sets: hand-written sets for this species. stats: its ladder statistics, or undefined.
// banned: items that a teammate already has, in formats that allow each item once.
function complete(seen, sets, stats, banned = () => false, dex = null) {
    const share = (table, id) => (stats && stats[table][id]) || 0;
    const best = (list, table) => [...list].sort((a, b) => share(table, b) - share(table, a))[0];
    const itemFits = id => !banned(id) && !(seen.notBoots && id === 'heavydutyboots') && !(seen.notChoice && id.startsWith('choice')) && !(seen.notVest && id === 'assaultvest');
    const fit = set => {
        let score = seen.moves.filter(m => set.moves.some(slot => slot.includes(m))).length * 2;
        if (seen.item) score += set.items.includes(seen.item) ? 3 : 0; else if (!set.items.some(itemFits)) score -= 2;
        if (seen.ability && set.abilities.includes(seen.ability)) score += 1;
        if (seen.tera && set.tera.map(toId).includes(toId(seen.tera))) score += 1;
        // Between equally good fits, prefer what the ladder uses more.
        return score + set.moves.reduce((sum, slot) => sum + Math.max(...slot.map(m => share('moves', m))), 0) / 4;
    };
    const set = [...(sets || [])].sort((a, b) => fit(b) - fit(a))[0];
    if (!set) return null;

    const guessed = [];
    const moves = seen.moves.slice(0, 4);
    const known = moves.length;
    for (const slot of set.moves) {
        if (moves.length === 4) break;
        if (slot.some(m => seen.moves.includes(m))) continue;     // this slot's move is already known
        const move = best(slot.filter(m => !moves.includes(m)), 'moves');
        if (move) moves.push(move);
    }
    for (const move of Object.keys((stats && stats.moves) || {})) if (moves.length < 4 && !moves.includes(move)) moves.push(move);
    if (moves.length < 4) return null;
    moves.slice(known).forEach(m => guessed.push(m));

    let item = seen.item;
    if (!item) {
        item = best(set.items.filter(itemFits), 'items') || Object.keys((stats && stats.items) || {}).find(itemFits) || 'leftovers';
        guessed.push('item');
    }
    let tera = seen.tera;
    if (!tera && set.tera.length) { tera = best(set.tera, 'tera'); guessed.push('tera'); }
    if (!seen.ability) guessed.push('ability');
    let nature = set.natures[0], evs = set.evs[0];
    if (dex && ATTACKING.has(item) && !set.items.includes(item)) ({nature, evs} = attackingSpread(moves, item, stats, dex));
    guessed.push('spread');                                        // a log never shows EVs or natures
    return {
        species: toId(seen.species), label: '', source: 'tournament', moves: moves.map(m => [m]), abilities: [seen.ability || set.abilities[0]],
        items: [item], natures: nature ? [nature] : [], evs: [evs], ivs: set.ivs, tera: tera ? [tera] : [], guessed,
    };
}

// Completes all six. Returns null when we know too little about one of them.
function completeTeam(pokemon, sets, stats, dex, oneOfEachItem) {
    const isStone = id => Boolean(dex.items.get(id).megaStone);
    const taken = new Set(pokemon.map(p => p.item).filter(Boolean));
    const banned = id => (oneOfEachItem && taken.has(id)) || (isStone(id) && [...taken].some(isStone));
    const out = [];
    for (const p of pokemon) {
        const id = toId(p.species);
        const mega = Object.keys(sets).filter(s => s.startsWith(`${id}mega`));   // sets are also listed under the Mega's name
        const team = complete(p, [...(sets[id] || []), ...mega.flatMap(m => sets[m])], stats[id] || stats[mega[0]], banned, dex);
        if (!team) return null;
        taken.add(team.items[0]);
        out.push(team);
    }
    return out;
}

// Gives a function that says what is illegal about a completed team, or null when all is well.
function teamChecker(dex, validator, format) {
    const names = ['hp', 'atk', 'def', 'spa', 'spd', 'spe'];
    const byName = values => Object.fromEntries(names.map((name, i) => [name, values[i]]));
    const level = dex.formats.getRuleTable(dex.formats.get(format)).adjustLevel || 100;
    return team => validator.validateTeam(team.map(s => ({
        name: '', species: dex.species.get(s.species).name, moves: s.moves.map(m => m[0]), ability: s.abilities[0], item: s.items[0], nature: s.natures[0], gender: '',
        evs: byName(s.evs[0]), ivs: byName(s.ivs), teraType: s.tera[0], level,
    })));
}

module.exports = {toId, readLog, complete, completeTeam, teamChecker};
