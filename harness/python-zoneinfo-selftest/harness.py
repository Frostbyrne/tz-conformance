#!/usr/bin/env python3
"""Smoke-test harness: CPython stdlib zoneinfo. Honours TZ_CONFORMANCE_ZONEINFO
via zoneinfo.reset_tzpath([dir]) and refuses the 'tzdata' pip fallback so the
compiled zoneinfo is the only data source."""
import datetime as dt
import json
import os
import platform
import sys
import zoneinfo

ZI = os.environ.get("TZ_CONFORMANCE_ZONEINFO")
if ZI:
    zoneinfo.reset_tzpath([ZI])
    sys.modules["tzdata"] = None  # block bundled-data fallback
EPOCH = dt.datetime(1970, 1, 1, tzinfo=dt.timezone.utc)
CACHE = {}


def zone(name):
    if name not in CACHE:
        try:
            CACHE[name] = zoneinfo.ZoneInfo(name)
        except Exception as e:  # noqa
            CACHE[name] = e
    return CACHE[name]


def u2l(z, t):
    try:
        d = EPOCH + dt.timedelta(seconds=t)
        loc = d.astimezone(z)
        off = loc.utcoffset()
        dst = loc.dst()
        return [int(off.total_seconds()), loc.tzname(), None if dst is None else dst != dt.timedelta(0)]
    except Exception as e:  # noqa
        return f"err:{type(e).__name__}: {e}"



def l2u(z, f):
    try:
        y, mo, d, h, mi, s = f
        a = dt.datetime(y, mo, d, h, mi, s, tzinfo=z, fold=0)
        b = a.replace(fold=1)
        t0 = int((a - EPOCH).total_seconds())
        t1 = int((b - EPOCH).total_seconds())
        return {"default": t0, "earlier": min(t0, t1), "later": max(t0, t1)}
    except Exception as e:  # noqa
        return {"default": f"err:{type(e).__name__}: {e}"}


def main():
    for line in sys.stdin:
        line = line.strip()
        if not line:
            continue
        try:
            req = json.loads(line)
            op = req.get("op")
            if op == "version":
                v = None
                if ZI and os.path.exists(os.path.join(ZI, "version")):
                    v = open(os.path.join(ZI, "version")).read().strip()
                out = {"tzdata": v, "impl": f"cpython-zoneinfo {platform.python_version()}"}
            elif op == "zones":
                out = {"zones": sorted(zoneinfo.available_timezones())}
            elif op in ("u2l", "l2u"):
                z = zone(req["zone"])
                items = req["t"] if op == "u2l" else req["local"]
                if isinstance(z, Exception):
                    e = f"err:{type(z).__name__}: {z}"
                    out = {"r": [e if op == "u2l" else {"default": e} for _ in items]}
                else:
                    fn = u2l if op == "u2l" else l2u
                    out = {"r": [fn(z, x) for x in items]}
            else:
                out = {"error": f"unknown op {op}"}
        except Exception as e:  # noqa
            out = {"error": f"{type(e).__name__}: {e}"}
        sys.stdout.write(json.dumps(out) + "\n")
        sys.stdout.flush()


main()
