// ICU4C harness. ICU uses its own bundled, precompiled tz data (zoneinfo64.res
// inside libicudata); it never reads TZif. The only override is
// ICU_TIMEZONE_FILES_DIR pointing at ICU-format .res files, which we do not
// have, so TZ_CONFORMANCE_ZONEINFO is ignored.
//  u2l: TimeZone::getOffset(UDate, local=false, raw, dst). ICU exposes no tzdb
//       abbreviation (only CLDR display names), so abbr = null; isdst = dst!=0.
//  l2u: GregorianCalendar (proleptic: Gregorian change moved to -inf so it
//       matches the tz model), lenient, fields set with UCAL_EXTENDED_YEAR.
//       default = ICU defaults (repeated LAST, skipped LAST -- both LAST per ICU docs)
//       earlier = repeated FIRST + skipped FIRST; later = repeated LAST + skipped LAST
#include "common.hpp"
#include <cmath>
#include <limits>
#include <unicode/locid.h>
#include <unicode/basictz.h>
#include <unicode/gregocal.h>
#include <unicode/strenum.h>
#include <unicode/timezone.h>
#include <unicode/uversion.h>

using namespace icu;

namespace {
std::string u8(const UnicodeString& s) { std::string o; s.toUTF8String(o); return o; }

struct IcuBackend : tzc::Backend {
  std::pair<std::optional<std::string>, std::string> version() override {
    UErrorCode st = U_ZERO_ERROR;
    const char* v = TimeZone::getTZDataVersion(st);
    std::string impl = std::string("ICU4C ") + U_ICU_VERSION + " (bundled tz data)";
    if (U_FAILURE(st) || !v) return {std::nullopt, impl};
    return {std::string(v), impl};
  }
  std::vector<std::string> zones() override {
    UErrorCode st = U_ZERO_ERROR;
    std::unique_ptr<StringEnumeration> en(TimeZone::createEnumeration(st));
    if (U_FAILURE(st)) throw std::runtime_error(u_errorName(st));
    std::vector<std::string> out;
    while (const UnicodeString* s = en->snext(st)) { if (U_FAILURE(st)) break; out.push_back(u8(*s)); }
    return out;
  }
  std::unique_ptr<TimeZone> load(const std::string& zone) {
    std::unique_ptr<TimeZone> tz(TimeZone::createTimeZone(UnicodeString::fromUTF8(zone)));
    UnicodeString id; tz->getID(id);
    // ICU silently returns "Etc/Unknown" (UTC) for unknown IDs.
    if (u8(id) == "Etc/Unknown" && zone != "Etc/Unknown") throw std::runtime_error("unknown zone (ICU returned Etc/Unknown)");
    return tz;
  }
  void u2l(const std::string& zone, const std::vector<tzc::TItem>& ts, std::vector<tzc::U2L>& out) override {
    auto tz = load(zone);
    for (size_t k = 0; k < ts.size(); ++k) {
      auto& r = out[k];
      if (!ts[k].ok) { r.err = ts[k].err; continue; }
      UErrorCode st = U_ZERO_ERROR;
      int32_t raw = 0, dst = 0;
      tz->getOffset(double(ts[k].t) * 1000.0, false, raw, dst, st);
      if (U_FAILURE(st)) { r.err = u_errorName(st); continue; }
      int64_t ms = int64_t(raw) + dst;
      r.off = ms / 1000;  // ICU offsets are whole seconds in practice
      r.abbr = std::nullopt;
      r.dst = dst != 0;
    }
  }
  static std::unique_ptr<GregorianCalendar> mkcal(const TimeZone& tz, bool set_opts, UCalendarWallTimeOption rep, UCalendarWallTimeOption skip) {
    UErrorCode st = U_ZERO_ERROR;
    auto cal = std::make_unique<GregorianCalendar>(tz, Locale::getRoot(), st);
    if (U_FAILURE(st)) throw std::runtime_error(std::string("GregorianCalendar: ") + u_errorName(st));
    cal->setGregorianChange(-std::numeric_limits<double>::max(), st);
    if (U_FAILURE(st)) throw std::runtime_error(std::string("setGregorianChange: ") + u_errorName(st));
    if (set_opts) { cal->setRepeatedWallTimeOption(rep); cal->setSkippedWallTimeOption(skip); }
    return cal;
  }
  static tzc::Inst conv(GregorianCalendar& cal, const tzc::Local& L) {
    UErrorCode st = U_ZERO_ERROR;
    cal.clear();
    cal.set(UCAL_EXTENDED_YEAR, int32_t(L.y));
    cal.set(UCAL_MONTH, int32_t(L.mo - 1));
    cal.set(UCAL_DATE, int32_t(L.d));
    cal.set(UCAL_HOUR_OF_DAY, int32_t(L.h));
    cal.set(UCAL_MINUTE, int32_t(L.mi));
    cal.set(UCAL_SECOND, int32_t(L.s));
    UDate ms = cal.getTime(st);
    if (U_FAILURE(st)) return tzc::Inst::E(u_errorName(st));
    return tzc::Inst::V(int64_t(std::floor(ms / 1000.0)));
  }
  void l2u(const std::string& zone, const std::vector<tzc::LItem>& ls, std::vector<tzc::L2U>& out) override {
    auto tz = load(zone);
    auto cd = mkcal(*tz, false, UCAL_WALLTIME_LAST, UCAL_WALLTIME_LAST);  // opts not set: library defaults
    auto ce = mkcal(*tz, true, UCAL_WALLTIME_FIRST, UCAL_WALLTIME_FIRST);
    auto cl = mkcal(*tz, true, UCAL_WALLTIME_LAST, UCAL_WALLTIME_LAST);
    for (size_t k = 0; k < ls.size(); ++k) {
      auto& r = out[k];
      if (!ls[k].ok) { r.def = tzc::Inst::E(ls[k].err); continue; }
      const auto& L = ls[k].l;
      auto fits = [](int64_t v) { return v >= -2000000000LL && v <= 2000000000LL; };
      if (!fits(L.y) || !fits(L.mo) || !fits(L.d) || !fits(L.h) || !fits(L.mi) || !fits(L.s)) {
        r.def = tzc::Inst::E("harness: field does not fit in int32"); continue;
      }
      r.def = conv(*cd, L);
      r.earlier = conv(*ce, L);
      r.later = conv(*cl, L);
    }
  }
};
}  // namespace

int main() { IcuBackend be; return tzc::run(be); }
