# jvm-dotnet harnesses

Build: `./build.sh` (downloads sha256-pinned Temurin 25.0.5.1+2 into vendor/, compiles
java/src/TzHarness.java with --release 8, restores NodaTime 3.3.7 in locked mode and
publishes dotnet/ into bin/dotnet). Smoke test: `./smoke.sh`.

| impl | library | tz data | honours TZ_CONFORMANCE_ZONEINFO |
|---|---|---|---|
| java-time-temurin25 | java.time, Temurin 25.0.5.1+2 (pinned) | bundled lib/tzdb.dat (2026f) | no |
| java-time-system8 | java.time, system OpenJDK 8 JRE (unpinned, override SYSTEM_JAVA8) | bundled tzdb.dat (2026b) | no |
| java-time-system26 | java.time, system OpenJDK 26 (unpinned, override SYSTEM_JAVA26) | bundled tzdb.dat (2026b) | no |
| dotnet-tzi | System.TimeZoneInfo, .NET 10 | TZif files from TZDIR | yes (sets TZDIR) |
| nodatime-tzdb | NodaTime 3.3.7 DateTimeZoneProviders.Tzdb | embedded NZD (2026f) | no |
| nodatime-bcl | NodaTime 3.3.7 DateTimeZoneProviders.Bcl | TimeZoneInfo, i.e. TZif via TZDIR | yes |

Field semantics:
- java: abbr always null (java.time has no tz abbreviation; "z" formatting is CLDR names);
  isdst = ZoneRules.isDaylightSavings; l2u default = ZonedDateTime.of(ldt, zone),
  earlier/later = withEarlier/LaterOffsetAtOverlap.
- dotnet-tzi: abbr null (no per-instant abbreviation API); isdst = IsDaylightSavingTime;
  l2u default = TimeZoneInfo.ConvertTimeToUtc (throws in gaps, standard offset in overlaps);
  earlier/later from GetAmbiguousTimeOffsets ("err:IsInvalidTime" in gaps).
  zones = every TZif file under TZDIR (excluding posix/, right/, localtime, posixrules)
  that FindSystemTimeZoneById loads; tzdata = "# version" line of TZDIR/tzdata.zi or null.
- nodatime-*: abbr = ZoneInterval.Name, isdst = Savings != 0; l2u default = AtLeniently,
  earlier/later = MapLocal(...).First()/Last() (SkippedTimeException in gaps).
