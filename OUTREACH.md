# Outreach

Ready-to-file upstream reports. Filing from this account is blocked by the agent's permission checks, so nothing below has been filed. Check each tracker again for duplicates before filing; searches were done on 2026-12-07.

## 1. ICU — Jira (unicode-org.atlassian.net, project ICU)
* **Title:** detectHostTimeZone discards TZ=Eire and returns a fixed UTC+01:00 zone
* **Body:** [findings/icu4c.md](findings/icu4c.md). Repro: [findings/repro/icu-detecthost-eire.cpp](findings/repro/icu-detecthost-eire.cpp). With `TZ=Eire`, the ≤4-character ID heuristic compares glibc's raw offset (+1 h, because tzdata's main form uses negative DST for Eire) against ICU's rearguard raw offset (0), rejects the ID, and falls back to a fixed +01:00 zone, so local time is wrong all winter. Node.js: `TZ=Eire node -e 'console.log(new Date("2025-01-15T12:00:00Z").toString())'` prints 13:00 GMT+0100. Related to, but not the same as, ICU-22274.

## 2. luxon — https://github.com/moment/luxon/issues/new
* **Title:** fromObject returns the wrong instant for an unambiguous wall time at some transitions
* **Body:** [findings/luxon.md](findings/luxon.md). Repro: [findings/repro/luxon-unambiguous.js](findings/repro/luxon-unambiguous.js). America/Scoresbysund 2022-10-29 23:59:59 gives 1667091599; expected 1667087999 (CPython zoneinfo and tzcode agree, and the time is unambiguous). Africa/Addis_Ababa 1937-01-01 00:15 is 900 s off. Cause: `fixOffset` takes its "hole" branch when the zone's current offset matches neither side of the transition.

## 3. date-fns-tz — https://github.com/marnusw/date-fns-tz/issues/new
* **Title:** getTimezoneOffset / fromZonedTime ignore the era for dates before year 1
* **Body:** [findings/date-fns-tz.md](findings/date-fns-tz.md). `getTimezoneOffset('UTC', new Date('0000-12-31T23:59:59Z'))` returns 94694400000; expected 0.

## 4. time-tz — https://github.com/Yuri6037/time-tz/issues/new
* **Title:** no transitions from 2100 on; UNTIL times with s/u suffix applied as wall time
* **Body:** [findings/time-tz.md](findings/time-tz.md). Repro: [findings/repro/rust](findings/repro/rust). Examples: New York 2100-07-01 gives offset −18000 (expected −14400); Almaty 2004-10-31 01:59:59 comes back Ambiguous; Bissau 1912-01-01T01:00Z gives −3740 (expected −3600).

## 5. .NET runtime — https://github.com/dotnet/runtime/issues/new (only if it still reproduces on .NET 11)
* **Title:** TimeZoneInfo reports existing wall times as invalid when only isdst or the standard offset changes
* **Body:** [findings/dotnet.md](findings/dotnet.md). On .NET 10.0.9 (Linux, TZif), America/Indiana/Knox 2006-04-02 02:30 and America/Anguilla 1945-08-14 20:00 give `IsInvalidTime=True` and `ConvertTimeToUtc` throws. There are 602 cases in 135 zones. PR #119662 (11.0) may fix it; re-test first.

## Log
| Date | Item | Status |
|---|---|---|
| 2026-12-07 | all | drafted; filing blocked by agent permissions |
| 2026-12-07 | luxon (#2) | filed: https://github.com/moment/luxon/issues/1863 |
| 2026-12-07 | date-fns-tz (#3) | filed: https://github.com/marnusw/date-fns-tz/issues/321 |
| 2026-12-07 | time-tz (#4) | filed: https://github.com/Yuri6037/time-tz/issues/26 |
| 2026-12-07 | ICU (#1) | not filed: Jira needs a human account (still human-only) |
| 2026-12-07 | .NET (#5) | not filed: PR #119662 (merged, .NET 11) may fix it; .NET 11 not available here to retest |
| 2026-12-07 | time-tz#26 | maintainer fixed item (b), UNTIL s/u suffix, on develop 3e522709c6. Verified: Almaty and Bissau correct; item (a), post-2100, still fails. Replied once with confirmation. Matrix marked FIXED. |
| 2026-12-08 | time-tz#26 | post-2100 partially fixed in 4.0.0-rc.1.0.0 (posix-tz): northern hemisphere OK; southern-hemisphere DST still missing (Sydney/Auckland January). Verified, replied once. |
| 2026-12-09 | time-tz#26 | southern-hemisphere post-2100 DST FIXED on develop dbe77af (posix-tz). Verified: 78/78 far-future offsets (13 zones, 2100–2150) match the tzcode oracle; Almaty/Bissau regressions pass. Matrix marked FIXED. Replied once. |
| 2026-12-09 | time-tz#26 CLOSED as completed after the maintainer's new release; all three reported bugs fixed | closed |
