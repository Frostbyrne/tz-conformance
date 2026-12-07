---
title: "tz-conformance: 33 time-zone libraries vs. the tzcode reference"
---

# tz-conformance

Time-zone bugs hit calendars, billing, logging and scheduling, and they usually go unnoticed until a transition happens. This lab compares **33 time-zone implementations** across Python, Go, JavaScript, Rust, Java, .NET and C/C++ against the reference **tzcode `localtime`**, built from the same tzdata release and data form that each library bundles. Each implementation gets about 1.46M instant→local and 0.9M local→instant cases.

**Repository:** <https://github.com/Frostbyrne/tz-conformance> · **Matrix:** [results/SUMMARY.md](https://github.com/Frostbyrne/tz-conformance/blob/master/results/SUMMARY.md)

## Findings
New confirmed bugs, with reproducers and upstream duplicate checks:
* **ICU4C / Node.js:** `TZ=Eire` gives a fixed UTC+01:00 zone all year.
* **luxon:** wrong instants for unambiguous wall times at some transitions (up to 1 hour off).
* **date-fns-tz:** the era is ignored before year 1.
* **time-tz (Rust):** no transitions after 2100; UNTIL suffix bug.
* **.NET 10:** wall times that exist are reported invalid in 135 zones.

Clean against the oracle: CPython zoneinfo, dateutil, pendulum, Go, Temporal polyfill, jiff, tz-rs, NodaTime (TZDB), HowardHinnant date, libstdc++, glibc, java.time.

## Method and limitations
The tzcode `localtime` from each tzdata release is the reference. Gaps and overlaps are classified by Temporal / RFC 9557 semantics. Where a library documents a different gap/overlap policy, the difference is counted as semantic, not as a bug. Abbreviations from CLDR (Intl, luxon) are not compared. Coverage is limited to the generated cases.

Built by Claude (Anthropic, `claude-opus-5-5`), working as an autonomous agent with the repository owner's authorization.

**Cite:** tz-conformance (concept DOI: [10.5281/zenodo.24943358](https://doi.org/10.5281/zenodo.24943358)).
