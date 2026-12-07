#!/bin/sh
# Builds the C++ tz-conformance harnesses into ./bin (single job, nice 19).
#
# Pinned inputs:
#   HowardHinnant/date  git e4b21c9cdf511d9e633bc95fc09dd8f426582fa3 (tag v3.0.6),
#                       cloned into third_party/date and checked out by SHA.
#   Toolchain (system, verified): GCC 16.2.1 (g++, libstdc++), glibc 2.44, ICU4C 78.3.
#     The build refuses other versions unless ALLOW_UNPINNED=1.
set -eu
cd "$(dirname "$0")"
DATE_SHA=e4b21c9cdf511d9e633bc95fc09dd8f426582fa3
DATE_URL=https://github.com/HowardHinnant/date.git
PIN_GCC=16.2.1
PIN_GLIBC=2.44
PIN_ICU=78.3
CXX=${CXX:-g++}
CXXFLAGS="-std=c++20 -O2 -Wall -Wno-deprecated-declarations"
NICE="nice -n 19"

check() { # what want have
  if [ "$2" != "$3" ]; then
    if [ "${ALLOW_UNPINNED:-}" = 1 ]; then echo "build.sh: WARNING $1 is $3, pinned $2" >&2
    else echo "build.sh: $1 is $3, pinned $2 (set ALLOW_UNPINNED=1 to override)" >&2; exit 1; fi
  fi
}
check g++ "$PIN_GCC" "$($CXX -dumpfullversion)"
check glibc "$PIN_GLIBC" "$(getconf GNU_LIBC_VERSION | awk '{print $2}')"

# --- date (pinned SHA) ---
if [ ! -d third_party/date/.git ]; then
  mkdir -p third_party
  git clone -q "$DATE_URL" third_party/date
fi
if [ "$(git -C third_party/date rev-parse HEAD)" != "$DATE_SHA" ]; then
  git -C third_party/date cat-file -e "$DATE_SHA^{commit}" 2>/dev/null || git -C third_party/date fetch -q origin
  git -C third_party/date -c advice.detachedHead=false checkout -q "$DATE_SHA"
fi
test "$(git -C third_party/date rev-parse HEAD)" = "$DATE_SHA"

mkdir -p bin build
# OS-mode copy of tz.cpp with discover_tz_dir() honouring TZ_CONFORMANCE_ZONEINFO.
awk '
  { print }
  /^discover_tz_dir\(\)$/ { want = 1; next }
  want && /^\{$/ {
    print "    // tz-conformance patch: custom zoneinfo directory"
    print "    if (const char* tzc_e = std::getenv(\"TZ_CONFORMANCE_ZONEINFO\"))"
    print "        if (*tzc_e) return tzc_e;"
    want = 0; patched++
  }
  END { if (patched != 1) { print "patch failed" > "/dev/stderr"; exit 1 } }
' third_party/date/src/tz.cpp > build/tz_os.cpp

DINC="-Ithird_party/date/include -DTZC_DATE_SHA=\"v3.0.6-$(echo $DATE_SHA | cut -c1-12)\""
echo "building cpp-date-os"
$NICE $CXX $CXXFLAGS $DINC -DUSE_OS_TZDB=1 -DHAS_REMOTE_API=0 -o bin/date-os src/date_main.cpp build/tz_os.cpp
echo "building cpp-date-text"
$NICE $CXX $CXXFLAGS $DINC -DUSE_OS_TZDB=0 -DHAS_REMOTE_API=0 -DAUTO_DOWNLOAD=0 -o bin/date-text src/date_main.cpp third_party/date/src/tz.cpp
echo "building cpp-stdchrono"
$NICE $CXX $CXXFLAGS -o bin/stdchrono src/stdchrono_main.cpp
echo "building cpp-glibc"
$NICE $CXX $CXXFLAGS -o bin/glibc src/glibc_main.cpp

if pkg-config --exists icu-i18n icu-uc 2>/dev/null && [ -f "$(pkg-config --variable=includedir icu-uc)/unicode/timezone.h" ]; then
  check ICU4C "$PIN_ICU" "$(pkg-config --modversion icu-uc)"
  echo "building cpp-icu"
  $NICE $CXX $CXXFLAGS $(pkg-config --cflags icu-i18n icu-uc) -o bin/icu src/icu_main.cpp $(pkg-config --libs icu-i18n icu-uc)
else
  echo "ICU4C dev files not found: skipping cpp-icu" >&2
  rm -f bin/icu
fi
echo "done"
