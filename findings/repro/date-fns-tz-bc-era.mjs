// date-fns-tz 3.2.0: instants before 0001-01-01 (and the instant 0001-01-01T00:00Z)
// get offsets off by whole years because the era ("BC") is ignored.
// Run from a directory where date-fns-tz@3.2.0 is installed:  node date-fns-tz-bc-era.mjs
import { getTimezoneOffset, fromZonedTime } from 'date-fns-tz';
const d = new Date('0000-12-31T23:59:59Z');                 // 1 BC, Dec 31
console.log(getTimezoneOffset('UTC', d));                    // expected 0,        got 94694400000
console.log(getTimezoneOffset('Asia/Tokyo', d));             // expected 33539000, got 31655939000
console.log(getTimezoneOffset('UTC', new Date('0001-01-01T00:00:00Z'))); // expected 0, got 31622400000
console.log(fromZonedTime('0000-06-01T00:00:00', 'UTC').toISOString()); // expected 0000-06-01T00:00:00.000Z, got -000007-06-01T00:00:00.000Z
