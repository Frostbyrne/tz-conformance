#!/usr/bin/env node
'use strict';
// tz-conformance harness for JavaScript time-zone implementations.
// Usage: node harness.js <impl>
//   impl: node-intl | node-date | temporal | luxon | moment-tz | date-fns-tz
// Protocol: one JSON request per stdin line, one JSON response per stdout line.
//
// Data sources: every impl except moment-tz uses the tz data compiled into
// Node's bundled ICU (process.versions.tz).  moment-tz uses the data bundled in
// moment-timezone (moment.tz.dataVersion).  None of them read TZif files, so
// TZ_CONFORMANCE_ZONEINFO cannot change their behaviour; it is only used as a
// source of candidate zone NAMES for the "zones" op (tzdata.zi).

const fs = require('fs');
const path = require('path');
const readline = require('readline');

const IMPL = process.argv[2];
const IMPLS = ['node-intl', 'node-date', 'temporal', 'luxon', 'moment-tz', 'date-fns-tz'];
if (!IMPLS.includes(IMPL)) {
  process.stderr.write(`usage: harness.js <${IMPLS.join('|')}>\n`);
  process.exit(2);
}

// Keep the host time zone out of the picture for every impl that does not
// deliberately use it (node-date / node-intl l2u set TZ per request).
process.env.TZ = 'UTC';

function pkgVersion(name) {
  try {
    const p = path.join(__dirname, 'node_modules', name, 'package.json');
    return JSON.parse(fs.readFileSync(p, 'utf8')).version;
  } catch (e) {
    return 'unknown';
  }
}

function errStr(e) {
  const m = (e && e.message) ? e.message : String(e);
  return 'err:' + m.replace(/\s+/g, ' ').slice(0, 200);
}

const NODE_DESC = `node ${process.versions.node} icu ${process.versions.icu} cldr ${process.versions.cldr} tz ${process.versions.tz}`;

// ---------------------------------------------------------------- Intl helpers
const fmtCache = new Map();
function partsFormatter(zone) {
  let f = fmtCache.get(zone);
  if (!f) {
    f = new Intl.DateTimeFormat('en-US', {
      timeZone: zone, hourCycle: 'h23', era: 'short',
      year: 'numeric', month: 'numeric', day: 'numeric',
      hour: 'numeric', minute: 'numeric', second: 'numeric',
      timeZoneName: 'short',
    });
    fmtCache.set(zone, f);
  }
  return f;
}

function intlValid(zone) {
  if (typeof zone !== 'string') return false;
  try { new Intl.DateTimeFormat('en-US', { timeZone: zone }); return true; } catch (e) { return false; }
}

// Days since 1970-01-01 of proleptic Gregorian y-m-d (H. Hinnant's algorithm).
function daysFromCivil(y, m, d) {
  y -= m <= 2 ? 1 : 0;
  const era = Math.floor(y / 400);
  const yoe = y - era * 400;
  const doy = Math.floor((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5) + d - 1;
  const doe = yoe * 365 + Math.floor(yoe / 4) - Math.floor(yoe / 100) + doy;
  return era * 146097 + doe - 719468;
}

// Offset = (wall-clock fields read as UTC) - instant.  Seconds are kept, so
// LMT offsets such as -17762 survive.
function intlU2L(zone, t) {
  const ms = t * 1000;
  const d = new Date(ms);
  if (isNaN(d.getTime())) return 'err:out of Date range';
  const f = partsFormatter(zone);
  const p = {};
  for (const x of f.formatToParts(d)) p[x.type] = x.value;
  let y = parseInt(p.year, 10);
  if (p.era === 'BC' || p.era === 'B') y = 1 - y;
  // Pure arithmetic (not Date) so wall times just outside Date's range work.
  const wall = daysFromCivil(y, parseInt(p.month, 10), parseInt(p.day, 10)) * 86400
    + parseInt(p.hour, 10) * 3600 + parseInt(p.minute, 10) * 60 + parseInt(p.second, 10);
  // formatToParts truncates sub-second; compare against the second-floored instant.
  const off = wall - Math.floor(ms / 1000);
  return [off, p.timeZoneName === undefined ? null : p.timeZoneName, null];
}

// ECMAScript Date local-time constructor with process.env.TZ = zone.
let curTZ = 'UTC';
function setTZ(zone) {
  if (curTZ !== zone) { process.env.TZ = zone; curTZ = zone; }
}
function dateLocal(y, mo, d, h, mi, s) {
  let dt;
  if (y >= 0 && y <= 99) {
    // The Date constructor maps 0..99 to 1900..1999; use setters instead.
    dt = new Date(2000, 0, 1, 12, 0, 0);
    dt.setFullYear(y, mo - 1, d);
    dt.setHours(h, mi, s, 0);
  } else {
    dt = new Date(y, mo - 1, d, h, mi, s);
  }
  const v = dt.getTime();
  if (isNaN(v)) return 'err:invalid Date';
  return v / 1000;
}

// ---------------------------------------------------------------- impls
function makeImpl() {
  switch (IMPL) {
    case 'node-intl':
    case 'node-date': {
      const isIntl = IMPL === 'node-intl';
      return {
        version: () => ({
          tzdata: process.versions.tz || null,
          impl: isIntl ? `node Intl.DateTimeFormat (${NODE_DESC})` : `node Date+process.env.TZ (${NODE_DESC})`,
        }),
        valid: intlValid,
        u2l: isIntl
          ? (zone, t) => intlU2L(zone, t)
          : (zone, t) => {
            setTZ(zone);
            const d = new Date(t * 1000);
            if (isNaN(d.getTime())) return 'err:out of Date range';
            return [-d.getTimezoneOffset() * 60, null, null];
          },
        l2u: (zone, [y, mo, d, h, mi, s]) => {
          setTZ(zone);
          return { default: dateLocal(y, mo, d, h, mi, s) };
        },
        after: () => setTZ('UTC'),
      };
    }

    case 'temporal': {
      const { Temporal } = require('@js-temporal/polyfill');
      const toSec = (zdt) => Number(zdt.epochNanoseconds / 1000000000n);
      const tryDis = (fields, dis) => {
        try { return toSec(Temporal.ZonedDateTime.from(fields, { disambiguation: dis })); } catch (e) { return errStr(e); }
      };
      return {
        version: () => ({
          tzdata: process.versions.tz || null,
          impl: `@js-temporal/polyfill ${pkgVersion('@js-temporal/polyfill')} (${NODE_DESC})`,
        }),
        valid: (zone) => {
          try { Temporal.Now.zonedDateTimeISO(zone); return true; } catch (e) { return false; }
        },
        u2l: (zone, t) => {
          const ns = Number.isInteger(t) ? BigInt(t) * 1000000000n : BigInt(Math.round(t * 1e9));
          const z = Temporal.Instant.fromEpochNanoseconds(ns).toZonedDateTimeISO(zone);
          return [z.offsetNanoseconds / 1e9, null, null];
        },
        l2u: (zone, [y, mo, d, h, mi, s]) => {
          const f = { timeZone: zone, year: y, month: mo, day: d, hour: h, minute: mi, second: s };
          return {
            default: tryDis(f, 'compatible'),
            earlier: tryDis(f, 'earlier'),
            later: tryDis(f, 'later'),
            reject: tryDis(f, 'reject'),
          };
        },
      };
    }

    case 'luxon': {
      const { DateTime, IANAZone } = require('luxon');
      const { Settings } = require('luxon');
      Settings.defaultLocale = 'en-US';
      // luxon resolves ambiguous wall times using the offset in force at
      // Settings.now() (the real current time), so l2u "default" for a fold
      // flips between summer and winter runs.  Optionally pin it.
      if (process.env.TZ_CONFORMANCE_LUXON_NOW_MS) {
        const pinned = Number(process.env.TZ_CONFORMANCE_LUXON_NOW_MS);
        Settings.now = () => pinned;
      }
      const sec = (dt) => (dt.isValid ? dt.toMillis() / 1000 : 'err:' + (dt.invalidReason || 'invalid') + (dt.invalidExplanation ? ': ' + dt.invalidExplanation : ''));
      return {
        version: () => ({
          tzdata: process.versions.tz || null,
          impl: `luxon ${pkgVersion('luxon')} (${NODE_DESC})`,
        }),
        valid: (zone) => IANAZone.isValidZone(zone),
        u2l: (zone, t) => {
          const dt = DateTime.fromMillis(t * 1000, { zone });
          if (!dt.isValid) return sec(dt);
          // luxon offsets are minutes (possibly fractional for LMT).
          return [Math.round(dt.offset * 60), dt.offsetNameShort, dt.isInDST];
        },
        l2u: (zone, [y, mo, d, h, mi, s]) => {
          const dt = DateTime.fromObject({ year: y, month: mo, day: d, hour: h, minute: mi, second: s }, { zone });
          const r = { default: sec(dt) };
          if (dt.isValid) {
            // getPossibleOffsets(): all instants whose wall time equals dt's
            // wall time.  Only meaningful if dt kept the requested wall time.
            const same = dt.year === y && dt.month === mo && dt.day === d && dt.hour === h && dt.minute === mi && dt.second === s;
            if (same) {
              const ps = dt.getPossibleOffsets().map((x) => x.toMillis() / 1000).sort((a, b) => a - b);
              if (ps.length) { r.earlier = ps[0]; r.later = ps[ps.length - 1]; }
            }
          }
          return r;
        },
      };
    }

    case 'moment-tz': {
      const moment = require('moment-timezone');
      moment.suppressDeprecationWarnings = true;
      return {
        version: () => ({
          tzdata: moment.tz.dataVersion || null,
          impl: `moment-timezone ${moment.tz.version} (data ${moment.tz.dataVersion}) + moment ${moment.version}`,
        }),
        valid: (zone) => typeof zone === 'string' && moment.tz.zone(zone) !== null,
        names: () => moment.tz.names(),
        u2l: (zone, t) => {
          const m = moment.tz(t * 1000, zone);
          if (!m.isValid()) return 'err:invalid moment';
          return [Math.round(m.utcOffset() * 60), m.zoneAbbr() || null, m.isDST()];
        },
        l2u: (zone, [y, mo, d, h, mi, s]) => {
          const m = moment.tz([y, mo - 1, d, h, mi, s], zone);
          return { default: m.isValid() ? m.valueOf() / 1000 : 'err:invalid moment' };
        },
      };
    }

    case 'date-fns-tz': {
      const { getTimezoneOffset, fromZonedTime, formatInTimeZone } = require('date-fns-tz');
      // Process TZ is UTC, so a Date's "local" fields equal its UTC fields.
      return {
        version: () => ({
          tzdata: process.versions.tz || null,
          impl: `date-fns-tz ${pkgVersion('date-fns-tz')} + date-fns ${pkgVersion('date-fns')} (${NODE_DESC})`,
        }),
        valid: (zone) => intlValid(zone) && !isNaN(getTimezoneOffset(zone, new Date(0))),
        u2l: (zone, t) => {
          const d = new Date(t * 1000);
          if (isNaN(d.getTime())) return 'err:out of Date range';
          const off = getTimezoneOffset(zone, d);
          if (isNaN(off)) return 'err:getTimezoneOffset returned NaN';
          let abbr = null;
          try { abbr = formatInTimeZone(d, zone, 'zzz'); } catch (e) { abbr = null; }
          return [off / 1000, abbr, null];
        },
        l2u: (zone, [y, mo, d, h, mi, s]) => {
          const w = new Date(0);
          w.setUTCFullYear(y, mo - 1, d);
          w.setUTCHours(h, mi, s, 0);
          if (isNaN(w.getTime())) return { default: 'err:invalid Date' };
          const r = fromZonedTime(w, zone);
          const v = r.getTime();
          return { default: isNaN(v) ? 'err:fromZonedTime returned Invalid Date' : v / 1000 };
        },
      };
    }
  }
  throw new Error('unreachable');
}

const impl = makeImpl();

// Candidate zone names: Z/L lines of tzdata.zi (custom dir first, then system),
// plus Intl.supportedValuesOf, filtered by what the impl accepts.
function candidateZones() {
  const set = new Set();
  const dirs = [process.env.TZ_CONFORMANCE_ZONEINFO, '/usr/share/zoneinfo'].filter(Boolean);
  for (const dir of dirs) {
    try {
      const txt = fs.readFileSync(path.join(dir, 'tzdata.zi'), 'utf8');
      for (const line of txt.split('\n')) {
        const f = line.split(/\s+/);
        if (f[0] === 'Z') set.add(f[1]);
        else if (f[0] === 'L') set.add(f[2]);
      }
      break;
    } catch (e) { /* try next */ }
  }
  try { for (const z of Intl.supportedValuesOf('timeZone')) set.add(z); } catch (e) { /* ignore */ }
  if (impl.names) for (const z of impl.names()) set.add(z);
  return [...set].sort();
}

function handle(req) {
  switch (req.op) {
    case 'version':
      return impl.version();
    case 'zones':
      return { zones: candidateZones().filter((z) => { try { return impl.valid(z); } catch (e) { return false; } }) };
    case 'u2l': {
      const zone = req.zone;
      const ts = Array.isArray(req.t) ? req.t : [];
      if (!impl.valid(zone)) return { r: ts.map(() => 'err:unknown zone ' + zone) };
      try {
        return {
          r: ts.map((t) => {
            try {
              if (typeof t !== 'number' || !isFinite(t)) return 'err:bad t';
              return impl.u2l(zone, t);
            } catch (e) { return errStr(e); }
          }),
        };
      } finally { if (impl.after) impl.after(); }
    }
    case 'l2u': {
      const zone = req.zone;
      const ls = Array.isArray(req.local) ? req.local : [];
      if (!impl.valid(zone)) return { r: ls.map(() => ({ default: 'err:unknown zone ' + zone })) };
      try {
        return {
          r: ls.map((l) => {
            try {
              if (!Array.isArray(l) || l.length < 6 || !l.every((x) => Number.isInteger(x))) return { default: 'err:bad local' };
              return impl.l2u(zone, l);
            } catch (e) { return { default: errStr(e) }; }
          }),
        };
      } finally { if (impl.after) impl.after(); }
    }
    default:
      return { error: 'err:unknown op ' + req.op };
  }
}

const rl = readline.createInterface({ input: process.stdin, crlfDelay: Infinity });
rl.on('line', (line) => {
  if (!line.trim()) return;
  let out;
  try {
    out = handle(JSON.parse(line));
  } catch (e) {
    out = { error: errStr(e) };
  }
  let s;
  try { s = JSON.stringify(out); } catch (e) { s = JSON.stringify({ error: errStr(e) }); }
  process.stdout.write(s + '\n');
});
