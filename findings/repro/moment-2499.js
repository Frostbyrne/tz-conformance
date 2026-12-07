// moment-timezone 0.6.6 (data 2026f): packed data ends in 2499.
const moment = require('moment-timezone');
console.log(moment.tz(16731471600 * 1000, 'America/New_York').utcOffset());   // 2500-03-14T07:00Z: expected -240 (EDT), got -300
console.log(moment.tz(4118083200 * 1000, 'America/New_York').utcOffset());    // 2100-07-01: -240 (fine before 2500)
