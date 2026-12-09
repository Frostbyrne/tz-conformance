// time-tz develop @dbe77af (posix-tz): far-future offsets for southern and northern DST zones,
// plus regression checks for the earlier fixed items (Almaty UNTIL suffix, Bissau, New York 2100).
use time_tz::{PrimitiveDateTimeExt, ToTimezone, OffsetError, timezones};
use time::macros::datetime;

fn main() {
    let zones = ["Australia/Sydney","Australia/Melbourne","Australia/Lord_Howe","Pacific/Auckland","America/Santiago","Europe/London","America/Sao_Paulo","Australia/Hobart","Australia/Adelaide","Pacific/Chatham","America/Asuncion","Pacific/Norfolk","America/New_York"];
    let ts: [i64; 6] = [4102444800, 4105123200, 4118083200, 4133980800, 5680281600, 5695920000];
    for n in zones.iter() {
        let z = timezones::get_by_name(n).expect("zone");
        for t in ts.iter() {
            let o = time::OffsetDateTime::from_unix_timestamp(*t).unwrap().to_timezone(z);
            println!("{} {} {}", n, t, o.offset().whole_seconds());
        }
    }
    let alm = timezones::get_by_name("Asia/Almaty").unwrap();
    match datetime!(2004-10-31 1:59:59).assume_timezone(alm) {
        Ok(x) => println!("REG Almaty {} (expect 1099162799)", x.unix_timestamp()),
        Err(OffsetError::Ambiguous(a, b)) => println!("REG Almaty Ambiguous({}, {})", a.unix_timestamp(), b.unix_timestamp()),
        Err(OffsetError::Undefined) => println!("REG Almaty Undefined"),
    }
    let bis = timezones::get_by_name("Africa/Bissau").unwrap();
    let b = time::OffsetDateTime::from_unix_timestamp(-1830380400).unwrap().to_timezone(bis);
    println!("REG Bissau {} (expect -3600)", b.offset().whole_seconds());
}
