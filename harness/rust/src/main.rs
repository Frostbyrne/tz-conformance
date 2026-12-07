//! tz-conformance harness for Rust time zone libraries.
//!
//! Usage: rust-tz-harness <impl>
//!   chrono-tz        chrono 0.4 + chrono-tz (bundled tzdb, compiled in)
//!   jiff-zoneinfo    jiff TimeZoneDatabase::from_dir($TZ_CONFORMANCE_ZONEINFO), else jiff::tz::db() (system)
//!   jiff-TZDIR       jiff::tz::db() with TZDIR=$TZ_CONFORMANCE_ZONEINFO (NB: jiff falls back to its
//!                    bundled copy if the directory has no TZif files)
//!   jiff-bundled     jiff TimeZoneDatabase::bundled() (jiff-tzdb crate)
//!   tz-rs            tz-rs TimeZoneSettings{dirs:[$TZ_CONFORMANCE_ZONEINFO or /usr/share/zoneinfo]}
//!                    .parse_posix_tz(":"+zone)
//!   time-tz          time 0.3 + time-tz 2.0 (bundled tzdb, compiled in)
//!
//! Line protocol: one JSON request per stdin line -> one JSON response line.

use serde_json::{json, Value};
use std::collections::HashMap;
use std::io::{BufRead, Write};
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::path::{Path, PathBuf};

trait Impl {
    fn version(&self) -> Value;
    fn zones(&mut self) -> Result<Vec<String>, String>;
    /// Err(..) = zone could not be loaded (every entry gets that error).
    fn u2l(&mut self, zone: &str, ts: &[Value]) -> Result<Vec<Value>, String>;
    fn l2u(&mut self, zone: &str, locals: &[Value]) -> Result<Vec<Value>, String>;
}

fn err<E: std::fmt::Display>(e: E) -> Value {
    let s = format!("{e}").replace('\n', " ");
    Value::String(format!("err:{s}"))
}

fn as_i64(v: &Value) -> Result<i64, String> {
    v.as_i64()
        .or_else(|| v.as_f64().filter(|f| f.fract() == 0.0 && f.abs() < 9.2e18).map(|f| f as i64))
        .ok_or_else(|| format!("bad integer {v}"))
}

fn parse_local(v: &Value) -> Result<[i64; 6], String> {
    let a = v.as_array().ok_or("local entry not an array")?;
    if a.len() != 6 {
        return Err("local entry must have 6 fields".into());
    }
    let mut out = [0i64; 6];
    for (i, x) in a.iter().enumerate() {
        out[i] = as_i64(x)?;
    }
    Ok(out)
}

/// Per-entry panic isolation: a library panic becomes "err:panic: ...".
fn guarded<F: FnOnce() -> Value>(f: F) -> Value {
    match catch_unwind(AssertUnwindSafe(f)) {
        Ok(v) => v,
        Err(p) => {
            let msg = p
                .downcast_ref::<&str>()
                .map(|s| s.to_string())
                .or_else(|| p.downcast_ref::<String>().cloned())
                .unwrap_or_else(|| "?".into());
            err(format!("panic: {msg}"))
        }
    }
}

fn map_t<F: FnMut(i64) -> Value>(ts: &[Value], mut f: F) -> Vec<Value> {
    ts.iter()
        .map(|v| match as_i64(v) {
            Ok(t) => guarded(|| f(t)),
            Err(e) => err(e),
        })
        .collect()
}

fn map_local<F: FnMut([i64; 6]) -> Value>(ls: &[Value], mut f: F) -> Vec<Value> {
    ls.iter()
        .map(|v| match parse_local(v) {
            Ok(l) => {
                let r = guarded(|| f(l));
                if r.is_string() {
                    json!({ "default": r })
                } else {
                    r
                }
            }
            Err(e) => json!({ "default": err(e) }),
        })
        .collect()
}

fn valid_name(name: &str) -> Result<(), String> {
    if name.is_empty() || name.starts_with('/') || name.split('/').any(|c| c == ".." || c.is_empty()) {
        return Err("invalid zone name".into());
    }
    Ok(())
}

/// "# version X" from tzdata.zi, else version / +VERSION file.
fn dir_version(dir: &Path) -> Value {
    if let Ok(s) = std::fs::read_to_string(dir.join("tzdata.zi")) {
        if let Some(l) = s.lines().next() {
            if let Some(v) = l.strip_prefix("# version ") {
                return json!(v.trim());
            }
        }
    }
    for f in ["version", "+VERSION"] {
        if let Ok(s) = std::fs::read_to_string(dir.join(f)) {
            let s = s.trim();
            if !s.is_empty() {
                return json!(s);
            }
        }
    }
    Value::Null
}

/// All TZif files under dir (skipping posix/, right/, localtime, posixrules).
fn dir_zones(dir: &Path) -> Vec<String> {
    fn walk(base: &Path, d: &Path, out: &mut Vec<String>) {
        let Ok(rd) = std::fs::read_dir(d) else { return };
        for e in rd.flatten() {
            let p = e.path();
            let rel = p.strip_prefix(base).unwrap().to_string_lossy().replace('\\', "/");
            let Ok(md) = std::fs::metadata(&p) else { continue };
            if md.is_dir() {
                if rel == "posix" || rel == "right" {
                    continue;
                }
                walk(base, &p, out);
            } else {
                if rel == "localtime" || rel == "posixrules" {
                    continue;
                }
                let mut magic = [0u8; 4];
                if let Ok(mut f) = std::fs::File::open(&p) {
                    use std::io::Read;
                    if f.read_exact(&mut magic).is_ok() && &magic == b"TZif" {
                        out.push(rel);
                    }
                }
            }
        }
    }
    let mut out = Vec::new();
    walk(dir, dir, &mut out);
    out.sort();
    out
}

fn custom_dir() -> Option<PathBuf> {
    std::env::var_os("TZ_CONFORMANCE_ZONEINFO").filter(|s| !s.is_empty()).map(PathBuf::from)
}

// ---------------------------------------------------------------- chrono-tz
mod chrono_impl {
    use super::*;
    use chrono::{NaiveDate, Offset, TimeZone, Utc};
    use chrono_tz::{OffsetComponents, OffsetName, Tz};

    pub struct C;

    fn load(zone: &str) -> Result<Tz, String> {
        zone.parse::<Tz>().map_err(|e| format!("{e}"))
    }

    impl Impl for C {
        fn version(&self) -> Value {
            json!({"tzdata": chrono_tz::IANA_TZDB_VERSION,
                   "impl": "chrono-tz 0.10.4 + chrono 0.4.45 (bundled tzdb)"})
        }
        fn zones(&mut self) -> Result<Vec<String>, String> {
            Ok(chrono_tz::TZ_VARIANTS.iter().map(|z| z.name().to_string()).collect())
        }
        fn u2l(&mut self, zone: &str, ts: &[Value]) -> Result<Vec<Value>, String> {
            let tz = load(zone)?;
            Ok(map_t(ts, |t| match Utc.timestamp_opt(t, 0).single() {
                Some(u) => {
                    let d = u.with_timezone(&tz);
                    let o = d.offset();
                    // chrono-tz has no isdst flag; report dst_offset != 0.
                    json!([o.fix().local_minus_utc(), o.abbreviation(), o.dst_offset().num_seconds() != 0])
                }
                None => err("timestamp out of range for chrono"),
            }))
        }
        fn l2u(&mut self, zone: &str, ls: &[Value]) -> Result<Vec<Value>, String> {
            use chrono::LocalResult;
            let tz = load(zone)?;
            Ok(map_local(ls, |l| {
                let nd = i32::try_from(l[0]).ok().and_then(|y| {
                    let u = |x: i64| u32::try_from(x).ok();
                    NaiveDate::from_ymd_opt(y, u(l[1])?, u(l[2])?)?.and_hms_opt(u(l[3])?, u(l[4])?, u(l[5])?)
                });
                let Some(ndt) = nd else { return err("invalid civil datetime") };
                let ts = |d: chrono::DateTime<Tz>| json!(d.timestamp());
                // "default" = TimeZone::from_local_datetime(..).single()
                match tz.from_local_datetime(&ndt) {
                    LocalResult::Single(a) => json!({"default": ts(a), "earlier": ts(a), "later": ts(a)}),
                    LocalResult::Ambiguous(a, b) => {
                        json!({"default": "err:ambiguous (LocalResult::Ambiguous)", "earlier": ts(a), "later": ts(b)})
                    }
                    LocalResult::None => {
                        let e = "err:nonexistent (LocalResult::None)";
                        json!({"default": e, "earlier": e, "later": e})
                    }
                }
            }))
        }
    }
}

// ---------------------------------------------------------------- jiff
mod jiff_impl {
    use super::*;
    use jiff::civil::DateTime;
    use jiff::tz::{TimeZone, TimeZoneDatabase};
    use jiff::Timestamp;

    pub struct J {
        pub db: TimeZoneDatabase,
        pub name: String,
        pub tzdata: Value,
        pub cache: HashMap<String, Result<TimeZone, String>>,
        /// Database construction error (e.g. from_dir on a bad directory); every request reports it.
        pub init_err: Option<String>,
    }

    impl J {
        fn load(&mut self, zone: &str) -> Result<TimeZone, String> {
            if let Some(e) = &self.init_err {
                return Err(e.clone());
            }
            if let Some(r) = self.cache.get(zone) {
                return r.clone();
            }
            let r = self.db.get(zone).map_err(|e| format!("{e}"));
            self.cache.insert(zone.to_string(), r.clone());
            r
        }
    }

    impl Impl for J {
        fn version(&self) -> Value {
            json!({"tzdata": self.tzdata, "impl": format!("jiff 1.1.0 ({})", self.name)})
        }
        fn zones(&mut self) -> Result<Vec<String>, String> {
            if let Some(e) = &self.init_err {
                return Err(e.clone());
            }
            let mut v: Vec<String> = self.db.available().map(|n| n.as_str().to_string()).collect();
            v.sort();
            Ok(v)
        }
        fn u2l(&mut self, zone: &str, ts: &[Value]) -> Result<Vec<Value>, String> {
            let tz = self.load(zone)?;
            Ok(map_t(ts, |t| match Timestamp::from_second(t) {
                Ok(ts) => {
                    let i = tz.to_offset_info(ts);
                    json!([i.offset().seconds(), i.abbreviation(), i.dst().is_dst()])
                }
                Err(e) => err(e),
            }))
        }
        fn l2u(&mut self, zone: &str, ls: &[Value]) -> Result<Vec<Value>, String> {
            let tz = self.load(zone)?;
            Ok(map_local(ls, |l| {
                let dt = (|| -> Result<DateTime, String> {
                    let c = |x: i64| i8::try_from(x).map_err(|_| "field out of range".to_string());
                    let y = i16::try_from(l[0]).map_err(|_| "year out of range".to_string())?;
                    DateTime::new(y, c(l[1])?, c(l[2])?, c(l[3])?, c(l[4])?, c(l[5])?, 0).map_err(|e| format!("{e}"))
                })();
                let dt = match dt {
                    Ok(d) => d,
                    Err(e) => return err(e),
                };
                let r = |x: Result<Timestamp, jiff::Error>| match x {
                    Ok(t) => json!(t.as_second()),
                    Err(e) => err(e),
                };
                // default = ordinary API: civil::DateTime::to_zoned_datetime (Disambiguation::Compatible).
                let def = match dt.to_zoned_datetime(tz.clone()) {
                    Ok(z) => json!(z.timestamp().as_second()),
                    Err(e) => err(e),
                };
                json!({"default": def,
                       "earlier": r(tz.to_ambiguous_timestamp(dt).earlier()),
                       "later": r(tz.to_ambiguous_timestamp(dt).later())})
            }))
        }
    }
}

// ---------------------------------------------------------------- tz-rs
mod tzrs_impl {
    use super::*;
    use tz::datetime::DateTime;
    use tz::timezone::TimeZoneSettings;
    use tz::TimeZone;

    pub struct T {
        pub dir: PathBuf,
        pub cache: HashMap<String, Result<TimeZone, String>>,
    }

    impl T {
        fn load(&mut self, zone: &str) -> Result<TimeZone, String> {
            if let Some(r) = self.cache.get(zone) {
                return r.clone();
            }
            let r = (|| {
                valid_name(zone)?;
                let d = self.dir.to_string_lossy().to_string();
                let dirs = [d.as_str()];
                let settings = TimeZoneSettings::new(&dirs, TimeZoneSettings::DEFAULT_READ_FILE_FN);
                // Leading ':' = TZif file only (no fallback to parsing the name as a POSIX TZ string).
                settings.parse_posix_tz(&format!(":{zone}")).map_err(|e| format!("{e}"))
            })();
            self.cache.insert(zone.to_string(), r.clone());
            r
        }
    }

    impl Impl for T {
        fn version(&self) -> Value {
            json!({"tzdata": dir_version(&self.dir),
                   "impl": format!("tz-rs 0.7.3 (TZif from {})", self.dir.display())})
        }
        fn zones(&mut self) -> Result<Vec<String>, String> {
            let all = dir_zones(&self.dir);
            Ok(all.into_iter().filter(|z| self.load(z).is_ok()).collect())
        }
        fn u2l(&mut self, zone: &str, ts: &[Value]) -> Result<Vec<Value>, String> {
            let tz = self.load(zone)?;
            Ok(map_t(ts, |t| match tz.find_local_time_type(t) {
                Ok(lt) => json!([lt.ut_offset(), lt.time_zone_designation(), lt.is_dst()]),
                Err(e) => err(e),
            }))
        }
        fn l2u(&mut self, zone: &str, ls: &[Value]) -> Result<Vec<Value>, String> {
            let tz = self.load(zone)?;
            Ok(map_local(ls, |l| {
                let found = (|| -> Result<_, String> {
                    let f = |x: i64| u8::try_from(x).map_err(|_| "field out of range".to_string());
                    let y = i32::try_from(l[0]).map_err(|_| "year out of range".to_string())?;
                    DateTime::find(y, f(l[1])?, f(l[2])?, f(l[3])?, f(l[4])?, f(l[5])?, 0, tz.as_ref())
                        .map_err(|e| format!("{e}"))
                })();
                let found = match found {
                    Ok(x) => x,
                    Err(e) => return err(e),
                };
                let ts = |d: Option<DateTime>, what: &str| match d {
                    Some(d) => json!(d.unix_time()),
                    None => Value::String(format!("err:{what}")),
                };
                let n = found.clone().into_inner().len();
                let def_err = match n {
                    0 => "no local time type found",
                    1 => "skipped (FoundDateTimeKind::Skipped)",
                    _ => "ambiguous (FoundDateTimeList has >1 entries)",
                };
                // default = FoundDateTimeList::unique(); earlier/later = earliest()/latest()
                // (for a gap these return the transition instant, per tz-rs docs).
                json!({"default": ts(found.unique(), def_err),
                       "earlier": ts(found.earliest(), "no local time type found"),
                       "later": ts(found.latest(), "no local time type found")})
            }))
        }
    }
}

// ---------------------------------------------------------------- time-tz
mod timetz_impl {
    use super::*;
    use time::{Date, Month, OffsetDateTime, PrimitiveDateTime, Time};
    use time_tz::{timezones, Offset, OffsetDateTimeExt, OffsetResult, PrimitiveDateTimeExt, TimeZone, Tz};

    pub struct TT;

    fn load(zone: &str) -> Result<&'static Tz, String> {
        timezones::get_by_name(zone).ok_or_else(|| "unknown zone".to_string())
    }

    impl Impl for TT {
        fn version(&self) -> Value {
            // time-tz 2.0.0 vendors an unreleased tz git snapshot (tz/NEWS: "Unreleased,
            // experimental changes" above 2022a; includes Europe/Kyiv + Iran DST abolition).
            json!({"tzdata": "2022a+ (unreleased git snapshot, pre-2022b)",
                   "impl": "time-tz 2.0.0 + time 0.3.55 (bundled tzdb)"})
        }
        fn zones(&mut self) -> Result<Vec<String>, String> {
            let mut v: Vec<String> = timezones::iter().map(|z| z.name().to_string()).collect();
            v.sort();
            Ok(v)
        }
        fn u2l(&mut self, zone: &str, ts: &[Value]) -> Result<Vec<Value>, String> {
            let tz = load(zone)?;
            Ok(map_t(ts, |t| match OffsetDateTime::from_unix_timestamp(t) {
                Ok(u) => {
                    let o = tz.get_offset_utc(&u);
                    let local = u.to_timezone(tz); // ordinary API; same offset lookup
                    if local.offset() != o.to_utc() {
                        return err("to_timezone/get_offset_utc disagree");
                    }
                    json!([o.to_utc().whole_seconds(), o.name(), o.is_dst()])
                }
                Err(e) => err(e),
            }))
        }
        fn l2u(&mut self, zone: &str, ls: &[Value]) -> Result<Vec<Value>, String> {
            let tz = load(zone)?;
            Ok(map_local(ls, |l| {
                let pdt = (|| -> Result<PrimitiveDateTime, String> {
                    let f = |x: i64| u8::try_from(x).map_err(|_| "field out of range".to_string());
                    let y = i32::try_from(l[0]).map_err(|_| "year out of range".to_string())?;
                    let m = Month::try_from(f(l[1])?).map_err(|e| e.to_string())?;
                    let d = Date::from_calendar_date(y, m, f(l[2])?).map_err(|e| e.to_string())?;
                    let t = Time::from_hms(f(l[3])?, f(l[4])?, f(l[5])?).map_err(|e| e.to_string())?;
                    Ok(PrimitiveDateTime::new(d, t))
                })();
                let pdt = match pdt {
                    Ok(p) => p,
                    Err(e) => return err(e),
                };
                let ts = |o: OffsetDateTime| json!(o.unix_timestamp());
                // default = PrimitiveDateTimeExt::assume_timezone(..) when unambiguous
                match pdt.assume_timezone(tz) {
                    OffsetResult::Some(a) => json!({"default": ts(a), "earlier": ts(a), "later": ts(a)}),
                    OffsetResult::Ambiguous(a, b) => {
                        json!({"default": "err:ambiguous (OffsetResult::Ambiguous)", "earlier": ts(a), "later": ts(b)})
                    }
                    OffsetResult::None => {
                        let e = "err:nonexistent (OffsetResult::None)";
                        json!({"default": e, "earlier": e, "later": e})
                    }
                }
            }))
        }
    }
}

fn make(name: &str) -> Result<Box<dyn Impl>, String> {
    use jiff::tz::TimeZoneDatabase;
    let custom = custom_dir();
    let sysdir = PathBuf::from("/usr/share/zoneinfo");
    Ok(match name {
        "chrono-tz" => Box::new(chrono_impl::C),
        "time-tz" => Box::new(timetz_impl::TT),
        "jiff-bundled" => Box::new(jiff_impl::J {
            db: TimeZoneDatabase::bundled(),
            name: "TimeZoneDatabase::bundled, jiff-tzdb 1.0.0".into(),
            tzdata: json!(jiff_tzdb::VERSION),
            cache: HashMap::new(),
            init_err: None,
        }),
        "jiff-zoneinfo" => {
            let (db, label, dir, init_err) = match &custom {
                Some(d) => {
                    let (db, e) = match TimeZoneDatabase::from_dir(d) {
                        Ok(db) => (db, None),
                        Err(e) => (TimeZoneDatabase::none(), Some(format!("TimeZoneDatabase::from_dir: {e}"))),
                    };
                    (db, format!("TimeZoneDatabase::from_dir({})", d.display()), d.clone(), e)
                }
                None => (jiff::tz::db().clone(), "jiff::tz::db() system zoneinfo".to_string(), sysdir.clone(), None),
            };
            Box::new(jiff_impl::J { db, name: label, tzdata: dir_version(&dir), cache: HashMap::new(), init_err })
        }
        "jiff-TZDIR" => {
            let dir = match &custom {
                Some(d) => {
                    // SAFETY: still single-threaded, and no jiff db has been initialised yet.
                    unsafe { std::env::set_var("TZDIR", d) };
                    d.clone()
                }
                None => std::env::var_os("TZDIR").map(PathBuf::from).unwrap_or(sysdir.clone()),
            };
            Box::new(jiff_impl::J {
                db: jiff::tz::db().clone(),
                name: format!("jiff::tz::db() with TZDIR={}", dir.display()),
                tzdata: dir_version(&dir),
                cache: HashMap::new(),
                init_err: None,
            })
        }
        "tz-rs" => Box::new(tzrs_impl::T { dir: custom.unwrap_or(sysdir), cache: HashMap::new() }),
        _ => return Err(format!("unknown impl {name}")),
    })
}

fn handle(imp: &mut dyn Impl, line: &str) -> Value {
    let req: Value = match serde_json::from_str(line) {
        Ok(v) => v,
        Err(e) => return json!({"error": format!("err:bad json: {e}")}),
    };
    let op = req.get("op").and_then(|v| v.as_str()).unwrap_or("");
    let zone = req.get("zone").and_then(|v| v.as_str()).unwrap_or("");
    let empty = Vec::new();
    match op {
        "version" => imp.version(),
        "zones" => match imp.zones() {
            Ok(z) => json!({ "zones": z }),
            Err(e) => json!({ "error": e }),
        },
        "u2l" => {
            let ts = req.get("t").and_then(|v| v.as_array()).unwrap_or(&empty);
            match imp.u2l(zone, ts) {
                Ok(r) => json!({ "r": r }),
                Err(e) => json!({ "r": vec![err(&e); ts.len()] }),
            }
        }
        "l2u" => {
            let ls = req.get("local").and_then(|v| v.as_array()).unwrap_or(&empty);
            match imp.l2u(zone, ls) {
                Ok(r) => json!({ "r": r }),
                Err(e) => json!({ "r": vec![json!({"default": err(&e)}); ls.len()] }),
            }
        }
        _ => json!({ "error": format!("unknown op {op:?}") }),
    }
}

fn main() {
    // Keep stderr quiet on caught library panics (they are reported as "err:panic: ...").
    std::panic::set_hook(Box::new(|_| {}));
    let name = std::env::args().nth(1).unwrap_or_default();
    let mut imp = match make(&name) {
        Ok(i) => i,
        Err(e) => {
            eprintln!("rust-tz-harness: {e}");
            eprintln!("usage: rust-tz-harness chrono-tz|jiff-zoneinfo|jiff-TZDIR|jiff-bundled|tz-rs|time-tz");
            std::process::exit(2);
        }
    };
    let stdin = std::io::stdin();
    let mut out = std::io::stdout().lock();
    for line in stdin.lock().lines() {
        let Ok(line) = line else { break };
        if line.trim().is_empty() {
            continue;
        }
        let resp = guarded(|| handle(&mut *imp, &line));
        let resp = if resp.is_string() { json!({ "error": resp }) } else { resp };
        let _ = writeln!(out, "{resp}");
        let _ = out.flush();
    }
}
