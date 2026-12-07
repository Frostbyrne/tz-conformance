# tz-conformance summary

| impl | reported tzdata | oracle | mismatch | profile | zones | u2l checked | l2u checked | OFFSET | ABBR | DST_FLAG | L2U_DEFAULT | L2U_CANDIDATE | MISSING_ZONE | ERROR | CRASH | TIMEOUT | PROTOCOL |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| cpp-date-os | 2026f | tzcode-2026f |  | moderate | 598 | 1456891 | 896364 | 0 | 0 | 0 | 212028 | 177528 | 1 | 0 | 0 | 0 | 0 |
| cpp-date-text | 2026f | tzcode-2026f |  | moderate | 598 | 1456891 | 896364 | 0 | 0 | 0 | 212028 | 177528 | 1 | 0 | 0 | 0 | 0 |
| cpp-glibc | 2026f | tzcode-2026f |  | moderate | 598 | 1458974 | 897272 | 0 | 0 | 0 | 1035 | 0 | 0 | 0 | 0 | 0 | 0 |
| cpp-icu | 2026a | tzcode-2026a+rearguard |  | moderate | 598 | 1465376 | 907957 | 0 | 0 | 0 | 108737 | 0 | 0 | 0 | 0 | 0 | 0 |
| cpp-stdchrono | 2026f | tzcode-2026f |  | moderate | 598 | 1458974 | 897272 | 0 | 0 | 0 | 212028 | 177528 | 0 | 0 | 0 | 0 | 0 |
| dotnet-tzi | 2026f | tzcode-2026f |  | moderate | 598 | 1458974 | 897272 | 349315 | 0 | 0 | 367245 | 549297 | 0 | 602 | 0 | 0 | 0 |
| go-stdlib-ZONEINFO | 2026f | tzcode-2026f |  | moderate | 598 | 1458974 | 897272 | 0 | 0 | 0 | 106062 | 0 | 0 | 0 | 0 | 0 | 0 |
| go-stdlib | 2026f | tzcode-2026f |  | moderate | 598 | 1458974 | 897272 | 0 | 0 | 0 | 106062 | 0 | 0 | 0 | 0 | 0 | 0 |
| go-tzdata-embedded | 2025c | tzcode-2025c+backzone |  | moderate | 598 | 1465155 | 907616 | 0 | 0 | 0 | 109218 | 0 | 0 | 0 | 0 | 0 | 0 |
| java-time-system26 | 2026b | tzcode-2026b+rearguard |  | moderate | 598 | 1453674 | 901269 | 0 | 0 | 808 | 0 | 109063 | 5 | 0 | 0 | 0 | 0 |
| java-time-system8 | 2026b | tzcode-2026b+rearguard |  | moderate | 598 | 1453674 | 901269 | 0 | 0 | 0 | 0 | 109063 | 5 | 0 | 0 | 0 | 0 |
| java-time-temurin25 | 2026f | tzcode-2026f+rearguard |  | moderate | 598 | 1448376 | 892430 | 0 | 0 | 808 | 0 | 106423 | 5 | 0 | 0 | 0 | 0 |
| js-date-fns-tz | 2026e | tzcode-2026e |  | light | 598 | 848349 | 626796 | 95211 | 0 | 0 | 162694 | 0 | 1 | 0 | 0 | 0 | 0 |
| js-luxon | 2026e | tzcode-2026e |  | light | 598 | 848349 | 626796 | 0 | 0 | 10189 | 84171 | 0 | 1 | 0 | 0 | 0 | 0 |
| js-moment-timezone | 2026f | tzcode-2026f+rearguard |  | moderate | 598 | 1456891 | 896364 | 570 | 0 | 11645 | 950 | 0 | 1 | 0 | 0 | 0 | 0 |
| js-node-date | 2026e | tzcode-2026e |  | moderate | 598 | 1456903 | 896384 | 348190 | 0 | 0 | 1538 | 0 | 1 | 0 | 0 | 0 | 0 |
| js-node-intl | 2026e | tzcode-2026e |  | moderate | 598 | 1456903 | 896384 | 0 | 0 | 0 | 1538 | 0 | 1 | 0 | 0 | 0 | 0 |
| js-temporal-polyfill | 2026e | tzcode-2026e |  | light | 598 | 848349 | 626796 | 0 | 0 | 0 | 0 | 0 | 1 | 0 | 0 | 0 | 0 |
| nodatime-bcl | 2026f | tzcode-2026f |  | moderate | 598 | 1013203 | 613556 | 264112 | 115181 | 0 | 128954 | 392956 | 179 | 390 | 0 | 0 | 0 |
| nodatime-tzdb | 2026f | tzcode-2026f |  | moderate | 598 | 1456891 | 896364 | 0 | 0 | 0 | 0 | 213510 | 1 | 542 | 0 | 0 | 0 |
| py-dateutil | 2026f | tzcode-2026f |  | moderate | 598 | 1458974 | 897272 | 0 | 0 | 0 | 0 | 213032 | 0 | 564 | 0 | 0 | 0 |
| py-pendulum | 2026f | tzcode-2026f |  | moderate | 598 | 1458974 | 897272 | 0 | 0 | 0 | 105512 | 0 | 0 | 564 | 0 | 0 | 0 |
| py-pytz | 2026f | tzcode-2026f |  | moderate | 598 | 1456891 | 896364 | 478747 | 1840 | 84 | 331161 | 665653 | 1 | 1079 | 0 | 0 | 0 |
| py-zoneinfo-system | 2026f | tzcode-2026f |  | moderate | 598 | 1458974 | 897272 | 0 | 0 | 0 | 0 | 213032 | 0 | 564 | 0 | 0 | 0 |
| py-zoneinfo-tzdata | 2026f | tzcode-2026f |  | moderate | 598 | 1458974 | 897272 | 0 | 0 | 0 | 0 | 213032 | 0 | 564 | 0 | 0 | 0 |
| python-zoneinfo-selftest | 2026f | tzcode-2026f |  | moderate | 598 | 1458974 | 897272 | 0 | 0 | 0 | 0 | 0 | 0 | 564 | 0 | 0 | 0 |
| rust-chrono-tz | 2025b | tzcode-2025b |  | moderate | 598 | 1462909 | 906409 | 40138 | 0 | 0 | 214651 | 234898 | 1 | 0 | 0 | 0 | 0 |
| rust-jiff-TZDIR | 2026f | tzcode-2026f |  | moderate | 598 | 1458974 | 897272 | 0 | 0 | 0 | 0 | 1196 | 0 | 1196 | 0 | 0 | 0 |
| rust-jiff-bundled | 2026f | tzcode-2026f+rearguard |  | moderate | 598 | 1458974 | 897272 | 0 | 0 | 0 | 0 | 1196 | 0 | 1196 | 0 | 0 | 0 |
| rust-jiff-zoneinfo | 2026f | tzcode-2026f |  | moderate | 598 | 1458974 | 897272 | 0 | 0 | 0 | 0 | 1196 | 0 | 1196 | 0 | 0 | 0 |
| rust-time-tz | 2022a+ (unreleased git snapshot, pre-2022b) | tzcode-2022a+rearguard |  | moderate | 595 | 1457934 | 905902 | 40782 | 35 | 2954 | 216030 | 237432 | 1 | 342 | 0 | 0 | 0 |
| rust-tz-rs | 2026f | tzcode-2026f |  | moderate | 598 | 1458974 | 897272 | 0 | 0 | 0 | 212028 | 177528 | 0 | 0 | 0 | 0 | 0 |
| tzcode-2026f | 2026f | tzcode-2026f |  | moderate | 598 | 1458974 | 897272 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

Per-category breakdowns (by case tag and reason) are in results/<impl>.summary.json;
individual discrepancies in results/<impl>.jsonl (capped per category+zone).

## Classification of the differences (run of 2026-12-07)

### Run setup
- **Profiles:** `moderate` for everything except `js-temporal-polyfill`, `js-luxon` and `js-date-fns-tz`, which ran `light` because they are about 10x slower.
- **Oracle per impl:** each impl is compared with the tzcode oracle for the tzdata release it reports, built in the data form it ships:
  - `+rearguard`: Java, ICU, moment, jiff-bundled, time-tz.
  - `+backzone`: Go's embedded zip.
  - Variants are chosen with `--oracle-for`.
- **Data-version check (a):** with the matching oracle, no residual data-version differences remain, with one exception: time-tz's 2022a+ git snapshot already contains Iran's 2022b change (Asia/Tehran and Iran from 2023).
- **Before/after for data form:** against the plain main-form oracle, ICU had 2,201 and Go-embedded 75,781 extra differences on the smoke and full sets respectively, and all of them disappeared. Java 25/26 dropped from about 1.5k DST_FLAG on the 3-zone smoke set to 808 on the full set (the 808 are JDK-8398935), and Java 8 dropped to 0.

### Categories
- (a) **Data:** release or data-form effects.
- (b) **Semantic:** documented API policy (gap/overlap choice, refusing gaps or overlaps, range limits, minute-precision APIs, heuristic isdst, missing `Factory`/legacy IDs).
- (c) **Bug:** wrong answers for inputs the API claims to support. Details are in `findings/<library>.md`.

| impl | (a) data | (b) semantic (main items) | (c) bugs |
|---|---|---|---|
| tzcode-2026f (oracle self-test) | – | – | – |
| python-zoneinfo-selftest, py-zoneinfo-system, py-zoneinfo-tzdata | – | fold=0/1 → earlier/later are swapped in gaps (PEP 495); year 1/9999 limits | – |
| py-dateutil | – | same as zoneinfo | – |
| py-pendulum | – | defaults to the later instant in overlaps; datetime range | – |
| py-pytz | – | `localize(is_dst=False)` policy; pre-1901 data and LMT minute rounding; `dst()` inferred | KNOWN: no DST after 2037 (stub42/pytz#31) |
| cpp-date-os, cpp-date-text, cpp-stdchrono | – | `to_sys` throws in gaps/overlaps; `choose::*` returns the transition instant in gaps; no `Factory` | KNOWN, only with slim TZif: wrong offsets (HowardHinnant/date#614) |
| cpp-glibc | – | `mktime` in gaps is unspecified; goes backwards for negative-DST zones (Dublin, Windhoek, Casablanca) | – |
| cpp-icu | 2026a, rearguard | overlap default is the later instant (UCAL_WALLTIME_LAST) | NEW: `detectHostTimeZone` turns TZ=Eire into a fixed +01:00 zone (findings/icu4c.md) |
| go-stdlib, go-stdlib-ZONEINFO | – | `time.Date` gap/overlap choice depends on the zone's side of UTC (documented as unspecified) | – |
| go-tzdata-embedded | 2025c + **backzone** | same as go-stdlib | – |
| java-time-temurin25, java-time-system26 | 2026f / 2026b, rearguard | earlier/later in gaps (harness); EST/HST/MST/ROC not ZoneIds | KNOWN Won't Fix: `isDaylightSavings` true for Windhoek CAT and Dublin 1968-71 (JDK-8398935, JDK-8300097) |
| java-time-system8 | 2026b, rearguard | same as above | – |
| dotnet-tzi | – | throws in gaps; standard time in overlaps; whole-minute offsets (LMT) | NEW candidate: existing wall times reported invalid (Knox 2006, Anguilla 1945); KNOWN: TZ-string hours outside 0..24 (dotnet/runtime#14966, #138727); KNOWN: gap detection after a standard-offset change (dotnet/runtime#114476, fixed only in 11.0) |
| nodatime-tzdb | – | `MapLocal().First()/Last()` throw in gaps; year range ±9999 | – |
| nodatime-bcl | – | abbreviations are the zone's current names; only the 419 zone.tab IDs | inherits the dotnet-tzi bugs |
| js-node-intl | 2026e | l2u through `Date` | NEW (ICU): TZ=Eire (1538 l2u entries) |
| js-node-date | 2026e | `getTimezoneOffset()` is whole minutes in V8 (LMT; cf. moment/moment#5515) | NEW (ICU): TZ=Eire |
| js-temporal-polyfill | 2026e | – (0 differences) | – |
| js-luxon | 2026e | `isInDST` heuristic; CLDR abbreviations ignored | NEW candidate: wrong instant for unambiguous boundary wall times; KNOWN: overlap choice depends on today's date (moment/luxon#1665) |
| js-moment-timezone | 2026f, rearguard | `isDST()` heuristic | KNOWN: no transitions after 2499 (moment/moment-timezone#891) |
| js-date-fns-tz | 2026e | gaps resolved backwards; CLDR abbreviations ignored | NEW: year-1/BC era ignored; KNOWN: `getTimezoneOffset` wrong near transitions (marnusw/date-fns-tz#227, #182) |
| rust-jiff-zoneinfo, rust-jiff-TZDIR | – | timestamp/civil range ±9999 | – |
| rust-jiff-bundled | 2026f, rearguard | same as jiff | – |
| rust-tz-rs | – | `unique()` refuses gaps/overlaps; `earliest/latest` = transition instant in gaps | – |
| rust-chrono-tz | 2025b | `LocalResult::None/Ambiguous` refusals; numeric abbreviations returned as `None` | KNOWN: no transitions from 2100 on (chronotope/chrono-tz#135) |
| rust-time-tz | 2022a+ snapshot (Iran residue), rearguard | as chrono-tz | NEW: no transitions from 2100 on; NEW: Zone UNTIL `s`/`u` suffix ignored (Almaty 2004, Bissau 1912) |

### How to reproduce this run
The run used two driver processes at a time, at nice 19.

```
./tools/fetch_tzdb.sh 2026f    # plus 2026e 2026b 2026a 2025c 2025b 2022a; variants are built on demand,
                               # e.g. ./tools/fetch_tzdb.sh 2025c+backzone, 2026f+rearguard
nice -n 19 python3 driver/run.py --profile moderate \
  --profile-for 'js-temporal-polyfill=light,js-luxon=light,js-date-fns-tz=light' \
  --data-form-for 'java-time-*=rearguard,cpp-icu=rearguard,js-moment-timezone=rearguard,rust-jiff-bundled=rearguard,go-tzdata-embedded=backzone' \
  --oracle-for 'rust-time-tz=2022a+rearguard'
```

- **Wall-clock time:** about 87 minutes (03:24–04:51), over the 60-minute target.
- **Why:** the machine's load average was about 13 on 8 cores during the run, and 7 releases plus 6 data variants had to be fetched, compiled, case-generated (zdump) and oracle-evaluated for the first time.
- **Next run:** cases, zdump transitions and oracle answers are now cached under `cases/` (about 1.9 GB, git-ignored), so a repeat run only pays for the harnesses themselves. The per-impl `elapsed_s` values sum to 142 min, and that includes the first-time generation; the time for a fully cached run was not measured.
- **Note:** records in `results/*.jsonl` are capped at 200 per (category, zone) in chronological order, so late-period problems in a zone can be hidden behind earlier ones. Counts are never capped.
