// time-tz develop @3e522709c6 (3.0.0-rc): same three checks as findings/repro/rust (public API only).
use time_tz::{PrimitiveDateTimeExt, ToTimezone, OffsetError, timezones};
use time::macros::datetime;

fn main() {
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
