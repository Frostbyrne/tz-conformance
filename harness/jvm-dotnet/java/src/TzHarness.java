// tz-conformance harness for java.time (bundled tzdb.dat of the running JRE).
// Protocol: one JSON request per stdin line, one JSON response per stdout line.
// Source-compatible with Java 8 (compiled with --release 8) so the same class
// runs on both the vendored Temurin JDK and the system OpenJDK 8 JRE.
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.time.*;
import java.time.zone.*;
import java.util.*;

public class TzHarness {
    public static void main(String[] args) throws IOException {
        String implName = args.length > 0 ? args[0] : "java-time";
        BufferedReader in = new BufferedReader(new InputStreamReader(System.in, StandardCharsets.UTF_8));
        PrintStream out = new PrintStream(new BufferedOutputStream(new FileOutputStream(FileDescriptor.out), 1 << 16), false, "UTF-8");
        String line;
        while ((line = in.readLine()) != null) {
            if (line.trim().isEmpty()) continue;
            StringBuilder sb = new StringBuilder();
            try {
                Object req = new Json(line).parse();
                handle(implName, (Map<?, ?>) req, sb);
            } catch (Throwable e) {
                sb.setLength(0);
                sb.append("{\"error\":");
                str(sb, "err:" + e);
                sb.append('}');
            }
            out.print(sb);
            out.print('\n');
            out.flush();
        }
    }

    static void handle(String implName, Map<?, ?> req, StringBuilder sb) {
        String op = (String) req.get("op");
        if ("version".equals(op)) {
            String v = null;
            try {
                NavigableMap<String, ZoneRules> m = ZoneRulesProvider.getVersions("UTC");
                if (!m.isEmpty()) v = m.lastKey();
            } catch (Throwable ignored) { }
            sb.append("{\"tzdata\":");
            if (v == null) sb.append("null"); else str(sb, v);
            sb.append(",\"impl\":");
            str(sb, implName + " java.time " + System.getProperty("java.vendor") + " "
                    + System.getProperty("java.runtime.version", System.getProperty("java.version")));
            sb.append('}');
        } else if ("zones".equals(op)) {
            TreeSet<String> ids = new TreeSet<>(ZoneId.getAvailableZoneIds());
            sb.append("{\"zones\":[");
            boolean first = true;
            for (String id : ids) {
                if (!first) sb.append(',');
                first = false;
                str(sb, id);
            }
            sb.append("]}");
        } else if ("u2l".equals(op)) {
            String zone = (String) req.get("zone");
            List<?> ts = (List<?>) req.get("t");
            ZoneId zid = null;
            String zerr = null;
            try { zid = ZoneId.of(zone); } catch (Throwable e) { zerr = "err:" + e; }
            sb.append("{\"r\":[");
            for (int i = 0; i < ts.size(); i++) {
                if (i > 0) sb.append(',');
                if (zid == null) { str(sb, zerr); continue; }
                try {
                    long t = toLong(ts.get(i));
                    Instant inst = Instant.ofEpochSecond(t);
                    ZonedDateTime z = ZonedDateTime.ofInstant(inst, zid);
                    boolean dst = zid.getRules().isDaylightSavings(inst);
                    sb.append('[').append(z.getOffset().getTotalSeconds()).append(",null,").append(dst).append(']');
                } catch (Throwable e) {
                    str(sb, "err:" + e);
                }
            }
            sb.append("]}");
        } else if ("l2u".equals(op)) {
            String zone = (String) req.get("zone");
            List<?> ls = (List<?>) req.get("local");
            ZoneId zid = null;
            String zerr = null;
            try { zid = ZoneId.of(zone); } catch (Throwable e) { zerr = "err:" + e; }
            sb.append("{\"r\":[");
            for (int i = 0; i < ls.size(); i++) {
                if (i > 0) sb.append(',');
                if (zid == null) {
                    sb.append("{\"default\":"); str(sb, zerr);
                    sb.append(",\"earlier\":"); str(sb, zerr);
                    sb.append(",\"later\":"); str(sb, zerr);
                    sb.append('}');
                    continue;
                }
                ZonedDateTime z = null;
                String err = null;
                try {
                    List<?> f = (List<?>) ls.get(i);
                    LocalDateTime ldt = LocalDateTime.of(
                            toInt(f.get(0)), toInt(f.get(1)), toInt(f.get(2)),
                            toInt(f.get(3)), toInt(f.get(4)), toInt(f.get(5)));
                    z = ZonedDateTime.of(ldt, zid);
                } catch (Throwable e) {
                    err = "err:" + e;
                }
                sb.append("{\"default\":");
                if (z == null) str(sb, err); else sb.append(z.toEpochSecond());
                sb.append(",\"earlier\":");
                if (z == null) str(sb, err); else {
                    try { sb.append(z.withEarlierOffsetAtOverlap().toEpochSecond()); } catch (Throwable e) { str(sb, "err:" + e); }
                }
                sb.append(",\"later\":");
                if (z == null) str(sb, err); else {
                    try { sb.append(z.withLaterOffsetAtOverlap().toEpochSecond()); } catch (Throwable e) { str(sb, "err:" + e); }
                }
                sb.append('}');
            }
            sb.append("]}");
        } else {
            sb.append("{\"error\":");
            str(sb, "err:unknown op " + op);
            sb.append('}');
        }
    }

    static long toLong(Object o) {
        if (o instanceof Long) return (Long) o;
        if (o instanceof Double) {
            double d = (Double) o;
            if (d != Math.rint(d) || Double.isInfinite(d)) throw new IllegalArgumentException("non-integer " + d);
            return (long) d;
        }
        throw new IllegalArgumentException("not a number: " + o);
    }

    static int toInt(Object o) {
        return Math.toIntExact(toLong(o));
    }

    static void str(StringBuilder sb, String s) {
        sb.append('"');
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            switch (c) {
                case '"': sb.append("\\\""); break;
                case '\\': sb.append("\\\\"); break;
                case '\n': sb.append("\\n"); break;
                case '\r': sb.append("\\r"); break;
                case '\t': sb.append("\\t"); break;
                default:
                    if (c < 0x20) sb.append(String.format("\\u%04x", (int) c));
                    else sb.append(c);
            }
        }
        sb.append('"');
    }

    /** Minimal JSON parser: objects->LinkedHashMap, arrays->ArrayList, ints->Long, other numbers->Double. */
    static final class Json {
        final String s;
        int p;
        Json(String s) { this.s = s; }

        Object parse() {
            Object v = value();
            ws();
            if (p != s.length()) throw new IllegalArgumentException("trailing data at " + p);
            return v;
        }

        void ws() { while (p < s.length() && Character.isWhitespace(s.charAt(p))) p++; }

        Object value() {
            ws();
            if (p >= s.length()) throw new IllegalArgumentException("unexpected end");
            char c = s.charAt(p);
            if (c == '{') {
                p++;
                Map<String, Object> m = new LinkedHashMap<>();
                ws();
                if (s.charAt(p) == '}') { p++; return m; }
                while (true) {
                    ws();
                    String k = string();
                    ws();
                    expect(':');
                    m.put(k, value());
                    ws();
                    if (s.charAt(p) == ',') { p++; continue; }
                    expect('}');
                    return m;
                }
            }
            if (c == '[') {
                p++;
                List<Object> l = new ArrayList<>();
                ws();
                if (s.charAt(p) == ']') { p++; return l; }
                while (true) {
                    l.add(value());
                    ws();
                    if (s.charAt(p) == ',') { p++; continue; }
                    expect(']');
                    return l;
                }
            }
            if (c == '"') return string();
            if (s.startsWith("true", p)) { p += 4; return Boolean.TRUE; }
            if (s.startsWith("false", p)) { p += 5; return Boolean.FALSE; }
            if (s.startsWith("null", p)) { p += 4; return null; }
            int st = p;
            boolean isInt = true;
            while (p < s.length() && "+-0123456789.eE".indexOf(s.charAt(p)) >= 0) {
                char d = s.charAt(p);
                if (d == '.' || d == 'e' || d == 'E') isInt = false;
                p++;
            }
            String num = s.substring(st, p);
            if (num.isEmpty()) throw new IllegalArgumentException("bad token at " + st);
            if (isInt) {
                try { return Long.parseLong(num); } catch (NumberFormatException e) { return Double.parseDouble(num); }
            }
            return Double.parseDouble(num);
        }

        void expect(char c) {
            if (p >= s.length() || s.charAt(p) != c) throw new IllegalArgumentException("expected " + c + " at " + p);
            p++;
        }

        String string() {
            expect('"');
            StringBuilder b = new StringBuilder();
            while (true) {
                char c = s.charAt(p++);
                if (c == '"') return b.toString();
                if (c == '\\') {
                    char e = s.charAt(p++);
                    switch (e) {
                        case 'n': b.append('\n'); break;
                        case 't': b.append('\t'); break;
                        case 'r': b.append('\r'); break;
                        case 'b': b.append('\b'); break;
                        case 'f': b.append('\f'); break;
                        case 'u': b.append((char) Integer.parseInt(s.substring(p, p + 4), 16)); p += 4; break;
                        default: b.append(e);
                    }
                } else b.append(c);
            }
        }
    }
}
