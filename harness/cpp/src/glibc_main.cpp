// glibc harness: localtime_r / mktime with TZ=":<dir>/<zone>".
// <dir> = $TZ_CONFORMANCE_ZONEINFO if set, else /usr/share/zoneinfo.
// glibc reads the TZif file itself (64-bit data + POSIX footer).
#include "common.hpp"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <ctime>
#include <climits>
#include <dirent.h>
#include <fstream>
#include <gnu/libc-version.h>
#include <sys/stat.h>

namespace {
std::string zdir() {
  std::string d = tzc::zoneinfo_env();
  if (d.empty()) d = "/usr/share/zoneinfo";
  while (d.size() > 1 && d.back() == '/') d.pop_back();
  return d;
}
bool is_tzif(const std::string& p) {
  std::ifstream in(p, std::ios::binary); char m[4] = {};
  in.read(m, 4);
  return in.gcount() == 4 && std::memcmp(m, "TZif", 4) == 0;
}

struct GlibcBackend : tzc::Backend {
  std::string cur;
  void use_zone(const std::string& zone) {
    if (zone.empty() || zone[0] == '/' || zone.find("..") != std::string::npos)
      throw std::runtime_error("harness: bad zone name");
    std::string path = zdir() + "/" + zone;
    if (!is_tzif(path)) throw std::runtime_error("harness: no TZif file " + path);
    if (path != cur) {
      std::string v = ":" + path;
      ::setenv("TZ", v.c_str(), 1);
      ::tzset();  // localtime_r is not required to re-read TZ
      cur = path;
    }
  }
  std::pair<std::optional<std::string>, std::string> version() override {
    // glibc has no tzdata-version API; report what the directory it reads says.
    std::string d = zdir(), v;
    { std::ifstream in(d + "/tzdata.zi"); std::string a, b; in >> a >> b >> v; if (a != "#" || b != "version") v.clear(); }
    if (v.empty()) { std::ifstream in(d + "/version"); in >> v; }
    if (v.empty()) { std::ifstream in(d + "/+VERSION"); in >> v; }
    std::string impl = std::string("glibc ") + gnu_get_libc_version() + " localtime_r/mktime (TZif from " + d + ")";
    if (v.empty()) return {std::nullopt, impl};
    return {v, impl};
  }
  std::vector<std::string> zones() override {
    std::string root = zdir();
    std::vector<std::string> out, stack{""};
    while (!stack.empty()) {
      std::string rel = stack.back(); stack.pop_back();
      std::string abs = rel.empty() ? root : root + "/" + rel;
      DIR* dp = ::opendir(abs.c_str());
      if (!dp) continue;
      while (dirent* e = ::readdir(dp)) {
        std::string n = e->d_name;
        if (n.empty() || n[0] == '.') continue;
        std::string r = rel.empty() ? n : rel + "/" + n;
        if (rel.empty() && (n == "posix" || n == "right" || n == "posixrules" || n == "localtime")) continue;
        struct stat sb;
        if (::stat((root + "/" + r).c_str(), &sb) != 0) continue;
        if (S_ISDIR(sb.st_mode)) stack.push_back(r);
        else if (S_ISREG(sb.st_mode) && is_tzif(root + "/" + r)) out.push_back(r);
      }
      ::closedir(dp);
    }
    std::sort(out.begin(), out.end());
    return out;
  }
  void u2l(const std::string& zone, const std::vector<tzc::TItem>& ts, std::vector<tzc::U2L>& out) override {
    use_zone(zone);
    for (size_t k = 0; k < ts.size(); ++k) {
      auto& r = out[k];
      if (!ts[k].ok) { r.err = ts[k].err; continue; }
      time_t t = time_t(ts[k].t);
      struct tm tm{};
      errno = 0;
      if (!::localtime_r(&t, &tm)) { r.err = std::string("localtime_r: ") + std::strerror(errno); continue; }
      r.off = tm.tm_gmtoff;
      if (tm.tm_zone) r.abbr = std::string(tm.tm_zone);
      r.dst = tm.tm_isdst > 0;
    }
  }
  void l2u(const std::string& zone, const std::vector<tzc::LItem>& ls, std::vector<tzc::L2U>& out) override {
    use_zone(zone);
    for (size_t k = 0; k < ls.size(); ++k) {
      auto& r = out[k];
      if (!ls[k].ok) { r.def = tzc::Inst::E(ls[k].err); continue; }
      const auto& L = ls[k].l;
      auto fits = [](int64_t v) { return v >= INT_MIN && v <= INT_MAX; };
      if (!fits(L.y - 1900) || !fits(L.mo - 1) || !fits(L.d) || !fits(L.h) || !fits(L.mi) || !fits(L.s)) {
        r.def = tzc::Inst::E("harness: field does not fit in int"); continue;
      }
      struct tm tm{};
      tm.tm_year = int(L.y - 1900); tm.tm_mon = int(L.mo - 1); tm.tm_mday = int(L.d);
      tm.tm_hour = int(L.h); tm.tm_min = int(L.mi); tm.tm_sec = int(L.s);
      tm.tm_isdst = -1;  // ordinary "let the library decide" call
      errno = 0;
      time_t t = ::mktime(&tm);
      if (t == time_t(-1) && errno != 0) r.def = tzc::Inst::E(std::string("mktime: ") + std::strerror(errno));
      else r.def = tzc::Inst::V(int64_t(t));
      // mktime has no earlier/later disambiguation API -> keys omitted.
    }
  }
};
}  // namespace

int main() { GlibcBackend be; return tzc::run(be); }
