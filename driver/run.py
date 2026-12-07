#!/usr/bin/env python3
"""tz-conformance differential driver.

    nice -n 19 python3 driver/run.py [--impl GLOB] [--sample N | --zones A,B | (all)]
                                     [--profile full|quick] [--timeout SEC]

For every implementation registered in harness/*/impls.json:
  1. start it with TZ_CONFORMANCE_ZONEINFO=tzdb/<latest>/zoneinfo, ask op=version;
  2. data-version guard: if the reported tzdata differs from the latest oracle,
     fetch/build that release (tools/fetch_tzdb.sh), restart the harness with
     TZ_CONFORMANCE_ZONEINFO=tzdb/<reported>/zoneinfo and compare against the
     oracle of the reported version; if that release cannot be built, compare
     against latest and flag data_version_mismatch;
  3. generate cases (driver/gen.py, cached under cases/<ver>/<profile>/),
     query the oracle and the harness in batches of <= 10000, compare;
  4. write results/<impl>.jsonl (one record per discrepancy, capped per
     (category, zone) by --max-records; counts are never capped),
     results/<impl>.summary.json, and regenerate results/SUMMARY.md.

Categories: OFFSET, ABBR, DST_FLAG, L2U_DEFAULT, L2U_CANDIDATE, MISSING_ZONE,
ERROR, CRASH, TIMEOUT (and PROTOCOL for malformed batch replies).
"""
import argparse
import collections
import fnmatch
import glob
import json
import os
import re
import select
import signal
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import gen  # noqa: E402

BATCH = 10000
CATS = ["OFFSET", "ABBR", "DST_FLAG", "L2U_DEFAULT", "L2U_CANDIDATE", "MISSING_ZONE",
        "ERROR", "CRASH", "TIMEOUT", "PROTOCOL"]


class HarnessDied(Exception):
    def __init__(self, kind, msg):
        super().__init__(msg)
        self.kind = kind


class Proc:
    def __init__(self, argv, cwd, env, stderr_path):
        self.argv, self.cwd, self.env, self.stderr_path = argv, cwd, env, stderr_path
        self.p = None
        self.start()

    def start(self):
        self.err = open(self.stderr_path, "ab")
        self.p = subprocess.Popen(["nice", "-n", "19"] + self.argv, cwd=self.cwd, env=self.env,
                                  stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=self.err,
                                  start_new_session=True)
        self.buf = b""

    def kill(self):
        if self.p and self.p.poll() is None:
            try:
                os.killpg(self.p.pid, signal.SIGKILL)  # only the group we created
            except ProcessLookupError:
                pass
            self.p.wait()
        if self.p:
            for f in (self.p.stdin, self.p.stdout):
                try:
                    f.close()
                except Exception:
                    pass
        self.err.close()

    def restart(self):
        self.kill()
        self.start()

    def request(self, obj, timeout):
        data = (json.dumps(obj, separators=(",", ":")) + "\n").encode()
        try:
            self.p.stdin.write(data)
            self.p.stdin.flush()
        except (BrokenPipeError, OSError) as e:
            raise HarnessDied("CRASH", f"write failed: {e}; exit={self.p.poll()}")
        deadline = time.monotonic() + timeout
        fd = self.p.stdout.fileno()
        while b"\n" not in self.buf:
            left = deadline - time.monotonic()
            if left <= 0:
                raise HarnessDied("TIMEOUT", f"no reply within {timeout}s")
            r, _, _ = select.select([fd], [], [], left)
            if not r:
                continue
            chunk = os.read(fd, 1 << 20)
            if not chunk:
                raise HarnessDied("CRASH", f"EOF from harness; exit={self.p.wait()}")
            self.buf += chunk
        line, self.buf = self.buf.split(b"\n", 1)
        try:
            return json.loads(line)
        except ValueError:
            raise HarnessDied("PROTOCOL", f"non-JSON reply: {line[:200]!r}")


# ---------------------------------------------------------------- tzdb / oracle
def norm_version(v):
    if not isinstance(v, str):
        return None
    m = re.search(r"(\d{4})\s*([a-z])\b", v)
    if m:
        return m.group(1) + m.group(2)
    m = re.search(r"\b(\d{4})\.(\d+)\b", v)  # PyPI tzdata style 2025.2 == 2025b
    if m and 1 <= int(m.group(2)) <= 26:
        return m.group(1) + chr(ord("a") + int(m.group(2)) - 1)
    return None


def built_versions():
    # plain releases only; data variants (2026f+backzone, ...) are never "latest"
    return sorted(v for v in (os.path.basename(os.path.dirname(p))
                              for p in glob.glob(os.path.join(ROOT, "tzdb", "*", ".complete")))
                  if re.fullmatch(r"\d{4}[a-z]", v))


def ensure_tzdb(v, log):
    if os.path.exists(os.path.join(ROOT, "tzdb", v, ".complete")):
        return True
    log(f"  fetching/building tzdb {v} ...")
    r = subprocess.run([os.path.join(ROOT, "tools", "fetch_tzdb.sh"), v],
                       capture_output=True, text=True)
    if r.returncode:
        log(f"  fetch_tzdb.sh {v} failed: {r.stderr.strip()[-500:]}")
    return r.returncode == 0


ORACLES = {}


def oracle(v):
    if v not in ORACLES:
        os.makedirs(os.path.join(ROOT, "results"), exist_ok=True)
        ORACLES[v] = Proc([os.path.join(ROOT, "tzdb", v, "oracle")], ROOT, dict(os.environ),
                          os.path.join(ROOT, "results", f".oracle-{v}.stderr"))
    return ORACLES[v]


CASES = {}
EXPECT = {}


def case_version(v):
    """Rearguard builds have exactly the transition instants of the main build
    (only isdst/save differ), so they reuse its cases; backzone builds do not."""
    if v.endswith("+rearguard") and "+backzone" not in v:
        return v[:-len("+rearguard")]
    return v


def cases(v, zone, profile):
    v = case_version(v)
    key = (v, zone, profile)
    if key not in CASES:
        CASES.clear()  # keep memory bounded: only the current zone is held
        d = os.path.join(ROOT, "cases", v, profile)
        os.makedirs(d, exist_ok=True)
        f = os.path.join(d, zone.replace("/", "__") + ".json")
        if os.path.exists(f):
            with open(f) as fh:
                CASES[key] = json.load(fh)
        else:
            c = gen.gen_zone(v, zone, profile)
            tmp = f + ".tmp%d" % os.getpid()
            with open(tmp, "w") as fh:
                json.dump(c, fh, separators=(",", ":"))
            os.replace(tmp, f)
            CASES[key] = c
    return CASES[key]


def batched(op, zone, items):
    key = "t" if op == "u2l" else "local"
    for i in range(0, len(items), BATCH):
        yield i, {"op": op, "zone": zone, key: items[i:i + BATCH]}


def expected(v, zone, profile, timeout):
    """Oracle answers for the cases; cached on disk next to the cases
    (cases/V/PROFILE/<zone>.exp.json, invalidated if the oracle binary or the
    case file is newer)."""
    key = (v, zone, profile)
    if key not in EXPECT:
        EXPECT.clear()
        c = cases(v, zone, profile)
        d = os.path.join(ROOT, "cases", v, profile)
        f = os.path.join(d, zone.replace("/", "__") + ".exp.json")
        os.makedirs(d, exist_ok=True)
        cf = os.path.join(ROOT, "cases", case_version(v), profile, zone.replace("/", "__") + ".json")
        ob = os.path.join(ROOT, "tzdb", v, "oracle")
        if os.path.exists(f) and os.path.getmtime(f) >= max(os.path.getmtime(ob), os.path.getmtime(cf)):
            with open(f) as fh:
                EXPECT[key] = json.load(fh)
            return EXPECT[key]
        o = oracle(v)
        res = {}
        for op, items in (("u2l", c["u2l"]), ("l2u", c["l2u"])):
            out = []
            for _, req in batched(op, zone, items):
                out += o.request(req, timeout)["r"]
            res[op] = out
        tmp = f + ".tmp%d" % os.getpid()
        with open(tmp, "w") as fh:
            json.dump(res, fh, separators=(",", ":"))
        os.replace(tmp, f)
        EXPECT[key] = res
    return EXPECT[key]


# ---------------------------------------------------------------- comparison
def is_err(x):
    return isinstance(x, str) and x.startswith("err:")


def cmp_u2l(exp, got, opts=None):
    """-> list of (cat, reason)"""
    if is_err(exp):
        return None  # oracle cannot evaluate; skipped
    if is_err(got):
        return [("ERROR", "impl refused")]
    if not (isinstance(got, list) and len(got) == 3 and isinstance(got[0], int)):
        return [("ERROR", "malformed entry")]
    if got[0] != exp[0]:
        return [("OFFSET", "")]
    out = []
    ignore = (opts or {}).get("ignore", ())
    if got[1] is not None and got[1] != exp[1] and "abbr" not in ignore:
        out.append(("ABBR", ""))
    if got[2] is not None and bool(got[2]) != bool(exp[2]) and "isdst" not in ignore:
        out.append(("DST_FLAG", ""))
    return out


def cmp_l2u(exp, got, opts=None):
    if not isinstance(exp, dict) or is_err(exp.get("default")):
        return None
    if not isinstance(got, dict) or "default" not in got:
        return [("ERROR", "malformed entry")]
    kind = exp["kind"]
    out = []
    gd = got["default"]
    if is_err(gd):
        if kind == "unique":
            out.append(("ERROR", "impl refused unambiguous wall time"))
        else:
            out.append(("L2U_DEFAULT", f"{kind}: impl refused"))
    elif not isinstance(gd, int):
        out.append(("ERROR", "malformed default"))
    elif gd != exp["default"]:
        if kind == "gap":
            why = "gap: impl default == earlier" if gd == exp["earlier"] else "gap: other"
        else:
            why = kind
        out.append(("L2U_DEFAULT", why))
    for k in ("earlier", "later"):
        if k not in got:
            continue
        v = got[k]
        other = "later" if k == "earlier" else "earlier"
        if is_err(v):
            out.append(("L2U_CANDIDATE", f"{kind}: {k} refused"))
        elif not isinstance(v, int):
            out.append(("ERROR", f"malformed {k}"))
        elif kind != "gap" and v not in exp["candidates"]:
            out.append(("L2U_CANDIDATE", f"{kind}: {k} not an oracle candidate"))
        elif v != exp[k]:
            if kind == "gap":
                if v == exp[other]:
                    why = f"gap: {k} == oracle {other} (fold-style swap)"
                elif exp["earlier"] < v < exp["later"]:
                    why = f"gap: {k} inside gap (transition instant)"
                else:
                    why = f"gap: {k} other"
            else:
                why = f"{kind}: {k} wrong pick (expected {k})"
            out.append(("L2U_CANDIDATE", why))
    return out


# ---------------------------------------------------------------- per impl
def glob_map(spec):
    """'pat=val,pat2=val2' -> [(pat, val)]"""
    out = []
    for part in (spec or "").split(","):
        if "=" in part:
            k, v = part.split("=", 1)
            out.append((k.strip(), v.strip()))
    return out


def lookup(pairs, name, default=None):
    for pat, v in pairs:
        if fnmatch.fnmatch(name, pat):
            return v
    return default


def run_impl(name, argv, hdir, args, latest, log):
    profile = lookup(glob_map(args.profile_for), name, args.profile)
    forced_oracle = lookup(glob_map(args.oracle_for), name)
    data_form = lookup(glob_map(args.data_form_for), name)
    copts = {}
    cj = os.path.join(hdir, "compare.json")
    if os.path.exists(cj):
        with open(cj) as fh:
            copts = json.load(fh).get(name, {})
    resdir = os.path.join(ROOT, "results")
    os.makedirs(resdir, exist_ok=True)
    safe = re.sub(r"[^A-Za-z0-9._+-]", "_", name)
    stderr_path = os.path.join(resdir, f"{safe}.stderr.log")
    open(stderr_path, "w").close()

    def env_for(v):
        e = dict(os.environ)
        e["TZ_CONFORMANCE_ZONEINFO"] = os.path.join(ROOT, "tzdb", v, "zoneinfo")
        return e

    counts = collections.Counter()
    by_tag = collections.defaultdict(collections.Counter)
    by_reason = collections.defaultdict(collections.Counter)
    percap = collections.Counter()
    checked = collections.Counter()
    meta = {"impl": name, "harness_dir": os.path.relpath(hdir, ROOT), "argv": argv,
            "profile": profile, "compare_options": copts, "started": time.strftime("%Y-%m-%dT%H:%M:%S%z")}
    out = open(os.path.join(resdir, f"{safe}.jsonl"), "w")

    def rec(cat, zone, op, inp, tag, exp, got, reason="", kind=None, n=1):
        counts[cat] += n
        by_tag[cat][tag] += n
        if reason:
            by_reason[cat][reason] += n
        k = (cat, zone)
        percap[k] += 1
        if percap[k] <= args.max_records:
            r = {"cat": cat, "zone": zone, "op": op, "input": inp, "tag": tag,
                 "expected": exp, "got": got}
            if reason:
                r["reason"] = reason
            if kind:
                r["kind"] = kind
            out.write(json.dumps(r, separators=(",", ":")) + "\n")

    argv_abs = [os.path.join(hdir, argv[0]) if not os.path.isabs(argv[0]) and
                os.path.exists(os.path.join(hdir, argv[0])) else argv[0]] + argv[1:]
    try:
        h = Proc(argv_abs, hdir, env_for(latest), stderr_path)
        ver = h.request({"op": "version"}, args.timeout)
    except (HarnessDied, OSError) as e:
        kind = e.kind if isinstance(e, HarnessDied) else "CRASH"
        rec(kind, None, "version", None, "startup", None, str(e))
        meta.update(error=f"startup failed: {e}")
        return finish(name, safe, meta, counts, by_tag, by_reason, checked, out, log)
    meta["reported"] = ver
    rv = norm_version(ver.get("tzdata"))
    ov = latest
    meta["data_version_mismatch"] = False
    if ver.get("tzdata") is None:
        meta["note"] = "impl reports tzdata=null; compared against latest oracle"
    elif rv is None:
        meta["note"] = f"unparseable tzdata version {ver.get('tzdata')!r}; compared against latest"
        meta["data_version_mismatch"] = True
    if data_form and rv is not None and not forced_oracle:
        # the library ships a differently-built form of its reported release
        # (rearguard = no negative DST; backzone = pre-1970 data of merged zones)
        rv = f"{rv}+{data_form}"
        meta["data_form"] = data_form
    if forced_oracle:
        meta["note"] = (f"oracle forced to tzcode-{forced_oracle} by --oracle-for "
                        f"(impl reports {ver.get('tzdata')!r})")
        meta["data_version_mismatch"] = False
        rv = forced_oracle
    if rv is not None and rv != latest:
        log(f"  data version guard: impl reports {rv}, latest oracle is {latest}")
        if ensure_tzdb(rv, log):
            ov = rv
            h.kill()
            h = Proc(argv_abs, hdir, env_for(ov), stderr_path)
            ver2 = h.request({"op": "version"}, args.timeout)
            meta["reported_after_restart"] = ver2
        else:
            meta["data_version_mismatch"] = True
            meta["note"] = f"tzdb {rv} could not be fetched/built; compared against {latest}"
    meta["oracle"] = f"tzcode-{ov}"
    meta["zoneinfo"] = env_for(ov)["TZ_CONFORMANCE_ZONEINFO"]
    log(f"  impl={ver.get('impl')!r} tzdata={ver.get('tzdata')!r} -> oracle tzcode-{ov}")

    if args.zones:
        zones = args.zones.split(",")
    elif args.sample:
        zones = gen.SMOKE_ZONES[:args.sample]
    else:
        zones = gen.zone_list(ov)
    try:
        zr = h.request({"op": "zones"}, args.timeout)
        impl_zones = set(zr.get("zones") or [])
    except HarnessDied as e:
        rec(e.kind, None, "zones", None, "zones", None, str(e))
        h.restart()
        impl_zones = set()
    meta["impl_zone_count"] = len(impl_zones)
    oracle_all = set(gen.zone_list(ov))
    meta["impl_extra_zones"] = sorted(impl_zones - oracle_all)[:200]

    def call(req):
        """-> list or None (and records CRASH/TIMEOUT/PROTOCOL)."""
        try:
            r = h.request(req, args.timeout)
        except HarnessDied as e:
            n = len(req.get("t") or req.get("local") or [])
            rec(e.kind, req["zone"], req["op"], {"first": (req.get("t") or req.get("local"))[0], "n": n},
                "batch", None, str(e), n=n)
            h.restart()
            return None
        res = r.get("r") if isinstance(r, dict) else None
        n = len(req.get("t") or req.get("local") or [])
        if not isinstance(res, list) or len(res) != n:
            rec("PROTOCOL", req["zone"], req["op"], {"n": n}, "batch", f"list of {n}",
                (json.dumps(r)[:300]), n=n)
            return None
        return res

    t0 = time.monotonic()
    for zi, zone in enumerate(zones):
        if zone not in oracle_all:
            log(f"  {zone}: not in tzdb {ov}; skipped")
            continue
        if zone not in impl_zones:
            probe = call({"op": "u2l", "zone": zone, "t": [0]})
            if probe is None or is_err(probe[0]):
                rec("MISSING_ZONE", zone, "zones", None, "zone", "present", probe[0] if probe else None)
                continue
            meta.setdefault("unlisted_but_loadable", []).append(zone)
        c = cases(ov, zone, profile)
        e = expected(ov, zone, profile, args.timeout)
        for op, items, tags, fn in (("u2l", c["u2l"], c["u2l_tags"], cmp_u2l),
                                    ("l2u", c["l2u"], c["l2u_tags"], cmp_l2u)):
            exp_all = e[op]
            for i, req in batched(op, zone, items):
                got = call(req)
                if got is None:
                    continue
                for j, g in enumerate(got):
                    x = exp_all[i + j]
                    res = fn(x, g, copts)
                    if res is None:
                        checked[op + "_oracle_skipped"] += 1
                        continue
                    checked[op] += 1
                    for cat, why in res:
                        kind = x.get("kind") if isinstance(x, dict) else None
                        rec(cat, zone, op, items[i + j], tags[i + j], x, g, why, kind)
        if (zi + 1) % 10 == 0 or zi + 1 == len(zones):
            log(f"  [{zi + 1}/{len(zones)}] {zone}  {dict(counts)}  {time.monotonic() - t0:.0f}s")
    h.kill()
    meta["elapsed_s"] = round(time.monotonic() - t0, 1)
    meta["zones_requested"] = len(zones)
    return finish(name, safe, meta, counts, by_tag, by_reason, checked, out, log)


def finish(name, safe, meta, counts, by_tag, by_reason, checked, out, log):
    out.close()
    summ = dict(meta)
    summ["checked"] = dict(checked)
    summ["counts"] = {c: counts.get(c, 0) for c in CATS}
    summ["by_tag"] = {c: dict(v) for c, v in by_tag.items()}
    summ["by_reason"] = {c: dict(v) for c, v in by_reason.items()}
    with open(os.path.join(ROOT, "results", f"{safe}.summary.json"), "w") as fh:
        json.dump(summ, fh, indent=1)
    return summ


def write_summary_md():
    rows = []
    for f in sorted(glob.glob(os.path.join(ROOT, "results", "*.summary.json"))):
        with open(f) as fh:
            rows.append(json.load(fh))
    short = ["OFFSET", "ABBR", "DST_FLAG", "L2U_DEFAULT", "L2U_CANDIDATE", "MISSING_ZONE",
             "ERROR", "CRASH", "TIMEOUT", "PROTOCOL"]
    lines = ["# tz-conformance summary", "",
             "| impl | reported tzdata | oracle | mismatch | profile | zones | u2l checked | l2u checked | "
             + " | ".join(short) + " |",
             "|" + "---|" * (8 + len(short))]
    for s in rows:
        rep = (s.get("reported") or {}).get("tzdata")
        lines.append("| " + " | ".join(str(x) for x in [
            s["impl"], rep, s.get("oracle"), "YES" if s.get("data_version_mismatch") else "",
            s.get("profile"), s.get("zones_requested", 0),
            s["checked"].get("u2l", 0), s["checked"].get("l2u", 0)]
            + [s["counts"].get(c, 0) for c in short]) + " |")
    lines += ["", "Per-category breakdowns (by case tag and reason) are in results/<impl>.summary.json;",
              "individual discrepancies in results/<impl>.jsonl (capped per category+zone)."]
    # hand-maintained classification of the differences (data-version / semantic / bug)
    cls = os.path.join(ROOT, "findings", "CLASSIFICATION.md")
    if os.path.exists(cls):
        with open(cls) as fh:
            lines += ["", fh.read().rstrip()]
    with open(os.path.join(ROOT, "results", "SUMMARY.md"), "w") as fh:
        fh.write("\n".join(lines) + "\n")
    return "\n".join(lines)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--impl", default="*", help="glob over impl names (comma-separated globs ok)")
    ap.add_argument("--zones", help="comma-separated zone list")
    ap.add_argument("--sample", type=int, help="first N zones of the built-in diverse smoke list")
    ap.add_argument("--profile", default="full", choices=["full", "quick", "moderate", "light"])
    ap.add_argument("--profile-for", help="per-impl profile override: 'GLOB=PROFILE,...'")
    ap.add_argument("--data-form-for", help="per-impl data form appended to the reported release: "
                    "'GLOB=rearguard|backzone|backzone+rearguard,...'")
    ap.add_argument("--oracle-for", help="per-impl oracle version override: 'GLOB=VERSION,...' "
                    "(for impls whose reported tzdata is approximate)")
    ap.add_argument("--timeout", type=float, default=300.0, help="seconds per batch reply")
    ap.add_argument("--max-records", type=int, default=200, help="records written per (category, zone)")
    ap.add_argument("--latest", help="treat this tzdb version as 'latest' (default: newest built)")
    ap.add_argument("--refresh-latest", action="store_true", help="run fetch_tzdb.sh latest first")
    a = ap.parse_args()

    def log(m):
        print(m, file=sys.stderr, flush=True)

    if a.refresh_latest:
        subprocess.run([os.path.join(ROOT, "tools", "fetch_tzdb.sh"), "latest"], check=True)
    vs = built_versions()
    if not vs and not ensure_tzdb("latest", log):
        sys.exit("no tzdb built; run tools/fetch_tzdb.sh latest")
    latest = a.latest or built_versions()[-1]
    if not ensure_tzdb(latest, log):
        sys.exit(f"cannot build tzdb {latest}")
    log(f"latest oracle: tzcode-{latest}")

    globs = a.impl.split(",")
    impls = []
    for f in sorted(glob.glob(os.path.join(ROOT, "harness", "*", "impls.json"))):
        with open(f) as fh:
            reg = json.load(fh)
        for name, argv in reg.items():
            if any(fnmatch.fnmatch(name, g) for g in globs):
                impls.append((name, argv, os.path.dirname(f)))
    if not impls:
        sys.exit("no implementations matched")
    try:
        for name, argv, hdir in impls:
            log(f"== {name}  ({os.path.relpath(hdir, ROOT)})")
            run_impl(name, argv, hdir, a, latest, log)
    finally:
        for o in ORACLES.values():
            o.kill()
    print(write_summary_md())


if __name__ == "__main__":
    main()
