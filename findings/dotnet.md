# .NET System.TimeZoneInfo (Linux, TZif)

- Versions: .NET runtime 10.0.9 (SDK 10.0.301), on Linux reading TZif from `TZDIR` (`tzdb/2026f/zoneinfo`, fat files). Every row was also confirmed with the system `/usr/share/zoneinfo` (2026c).
- Harnesses: `dotnet-tzi`, and `nodatime-bcl` (NodaTime's `BclDateTimeZone` sits on TimeZoneInfo and inherits A–D).
- Repro: `findings/repro/dotnet/Program.cs` with `repro.csproj` (`TZDIR=<dir>/ dotnet run`). It uses only `TimeZoneInfo` public API.
- Differential (moderate profile, 598 zones, oracle tzcode-2026f):

| category | count |
|---|---|
| OFFSET | 349,315 |
| L2U_DEFAULT | 367,245 |
| L2U_CANDIDATE | 549,297 |
| ERROR | 602 |

  Most of these come from items B, D and E below.

## A. NEW (candidate): existing wall times reported as invalid when only isdst/standard offset changes

```
America/Indiana/Knox 2006-04-02 02:30 IsInvalidTime=True ConvertTimeToUtc=ArgumentException
America/Anguilla     1945-08-14 20:00 IsInvalidTime=True ConvertTimeToUtc=ArgumentException
```

- **Expected:** both wall times exist exactly once. The oracle says `kind: unique`: Knox → 1143963000 (EST -5 → CDT -5, the UTC offset is unchanged), and Anguilla → -769395600 (AWT → AST, offset -4 unchanged).
- **Cross-checks:** python zoneinfo, jiff and NodaTime (Tzdb provider) all accept these times and agree with the oracle; each has 0 non-range discrepancies in the run.
- **Extent:** 602 ERROR entries ("impl refused unambiguous wall time") in 135 zones, tags `chg-at`, `gap-after` and `ovl-after`. Examples: Scoresbysund, Goose_Bay, Ust-Nera, Almaty, Juneau, Sitka, Metlakatla. Many of these are zones whose standard offset changed later (Almaty 2024, Scoresbysund 2023/24). There .NET also gets gap/overlap *widths* wrong: Almaty 2000-03-26 03:00 is refused, and 2000-10-29 01:59:59 is off by +2 h.
- **Root cause (guess):** the Unix TZif → AdjustmentRule conversion models each period as BaseUtcOffset + DaylightDelta. When the standard offset and isdst change at the same instant, the rule boundary is treated as a DST start with a non-zero delta.
- **Upstream:** nothing found for "IsInvalidTime returns true", "invalid time valid", "Indiana Knox" and similar. Part of this family may be covered by https://github.com/dotnet/runtime/pull/119662 ("TimeZones improvement", merged to main for 11.0.0; not in 10.0.9; .NET 11 was not available here to verify). **NEW** in the sense of no matching report; re-test on .NET 11 before filing.

## B. KNOWN: historical gaps not detected in zones whose standard offset changed later

```
America/Vancouver 2025-03-09 02:30 IsInvalidTime=False ConvertTimeToUtc=2025-03-09T09:30:00Z   (Los_Angeles: True / ArgumentException)
```

- In 2026f, BC, Alberta and Manitoba move to permanent MST/CST from 2026-11-01. Afterwards every past spring-forward gap in America/Vancouver, Edmonton, Winnipeg, Fort_Nelson and their links is silently accepted. That accounts for most of the 13,793 `gap: impl default == earlier` entries.
- Same root cause as https://github.com/dotnet/runtime/issues/114476 (America/Asuncion, closed). It was fixed by PR #119662 in milestone 11.0.0 and is not backported to 10.0.9; `America/Asuncion 2024-10-06 00:00` is still accepted in 10.0.9. **KNOWN.**

## C. KNOWN: TZ-string rules with hours outside 0..24 land on the wrong day

```
Africa/Cairo 2038-10-28T09:00:00Z offset=02:00:00   (expected +03:00: footer EET-2EEST,M4.5.5/0,M10.5.4/24)
```

- With fat files this only affects 2038 and later. The run wrote 1,386 OFFSET records after 2037 (records are capped at 200 per zone and category), in Nuuk, Santiago, Scoresbysund, Cairo, Jerusalem and their links.
- With slim TZif (`zic -b slim`), current years are already affected. For example, Cairo in 2025 ends DST a day early (`TZDIR=/tmp slim build`, t=1761771601 → +02:00, expected +03:00), and Santiago 2025-09 starts DST a day early.
- Upstream: https://github.com/dotnet/runtime/issues/14966 (open since 2015) and API proposal https://github.com/dotnet/runtime/issues/138727 (opened 2026-12-07). **KNOWN.**

## D. By design: offsets that are not whole minutes are bent to whole minutes

- Kolkata 1874 gives +05:22:00; the true value is MMT +05:21:10. London LMT gives -00:01 (true -00:01:15), and New York LMT gives -04:57 (true -04:56:02).
- The value is BaseUtcOffset plus a DaylightDelta truncated toward zero, which is why Kolkata moves *up* by 50 s. DateTimeOffset/TimeZoneInfo only support whole minutes.
- This accounts for about 340k OFFSET entries and about 166k l2u `unique: ... not an oracle candidate` entries, almost all before 1900.
- Related: https://github.com/dotnet/runtime/issues/11718 (closed). Semantic, not filed.

## E. Documented semantics

- `ConvertTimeToUtc` throws for gaps (91,464 refused; documented).
- For ambiguous times it assumes standard time (93,979 `overlap` default differences; documented).
- The harness takes `earlier`/`later` from `GetAmbiguousTimeOffsets`, which explains the `wrong pick` reasons wherever the DST/standard order does not match instant order.
