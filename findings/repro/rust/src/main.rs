// chrono-tz 0.10.4 and time-tz 2.0.0 repros (public API only).
use chrono::{Offset, TimeZone};
use time_tz::{OffsetDateTimeExt, PrimitiveDateTimeExt, OffsetResult, timezones};
use time::macros::datetime;

fn main() {
    // (1) no DST from 2100 on, America/New_York
    let t: i64 = 4118083200; // 2100-07-01T00:00:00Z, expected -14400 (EDT)
    let c = chrono_tz::America::New_York.timestamp_opt(t, 0).unwrap();
    println!("chrono-tz NY 2100-07-01T00Z offset={}s (expected -14400)", c.offset().fix().local_minus_utc());
    let ny = timezones::db::america::NEW_YORK;
    let o = time::OffsetDateTime::from_unix_timestamp(t).unwrap().to_timezone(ny);
    println!("time-tz   NY 2100-07-01T00Z offset={}s (expected -14400)", o.offset().whole_seconds());

    // (2) time-tz only: transitions whose UNTIL/AT has an 's'/'u' suffix are misplaced
    let alm = timezones::db::asia::ALMATY;
    match datetime!(2004-10-31 1:59:59).assume_timezone(alm) {
        OffsetResult::Some(x) => println!("time-tz Almaty 2004-10-31 01:59:59 -> Some({})", x.unix_timestamp()),
        OffsetResult::Ambiguous(a, b) => println!("time-tz Almaty 2004-10-31 01:59:59 -> Ambiguous({}, {})  (expected unique 1099162799)", a.unix_timestamp(), b.unix_timestamp()),
        OffsetResult::None => println!("time-tz Almaty 2004-10-31 01:59:59 -> None"),
    }
    let bis = timezones::db::africa::BISSAU;
    let b = time::OffsetDateTime::from_unix_timestamp(-1830380400).unwrap().to_timezone(bis);
    println!("time-tz Bissau 1912-01-01T01:00:00Z offset={}s (expected -3600)", b.offset().whole_seconds());
}
