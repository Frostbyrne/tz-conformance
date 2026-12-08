// time-tz develop @3e522709c6 (3.0.0-rc): same three checks as findings/repro/rust (public API only).
use time_tz::{PrimitiveDateTimeExt, ToTimezone, OffsetError, timezones};
use time::macros::datetime;

fn far() {
    let zones = [("Australia/Sydney", timezones::db::australia::SYDNEY), ("Australia/Melbourne", timezones::db::australia::MELBOURNE), ("Australia/Lord_Howe", timezones::db::australia::LORD_HOWE), ("Pacific/Auckland", timezones::db::pacific::AUCKLAND), ("America/Santiago", timezones::db::america::SANTIAGO), ("Europe/London", timezones::db::europe::LONDON)];
    let ts: [i64; 6] = [4102444800, 4105123200, 4118083200, 4133980800, 5680281600, 5695920000]; // 2100-01-01, 2100-02-01, 2100-07-01, 2101-01-01, 2150-01-01, 2150-07-01 // 2150-01-01, 2150-07-01, 2399-01-01, 2399-07-01 UTC
    for (n, z) in zones.iter() { for t in ts.iter() {
        let o = time::OffsetDateTime::from_unix_timestamp(*t).unwrap().to_timezone(*z);
        println!("FAR {} {} {}", n, t, o.offset().whole_seconds());
    }}
}

fn main() {
    far();
    let t: i64 = 4118083200; // 2100-07-01T00:00:00Z, expected -14400 (EDT)
    let ny = timezones::db::america::NEW_YORK;
    let o = time::OffsetDateTime::from_unix_timestamp(t).unwrap().to_timezone(ny);
    println!("time-tz   NY 2100-07-01T00Z offset={}s (expected -14400)", o.offset().whole_seconds());

    let alm = timezones::db::asia::ALMATY;
    match datetime!(2004-10-31 1:59:59).assume_timezone(alm) {
        Ok(x) => println!("time-tz Almaty 2004-10-31 01:59:59 -> Ok({})  (expected unique 1099162799)", x.unix_timestamp()),
        Err(OffsetError::Ambiguous(a, b)) => println!("time-tz Almaty 2004-10-31 01:59:59 -> Ambiguous({}, {})  (expected unique 1099162799)", a.unix_timestamp(), b.unix_timestamp()),
        Err(OffsetError::Undefined) => println!("time-tz Almaty 2004-10-31 01:59:59 -> Undefined"),
    }
    let bis = timezones::db::africa::BISSAU;
    let b = time::OffsetDateTime::from_unix_timestamp(-1830380400).unwrap().to_timezone(bis);
    println!("time-tz Bissau 1912-01-01T01:00:00Z offset={}s (expected -3600)", b.offset().whole_seconds());
}
