# pytz

- Version: pytz 2026.6 (OLSEN_VERSION 2026f, bundled), CPython 3.14.6. Harness: `py-pytz`, oracle tzcode-2026f.
- Differential (moderate profile, 598 zones):

| category | count |
|---|---|
| OFFSET | 478,747 |
| L2U_DEFAULT | 331,161 |
| L2U_CANDIDATE | 665,653 |
| ABBR | 1,840 |
| DST_FLAG | 84 |
| ERROR | 1,079 |
| MISSING_ZONE | 1 (Factory) |

  Every difference falls into one of the items below. No new bug was found.
- Repro: `findings/repro/pytz-limits.py`.

## KNOWN: no DST after 2037 (the TZif footer rule is ignored)
- America/New_York at t=4118097600 (2100-07-01) gives -18000 EST; expected -14400 EDT.
- About 36k 'future'/'trans' OFFSET entries after 2037, plus l2u gaps and overlaps after 2037 treated as ordinary times.
- Upstream: https://github.com/stub42/pytz/issues/31 ("Wrong DST for dates after year 2038", open). **KNOWN.**

## Documented / design limitations (not filed)
- **Before 1901:** only the 32-bit transition table is used, so everything before 1901-12-13T20:45:52Z gets the first table entry. LMT offsets are rounded to whole minutes (New York -17760 instead of -17762). This gives about 68k OFFSET records in the 1800s and most of the 225k l2u `unique` differences, which are 'ordinary' times before 1901.
- **`localize()` semantics:** `is_dst=False` default picks the standard-time instant in an overlap (98k `overlap` default differences). `is_dst=None` raises in gaps, so the harness's earlier/later are refused there (59.6k).
- **`dst()` is inferred** by pytz's table builder rather than read from the data, which gives the 84 DST_FLAG entries (for example America/Argentina/Buenos_Aires 1999-10-03: -03 isdst=1 in tzdb, pytz `dst()==0`).
- **Range:** year 1 / year 9999 limits of `datetime` (1,079 ERROR).
