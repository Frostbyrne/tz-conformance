# HowardHinnant/date (and libstdc++ std::chrono)

- Version: date v3.0.6 (e4b21c9cdf51), built two ways: `USE_OS_TZDB=1` (reads TZif; impl `cpp-date-os`) and `USE_OS_TZDB=0` (parses the tzdata text; impl `cpp-date-text`). Also libstdc++ (GCC 16.2.1) `std::chrono::tzdb` (impl `cpp-stdchrono`).
- Differential (moderate profile, 598 zones, oracle tzcode-2026f, **fat** TZif):
  - u2l: 0 differences.
  - l2u: every `to_sys` difference is the documented exception (`nonexistent_local_time` / `ambiguous_local_time`).
  - In gaps, `choose::earliest` / `choose::latest` return the transition instant, as [time.zone.timezone] specifies (`gap: ... inside gap (transition instant)`).
  - `Factory` is deliberately not listed by date-os.

## KNOWN: wrong offsets when reading "slim" TZif files (OS-TZDB mode)

This was not in the main run, which uses fat files. Reproduced with a slim copy of 2026f (`zic -b slim -d /tmp/tzc/slim tzdb/2026f/src/main.zi`), using the harness build of `date::locate_zone(z)->get_info(sys_seconds{t})`:

```
TZ_CONFORMANCE_ZONEINFO=/tmp/tzc/slim harness/cpp/bin/date-os
{"op":"u2l","zone":"Pacific/Norfolk","t":[1445505172,1554330131]} -> [[43200,"+12",true],[43200,"+12",true]]  expected [39600,"+11",false] x2
{"op":"u2l","zone":"Europe/Vilnius","t":[954527450]}               -> [[10800,"EEST",true]]                     expected [7200,"EET",false]
{"op":"u2l","zone":"America/Nuuk","t":[1690000000]}                 -> [[-3600,"-01",true]]                      expected [-7200,"-02",false]
```

- **Cross-checks:** the tzcode oracle, and glibc 2.44 reading the *same* slim files, give the expected values. date-os reading the fat files is also correct.
- **Root cause (guess):** with slim files, date applies the TZ-string footer to instants that come before the file's last explicit transition.
- **Upstream:** https://github.com/HowardHinnant/date/issues/614 ("Parsing zone files generated with zic -b slim makes data be bogus", open since 2020). **KNOWN.**
- **Relevance:** many distributions ship slim TZif, which is zic's default since 2020b. Arch's `/usr/share/zoneinfo` here is fat.
