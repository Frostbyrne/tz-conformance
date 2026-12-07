// Howard Hinnant date/tz.h harness.
//   USE_OS_TZDB=1 build ("cpp-date-os"):   reads compiled TZif files. Directory:
//       $TZ_CONFORMANCE_ZONEINFO if set (via a 3-line patch to discover_tz_dir()
//       applied by build.sh), else /usr/share/zoneinfo.
//   USE_OS_TZDB=0 build ("cpp-date-text"): parses tzdata *source* text with
//       date's own rule engine. Directory: $TZ_CONFORMANCE_TZDATA_SRC, else
//       dirname($TZ_CONFORMANCE_ZONEINFO)/src (the tzdb/<ver>/ layout), via
//       date::set_install(). No download (HAS_REMOTE_API=0, AUTO_DOWNLOAD=0).
#include "date/tz.h"
#define TZC_NS date
#if USE_OS_TZDB
#define TZC_NO_LINKS 1  // OS mode: every TZif file (incl. links) is a zone
#endif
#include "chrono_like.hpp"
#include <sys/stat.h>

#ifndef TZC_DATE_SHA
#define TZC_DATE_SHA "unknown"
#endif

namespace {
[[maybe_unused]] bool exists(const std::string& p) { struct stat sb; return ::stat(p.c_str(), &sb) == 0; }

struct DateBackend : tzc::ChronoLike {
  bool inited = false;
  std::string init_err;
  void init() {
    if (inited) return;
    inited = true;
#if !USE_OS_TZDB
    std::string src;
    if (const char* e = std::getenv("TZ_CONFORMANCE_TZDATA_SRC"); e && *e) src = e;
    else {
      std::string zi = tzc::zoneinfo_env();
      if (!zi.empty()) {
        while (zi.size() > 1 && zi.back() == '/') zi.pop_back();
        auto p = zi.rfind('/');
        std::string cand = (p == std::string::npos ? std::string(".") : zi.substr(0, p)) + "/src";
        if (exists(cand + "/northamerica")) src = cand;
      }
    }
    if (src.empty()) { init_err = "no tzdata source dir (set TZ_CONFORMANCE_TZDATA_SRC or TZ_CONFORMANCE_ZONEINFO with ../src)"; return; }
    date::set_install(src);
#endif
  }
  const date::tzdb& db() override {
    init();
    if (!init_err.empty()) throw std::runtime_error(init_err);
    return date::get_tzdb();
  }
  std::pair<std::optional<std::string>, std::string> version() override {
    std::string impl = std::string("HowardHinnant/date ") + TZC_DATE_SHA +
#if USE_OS_TZDB
        " USE_OS_TZDB=1 (TZif)";
#else
        " USE_OS_TZDB=0 (tzdata text)";
#endif
    try {
      std::string v = db().version;
      if (v.empty() || v == "unknown") return {std::nullopt, impl};
      return {v, impl};
    } catch (const std::exception&) { return {std::nullopt, impl}; }
  }
};
}  // namespace

int main() { DateBackend be; return tzc::run(be); }
