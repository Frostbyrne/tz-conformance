# luxon

- Version: luxon 3.7.2 (the latest npm release), node 22.23.4 / ICU 78.3 / tz 2026e. Harness: `js-luxon`, oracle tzcode-2026e.
- Profile `light`: luxon is about 10x slower than the other harnesses.
- Differential (598 zones):

| category | count |
|---|---|
| OFFSET | 0 |
| DST_FLAG | 10,189 |
| L2U_DEFAULT | 84,171 (83,359 overlap + 812 unique) |
| MISSING_ZONE | 1 (Factory) |

- Abbreviations are CLDR display names and are ignored (`harness/js/compare.json`).
- Repro: `findings/repro/luxon-unambiguous.js`.

## 1. NEW (candidate): wrong instant for an unambiguous wall time next to a transition

```js
const { DateTime, Settings } = require('luxon');
Settings.now = () => Date.UTC(2026, 11, 7);          // any "now" whose offset is neither of the two below
DateTime.fromObject({year:2022,month:10,day:29,hour:23,minute:59,second:59},{zone:'America/Scoresbysund'}).toSeconds();
// got 1667091599, expected 1667087999  (last second before the 2022-10-30 fall-back; exists once at +00:00)
DateTime.fromObject({year:1937,month:1,day:1,hour:0,minute:15},{zone:'Africa/Addis_Ababa'}).toSeconds();
// got -1041387300, expected -1041388200  (first wall time after a 15-minute gap; exists once)
```

- **Cross-checks:** the tzcode oracle (2026e) reports `kind: unique` with the expected values. @js-temporal/polyfill (same ICU data) had 0 l2u differences over the same case set.
- **Root cause:** `fixOffset(localTS, o, tz)` starts from the zone's offset at `Settings.now()` (or the `o` guess) and corrects it only twice. It assumes the guess is one of the two offsets around the target time. When it is not, the second correction lands on the other side of the transition, `o2 !== o3`, and the code takes the "hole time" branch (`localTS - min(o2,o3)`) for a time that is not in a hole. Scoresbysund now uses -02 while 2022 used +00/-01. Addis Ababa now uses +03 while 1937 used +02:30/+02:45.
- **Extent:** 812 `unique` L2U_DEFAULT entries, all with tags `ovl-before` / `gap-after` (the first or last unambiguous second at a boundary), in 2026e zones whose current offset differs from the historical one. Examples: Scoresbysund, Ust-Nera, Goose_Bay, Almaty, Metlakatla, Nome, Danmarkshavn, Juneau. With an unlucky `Settings.now()` some cases also flip with the date (see 2).
- **Upstream:** searched moment/luxon for "fixOffset", "fromObject off by one hour", "Scoresbysund", "guess offset now" and "first valid time after gap". #1656 (closed) only discusses the `fixOffset` code with no failing example; #1665 is the ambiguous-time variant. **NEW** (related: #1665, #1656).

## 2. KNOWN: the choice for an ambiguous wall time depends on the current date

- NY 2025-11-02 01:30 gives 1762065000 when "now" is in December and 1762061400 when "now" is in July.
- This accounts for the 83,359 `overlap` L2U_DEFAULT entries in a December run.
- https://github.com/moment/luxon/issues/1665 (open). **KNOWN.**

## 3. Documented semantics

`isInDST` is computed by comparing the offset with the January and July offsets of that year. It is a heuristic, not tzdb isdst, and accounts for the 10,189 DST_FLAG entries: war time, double summer time, negative DST, and zones whose January and July offsets are equal.
