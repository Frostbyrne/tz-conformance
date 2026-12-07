# ICU4C host time-zone detection (seen through Node.js `Date`)

- Versions: ICU4C 78.3 (system copy, and the copy bundled in node 22.23.4); tz data 2026e (node) / 2026a (system ICU).
- Upstream code checked: `icu4c/source/i18n/timezone.cpp` on unicode-org/icu `main` (fetched 2026-12-07) still has the logic described below, at lines 505-519.
- Harnesses affected: `js-node-date` (u2l and l2u), and `js-node-intl` l2u, which uses `new Date(y,m,d,...)` under `process.env.TZ`. Neither of these is the explicit-zone `Intl.DateTimeFormat` path; that path is correct.

## NEW: `TZ=Eire` gives a fixed UTC+01:00 zone instead of Europe/Dublin

**Repro, Node** (`findings/repro/node-tz-eire.sh`):

```sh
TZ=Eire node -e 'console.log(new Date("2025-01-15T12:00:00Z").toString())'
# actual:   Wed Jan 15 2025 13:00:00 GMT+0100 (Greenwich Mean Time)
# expected: Wed Jan 15 2025 12:00:00 GMT+0000 (Greenwich Mean Time)   (what TZ=Europe/Dublin prints)
```

**Repro, ICU C++ API** (`findings/repro/icu-detecthost-eire.cpp`; build with `g++ eire.cpp $(pkg-config --cflags --libs icu-uc icu-i18n)`):

```
TZ=Eire ./eire
detectHostTimeZone id=Eire raw=3600 dst=0      <- fixed SimpleTimeZone, +1h all year
createTimeZone(Eire) raw=0 dst=0               <- the real Eire = Europe/Dublin
```

**Expected vs actual:** "Eire" is a valid tzdb link to Europe/Dublin. All year round, every Date local-time field and `getTimezoneOffset()` is computed with a constant +01:00. In the differential, `js-node-date` has OFFSET entries for `Eire` throughout its history (for example t=-2821649680: expected -1521 LMT, got +3600). `js-node-date` and `js-node-intl` each have 1538 L2U_DEFAULT entries, all in `Eire` (for example `[1950,1,15,12,0,0]`: expected -629899200, got -629902800). The alias `Europe/Dublin` is correct in both.

**Cross-checks:**
- tzcode oracle 2026e/2026f: `Eire` 2025-01-15T12:00Z is `[0,"GMT",true]`.
- glibc (`TZ=Eire date -d @1736942400` → "12:00:00 PM GMT") and CPython `time.localtime` both agree with the oracle.
- `Intl.DateTimeFormat` with `timeZone:'Eire'` also agrees.

**Root cause:** `TimeZone::detectHostTimeZone()` does the following:
1. It takes the host ID from `TZ`.
2. It takes the host raw offset from libc's `timezone` global. glibc reads the main-format TZif, where Irish *standard* time is IST +01:00 and winter is negative DST, so the raw offset is +3600.
3. It compares that raw offset with ICU's own raw offset for the ID. ICU's data is rearguard, so the raw offset is 0.
4. If they differ **and the ID is 3 or 4 characters long** ("probably an ambiguous abbreviation"), it throws the zone away and builds `new SimpleTimeZone(rawOffset, hostStrID)`.

"Eire" is the only tzdb ID of length 3 or 4 that trips this. I scanned every zone and link of length ≤4 in 2026f with the C++ repro; only Eire mismatched, on 490 of 490 sampled days. The heuristic should not discard IDs that `createTimeZone` resolves to a real Olson zone.

**Upstream duplicates:**
- GitHub: `nodejs/node` "Eire" and `unicode-org/icu` PRs for "detectHostTimeZone" and "Eire" found nothing relevant.
- ICU Jira (REST API, text ~ "detectHostTimeZone" and text ~ "Eire"): the closest is ICU-22274 ("tz env test breakage ... detectHostTimeZone()'s raw offset != host timezone's offset" for TZ=Europe/Dublin, Africa/Casablanca, America/Nuuk; status Done). That ticket is about the test assertion for long IDs, not the ≤4-character discard path.
- **NEW** (related: ICU-22274).
