# date-fns-tz

- Version tested: date-fns-tz 3.2.0 with date-fns 4.4.0, on node 22.23.4 (ICU 78.3, tz 2026e). 3.2.0 is the latest npm release (published 2024-09-30). The main branch was last changed 2024-12-31 and has the same tokenizer code.
- Harness: `harness/js` (impl `js-date-fns-tz`). It uses `getTimezoneOffset(zone, date)` for u2l and `fromZonedTime(wall, zone)` for l2u.
- Oracle: tzcode-2026e, the tzdata release in node's ICU.
- Differential run (profile `light`, 598 zones):

| category | count |
|---|---|
| OFFSET | 95,211 |
| L2U_DEFAULT | 162,694 (106,484 gap-backwards + 55,949 overlap + 261 unique) |
| MISSING_ZONE | 1 (Factory) |

## 1. NEW: instants before 0001-01-01 get offsets that are wrong by whole years (the era is ignored)

**Repro** (public API only; `findings/repro/date-fns-tz-bc-era.mjs`):

```js
import { getTimezoneOffset, fromZonedTime } from 'date-fns-tz';
const d = new Date('0000-12-31T23:59:59Z');                 // 1 BC, Dec 31
getTimezoneOffset('UTC', d);                                 // got 94694400000, expected 0
getTimezoneOffset('Asia/Tokyo', d);                          // got 31655939000, expected 33539000 (LMT +9:18:59)
getTimezoneOffset('UTC', new Date('0001-01-01T00:00:00Z'));  // got 31622400000, expected 0
fromZonedTime('0000-06-01T00:00:00', 'UTC').toISOString();   // got -000007-06-01T00:00:00.000Z, expected 0000-06-01T00:00:00.000Z
```

**Expected vs actual:** for `UTC` the offset must be 0. Instead it is off by 1, 3 or more years' worth of milliseconds.

**Cross-checks:**
- The tzcode oracle (2026e and 2026f) gives `[33539,"LMT",false]` for Asia/Tokyo at t=-62135596801.
- @js-temporal/polyfill 0.5.1 gives 33539 for Tokyo and 0 for UTC. It had 0 discrepancies over the whole light case set.

**Root cause (guess):** `_lib/tzTokenizeDate` reads `year` from `Intl.DateTimeFormat#formatToParts` but drops the `era` part. A date in "1 BC" is therefore rebuilt as year 1 AD, which is 1 year off, and the `fixOffset` round trip compounds the error. The same reconstruction is used by `fromZonedTime`, `toZonedTime` and `formatInTimeZone`; for example, `formatInTimeZone(new Date('0000-12-31T23:59:59Z'),'UTC','yyyy-MM-dd')` gives `0001-12-31`. A fix is to read the `era` part and use `year = 1 - year` when the era is BC, or to use `formatToParts` with `era:'short'` and handle it there.

**Upstream duplicates:** none found. `gh search issues --repo marnusw/date-fns-tz` for "BC", "era", "negative year", "year 0" and "before year" turned up only #188, which is about parsing years 0000–0099 and was closed 2022. **NEW.**

**In the differential (light profile):** 261 OFFSET entries tagged 'past', all at year-1 instants whose local date is in 1 BC. There are also 261 l2u 'extreme' entries for wall time [1,1,1,0,0,0], reported as `unique` L2U_DEFAULT, where `fromZonedTime` lands exactly 366 days early. For example, Africa/Abidjan gives -62167218232; the oracle says -62135595832. Every other implementation, apart from documented range refusals, matches the oracle on these entries.

## 2. KNOWN: `getTimezoneOffset(zone, date)` is wrong within |offset| hours of each transition

**Repro** (`findings/repro/date-fns-tz-getTimezoneOffset-dst.mjs`):

```js
const T = Date.UTC(2025, 2, 9, 7, 0, 0);   // New York spring-forward instant
getTimezoneOffset('America/New_York', new Date(T - 5*3600e3)) / 3600e3;  // got -4, expected -5
getTimezoneOffset('America/New_York', new Date(T - 1*3600e3)) / 3600e3;  // got -4, expected -5
```

- **Cross-checks:** the oracle gives -18000 at 1741500000. Temporal gives -5.
- **Root cause:** when `isUtcDate` is not set, `tzParseTimezone` → `fixOffset` reads the Date as a wall-clock time in the target zone, not as an instant. The answer is therefore the offset at instant + |offset| for zones west of UTC (and the mirror case for zones east of UTC).
- **Upstream:** KNOWN. https://github.com/marnusw/date-fns-tz/issues/227 (open) and https://github.com/marnusw/date-fns-tz/issues/182 (open).
- **In the differential:** 94,667 of the 95,211 OFFSET entries are tagged 'trans' (T-1 cases in zones west of UTC; T/T+1 in zones east of UTC). The remaining OFFSET entries are 272 'month', 11 'future' and 261 'past' (item 1).

## 3. Documented / semantic behaviour (not filed)

- **Gaps:** `fromZonedTime` resolves a nonexistent wall time backwards (NY 2025-03-09 02:30 → 01:30 EST, 1741501800). Temporal's "compatible" goes forwards. The docs say nothing about gaps; the result is classed as semantic (`gap: impl default == earlier`).
- **Overlaps:** the choice depends on the sign of the zone offset. The same "guess and fix once" approach as Go gives the earlier instant west of UTC and the later instant east of UTC.
- **Abbreviations:** these come from Intl (CLDR names such as `GMT-5`), so they are ignored via `harness/js/compare.json`.
