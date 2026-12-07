#!/bin/sh
# Builds the Go harnesses into ./bin. Pinned toolchain: go1.26.5 (go.mod
# "toolchain go1.26.5"; GOTOOLCHAIN=local so nothing is downloaded -- the
# build fails if the local go is not 1.26.5). No third-party dependencies.
set -eu
cd "$(dirname "$0")"
PINNED=go1.26.5
export GOTOOLCHAIN=local CGO_ENABLED=0 GOFLAGS=-mod=mod
GOV=$(go env GOVERSION)
case "$GOV" in
  "$PINNED"|"$PINNED"-*) ;;
  *) echo "build.sh: need $PINNED, found $GOV" >&2; exit 1 ;;
esac
GOROOT=$(go env GOROOT)
TZVER=$(sed -n 's/^DATA=\(.*\)$/\1/p' "$GOROOT/lib/time/update.bash")
mkdir -p bin
nice -n 19 go build -p 1 -trimpath -o bin/listzip ./tools/listzip
./bin/listzip "$GOROOT/lib/time/zoneinfo.zip" > cmd/goembed/zones.txt
nice -n 19 go build -p 1 -trimpath -o bin/gostd ./cmd/gostd
nice -n 19 go build -p 1 -trimpath \
  -ldflags="-checklinkname=0 -X main.tzdataVersion=$TZVER" \
  -o bin/goembed ./cmd/goembed
echo "built with $GOV; embedded tzdata $TZVER"
