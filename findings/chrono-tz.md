# chrono-tz

- Version: chrono-tz 0.10.4 + chrono 0.4.45, bundled data `IANA_TZDB_VERSION` 2025b. Harness `rust-chrono-tz`, oracle tzcode-2025b (data-version guard).
- Differential (moderate profile, 598 zones):

| category | count | what it is |
|---|---|---|
| OFFSET | 40,138 | every one in 2100 or later |
| L2U_DEFAULT | 214,651 | |
| L2U_CANDIDATE | 234,898 | |
| MISSING_ZONE | 1 | Factory |

  Before 2100: 0 OFFSET/ABBR/DST_FLAG differences. All l2u differences before 2100 are the documented `LocalResult::None` / `Ambiguous` refusals in gaps and overlaps; the harness maps `default` to `single()`.
- Repro: `findings/repro/rust` (`cargo run --release`). It uses only public API.

## KNOWN: no DST (or any rule-based transition) from 2100 on

```rust
chrono_tz::America::New_York.timestamp_opt(4118083200, 0).unwrap().offset().fix().local_minus_utc()
// 2100-07-01T00:00Z: got -18000 (EST), expected -14400 (EDT)
```

- **Cross-checks:** tzcode oracle (2025b and 2026f): -14400 EDT. jiff 1.1.0 and tz-rs 0.7.3 give -14400.
- **Root cause:** transitions are precomputed at build time by parse-zoneinfo, which iterates a fixed range of years ("currently 1800..2100", `parse-zoneinfo-0.3.1/src/transitions.rs` line 16). There is no extrapolation of the final rule or TZ string.
- **Upstream:** https://github.com/chronotope/chrono-tz/issues/135 (open, labelled documentation). Duplicate https://github.com/chronotope/chrono-tz/issues/155 is closed. **KNOWN.**
- **Extent:** all 40,138 OFFSET entries, plus the `unique` (7,933) and post-2100 `overlap` / gap-swap l2u entries.

## Documented semantics

- Numeric abbreviations ("+11", "-03") are returned as `None`, so they are not compared.
- isdst is `dst_offset() != 0`.
