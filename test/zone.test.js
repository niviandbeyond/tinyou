// The time zone that the phone tells the board, against the computer's own rules, every six hours of a year.   node zone.test.js
const fs = require('fs'), { execFileSync } = require('child_process');
const zone = new Function(fs.readFileSync(__dirname + '/../pictures/page.html', 'utf8').match(/^function zone[^]*?^return at\(on.*$/m)[0] + '\nreturn zone')();
const fits = z => z.length >= 4 && z.length <= 60 && /^<[<>+\-:,./0-9M]+$/.test(z);          // as in Home::zone
const PLACES = ['UTC', 'Europe/London', 'Europe/Berlin', 'Europe/Dublin', 'America/New_York', 'America/Los_Angeles', 'America/St_Johns', 'America/Sao_Paulo', 'America/Santiago', 'Australia/Sydney', 'Australia/Lord_Howe', 'Australia/Darwin', 'Pacific/Auckland', 'Pacific/Chatham', 'Asia/Kolkata', 'Asia/Kathmandu', 'Asia/Tokyo', 'Africa/Johannesburg', 'Pacific/Honolulu', 'Atlantic/Azores'];
let bad = 0;
for (const y of [2026, 2027, 2028]) for (const place of PLACES) {
  process.env.TZ = place;
  const z = zone(y), times = [];
  for (let t = Date.UTC(y, 0, 1); t < Date.UTC(y + 1, 0, 1); t += 216e5) times.push(t / 1000);
  const theirs = execFileSync('date', ['-f', '-', '+%z'], { input: times.map(t => '@' + t).join('\n'), env: { ...process.env, TZ: z } }).toString().trim().split('\n').map(s => (s[0] === '-' ? -1 : 1) * (+s.slice(1, 3) * 60 + +s.slice(3)));
  const wrong = times.filter((t, i) => theirs[i] !== -new Date(t * 1000).getTimezoneOffset()).length;
  if (wrong || !fits(z)) { bad++; console.log('FAILED', y, place, z, wrong, 'times differ'); }
}
console.log(`${PLACES.length * 3} checks, ${bad} failed`);
process.exit(bad ? 1 : 0);
