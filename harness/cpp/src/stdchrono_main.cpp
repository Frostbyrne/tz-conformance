// libstdc++ std::chrono tzdb harness (C++20 <chrono>, g++ -std=c++20).
//
// libstdc++ reads <dir>/tzdata.zi (text, compact zic input) -- not TZif files --
// where <dir> is the compiled-in /usr/share/zoneinfo unless the program defines
// the weak hook __gnu_cxx::zoneinfo_dir_override(). We define it:
//   * TZ_CONFORMANCE_ZONEINFO unset         -> /usr/share/zoneinfo (what a plain
//         program uses on this system; returning nullptr would NOT mean "default":
//         libstdc++ then silently uses its embedded copy)
//   * $TZ_CONFORMANCE_ZONEINFO/tzdata.zi    -> that dir
//   * else dirname(dir)/src/main.zi exists  -> stage cache/<hash>/tzdata.zi =
//         "# version <dir/version>\n" + main.zi, and return the cache dir
//   * else                                   -> return the dir as-is; libstdc++
//         then SILENTLY falls back to the copy of tzdata.zi embedded in
//         libstdc++.so (the "version" op exposes this).
#include <chrono>
#include <fstream>
#include <sstream>
#include <unistd.h>
#include <sys/stat.h>
#define TZC_NS std::chrono
#include "chrono_like.hpp"

namespace {
bool exists(const std::string& p) { struct stat sb; return ::stat(p.c_str(), &sb) == 0; }
std::string first_word(const std::string& path) {
  std::ifstream in(path); std::string w; in >> w; return w;
}
std::string self_dir() {
  char buf[4096]; ssize_t n = ::readlink("/proc/self/exe", buf, sizeof buf - 1);
  if (n <= 0) return ".";
  std::string p(buf, size_t(n)); auto k = p.rfind('/');
  return k == std::string::npos ? "." : p.substr(0, k);
}
std::string g_dir;      // what the hook returns ("" -> nullptr)
std::string g_note;     // provenance note for "impl"

void compute_dir() {
  std::string zi = tzc::zoneinfo_env();
  if (zi.empty()) { g_dir = "/usr/share/zoneinfo"; g_note = "/usr/share/zoneinfo/tzdata.zi (system default)"; return; }
  while (zi.size() > 1 && zi.back() == '/') zi.pop_back();
  if (exists(zi + "/tzdata.zi")) { g_dir = zi; g_note = zi + "/tzdata.zi"; return; }
  auto p = zi.rfind('/');
  std::string base = p == std::string::npos ? "." : zi.substr(0, p);
  std::string main_zi = base + "/src/main.zi";
  if (exists(main_zi)) {
    std::string ver = first_word(zi + "/version");
    if (ver.empty()) ver = first_word(base + "/src/version");
    std::ifstream in(main_zi, std::ios::binary);
    std::stringstream ss; ss << in.rdbuf();
    std::string body = "# version " + ver + "\n" + ss.str();
    uint64_t h = 1469598103934665603ULL;  // FNV-1a of the content
    for (unsigned char c : body) { h ^= c; h *= 1099511628211ULL; }
    char hx[17]; std::snprintf(hx, sizeof hx, "%016llx", (unsigned long long)h);
    std::string cache = self_dir() + "/../cache";
    ::mkdir(cache.c_str(), 0755);
    std::string dir = cache + "/zi-" + hx;
    if (!exists(dir + "/tzdata.zi")) {
      ::mkdir(dir.c_str(), 0755);
      std::string tmp = dir + "/tzdata.zi.tmp." + std::to_string(::getpid());
      { std::ofstream o(tmp, std::ios::binary); o << body; }
      std::rename(tmp.c_str(), (dir + "/tzdata.zi").c_str());
    }
    g_dir = dir; g_note = "staged from " + main_zi;
    return;
  }
  g_dir = zi;
  g_note = "no tzdata.zi under " + zi + " -> libstdc++ embedded fallback";
  std::fprintf(stderr, "stdchrono harness: %s\n", g_note.c_str());
}
}  // namespace

namespace __gnu_cxx {
const char* zoneinfo_dir_override() {
  static bool done = false;
  if (!done) { done = true; compute_dir(); }
  return g_dir.c_str();
}
}  // namespace __gnu_cxx

namespace {
struct StdBackend : tzc::ChronoLike {
  const std::chrono::tzdb& db() override { return std::chrono::get_tzdb(); }
  std::pair<std::optional<std::string>, std::string> version() override {
    std::string impl = "libstdc++ std::chrono tzdb (GCC " __VERSION__ ", GLIBCXX " +
                       std::to_string(_GLIBCXX_RELEASE) + ")";
    std::string v = db().version;
    impl += "; source: " + g_note;
    if (v.empty()) return {std::nullopt, impl};
    return {v, impl};
  }
};
}  // namespace

int main() { StdBackend be; return tzc::run(be); }
