#!/usr/bin/env bash
# fetch_tzdb.sh VERSION  (e.g. 2026f, or "latest")
#
# Downloads tzdata+tzcode VERSION from https://data.iana.org/time-zones/releases/,
# verifies the OpenPGP signatures against the tzdb signing key (Paul Eggert,
# fingerprint 7E3792A9D8ACF7D633BC1588ED97E90E62AA7E34) in a project-local
# keyring, builds zic/zdump/libtz.a with nice -n 19 / make -j1, and compiles the
# 'main' data (backzone EXCLUDED, PACKRATDATA/PACKRATLIST empty) into
#   tzdb/VERSION/zoneinfo         (ZFLAGS default => '-b fat' — see below)
# and also builds the oracle (oracle/oracle.c) against this version's localtime.c:
#   tzdb/VERSION/oracle
#
# Bloat: we compile with "zic -b fat" explicitly. Fat TZif files contain explicit
# transitions up to 2037 in addition to the POSIX TZ footer, which is the most
# compatible form for third-party readers (some still ignore footers). A slim
# copy can be produced with ZIC_BLOAT=slim (written to zoneinfo instead).
#
# Idempotent: re-running for an already-built version is a no-op (use FORCE=1).
# Tarballs are cached in tzdb/_dist/.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VER="${1:?usage: fetch_tzdb.sh VERSION|latest}"
BASE="https://data.iana.org/time-zones/releases"
KEYFP="7E3792A9D8ACF7D633BC1588ED97E90E62AA7E34"
BLOAT="${ZIC_BLOAT:-fat}"
NICE="nice -n 19"

if [ "$VER" = latest ]; then
  VER="$(curl -sfL "$BASE/" | grep -o 'tzdata[0-9]\{4\}[a-z]\.tar\.gz' | sed 's/tzdata\(.*\)\.tar\.gz/\1/' | sort -u | tail -1)"
  echo "latest = $VER" >&2
fi
# Data variants (for libraries that ship differently-built data):
#   VER+backzone    PACKRATDATA=backzone PACKRATLIST=zone.tab (as Go/Ubuntu ship)
#   VER+rearguard   rearguard.zi (no negative DST; as Java/ICU/... consume)
#   VER+backzone+rearguard  both
BASEVER="${VER%%+*}"
VARIANT=""; [ "$BASEVER" != "$VER" ] && VARIANT="+${VER#*+}"
case "$BASEVER" in [0-9][0-9][0-9][0-9][a-z]) ;; *) echo "bad version $VER" >&2; exit 2;; esac
case "$VARIANT" in ""|+backzone|+rearguard|+backzone+rearguard) ;; *) echo "bad variant $VARIANT" >&2; exit 2;; esac
PR_DATA=""; PR_LIST=""; DATAFORM=main
case "$VARIANT" in *backzone*) PR_DATA=backzone; PR_LIST=zone.tab;; esac
case "$VARIANT" in *rearguard*) DATAFORM=rearguard;; esac

OUT="$ROOT/tzdb/$VER"
DIST="$ROOT/tzdb/_dist"
if [ -z "${FORCE:-}" ] && [ -f "$OUT/.complete" ]; then
  echo "$OUT already built" >&2; exit 0
fi
mkdir -p "$DIST" "$OUT"

# --- key (project-local keyring; never touches ~/.gnupg) ---
export GNUPGHOME="$ROOT/tzdb/_gnupg"
mkdir -p "$GNUPGHOME"; chmod 700 "$GNUPGHOME"
if ! gpg --batch --list-keys "$KEYFP" >/dev/null 2>&1; then
  curl -sf "https://keys.openpgp.org/vks/v1/by-fingerprint/$KEYFP" -o "$GNUPGHOME/tzdb.asc"
  gpg --batch --import "$GNUPGHOME/tzdb.asc" 2>/dev/null
fi

fetch() { # name
  local f="$1"
  if [ ! -s "$DIST/$f" ]; then
    curl -sfL --retry 3 "$BASE/$f" -o "$DIST/$f.part" && mv "$DIST/$f.part" "$DIST/$f" || rm -f "$DIST/$f.part"
  fi
  [ -s "$DIST/$f" ] || { echo "download failed: $f" >&2; exit 1; }
}
for kind in tzdata tzcode; do
  fetch "$kind$BASEVER.tar.gz"; fetch "$kind$BASEVER.tar.gz.asc"
  st="$(gpg --batch --status-fd 1 --verify "$DIST/$kind$BASEVER.tar.gz.asc" "$DIST/$kind$BASEVER.tar.gz" 2>/dev/null || true)"
  if ! grep -q "VALIDSIG $KEYFP" <<<"$st"; then
    echo "SIGNATURE VERIFICATION FAILED for $kind$BASEVER.tar.gz" >&2; exit 1
  fi
  echo "verified $kind$BASEVER.tar.gz (key $KEYFP)" >&2
done
( cd "$DIST" && sha256sum "tzdata$BASEVER.tar.gz" "tzcode$BASEVER.tar.gz" ) > "$OUT/SHA256SUMS"

# --- extract into fresh dir ---
SRC="$OUT/src"
rm -rf "$SRC"; mkdir -p "$SRC"
tar -xzf "$DIST/tzcode$BASEVER.tar.gz" -C "$SRC"
tar -xzf "$DIST/tzdata$BASEVER.tar.gz" -C "$SRC"
grep -q "^$BASEVER\$" "$SRC/version" 2>/dev/null || echo "$BASEVER" > "$SRC/version"

# --- build tzcode (zic, zdump, libtz.a) ---
ZI="$OUT/zoneinfo"
( cd "$SRC" && $NICE make -j1 -s \
    TOPDIR="$OUT/install" TZDIR="$ZI" \
    CFLAGS="-O2" PACKRATDATA= PACKRATLIST= \
    zic zdump libtz.a >"$OUT/build.log" 2>&1 ) || { tail -30 "$OUT/build.log"; exit 1; }
mkdir -p "$OUT/bin"
cp "$SRC/zic" "$SRC/zdump" "$OUT/bin/"

# --- compile 'main' data (no backzone) ---
( cd "$SRC" && $NICE make -j1 -s PACKRATDATA="$PR_DATA" PACKRATLIST="$PR_LIST" $DATAFORM.zi >>"$OUT/build.log" 2>&1 ) || true
[ "$DATAFORM" = main ] || cp "$SRC/$DATAFORM.zi" "$SRC/main.zi.variant"
# tzdata.zi ("# version X" header, same main data) so readers that take the
# version from <dir>/tzdata.zi (libstdc++, .NET harness, ...) see it
( cd "$SRC" && $NICE make -j1 -s PACKRATDATA="$PR_DATA" PACKRATLIST="$PR_LIST" DATAFORM=$DATAFORM tzdata.zi >>"$OUT/build.log" 2>&1 ) || true
ZISRC="$SRC/main.zi"; [ "$DATAFORM" = main ] || ZISRC="$SRC/main.zi.variant"
rm -rf "$ZI"; mkdir -p "$ZI"
if [ -s "$ZISRC" ]; then
  $NICE "$OUT/bin/zic" -b "$BLOAT" -d "$ZI" "$ZISRC"
else  # older releases without main.zi target
  ( cd "$SRC" && $NICE "$OUT/bin/zic" -b "$BLOAT" -d "$ZI" africa antarctica asia australasia europe northamerica southamerica etcetera backward factory )
fi
cp "$SRC/zone1970.tab" "$SRC/zone.tab" "$SRC/version" "$ZI/" 2>/dev/null || true
[ -f "$SRC/tzdata.zi" ] && cp "$SRC/tzdata.zi" "$ZI/" || true

# zone list = every Zone and Link name in the main data (canonical first)
if [ -s "$ZISRC" ]; then
  awk '$1=="Z"||$1=="Zone"{print $2}' "$ZISRC" | sort -u > "$OUT/zones.txt"
  awk '$1=="L"||$1=="Link"{print $3}' "$ZISRC" | sort -u > "$OUT/links.txt"
else
  ( cd "$SRC" && cat africa antarctica asia australasia europe northamerica southamerica etcetera factory ) | awk '$1=="Zone"{print $2}' | sort -u > "$OUT/zones.txt"
  ( cd "$SRC" && cat backward ) | awk '$1=="Link"{print $3}' | sort -u > "$OUT/links.txt"
fi

# --- oracle ---
"$ROOT/oracle/build.sh" "$VER"

echo "$BLOAT" > "$OUT/BLOAT"
echo "${VARIANT:-main}" > "$OUT/VARIANT"
touch "$OUT/.complete"
echo "built tzdb $VER -> $ZI ($(wc -l <"$OUT/zones.txt") zones, $(wc -l <"$OUT/links.txt") links, bloat=$BLOAT)" >&2
