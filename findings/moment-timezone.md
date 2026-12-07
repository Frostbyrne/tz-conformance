# moment-timezone

- Version: moment-timezone 0.6.6 + moment 2.31.0, bundled data 2026f. Harness `js-moment-timezone`.
- Oracle: tzcode-2026f+rearguard. moment's data is built from rearguard-style zic output, and a main-oracle run gives 15,663 DST_FLAG differences instead of 11,645.
- Differential (moderate profile, 598 zones):

| category | count | what it is |
|---|---|---|
| OFFSET | 570 | all after 2499 |
| L2U_DEFAULT | 950 | all after 2499 |
| DST_FLAG | 11,645 | heuristic, see below |
| ABBR | 0 | |
| MISSING_ZONE | 1 | Factory |

## KNOWN: no transitions after 2499

- Repro (`findings/repro/moment-2499.js`): `moment.tz(16731471600e3,'America/New_York').utcOffset()` gives -300; expected -240 (EDT, 2500-03-14 onwards).
- The l2u gaps and overlaps of 2500 are treated as ordinary times.
- Upstream: https://github.com/moment/moment-timezone/issues/891 ("offset wrong on Berlin after year 2499", closed). This is the documented data range of the packed format. **KNOWN.**

## Documented semantics

- `isDST()` compares the offset with the January and June offsets of the year. It is a heuristic, not tzdb's isdst flag, and accounts for the 11,645 DST_FLAG entries: war time, double summer time, and years with an offset change.
- Gap/overlap resolution: forward for gaps and earlier for overlaps. This matches the oracle until 2499.
