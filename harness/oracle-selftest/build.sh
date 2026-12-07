#!/bin/sh
# Builds the oracle for the latest tzdb release (pinned by tzdb signature + version).
exec "$(dirname "$0")/../../tools/fetch_tzdb.sh" "${1:-latest}"
