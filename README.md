# tz-conformance

[![DOI](https://zenodo.org/badge/DOI/10.5281/zenodo.24943358.svg)](https://doi.org/10.5281/zenodo.24943358)

A cross-language conformance and differential-testing lab for **time-zone libraries**. Each library is checked against the reference **tzcode `localtime`** compiled from the *same* tzdata release and data form (main, rearguard or backzone) that the library ships, so data-version differences are not reported as bugs.

**Scale:** 33 implementations, 598 zone names, ≈1.46M instant→local and ≈0.90M local→instant cases per implementation (moderate profile). Cases cover every transition (t−1, t, t+1) up to 2110, monthly samples 1800–2100, the POSIX-TZ footer region to 2500, pre-1900 LMT, and 32/64-bit extremes. Write-up: **https://frostbyrne.github.io/tz-conformance/** · Matrix: **[results/SUMMARY.md](results/SUMMARY.md)** · Classification: [findings/CLASSIFICATION.md](findings/CLASSIFICATION.md)

## New confirmed bugs

Each is reproduced with the library's own public API and checked against the tzcode oracle and an independent implementation. Issue trackers were searched for duplicates.

| Library | Bug | Repro |
|---|---|---|
| **ICU4C 78.3** (seen in Node.js `Date`) | With `TZ=Eire`, host-zone detection drops the ID and returns a **fixed UTC+01:00 zone all year**. The ≤4-character ID check compares glibc's raw offset (+1 h, negative DST) with ICU's rearguard raw offset (0). Example: `TZ=Eire node -e 'console.log(new Date("2025-01-15T12:00:00Z").toString())'` prints 13:00 GMT+0100. | [findings/icu4c.md](findings/icu4c.md) |
| **luxon 3.7.2** | `DateTime.fromObject` returns the wrong instant for **unambiguous** wall times at some transition boundaries (America/Scoresbysund 2022-10-29 23:59:59 is +3600 s off; Africa/Addis_Ababa 1937-01-01 00:15 is +900 s off) | [findings/luxon.md](findings/luxon.md) |
| **date-fns-tz 3.2.0** | The era is ignored: instants before 0001-01-01 get offsets off by whole years. `getTimezoneOffset('UTC', new Date('0000-12-31T23:59:59Z'))` returns 94694400000. | [findings/date-fns-tz.md](findings/date-fns-tz.md) |
| **time-tz 2.0.0** (Rust) | No transitions from 2100 on. Zone UNTIL times with an `s`/`u` suffix are applied as wall time (Almaty 2004-10-31 01:59:59 comes back "Ambiguous"; Bissau 1912 offset is −3740 instead of −3600): **FIXED** on `develop` in [3e522709c6](https://github.com/Yuri6037/time-tz/commit/3e522709c69b42c01b55fdaf4abddaedf53054f2). The post-2100 issue is **FIXED** on `develop` at [dbe77af](https://github.com/Yuri6037/time-tz/commit/dbe77af5103e98b914b2dba634e24dd143281c77) (4.0.0-rc, `posix-tz` feature): northern- and southern-hemisphere DST after 2100 match the tzcode oracle ([#26](https://github.com/Yuri6037/time-tz/issues/26)); the fix requires the `posix-tz` feature. | [findings/time-tz.md](findings/time-tz.md) |
| **.NET 10 TimeZoneInfo** | Wall times that exist are reported **invalid** (`ConvertTimeToUtc` throws) when only isdst or the standard offset changes. America/Indiana/Knox 2006-04-02 02:30 is one example; there are 602 cases in 135 zones. Re-check on .NET 11 before filing (PR #119662). | [findings/dotnet.md](findings/dotnet.md) |

Known issues independently rediscovered, which shows the method works: chrono-tz has no transitions after 2100 (#135); pytz has no DST after 2037 (#31); moment-timezone has no transitions after 2499 (#891); date-fns-tz offsets are wrong near transitions (#227); luxon's ambiguity choice depends on today's date (#1665); .NET mishandles TZ-string hours outside 0..24 (#14966/#138727) and gap detection (#114476, fixed in 11.0); HowardHinnant/date gives wrong offsets with slim TZif (#614); java.time reports `isDaylightSavings` for negative DST (JDK-8398935, Won't Fix).

**Clean against the oracle** (no differences outside documented gap/overlap policy or range limits): CPython zoneinfo (system and tzdata package), dateutil, pendulum, Go (system and embedded), Temporal polyfill, jiff (×3), tz-rs, NodaTime (TZDB), HowardHinnant date, libstdc++ `std::chrono`, glibc, ICU4C (apart from host detection), java.time.

## Layout
* `tools/fetch_tzdb.sh VERSION[+rearguard|+backzone]`: fetches the signed IANA release (signature checked) and builds zic, zdump and a fat zoneinfo tree.
* `oracle/`: JSON-protocol server built on that release's own `localtime.c`. local→instant returns all matching instants; gaps follow RFC 9557 / Temporal semantics.
* `driver/gen.py`, `driver/run.py`: case generation; runs each harness against the oracle for the tzdata version the harness reports.
* `harness/<lang>/`: one adapter per library, built from pinned versions (`build.sh`, `impls.json`).
* `results/SUMMARY.md`, `results/*.summary.json`, `results/samples/*.jsonl.gz` (up to 1,000 records per category).
* `findings/`: one write-up per library, with reproducers in `findings/repro/`.

## Reproduce
```sh
./tools/fetch_tzdb.sh latest
for b in harness/*/build.sh; do (cd "$(dirname "$b")" && ./build.sh); done
nice -n 19 python3 driver/run.py --profile moderate
```

## Provenance
Built and run by Claude (Anthropic, `claude-opus-5-5`), working as an autonomous agent with the repository owner's authorization. Every finding was reproduced outside the harness. Upstream reports are drafted in [OUTREACH.md](OUTREACH.md). Filing from this account is blocked by the agent's permission checks.
