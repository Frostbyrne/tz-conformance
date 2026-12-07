// Backend shared by Howard Hinnant's date/tz.h and libstdc++ std::chrono tzdb,
// whose APIs are (almost) identical. Define TZC_NS to `date` or `std::chrono`
// before including.
#pragma once
#include "common.hpp"
#include <chrono>

namespace tzc {

struct ChronoLike : Backend {
  using sec = std::chrono::seconds;
  // Harness guard: the C++ calendar types only cover years -32767..32767.
  // Instants outside that range are refused (UB otherwise), not passed through.
  static constexpr int64_t kMinT = -1096193779200LL;  // -32767-01-01T00:00:00Z
  static constexpr int64_t kMaxT = 971859427199LL;    // 32767-12-31T23:59:59Z

  virtual const TZC_NS::tzdb& db() = 0;

  std::vector<std::string> zones() override {
    const auto& d = db();
    std::vector<std::string> out;
    for (const auto& z : d.zones) out.emplace_back(std::string(z.name()));
#ifndef TZC_NO_LINKS
    for (const auto& l : d.links) out.emplace_back(std::string(l.name()));
#endif
    return out;
  }

  void u2l(const std::string& zone, const std::vector<TItem>& ts, std::vector<U2L>& out) override {
    const TZC_NS::time_zone* tz = db().locate_zone(zone);
    for (size_t k = 0; k < ts.size(); ++k) {
      U2L& r = out[k];
      if (!ts[k].ok) { r.err = ts[k].err; continue; }
      if (ts[k].t < kMinT || ts[k].t > kMaxT) { r.err = "harness: t outside +-32767-year calendar range"; continue; }
      try {
        auto info = tz->get_info(TZC_NS::sys_seconds{sec{ts[k].t}});
        r.off = info.offset.count();
        r.abbr = std::string(info.abbrev);
        r.dst = info.save != std::chrono::minutes{0};
      } catch (const std::exception& e) { r.err = e.what(); }
    }
  }

  void l2u(const std::string& zone, const std::vector<LItem>& ls, std::vector<L2U>& out) override {
    const TZC_NS::time_zone* tz = db().locate_zone(zone);
    for (size_t k = 0; k < ls.size(); ++k) {
      L2U& r = out[k];
      if (!ls[k].ok) { r.def = Inst::E(ls[k].err); continue; }
      const Local& L = ls[k].l;
      if (L.y < -32767 || L.y > 32767 || L.mo < 1 || L.mo > 12 || L.d < 1 || L.d > 31) {
        r.def = Inst::E("harness: date field out of range"); continue;
      }
      TZC_NS::year_month_day ymd{TZC_NS::year{int(L.y)}, TZC_NS::month{unsigned(L.mo)}, TZC_NS::day{unsigned(L.d)}};
      if (!ymd.ok()) { r.def = Inst::E("harness: invalid calendar date"); continue; }
      if (L.h < -1000000 || L.h > 1000000 || L.mi < -1000000 || L.mi > 1000000 || L.s < -1000000000 || L.s > 1000000000) {
        r.def = Inst::E("harness: time field out of range"); continue;
      }
      // Time-of-day fields are added arithmetically (no validation), like local_days + hh:mm:ss.
      auto lt = TZC_NS::local_days{ymd} + std::chrono::hours{L.h} + std::chrono::minutes{L.mi} + sec{L.s};
      try {
        r.def = Inst::V(tz->to_sys(lt).time_since_epoch().count());
      } catch (const TZC_NS::nonexistent_local_time&) {
        r.def = Inst::E("nonexistent_local_time");
      } catch (const TZC_NS::ambiguous_local_time&) {
        r.def = Inst::E("ambiguous_local_time");
      } catch (const std::exception& e) { r.def = Inst::E(e.what()); }
      try { r.earlier = Inst::V(tz->to_sys(lt, TZC_NS::choose::earliest).time_since_epoch().count()); }
      catch (const std::exception& e) { r.earlier = Inst::E(e.what()); }
      try { r.later = Inst::V(tz->to_sys(lt, TZC_NS::choose::latest).time_since_epoch().count()); }
      catch (const std::exception& e) { r.later = Inst::E(e.what()); }
    }
  }
};

}  // namespace tzc
