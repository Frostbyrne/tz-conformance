// luxon 3.7.2: DateTime.fromObject returns the wrong instant for an UNAMBIGUOUS wall time
// right next to a transition when the zone's current offset ("now" guess) is neither of the
// offsets in force at that time.
const { DateTime, Settings } = require('luxon');
const f = (z, o) => DateTime.fromObject(o, { zone: z }).toSeconds();
Settings.now = () => Date.UTC(2026, 11, 7);   // a winter "now" (default: real clock)
console.log(f('America/Scoresbysund', { year: 2022, month: 10, day: 29, hour: 23, minute: 59, second: 59 }));
// expected 1667087999 (23:59:59 +00:00, last second before the overlap; unique), got 1667091599 (+1 h)
console.log(f('Africa/Addis_Ababa', { year: 1937, month: 1, day: 1, hour: 0, minute: 15 }));
// expected -1041388200 (first wall time after the 15-min gap; unique), got -1041387300 (+15 min)
