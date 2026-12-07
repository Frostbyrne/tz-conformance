#!/bin/sh
# Serves the reference oracle as a harness (self-test). Uses the oracle built for
# ORACLE_VERSION (default: newest built), reading TZ_CONFORMANCE_ZONEINFO if set.
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
V="${ORACLE_VERSION:-$(ls "$ROOT/tzdb" | grep -E '^[0-9]{4}[a-z]$' | sort | tail -1)}"
exec "$ROOT/tzdb/$V/oracle" ${TZ_CONFORMANCE_ZONEINFO:+"$TZ_CONFORMANCE_ZONEINFO"}
