// Downloads public battles between people, to learn from. Run it again whenever you want newer ones.
//
//   node scripts/update_replays.js [format] [days] [minRating] [mostBattles]
//
// Defaults: gen9ou, the last 30 days, rated 1000 or higher, at most 1000 battles per run.
// 1000 is where everyone starts, so that is every rated battle. Weak players are useful too:
// they show which mistakes people make. Tournament battles have no rating and are always
// taken. Each log also holds the rating of both players. The result is
// build/replays/<format>/, one file per month with one battle per line. The file
// covered.json remembers which stretches of time are done, so a second run
// downloads only what is new. It can be stopped at any moment with Ctrl+C.
'use strict';
const {execFile} = require('child_process');
const fs = require('fs');
const path = require('path');
const run = require('util').promisify(execFile);

const format = process.argv[2] || 'gen9ou';
const days = Number(process.argv[3] || 30);
const minRating = Number(process.argv[4] || 1000);
const mostBattles = Number(process.argv[5] || 1000);
const LANES = 3, PAUSE = 300;      // three downloads at a time, each resting in between: be gentle with the website
const site = 'https://replay.pokemonshowdown.com';
const dir = path.join(__dirname, '..', 'build', 'replays', format);
const coveredFile = path.join(dir, 'covered.json');
fs.mkdirSync(dir, {recursive: true});

const pause = ms => new Promise(done => setTimeout(done, ms));
async function download(url) {
    for (let attempt = 1; ; attempt++) {
        await pause(PAUSE);
        try {
            // curl, because it follows the computer's proxy settings by itself
            return JSON.parse((await run('curl', ['-sSfL', '--compressed', '--max-time', '20', url], {encoding: 'utf8', maxBuffer: 1 << 26})).stdout);
        } catch (error) {
            if (/ 404/.test(error.stderr || '')) return null;      // its players removed it
            if (attempt === 4) throw new Error(`could not download ${url}: ${String(error.stderr || error.message).trim()}`);
            await pause(attempt * 5000);                           // busy or offline: wait longer each time
        }
    }
}

// Stretches of time that are done, as [oldest, newest] in seconds. A stretch belongs to one
// minRating, because a lower one would need the skipped battles too.
const allCovered = fs.existsSync(coveredFile) ? JSON.parse(fs.readFileSync(coveredFile, 'utf8')) : {};
function cover(oldest, newest) {
    const merged = [];
    for (const [a, b] of [...(allCovered[minRating] || []), [oldest, newest]].sort((x, y) => x[0] - y[0])) {
        const last = merged[merged.length - 1];
        if (last && a <= last[1]) last[1] = Math.max(last[1], b); else merged.push([a, b]);
    }
    allCovered[minRating] = merged;
    fs.writeFileSync(coveredFile + '.new', JSON.stringify(allCovered));
    fs.renameSync(coveredFile + '.new', coveredFile);
}

async function main() {
    const known = new Set();
    for (const file of fs.readdirSync(dir).filter(f => f.endsWith('.jsonl'))) {
        const lines = fs.readFileSync(path.join(dir, file), 'utf8').split('\n');
        if (lines.pop() !== '') fs.appendFileSync(path.join(dir, file), '\n');   // stopped halfway through a line
        for (const line of lines) { const m = line.match(/^\{"id":"([^"]+)"/); if (m) known.add(m[1]); }
    }
    const before = known.size;
    const now = Math.floor(Date.now() / 1000), oldest = now - days * 86400;
    let at = now, saved = 0;
    while (at > oldest && saved < mostBattles) {
        const done = (allCovered[minRating] || []).find(([a, b]) => a < at && at <= b);
        if (done) { at = done[0]; continue; }
        const page = await download(`${site}/search.json?format=${format}&before=${at}`) || [];
        const good = page.filter(r => !r.private && !known.has(r.id) && (r.id.startsWith('smogtours-') || (r.rating && r.rating >= minRating)));
        let next = 0;
        await Promise.all(Array.from({length: LANES}, async () => {
            while (next < good.length) {
                const r = await download(`${site}/${good[next++].id}.json`);
                if (!r || !r.log) continue;
                const month = new Date(r.uploadtime * 1000).toISOString().slice(0, 7);
                fs.appendFileSync(path.join(dir, `${month}.jsonl`),
                    JSON.stringify({id: r.id, uploadtime: r.uploadtime, rating: r.rating || 0, log: r.log}) + '\n');
                known.add(r.id);
                saved++;
            }
        }));
        const reached = page.length > 50 ? page[page.length - 1].uploadtime : oldest;   // 51 results mean there is another page
        cover(Math.min(reached, at - 1), at);
        at = Math.min(reached, at - 1);
        process.stdout.write(`\r${saved} new battles, back to ${new Date(at * 1000).toISOString().slice(0, 10)}   `);
    }
    console.log(`\n${format}: ${known.size} battles in ${path.relative(process.cwd(), dir)}, ${known.size - before} of them new`);
}
main().catch(error => { console.error(`\n${error.message}\nWhat was downloaded is kept. Run it again to go on.`); process.exit(1); });
