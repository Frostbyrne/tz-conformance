// Shared JSON-lines protocol plumbing for the C++ tz-conformance harnesses.
// Minimal self-contained JSON reader/writer (no third-party dependency).
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace tzc {

struct JVal;
using JArr = std::vector<JVal>;
using JObj = std::map<std::string, JVal>;
struct JVal {
  enum Kind { Null, Bool, Int, Dbl, Str, Arr, Obj } kind = Null;
  bool b = false;
  int64_t i = 0;     // valid when kind==Int
  double d = 0;      // valid when kind==Int or Dbl
  std::string s;
  std::shared_ptr<JArr> a;
  std::shared_ptr<JObj> o;
  const JVal* get(const std::string& k) const {
    if (kind != Obj) return nullptr;
    auto it = o->find(k);
    return it == o->end() ? nullptr : &it->second;
  }
};

class Parser {
  const std::string& t; size_t p = 0;
  [[noreturn]] void fail(const char* m) { throw std::runtime_error(std::string("json: ") + m); }
  void ws() { while (p < t.size() && (t[p]==' '||t[p]=='\t'||t[p]=='\r'||t[p]=='\n')) ++p; }
  static void put_utf8(std::string& o, uint32_t c) {
    if (c < 0x80) o += char(c);
    else if (c < 0x800) { o += char(0xC0|(c>>6)); o += char(0x80|(c&63)); }
    else if (c < 0x10000) { o += char(0xE0|(c>>12)); o += char(0x80|((c>>6)&63)); o += char(0x80|(c&63)); }
    else { o += char(0xF0|(c>>18)); o += char(0x80|((c>>12)&63)); o += char(0x80|((c>>6)&63)); o += char(0x80|(c&63)); }
  }
  uint32_t hex4() {
    if (p + 4 > t.size()) fail("bad \\u");
    uint32_t v = 0;
    for (int k = 0; k < 4; ++k) {
      char c = t[p++]; v <<= 4;
      if (c>='0'&&c<='9') v |= c-'0'; else if (c>='a'&&c<='f') v |= c-'a'+10;
      else if (c>='A'&&c<='F') v |= c-'A'+10; else fail("bad hex");
    }
    return v;
  }
  std::string str() {
    if (t[p] != '"') fail("expected string");
    ++p; std::string o;
    while (true) {
      if (p >= t.size()) fail("unterminated string");
      char c = t[p++];
      if (c == '"') break;
      if (c != '\\') { o += c; continue; }
      if (p >= t.size()) fail("bad escape");
      char e = t[p++];
      switch (e) {
        case '"': o += '"'; break; case '\\': o += '\\'; break; case '/': o += '/'; break;
        case 'b': o += '\b'; break; case 'f': o += '\f'; break; case 'n': o += '\n'; break;
        case 'r': o += '\r'; break; case 't': o += '\t'; break;
        case 'u': {
          uint32_t c1 = hex4();
          if (c1 >= 0xD800 && c1 < 0xDC00 && p + 1 < t.size() && t[p]=='\\' && t[p+1]=='u') {
            p += 2; uint32_t c2 = hex4();
            c1 = 0x10000 + ((c1 - 0xD800) << 10) + (c2 - 0xDC00);
          }
          put_utf8(o, c1); break;
        }
        default: fail("bad escape");
      }
    }
    return o;
  }
  JVal num() {
    size_t s = p;
    if (t[p]=='-') ++p;
    bool isint = true;
    while (p < t.size() && ((t[p]>='0'&&t[p]<='9')||t[p]=='.'||t[p]=='e'||t[p]=='E'||t[p]=='+'||t[p]=='-')) {
      if (t[p]=='.'||t[p]=='e'||t[p]=='E') isint = false;
      ++p;
    }
    std::string n = t.substr(s, p - s);
    if (n.empty() || n == "-") fail("bad number");
    JVal v;
    if (isint) {
      errno = 0; char* end;
      long long x = std::strtoll(n.c_str(), &end, 10);
      if (errno == 0 && *end == 0) { v.kind = JVal::Int; v.i = x; v.d = double(x); return v; }
    }
    v.kind = JVal::Dbl; v.d = std::strtod(n.c_str(), nullptr);
    // integral doubles in int64 range (e.g. 1e9) are treated as integers
    if (std::isfinite(v.d) && v.d == std::floor(v.d) && std::fabs(v.d) < 9.2e18) { v.kind = JVal::Int; v.i = int64_t(v.d); }
    return v;
  }
  JVal val() {
    ws(); if (p >= t.size()) fail("unexpected end");
    JVal v; char c = t[p];
    if (c == '{') {
      ++p; v.kind = JVal::Obj; v.o = std::make_shared<JObj>(); ws();
      if (p < t.size() && t[p]=='}') { ++p; return v; }
      while (true) {
        ws(); std::string k = str(); ws();
        if (p >= t.size() || t[p] != ':') fail("expected :");
        ++p;
        (*v.o)[k] = val(); ws();
        if (p < t.size() && t[p]==',') { ++p; continue; }
        if (p < t.size() && t[p]=='}') { ++p; return v; }
        fail("expected , or }");
      }
    }
    if (c == '[') {
      ++p; v.kind = JVal::Arr; v.a = std::make_shared<JArr>(); ws();
      if (p < t.size() && t[p]==']') { ++p; return v; }
      while (true) {
        v.a->push_back(val()); ws();
        if (p < t.size() && t[p]==',') { ++p; continue; }
        if (p < t.size() && t[p]==']') { ++p; return v; }
        fail("expected , or ]");
      }
    }
    if (c == '"') { v.kind = JVal::Str; v.s = str(); return v; }
    if (t.compare(p, 4, "true") == 0) { p += 4; v.kind = JVal::Bool; v.b = true; return v; }
    if (t.compare(p, 5, "false") == 0) { p += 5; v.kind = JVal::Bool; return v; }
    if (t.compare(p, 4, "null") == 0) { p += 4; return v; }
    return num();
  }
 public:
  explicit Parser(const std::string& s) : t(s) {}
  JVal parse() { JVal v = val(); ws(); if (p != t.size()) fail("trailing data"); return v; }
};

inline std::string jstr(const std::string& s) {
  std::string o = "\"";
  for (unsigned char c : s) {
    switch (c) {
      case '"': o += "\\\""; break; case '\\': o += "\\\\"; break;
      case '\n': o += "\\n"; break; case '\r': o += "\\r"; break; case '\t': o += "\\t"; break;
      default:
        if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += char(c);
    }
  }
  return o + "\"";
}
inline std::string jerr(const std::string& m) { return jstr("err:" + m); }
inline std::string jopt(const std::optional<std::string>& s) { return s ? jstr(*s) : "null"; }
inline std::string jbool(std::optional<bool> b) { return b ? (*b ? "true" : "false") : "null"; }

// One u2l answer: [offset, abbr|null, isdst|null]  or an "err:" string.
struct U2L {
  std::optional<std::string> err;
  int64_t off = 0;
  std::optional<std::string> abbr;
  std::optional<bool> dst;
  std::string json() const {
    if (err) return jerr(*err);
    return "[" + std::to_string(off) + "," + jopt(abbr) + "," + jbool(dst) + "]";
  }
};
// One l2u slot: integer seconds or an error.
struct Inst {
  std::optional<std::string> err; int64_t t = 0;
  std::string json() const { return err ? jerr(*err) : std::to_string(t); }
  static Inst E(std::string m) { Inst r; r.err = std::move(m); return r; }
  static Inst V(int64_t v) { Inst r; r.t = v; return r; }
};
struct L2U {
  Inst def; std::optional<Inst> earlier, later;
  std::string json() const {
    std::string s = "{\"default\":" + def.json();
    if (earlier) s += ",\"earlier\":" + earlier->json();
    if (later) s += ",\"later\":" + later->json();
    return s + "}";
  }
};
struct Local { int64_t y, mo, d, h, mi, s; };

// Request item wrappers: either a valid value or a per-entry error message.
struct TItem { bool ok; int64_t t; std::string err; };
struct LItem { bool ok; Local l; std::string err; };

struct Backend {
  virtual ~Backend() = default;
  // returns {tzdata version or nullopt, impl string}
  virtual std::pair<std::optional<std::string>, std::string> version() = 0;
  virtual std::vector<std::string> zones() = 0;
  // Called once per request; may throw (-> every entry gets the error).
  virtual void u2l(const std::string& zone, const std::vector<TItem>& ts, std::vector<U2L>& out) = 0;
  virtual void l2u(const std::string& zone, const std::vector<LItem>& ls, std::vector<L2U>& out) = 0;
};

inline std::string zoneinfo_env() {
  const char* e = std::getenv("TZ_CONFORMANCE_ZONEINFO");
  return (e && *e) ? std::string(e) : std::string();
}

inline std::string handle(Backend& be, const std::string& line) {
  JVal req;
  try { req = Parser(line).parse(); } catch (const std::exception& e) { return "{\"error\":" + jstr(e.what()) + "}"; }
  const JVal* op = req.get("op");
  if (!op || op->kind != JVal::Str) return "{\"error\":\"missing op\"}";
  try {
    if (op->s == "version") {
      auto v = be.version();
      return "{\"tzdata\":" + jopt(v.first) + ",\"impl\":" + jstr(v.second) + "}";
    }
    if (op->s == "zones") {
      auto zs = be.zones();
      std::string o = "{\"zones\":[";
      for (size_t k = 0; k < zs.size(); ++k) { if (k) o += ","; o += jstr(zs[k]); }
      return o + "]}";
    }
    const JVal* z = req.get("zone");
    std::string zone = (z && z->kind == JVal::Str) ? z->s : std::string();
    if (op->s == "u2l") {
      const JVal* t = req.get("t");
      if (!t || t->kind != JVal::Arr) return "{\"error\":\"missing t\"}";
      std::vector<TItem> ts;
      for (auto& v : *t->a) {
        if (v.kind == JVal::Int) ts.push_back({true, v.i, ""});
        else ts.push_back({false, 0, v.kind == JVal::Dbl ? "t not an int64 integer" : "t not a number"});
      }
      std::vector<U2L> out(ts.size());
      try { be.u2l(zone, ts, out); }
      catch (const std::exception& e) { for (auto& r : out) { r = U2L(); r.err = e.what(); } }
      catch (...) { for (auto& r : out) { r = U2L(); r.err = "unknown exception"; } }
      std::string o = "{\"r\":[";
      for (size_t k = 0; k < out.size(); ++k) { if (k) o += ","; o += out[k].json(); }
      return o + "]}";
    }
    if (op->s == "l2u") {
      const JVal* l = req.get("local");
      if (!l || l->kind != JVal::Arr) return "{\"error\":\"missing local\"}";
      std::vector<LItem> ls;
      for (auto& v : *l->a) {
        LItem it{false, {}, "local must be [y,mo,d,h,mi,s] integers"};
        if (v.kind == JVal::Arr && v.a->size() == 6) {
          bool ok = true; int64_t f[6];
          for (int k = 0; k < 6; ++k) { auto& e = (*v.a)[k]; if (e.kind != JVal::Int) ok = false; else f[k] = e.i; }
          if (ok) it = LItem{true, {f[0], f[1], f[2], f[3], f[4], f[5]}, ""};
        }
        ls.push_back(it);
      }
      std::vector<L2U> out(ls.size());
      try { be.l2u(zone, ls, out); }
      catch (const std::exception& e) { for (auto& r : out) r = L2U{Inst::E(e.what()), {}, {}}; }
      catch (...) { for (auto& r : out) r = L2U{Inst::E("unknown exception"), {}, {}}; }
      std::string o = "{\"r\":[";
      for (size_t k = 0; k < out.size(); ++k) { if (k) o += ","; o += out[k].json(); }
      return o + "]}";
    }
    return "{\"error\":" + jstr("unknown op " + op->s) + "}";
  } catch (const std::exception& e) {
    return "{\"error\":" + jstr(e.what()) + "}";
  } catch (...) {
    return "{\"error\":\"unknown exception\"}";
  }
}

inline int run(Backend& be) {
  std::ios::sync_with_stdio(false);
  std::string line;
  while (std::getline(std::cin, line)) {
    if (line.find_first_not_of(" \t\r") == std::string::npos) continue;
    std::string o = handle(be, line);
    std::fwrite(o.data(), 1, o.size(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
  }
  return 0;
}

}  // namespace tzc
