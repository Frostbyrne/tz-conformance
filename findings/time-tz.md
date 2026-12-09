# time-tz

- Version: time-tz 2.0.0 + time 0.3.55. The bundled data is an unreleased tzdb git snapshot between 2022a and 2022b (its tz/NEWS says "Unreleased, experimental changes" above 2022a). It already has the Kyiv rename and the main-format negative DST. 3.0.0-rc.6.0.1 exists but is only a release candidate and was not tested.
- Harness `rust-time-tz`. Oracle: `2022a+rearguard`, chosen with `--oracle-for`. Probes showed main-format zones with no backzone, and isdst false for Dublin winter time.
- Differential (moderate profile, 595 zones):

| category | count |
|---|---|
| OFFSET | 40,782 |
| ABBR | 35 |
| DST_FLAG | 2,954 |
| L2U_DEFAULT | 216,030 |
| L2U_CANDIDATE | 237,432 |
| ERROR | 342 |
| MISSING_ZONE | 1 (Factory) |

- Repro: `findings/repro/rust` (`cargo run --release`); only public API.

## 1. NEW: no DST from 2100 on

- `OffsetDateTime::from_unix_timestamp(4118083200)?.to_timezone(timezones::db::america::NEW_YORK).offset()` gives -18000; expected -14400 (EDT).
- **Cross-checks:** the oracle (2022a and 2026f), jiff and tz-rs give -14400.
- **Root cause:** the same as chrono-tz#135. The build script uses `parse_zoneinfo::transitions::TableTransitions`, which only iterates years 1800..2100.
- **Extent:** about 40.6k of the OFFSET entries (all 'future'/'trans' after 2099) and the post-2099 l2u entries.
- **Upstream:** the full issue list of Yuri6037/time-tz (16 issues) has no report. **NEW** for time-tz; known upstream as chrono-tz#135.

## 2. NEW: Zone-line UNTIL times with an `s`/`u` suffix are applied as wall-clock times

```rust
datetime!(2004-10-31 1:59:59).assume_timezone(timezones::db::asia::ALMATY)
// got OffsetResult::Ambiguous(1099162799, 1099166399); expected a single instant 1099162799
OffsetDateTime::from_unix_timestamp(-1830380400)?.to_timezone(timezones::db::africa::BISSAU).offset()
// 1912-01-01T01:00:00Z: got -3740 (LMT), expected -3600 (-01)
```

- **Cross-checks:** tzcode 2022a oracle gives `kind: unique` 1099162799 and `[-3600,"-01",false]`. chrono-tz 0.10.4 and jiff 1.1.0 agree with the oracle.
- **Data:** `6:00 RussiaAsia +06/+07 2004 Oct 31 2:00s` (Almaty) and `-1:02:20 - LMT 1912 Jan 1 1:00u` (Bissau). The transition is placed by the wall clock, 1 h early for Almaty and 1 h 2 m 20 s late for Bissau. That creates a phantom overlap or gap and wrong offsets in the hour around the transition.
- **Extent:** the pre-2100 residue of the run. 78 OFFSET records before 2100 outside Iran, 1 to 8 per zone (for example Simferopol, Aqtau, Istanbul, Lisbon, Dublin, Bissau, Sao_Tome), the 38 "refused unambiguous wall time" ERROR entries, and a few hundred of the 8,468 `unique` l2u entries. chrono-tz, with the same post-2099 limitation, has 7,933 such entries, so the rest are post-2099.
- **Upstream:** no matching time-tz issue; #5 (closed 2022) is about `assume_timezone` near a spring-forward and is unrelated. **NEW.**

## Data-version residue (not bugs)

- **Asia/Tehran / Iran:** the snapshot already contains 2022b's abolition of Iranian DST, which the 2022a oracle does not have. This accounts for the OFFSET entries in those zones from 2023-03-21 on. 400 records were written; records are capped at 200 per zone.
- **DST_FLAG:** remaining entries in Casablanca, El_Aaiun, Dublin and Windhoek come from how time-tz derives isdst from negative saves.

## Status update (2026-12-07): item (b) FIXED upstream
Upstream fixed the UNTIL `s`/`u` suffix parsing in commit [3e522709c6](https://github.com/Yuri6037/time-tz/commit/3e522709c69b42c01b55fdaf4abddaedf53054f2) on `develop` (3.0.0-rc, newer parse-zoneinfo). Re-verified with [repro/rust-time-tz-3.0](repro/rust-time-tz-3.0):
* Almaty 2004-10-31 01:59:59 → unique 1099162799 ✓ (was Ambiguous)
* Bissau 1912-01-01T01:00Z → −3600 ✓ (was −3740)
* New York 2100-07-01 → −18000 ✗ (item (a), no transitions from 2100 on, still open)

## Status update (2026-12-08): item (a) PARTIALLY FIXED in 4.0.0-rc.1.0.0, `posix-tz` feature
On `develop` at [fabbe1f](https://github.com/Yuri6037/time-tz/commit/fabbe1f8e7b74be0e2917ccbf5c6235df025b7bb) (4.0.0-rc.1.0.0), with the `posix-tz` feature enabled ([repro/rust-time-tz-4.0](repro/rust-time-tz-4.0)), compared against CPython zoneinfo on tzdata 2026f:
* New York, London and Santiago are correct after 2100 (NY 2100-07-01 gives −14400) ✓
* **Southern-hemisphere DST is still missing after 2100:** Australia/Sydney, Melbourne, Lord_Howe and Pacific/Auckland report standard time in January (e.g. Sydney 2100-01-01 gives +36000, expected +39600; Auckland 2150-01-01 gives +43200, expected +46800). July is correct.
* Without `posix-tz` (default features), NY 2100-07-01 still gives −18000.

## Status update (2026-12-09): item (a) FIXED on `develop` at [dbe77af](https://github.com/Yuri6037/time-tz/commit/dbe77af5103e98b914b2dba634e24dd143281c77), `posix-tz` feature
The maintainer added support for DST rules whose start month comes after the end month (southern hemisphere). With [repro/rust-time-tz-dbe77af](repro/rust-time-tz-dbe77af), all 78 checks (13 zones: Sydney, Melbourne, Lord_Howe, Hobart, Adelaide, Auckland, Chatham, Norfolk, Santiago, Asuncion, Sao_Paulo, London, New_York; at 2100-01-01, 2100-02-01, 2100-07-01, 2101-01-01, 2150-01-01, 2150-07-01 UTC) match the tzcode 2026f oracle ([oracle_2026f.txt](repro/rust-time-tz-dbe77af/oracle_2026f.txt) vs [output.txt](repro/rust-time-tz-dbe77af/output.txt)). Regression checks still pass: Almaty 2004-10-31 01:59:59 → 1099162799 (unique), Bissau 1912 → −3600.
