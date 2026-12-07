// .NET TimeZoneInfo on Linux (TZif). Run: TZDIR=<zoneinfo dir>/ dotnet run
using System;
Console.WriteLine($".NET {Environment.Version} TZDIR={Environment.GetEnvironmentVariable("TZDIR") ?? "/usr/share/zoneinfo"}");
TimeZoneInfo Z(string id) => TimeZoneInfo.FindSystemTimeZoneById(id);
void Local(string id, DateTime local) {
    var tz = Z(id); string conv;
    try { conv = TimeZoneInfo.ConvertTimeToUtc(local, tz).ToString("o"); } catch (Exception e) { conv = e.GetType().Name; }
    Console.WriteLine($"{id} {local:yyyy-MM-dd HH:mm} IsInvalidTime={tz.IsInvalidTime(local)} ConvertTimeToUtc={conv}");
}
void Utc(string id, string utc) {
    var t = DateTimeOffset.Parse(utc);
    Console.WriteLine($"{id} {utc} offset={Z(id).GetUtcOffset(t)}");
}
// (A) existing wall times reported invalid (UTC offset unchanged at these transitions)
Local("America/Indiana/Knox", new DateTime(2006, 4, 2, 2, 30, 0));   // expected valid -> 2006-04-02T07:30:00Z
Local("America/Anguilla",     new DateTime(1945, 8, 14, 20, 0, 0));  // expected valid -> 1945-08-15T00:00:00Z
// (B) historical gaps not detected in zones whose standard offset later changed (KNOWN dotnet/runtime#114476)
Local("America/Vancouver",    new DateTime(2025, 3, 9, 2, 30, 0));   // expected IsInvalidTime=True
// (C) TZ-string transitions with hour outside 0..24 land on the wrong day (KNOWN dotnet/runtime#14966/#138727)
Utc("Africa/Cairo", "2038-10-28T09:00:00Z");                         // expected +03:00 (EEST until 2038-10-28T21:00Z = Thu 24:00 local)
// (D) LMT offsets bent to whole minutes (by design)
Utc("Asia/Kolkata", "1874-12-07T00:00:00Z");                         // expected +05:21:10
