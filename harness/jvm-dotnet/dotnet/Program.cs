// tz-conformance harness for .NET System.TimeZoneInfo and NodaTime.
// argv[0] selects the implementation:
//   dotnet-tzi     System.TimeZoneInfo (reads TZif from TZDIR, default /usr/share/zoneinfo)
//   nodatime-tzdb  NodaTime DateTimeZoneProviders.Tzdb (TZDB data embedded in NodaTime.dll)
//   nodatime-bcl   NodaTime DateTimeZoneProviders.Bcl (wraps TimeZoneInfo, so TZif via TZDIR)
// If TZ_CONFORMANCE_ZONEINFO is set, TZDIR is set to it before TimeZoneInfo is first touched.
using System.Text;
using System.Text.Json;
using NodaTime;
using NodaTime.TimeZones;

static class Harness
{
    static string Mode = "dotnet-tzi";
    static string ZoneDir = "/usr/share/zoneinfo/";
    static readonly DateTime Epoch = new DateTime(1970, 1, 1, 0, 0, 0, DateTimeKind.Utc);

    static int Main(string[] args)
    {
        if (args.Length > 0) Mode = args[0];
        if (Mode != "dotnet-tzi" && Mode != "nodatime-tzdb" && Mode != "nodatime-bcl")
        {
            Console.Error.WriteLine("unknown impl " + Mode);
            return 2;
        }
        var custom = Environment.GetEnvironmentVariable("TZ_CONFORMANCE_ZONEINFO");
        if (!string.IsNullOrEmpty(custom))
        {
            // .NET's Unix TimeZoneInfo reads the TZDIR environment variable (managed env copy).
            Environment.SetEnvironmentVariable("TZDIR", custom);
        }
        var tzdir = Environment.GetEnvironmentVariable("TZDIR");
        if (!string.IsNullOrEmpty(tzdir)) ZoneDir = tzdir.EndsWith('/') ? tzdir : tzdir + "/";

        var stdin = new StreamReader(Console.OpenStandardInput(), new UTF8Encoding(false));
        var stdout = Console.OpenStandardOutput();
        string line;
        while ((line = stdin.ReadLine()) != null)
        {
            if (string.IsNullOrWhiteSpace(line)) continue;
            var ms = new MemoryStream();
            try
            {
                using var doc = JsonDocument.Parse(line);
                using (var w = new Utf8JsonWriter(ms, new JsonWriterOptions { Encoder = System.Text.Encodings.Web.JavaScriptEncoder.UnsafeRelaxedJsonEscaping }))
                {
                    Handle(doc.RootElement, w);
                }
            }
            catch (Exception e)
            {
                ms = new MemoryStream();
                using var w = new Utf8JsonWriter(ms);
                w.WriteStartObject();
                w.WriteString("error", "err:" + e.GetType().Name + ": " + e.Message);
                w.WriteEndObject();
            }
            ms.WriteByte((byte)'\n');
            ms.Position = 0;
            ms.CopyTo(stdout);
            stdout.Flush();
        }
        return 0;
    }

    static string Err(Exception e) => "err:" + e.GetType().Name + ": " + e.Message;

    static void Handle(JsonElement req, Utf8JsonWriter w)
    {
        string op = req.GetProperty("op").GetString();
        w.WriteStartObject();
        switch (op)
        {
            case "version": Version(w); break;
            case "zones": Zones(w); break;
            case "u2l": U2L(req, w); break;
            case "l2u": L2U(req, w); break;
            default: w.WriteString("error", "err:unknown op " + op); break;
        }
        w.WriteEndObject();
    }

    static string SystemTzdataVersion()
    {
        try
        {
            var zi = Path.Combine(ZoneDir, "tzdata.zi");
            if (File.Exists(zi))
            {
                using var r = new StreamReader(zi);
                var first = r.ReadLine();
                if (first != null && first.StartsWith("# version ")) return first.Substring(10).Trim();
            }
            var vf = Path.Combine(ZoneDir, "+VERSION");
            if (File.Exists(vf)) return File.ReadAllText(vf).Trim();
        }
        catch { }
        return null;
    }

    static string NodaVer() =>
        typeof(DateTimeZoneProviders).Assembly.GetName().Version?.ToString(3) ?? "?";

    static void Version(Utf8JsonWriter w)
    {
        string rt = System.Runtime.InteropServices.RuntimeInformation.FrameworkDescription;
        switch (Mode)
        {
            case "dotnet-tzi":
                WriteNullable(w, "tzdata", SystemTzdataVersion());
                w.WriteString("impl", "dotnet-tzi System.TimeZoneInfo " + rt + " TZDIR=" + ZoneDir);
                break;
            case "nodatime-tzdb":
                w.WriteString("tzdata", TzdbDateTimeZoneSource.Default.TzdbVersion);
                w.WriteString("impl", "nodatime-tzdb NodaTime " + NodaVer() + " (" + TzdbDateTimeZoneSource.Default.VersionId + ") " + rt);
                break;
            case "nodatime-bcl":
                WriteNullable(w, "tzdata", SystemTzdataVersion());
                w.WriteString("impl", "nodatime-bcl NodaTime " + NodaVer() + " BclDateTimeZone over System.TimeZoneInfo " + rt + " TZDIR=" + ZoneDir);
                break;
        }
    }

    static void WriteNullable(Utf8JsonWriter w, string k, string v)
    {
        if (v == null) w.WriteNull(k); else w.WriteString(k, v);
    }

    static void Zones(Utf8JsonWriter w)
    {
        IEnumerable<string> ids;
        if (Mode == "nodatime-tzdb") ids = DateTimeZoneProviders.Tzdb.Ids;
        else if (Mode == "nodatime-bcl") ids = DateTimeZoneProviders.Bcl.Ids;
        else ids = TziLoadableZones();
        w.WriteStartArray("zones");
        foreach (var id in ids.OrderBy(x => x, StringComparer.Ordinal)) w.WriteStringValue(id);
        w.WriteEndArray();
    }

    // TimeZoneInfo.GetSystemTimeZones() on Linux only lists zone.tab entries (no links,
    // no Etc/*), yet FindSystemTimeZoneById loads any TZif file under TZDIR. Report every
    // TZif file under TZDIR (minus the posix/ and right/ mirror trees and the
    // localtime/posixrules aliases) that FindSystemTimeZoneById actually loads.
    static IEnumerable<string> TziLoadableZones()
    {
        var result = new List<string>();
        if (!Directory.Exists(ZoneDir)) return result;
        var root = Path.GetFullPath(ZoneDir);
        foreach (var f in Directory.EnumerateFiles(root, "*", SearchOption.AllDirectories))
        {
            var rel = Path.GetRelativePath(root, f).Replace('\\', '/');
            if (rel.StartsWith("posix/") || rel.StartsWith("right/") || rel == "localtime" || rel == "posixrules") continue;
            try
            {
                var buf = new byte[4];
                using (var fs = File.OpenRead(f)) { if (fs.Read(buf, 0, 4) != 4) continue; }
                if (buf[0] != 'T' || buf[1] != 'Z' || buf[2] != 'i' || buf[3] != 'f') continue;
                TimeZoneInfo.FindSystemTimeZoneById(rel);
                result.Add(rel);
            }
            catch { }
        }
        return result;
    }

    static readonly Dictionary<string, object> ZoneCache = new();

    static object LoadZone(string id)
    {
        if (ZoneCache.TryGetValue(id, out var z)) return z;
        try
        {
            if (Mode == "dotnet-tzi") z = TimeZoneInfo.FindSystemTimeZoneById(id);
            else if (Mode == "nodatime-tzdb") z = DateTimeZoneProviders.Tzdb[id];
            else z = DateTimeZoneProviders.Bcl[id];
        }
        catch (Exception e) { z = Err(e); }
        ZoneCache[id] = z;
        return z;
    }

    static void U2L(JsonElement req, Utf8JsonWriter w)
    {
        var zone = LoadZone(req.GetProperty("zone").GetString());
        w.WriteStartArray("r");
        foreach (var te in req.GetProperty("t").EnumerateArray())
        {
            if (zone is string zerr) { w.WriteStringValue(zerr); continue; }
            try
            {
                long t = te.GetInt64();
                if (zone is TimeZoneInfo tz)
                {
                    var dto = DateTimeOffset.FromUnixTimeSeconds(t);
                    var local = TimeZoneInfo.ConvertTime(dto, tz);
                    bool dst = tz.IsDaylightSavingTime(dto);
                    w.WriteStartArray();
                    w.WriteNumberValue((long)local.Offset.TotalSeconds);
                    w.WriteNullValue();
                    w.WriteBooleanValue(dst);
                    w.WriteEndArray();
                }
                else
                {
                    var dz = (DateTimeZone)zone;
                    var zdt = Instant.FromUnixTimeSeconds(t).InZone(dz);
                    var zi = zdt.GetZoneInterval();
                    w.WriteStartArray();
                    w.WriteNumberValue(zdt.Offset.Seconds);
                    if (zi.Name == null) w.WriteNullValue(); else w.WriteStringValue(zi.Name);
                    w.WriteBooleanValue(zi.Savings != Offset.Zero);
                    w.WriteEndArray();
                }
            }
            catch (Exception e) { w.WriteStringValue(Err(e)); }
        }
        w.WriteEndArray();
    }

    static long Unix(DateTime utc) => (long)Math.Floor((utc - Epoch).TotalSeconds);

    static void L2U(JsonElement req, Utf8JsonWriter w)
    {
        var zone = LoadZone(req.GetProperty("zone").GetString());
        w.WriteStartArray("r");
        foreach (var le in req.GetProperty("local").EnumerateArray())
        {
            w.WriteStartObject();
            if (zone is string zerr)
            {
                w.WriteString("default", zerr); w.WriteString("earlier", zerr); w.WriteString("later", zerr);
                w.WriteEndObject();
                continue;
            }
            int[] f;
            try
            {
                f = le.EnumerateArray().Select(x => checked((int)x.GetInt64())).ToArray();
                if (f.Length != 6) throw new ArgumentException("need 6 fields");
            }
            catch (Exception e)
            {
                var s = Err(e);
                w.WriteString("default", s); w.WriteString("earlier", s); w.WriteString("later", s);
                w.WriteEndObject();
                continue;
            }
            if (zone is TimeZoneInfo tz) TziL2U(tz, f, w); else NodaL2U((DateTimeZone)zone, f, w);
            w.WriteEndObject();
        }
        w.WriteEndArray();
    }

    static void TziL2U(TimeZoneInfo tz, int[] f, Utf8JsonWriter w)
    {
        DateTime dt;
        try { dt = new DateTime(f[0], f[1], f[2], f[3], f[4], f[5], DateTimeKind.Unspecified); }
        catch (Exception e)
        {
            var s = Err(e);
            w.WriteString("default", s); w.WriteString("earlier", s); w.WriteString("later", s);
            return;
        }
        // default: the ordinary API. Throws ArgumentException for invalid (gap) times;
        // for ambiguous times it uses the zone's standard offset.
        try { w.WriteNumber("default", Unix(TimeZoneInfo.ConvertTimeToUtc(dt, tz))); }
        catch (Exception e) { w.WriteString("default", Err(e)); }
        // earlier/later: IsAmbiguousTime + GetAmbiguousTimeOffsets (larger offset = earlier instant).
        object earlier, later;
        try
        {
            if (tz.IsInvalidTime(dt))
            {
                earlier = later = "err:IsInvalidTime";
            }
            else if (tz.IsAmbiguousTime(dt))
            {
                var offs = tz.GetAmbiguousTimeOffsets(dt);
                earlier = Unix(DateTime.SpecifyKind(dt - offs.Max(), DateTimeKind.Utc));
                later = Unix(DateTime.SpecifyKind(dt - offs.Min(), DateTimeKind.Utc));
            }
            else
            {
                earlier = later = Unix(DateTime.SpecifyKind(dt - tz.GetUtcOffset(dt), DateTimeKind.Utc));
            }
        }
        catch (Exception e) { earlier = later = Err(e); }
        WriteVal(w, "earlier", earlier);
        WriteVal(w, "later", later);
    }

    static void WriteVal(Utf8JsonWriter w, string k, object v)
    {
        if (v is long l) w.WriteNumber(k, l); else w.WriteString(k, (string)v);
    }

    static void NodaL2U(DateTimeZone dz, int[] f, Utf8JsonWriter w)
    {
        LocalDateTime ldt;
        try { ldt = new LocalDateTime(f[0], f[1], f[2], f[3], f[4], f[5]); }
        catch (Exception e)
        {
            var s = Err(e);
            w.WriteString("default", s); w.WriteString("earlier", s); w.WriteString("later", s);
            return;
        }
        // default: DateTimeZone.AtLeniently (== LocalDateTime.InZoneLeniently):
        // ambiguous -> earlier, skipped -> shifted forward by the gap length.
        try { w.WriteNumber("default", dz.AtLeniently(ldt).ToInstant().ToUnixTimeSeconds()); }
        catch (Exception e) { w.WriteString("default", Err(e)); }
        // earlier/later: ZoneLocalMapping.First()/Last() (throw SkippedTimeException in a gap).
        ZoneLocalMapping m;
        try { m = dz.MapLocal(ldt); }
        catch (Exception e)
        {
            var s = Err(e);
            w.WriteString("earlier", s); w.WriteString("later", s);
            return;
        }
        try { w.WriteNumber("earlier", m.First().ToInstant().ToUnixTimeSeconds()); }
        catch (Exception e) { w.WriteString("earlier", Err(e)); }
        try { w.WriteNumber("later", m.Last().ToInstant().ToUnixTimeSeconds()); }
        catch (Exception e) { w.WriteString("later", Err(e)); }
    }
}
