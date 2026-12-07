#!/usr/bin/env bash
# oracle/build.sh VERSION -> tzdb/VERSION/oracle
# Compiles oracle.c together with that release's localtime.c. -Dtime_tz=int64_t
# renames every tz entry point to tz_* (no clash with glibc). TZDIR is the
# version's compiled zoneinfo (also baked into tzdir.h by fetch_tzdb.sh).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VER="${1:?usage: build.sh VERSION}"
SRC="$ROOT/tzdb/$VER/src"
ZI="$ROOT/tzdb/$VER/zoneinfo"
# Older releases (<= 2022x) define ctime_r in localtime.c via asctime_r, so link
# asctime.c as well (it is likewise renamed to tz_* by -Dtime_tz).
EXTRA=""
if grep -q 'asctime' "$SRC/localtime.c" && [ -f "$SRC/asctime.c" ]; then EXTRA="$SRC/asctime.c $SRC/strftime.c"; fi
nice -n 19 ${CC:-cc} -O2 -std=gnu11 -w -Dtime_tz=int64_t -DTZDIR="\"$ZI\"" \
  -I"$SRC" "$ROOT/oracle/oracle.c" "$SRC/localtime.c" $EXTRA -o "$ROOT/tzdb/$VER/oracle"
echo "built $ROOT/tzdb/$VER/oracle" >&2
