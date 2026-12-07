#!/usr/bin/env python3
"""Test-case generator for tz-conformance.

Usage (stand-alone):
    gen.py VERSION [--zones Z1,Z2 | --sample N] [--profile full|quick] [-o FILE.jsonl]
Writes one JSON object per zone:
    {"zone": Z, "u2l": [t,...], "u2l_tags": [tag,...],
     "l2u": [[y,mo,d,h,mi,s],...], "l2u_tags": [tag,...]}

Cases per zone (profile 'full'):
  u2l
    trans      every transition T reported by `zdump -v -c 1,2501` (t-1, t, t+1)
    month      two instants per month 1800..2100 (day 1 00:00:00 UTC and day 15
               at a zone-seeded pseudo-random second)
    future     2037..2500: 4 per year (POSIX TZ footer region)
    past       year 1..1799: every 25 years + seeded random (LMT region)
    extreme    -2^31-1, -2^31, -2^31+1, 2^31-1, 2^31, 2^32, 0, -1,
               0001-01-01T00:00:00Z, 9999-12-31T23:59:59Z
  l2u   (wall times derived from transitions, offsets before ob / after oa)
    gap-before/gap-start/gap-mid/gap-end/gap-after   when oa > ob
    ovl-before/ovl-start/ovl-mid/ovl-end/ovl-after   when oa < ob
    chg-before/chg-at                                when oa == ob (abbr/isdst only)
    ordinary   one wall time per month 1800..2100 (day 10..20, seeded time)
    extreme    0001-01-01 00:00:00, 9999-12-31 23:59:59, 1901-12-13 20:45:52,
               2038-01-19 03:14:07, 2038-01-19 03:14:08
Profile 'quick' keeps all transition-derived cases in 1900..2100 and a
1-in-6 subsample of the periodic ones (for slow harnesses).
Profile 'moderate' (the default for the full differential) keeps every
transition before 2101 plus the transitions of the years 2101..2110 and of
every year divisible by 50 up to 2500 (footer extrapolation spot checks); the
periodic samples are thinned: u2l 'month' one instant every 2 months
1800..2100, l2u 'ordinary' one wall time every 4 months, 'future' one instant
every 2 years 2037..2500, 'past' every 100 years.  Extremes are kept.
Profile 'light' = 'moderate' restricted to transitions 1850..2110 (+ the
every-50-years spot checks) and half of the moderate periodic samples; it is
meant for harnesses that are 10x slower than the rest.
"""
import argparse
import hashlib
import json
import os
import random
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MONTHS = {m: i + 1 for i, m in enumerate(
    "Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec".split())}

SMOKE_ZONES = [
    "Europe/Dublin", "Europe/London", "America/New_York", "Australia/Lord_Howe",
    "Africa/Casablanca", "Pacific/Apia", "Pacific/Kiritimati", "America/Sao_Paulo",
    "Asia/Kolkata", "Asia/Kathmandu", "America/St_Johns", "Antarctica/Troll",
    "Europe/Moscow", "Asia/Tehran", "America/Santiago", "Pacific/Chatham",
    "America/Nuuk", "Asia/Gaza", "Africa/Cairo", "Etc/GMT+12",
]


def days_from_civil(y, m, d):
    y -= m <= 2
    era = (y if y >= 0 else y - 399) // 400
    yoe = y - era * 400
    doy = (153 * (m + (-3 if m > 2 else 9)) + 2) // 5 + d - 1
    doe = yoe * 365 + yoe // 4 - yoe // 100 + doy
    return era * 146097 + doe - 719468


def civil_from_days(z):
    z += 719468
    era = (z if z >= 0 else z - 146096) // 146097
    doe = z - era * 146097
    yoe = (doe - doe // 1460 + doe // 36524 - doe // 146096) // 365
    y = yoe + era * 400
    doy = doe - (365 * yoe + yoe // 4 - yoe // 100)
    mp = (5 * doy + 2) // 153
    d = doy - (153 * mp + 2) // 5 + 1
    m = mp + 3 if mp < 10 else mp - 9
    return y + (m <= 2), m, d


def epoch(y, mo, d, h=0, mi=0, s=0):
    return days_from_civil(y, mo, d) * 86400 + h * 3600 + mi * 60 + s


def wall(w):
    days, rem = divmod(w, 86400)
    y, m, d = civil_from_days(days)
    return [y, m, d, rem // 3600, rem % 3600 // 60, rem % 60]


def year_of(t):
    return civil_from_days(t // 86400)[0]


LINE = re.compile(
    r"^\S+\s+\w{3} (\w{3})\s+(\d+) (\d\d):(\d\d):(\d\d) (-?\d+) UTC? = .* isdst=(\d) gmtoff=(-?\d+)$")


def transitions(version, zone):
    """[(T, off_before, off_after), ...] from zdump -v of that version.
    Cached (profile-independent) in cases/VERSION/_transitions/<zone>.json,
    because zdump -v -c 1,2501 is the expensive part of case generation."""
    d = os.path.join(ROOT, "cases", version, "_transitions")
    f = os.path.join(d, zone.replace("/", "__") + ".json")
    if os.path.exists(f):
        with open(f) as fh:
            return [tuple(x) for x in json.load(fh)]
    out = _transitions(version, zone)
    os.makedirs(d, exist_ok=True)
    with open(f + ".tmp%d" % os.getpid(), "w") as fh:
        json.dump(out, fh, separators=(",", ":"))
    os.replace(f + ".tmp%d" % os.getpid(), f)
    return out


def _transitions(version, zone):
    zdump = os.path.join(ROOT, "tzdb", version, "bin", "zdump")
    zi = os.path.join(ROOT, "tzdb", version, "zoneinfo")
    out = subprocess.run([zdump, "-v", "-c", "1,2501", os.path.join(zi, zone)],
                         capture_output=True, text=True, check=True).stdout
    pts = []
    for ln in out.splitlines():
        m = LINE.match(ln)
        if not m:
            continue
        mon, d, h, mi, s, y, isdst, off = m.groups()
        abbr = ln.rsplit(" isdst=", 1)[0].rsplit(" ", 1)[1]
        t = epoch(int(y), MONTHS[mon], int(d), int(h), int(mi), int(s))
        pts.append((t, int(off), int(isdst), abbr))
    out = []
    for (t0, o0, d0, a0), (t1, o1, d1, a1) in zip(pts, pts[1:]):
        if t1 == t0 + 1 and (o0, d0, a0) != (o1, d1, a1):
            out.append((t1, o0, o1))
    return out


def zone_list(version):
    out = []
    for f in ("zones.txt", "links.txt"):
        with open(os.path.join(ROOT, "tzdb", version, f)) as fh:
            out += [ln.strip() for ln in fh if ln.strip()]
    return sorted(set(out))


def gen_zone(version, zone, profile="full"):
    rng = random.Random(int(hashlib.sha256(zone.encode()).hexdigest()[:16], 16))
    quick = profile == "quick"
    u, ut, l, lt = [], [], [], []
    seen_u, seen_l = set(), set()

    def U(t, tag):
        if t not in seen_u:
            seen_u.add(t); u.append(t); ut.append(tag)

    def L(w, tag):
        if w not in seen_l:
            seen_l.add(w); l.append(wall(w)); lt.append(tag)

    moderate = profile in ("moderate", "light")
    light = profile == "light"

    def keep_transition(y):
        if quick:
            return 1900 <= y <= 2100
        if moderate:
            if light and y < 1850:
                return False
            return y <= 2110 or y % 50 == 0
        return True

    trs = transitions(version, zone)
    for T, ob, oa in trs:
        if not keep_transition(year_of(T)):
            continue
        for dt in (-1, 0, 1):
            U(T + dt, "trans")
        if oa > ob:      # gap: walls [T+ob, T+oa) do not exist
            pre = "gap"
            pts = [T + ob - 1, T + ob, T + (ob + oa) // 2, T + oa - 1, T + oa]
        elif oa < ob:    # overlap: walls [T+oa, T+ob) occur twice
            pre = "ovl"
            pts = [T + oa - 1, T + oa, T + (oa + ob) // 2, T + ob - 1, T + ob]
        else:
            pre = "chg"
            pts = [T + ob - 1, T + ob]
        names = ["before", "start", "mid", "end", "after"] if len(pts) == 5 else ["before", "at"]
        for w, n in zip(pts, names):
            L(w, pre + "-" + n)

    if moderate:
        # deterministic thinning (rng draws are kept identical to 'full' so the
        # moderate set is a subset of the full one)
        frac = 0.5 if light else 1.0
        sub = lambda: rng.random() < frac  # noqa: E731
        keep_m1 = lambda y, mo: mo % 2 == 1 and sub()                    # noqa: E731
        keep_m15 = lambda y, mo: False                                    # noqa: E731
        keep_ord = lambda y, mo: mo % 4 == 2 and sub()                   # noqa: E731
        keep_fut = lambda y, mo: y % 2 == 1 and mo == (1 + 3 * (y // 2 % 4)) and sub()  # noqa: E731
        keep_past = lambda y: y % 100 == 1                                # noqa: E731
    else:
        keep = (lambda: rng.random() < 1 / 6) if quick else (lambda: True)
        keep_m1 = keep_m15 = keep_ord = keep_fut = lambda y, mo: keep()  # noqa: E731
        keep_past = lambda y: keep()                                      # noqa: E731
    for y in range(1800, 2101):
        for mo in range(1, 13):
            r = rng.randrange(86400)
            if moderate:
                # one instant every 2 months, alternating day 1 00:00 / day 15 random
                if keep_m1(y, mo):
                    U(epoch(y, mo, 1) if (y + mo // 2) % 2 else epoch(y, mo, 15) + r, "month")
            else:
                if keep_m1(y, mo):
                    U(epoch(y, mo, 1), "month")
                if keep_m15(y, mo):
                    U(epoch(y, mo, 15) + r, "month")
            d, sec = rng.randrange(10, 21), rng.randrange(86400)
            if keep_ord(y, mo):
                L(epoch(y, mo, d) + sec, "ordinary")
    for y in range(2037, 2501):
        for mo in (1, 4, 7, 10):
            d, sec = rng.randrange(1, 29), rng.randrange(86400)
            if keep_fut(y, mo):
                U(epoch(y, mo, d) + sec, "future")
    for y in range(1, 1800, 25):
        if keep_past(y):
            U(epoch(y, 1, 1), "past")
            U(epoch(y, rng.randrange(1, 13), rng.randrange(1, 29)) + rng.randrange(86400), "past")
    for t in (-2**31 - 1, -2**31, -2**31 + 1, 2**31 - 1, 2**31, 2**32, 0, -1,
              epoch(1, 1, 1), epoch(9999, 12, 31, 23, 59, 59)):
        U(t, "extreme")
    for w in (epoch(1, 1, 1), epoch(9999, 12, 31, 23, 59, 59), epoch(1901, 12, 13, 20, 45, 52),
              epoch(2038, 1, 19, 3, 14, 7), epoch(2038, 1, 19, 3, 14, 8)):
        L(w, "extreme")
    return {"zone": zone, "u2l": u, "u2l_tags": ut, "l2u": l, "l2u_tags": lt}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("version")
    ap.add_argument("--zones", help="comma-separated zone list")
    ap.add_argument("--sample", type=int, help="first N zones of the built-in smoke list")
    ap.add_argument("--profile", default="full", choices=["full", "quick", "moderate", "light"])
    ap.add_argument("-o", "--out", default="-")
    a = ap.parse_args()
    zones = a.zones.split(",") if a.zones else (SMOKE_ZONES[:a.sample] if a.sample else zone_list(a.version))
    fh = sys.stdout if a.out == "-" else open(a.out, "w")
    nu = nl = 0
    for z in zones:
        c = gen_zone(a.version, z, a.profile)
        nu += len(c["u2l"]); nl += len(c["l2u"])
        fh.write(json.dumps(c, separators=(",", ":")) + "\n")
    print(f"{len(zones)} zones, {nu} u2l, {nl} l2u cases", file=sys.stderr)


if __name__ == "__main__":
    main()
