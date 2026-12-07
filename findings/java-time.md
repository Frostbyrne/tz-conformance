# java.time (OpenJDK)

- Versions:

| JDK | tzdb |
|---|---|
| Temurin 25.0.5.1+2 (pinned) | 2026f |
| OpenJDK 26.0.2 (system) | 2026b |
| OpenJDK 1.8.0_502 (system) | 2026b |

- Harnesses: `java-time-temurin25`, `java-time-system26`, `java-time-system8`.
- Oracle: the matching release, compiled as **rearguard** (`2026f+rearguard`, `2026b+rearguard`). This is the same format the JDK's tzdb compiler consumes, so negative-DST isdst differences are not counted as bugs.
- Result (Temurin 25, moderate profile, 598 zones):

| category | count | what it is |
|---|---|---|
| OFFSET | 0 | |
| ABBR | n/a | java.time has no abbreviations |
| L2U_DEFAULT | 0 | |
| MISSING_ZONE | 5 | EST, HST, MST, ROC, Factory (documented ZoneId set) |
| L2U_CANDIDATE | 106,423 | harness maps a gap's earlier/later to the single shifted instant (semantic) |
| DST_FLAG | 808 | see below |

## KNOWN (Won't Fix): `ZoneRules.isDaylightSavings()` true for standard time in Africa/Windhoek and Europe/Dublin

Repro: `findings/repro/JavaIsDst.java` (`java JavaIsDst.java`).

```
Africa/Windhoek 2025-01-15T12:00:00Z offset=+02:00 std=+01:00 isDST=true    (JDK 25 and 26; JDK 8: std=+02:00 isDST=false)
Africa/Windhoek 1992-06-01T00:00:00Z offset=+02:00 std=+01:00 isDST=true
Europe/Dublin   1970-06-01T00:00:00Z offset=+01:00 std=Z      isDST=true    (JDK 8: std=+01:00 isDST=false)
```

- **Expected:** Namibia has had no DST since 2017-10-24; CAT +02:00 is standard time in main, rearguard and vanguard alike. Ireland 1968-10-27 to 1971-10-31 was on standard time IST +01:00.
- **Cross-checks:**
  - The oracle (2026f and 2026f+rearguard) gives `isdst=false`.
  - ICU4C 78.3 has 0 DST_FLAG differences against the rearguard oracle.
  - CPython zoneinfo, and OpenJDK 8u502 with the same 2026b data, also give false.
- **Root cause:** since JDK-8212970 (JDK 13), the build-time tzdb compiler rewrites negative savings as positive savings on a lowered standard offset. For whole zone eras, that moves standard-time periods into "DST".
- **Upstream:** https://bugs.openjdk.org/browse/JDK-8398935 (Windhoek, closed **Won't Fix** 2026-12-03) and https://bugs.openjdk.org/browse/JDK-8300097 (Dublin 1968-71, closed Not an Issue). **KNOWN / by design.**
- **Extent in the run:** 808 DST_FLAG entries in Africa/Windhoek (1990-03-21..1994-03-20 and 2017-10-24..2100+), Europe/Dublin and Eire (1968-71). JDK 8 does not have this problem but differs elsewhere; see `results/java-time-system8.summary.json`.
