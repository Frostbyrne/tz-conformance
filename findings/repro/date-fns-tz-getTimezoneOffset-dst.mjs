// date-fns-tz 3.2.0: getTimezoneOffset(zone, date) treats the instant as a wall-clock
// time in `zone`, so it is wrong for |offset| hours before/after each transition.
import { getTimezoneOffset } from 'date-fns-tz';
const T = Date.UTC(2025, 2, 9, 7, 0, 0);                     // 2025-03-09T07:00Z, NY spring-forward instant
for (const h of [-6, -5, -1]) console.log(h, getTimezoneOffset('America/New_York', new Date(T + h * 3600e3)) / 3600e3);
// expected -5 -5 -5 (EST until 07:00Z); got -5 -4 -4
