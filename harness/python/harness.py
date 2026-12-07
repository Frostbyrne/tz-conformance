"""tz-conformance harness for Python time zone libraries.

Usage: harness.py <impl>
  impl in: zoneinfo-system, zoneinfo-tzdata, dateutil, pytz, pendulum

Protocol: one JSON request per stdin line, one JSON response per stdout line.

Data-source policy:
  * zoneinfo-system, dateutil, pendulum read TZif files from a directory:
    $TZ_CONFORMANCE_ZONEINFO if set, else the system default
    (zoneinfo.TZPATH, normally /usr/share/zoneinfo). The tzdata PyPI package is
    blocked in these modes so the result reflects only that directory.
  * zoneinfo-tzdata uses only the tzdata PyPI package (TZPATH emptied).
  * pytz always uses its bundled data.
"""

import os
import sys

IMPL = sys.argv[1] if len(sys.argv) > 1 else ""
ZDIR = os.environ.get("TZ_CONFORMANCE_ZONEINFO") or None

if IMPL in ("zoneinfo-system", "dateutil", "pendulum"):
    # Block the tzdata PyPI fallback: import tzdata -> ImportError.
    sys.modules["tzdata"] = None

import json  # noqa: E402
import datetime as _dt  # noqa: E402
import zoneinfo  # noqa: E402

if IMPL in ("zoneinfo-system", "dateutil", "pendulum"):
    if ZDIR:
        zoneinfo.reset_tzpath(to=[os.path.abspath(ZDIR)])
elif IMPL == "zoneinfo-tzdata":
    zoneinfo.reset_tzpath(to=[])

ZERO = _dt.timedelta(0)


def errstr(e):
    msg = "%s: %s" % (type(e).__name__, e)
    return "err:" + msg.replace("\n", " ")[:300]


def dir_tzdata_version(d):
    """Version from tzdata.zi (or +VERSION / version) in a zoneinfo dir."""
    for name in ("tzdata.zi", "+VERSION", "version"):
        p = os.path.join(d, name)
        try:
            with open(p, "r", encoding="utf-8", errors="replace") as f:
                line = f.readline().strip()
        except OSError:
            continue
        if name == "tzdata.zi":
            if line.startswith("# version "):
                return line[len("# version "):].strip()
        elif line:
            return line
    return None


def system_dir():
    if ZDIR:
        return os.path.abspath(ZDIR)
    for d in zoneinfo.TZPATH:
        if os.path.isdir(d):
            return d
    return None


def tzinfo_triplet(dt):
    off = dt.utcoffset()
    off_s = None if off is None else int(off.total_seconds())
    try:
        abbr = dt.tzname()
    except Exception:
        abbr = None
    try:
        d = dt.dst()
        isdst = None if d is None else (d != ZERO)
    except Exception:
        isdst = None
    return [off_s, abbr, isdst]


def ts(dt):
    t = dt.timestamp()
    return int(t) if t == int(t) else t


# ---------------------------------------------------------------- zoneinfo
class ZoneinfoImpl:
    def __init__(self, mode):
        self.mode = mode

    def version(self):
        if self.mode == "tzdata":
            import tzdata
            return {"tzdata": tzdata.IANA_VERSION,
                    "impl": "python-zoneinfo (CPython %s) + tzdata PyPI %s"
                    % (sys.version.split()[0], tzdata.__version__)}
        d = system_dir()
        return {"tzdata": dir_tzdata_version(d) if d else None,
                "impl": "python-zoneinfo (CPython %s), TZPATH=%s"
                % (sys.version.split()[0], list(zoneinfo.TZPATH))}

    def zones(self):
        return sorted(zoneinfo.available_timezones())

    def tz(self, name):
        return zoneinfo.ZoneInfo(name)

    def u2l(self, tz, t):
        return tzinfo_triplet(_dt.datetime.fromtimestamp(t, tz))

    def l2u(self, tz, f):
        res = {}
        for key, fold in (("default", None), ("earlier", 0), ("later", 1)):
            try:
                if fold is None:
                    dt = _dt.datetime(*f, tzinfo=tz)
                else:
                    dt = _dt.datetime(*f, tzinfo=tz, fold=fold)
                res[key] = ts(dt)
            except Exception as e:
                res[key] = errstr(e)
        return res


# ---------------------------------------------------------------- dateutil
class DateutilImpl:
    def __init__(self):
        from dateutil import tz as dtz
        import dateutil
        self.dtz = dtz
        self.ver = dateutil.__version__

    def version(self):
        d = system_dir()
        how = ("tz.tzfile(%s/<zone>)" % d) if ZDIR else "tz.gettz(<zone>)"
        return {"tzdata": dir_tzdata_version(d) if d else None,
                "impl": "python-dateutil %s via %s" % (self.ver, how)}

    def zones(self):
        return sorted(self.dtz.available_iana_timezones())

    def tz(self, name):
        if ZDIR:
            p = os.path.join(os.path.abspath(ZDIR), name)
            if not os.path.isfile(p):
                raise LookupError("no such zone file %s" % p)
            return self.dtz.tzfile(p)
        z = self.dtz.gettz(name)
        if z is None:
            raise LookupError("gettz(%r) returned None" % name)
        return z

    def u2l(self, tz, t):
        return tzinfo_triplet(_dt.datetime.fromtimestamp(t, tz))

    def l2u(self, tz, f):
        res = {}
        for key, fold in (("default", None), ("earlier", 0), ("later", 1)):
            try:
                dt = _dt.datetime(*f, tzinfo=tz)
                if fold is not None:
                    dt = self.dtz.enfold(dt, fold=fold)
                res[key] = ts(dt)
            except Exception as e:
                res[key] = errstr(e)
        return res


# ---------------------------------------------------------------- pytz
class PytzImpl:
    def __init__(self):
        import pytz
        self.pytz = pytz

    def version(self):
        return {"tzdata": self.pytz.OLSEN_VERSION,
                "impl": "pytz %s (bundled data)" % self.pytz.__version__}

    def zones(self):
        return list(self.pytz.all_timezones)

    def tz(self, name):
        return self.pytz.timezone(name)

    def u2l(self, tz, t):
        return tzinfo_triplet(_dt.datetime.fromtimestamp(t, tz))

    def _loc(self, tz, naive, is_dst):
        try:
            return ts(tz.localize(naive, is_dst=is_dst))
        except Exception as e:
            return errstr(e)

    def l2u(self, tz, f):
        try:
            naive = _dt.datetime(*f)
        except Exception as e:
            s = errstr(e)
            return {"default": s, "earlier": s, "later": s}
        res = {
            # pytz's ordinary API: tz.localize(naive) (is_dst defaults False)
            "default": self._loc(tz, naive, False),
            "is_dst_none": self._loc(tz, naive, None),
            "is_dst_true": self._loc(tz, naive, True),
            "is_dst_false": self._loc(tz, naive, False),
        }
        # earlier/later: pytz has no explicit API; derived from localize().
        # Ambiguous (is_dst=None raises AmbiguousTimeError): min/max of the
        # is_dst=True/False results. Otherwise: the is_dst=None result (an
        # instant, or the NonExistentTimeError string in a gap).
        n = res["is_dst_none"]
        if isinstance(n, str) and "AmbiguousTimeError" in n:
            a, b = res["is_dst_true"], res["is_dst_false"]
            if isinstance(a, str) or isinstance(b, str):
                res["earlier"], res["later"] = a, b
            else:
                res["earlier"], res["later"] = min(a, b), max(a, b)
        else:
            res["earlier"] = res["later"] = n
        return res


# ---------------------------------------------------------------- pendulum
class PendulumImpl:
    def __init__(self):
        import pendulum
        self.p = pendulum
        try:
            from importlib.metadata import version
            self.ver = version("pendulum")
        except Exception:
            self.ver = getattr(pendulum, "__version__", "?")

    def version(self):
        d = system_dir()
        return {"tzdata": dir_tzdata_version(d) if d else None,
                "impl": "pendulum %s (zoneinfo-backed), TZPATH=%s"
                % (self.ver, list(zoneinfo.TZPATH))}

    def zones(self):
        return sorted(self.p.timezones())

    def tz(self, name):
        return self.p.timezone(name)

    def u2l(self, tz, t):
        dt = self.p.from_timestamp(t, tz=tz)
        off = dt.offset
        try:
            abbr = dt.tzname()
        except Exception:
            abbr = None
        try:
            isdst = bool(dt.is_dst())
        except Exception:
            isdst = None
        return [off, abbr, isdst]

    def l2u(self, tz, f):
        res = {}
        for key, fold in (("default", None), ("earlier", 0), ("later", 1)):
            try:
                if fold is None:
                    dt = self.p.datetime(*f, tz=tz)
                else:
                    dt = self.p.datetime(*f, tz=tz, fold=fold)
                res[key] = int(dt.int_timestamp) if dt.microsecond == 0 \
                    else dt.timestamp()
            except Exception as e:
                res[key] = errstr(e)
        return res


def make_impl(name):
    if name == "zoneinfo-system":
        return ZoneinfoImpl("system")
    if name == "zoneinfo-tzdata":
        return ZoneinfoImpl("tzdata")
    if name == "dateutil":
        return DateutilImpl()
    if name == "pytz":
        return PytzImpl()
    if name == "pendulum":
        return PendulumImpl()
    raise SystemExit("unknown impl %r" % name)


def handle(impl, req, tzcache):
    op = req.get("op")
    if op == "version":
        return impl.version()
    if op == "zones":
        return {"zones": impl.zones()}
    if op in ("u2l", "l2u"):
        name = req.get("zone")
        items = req.get("t" if op == "u2l" else "local") or []
        try:
            if name not in tzcache:
                tzcache[name] = impl.tz(name)
            tz = tzcache[name]
        except Exception as e:
            s = errstr(e)
            if op == "u2l":
                return {"r": [s] * len(items)}
            return {"r": [{"default": s} for _ in items]}
        out = []
        if op == "u2l":
            for t in items:
                try:
                    out.append(impl.u2l(tz, t))
                except Exception as e:
                    out.append(errstr(e))
        else:
            for f in items:
                try:
                    out.append(impl.l2u(tz, [int(x) for x in f]))
                except Exception as e:
                    out.append({"default": errstr(e)})
        return {"r": out}
    return {"error": "err:unknown op %r" % (op,)}


def main():
    impl = make_impl(IMPL)
    tzcache = {}
    out = sys.stdout
    for line in sys.stdin:
        line = line.strip()
        if not line:
            continue
        try:
            req = json.loads(line)
            resp = handle(impl, req, tzcache)
        except Exception as e:
            resp = {"error": errstr(e)}
        out.write(json.dumps(resp, separators=(",", ":")) + "\n")
        out.flush()


if __name__ == "__main__":
    main()
