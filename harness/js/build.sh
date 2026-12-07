#!/bin/sh
# Installs the exact dependency versions from package-lock.json into
# harness/js/node_modules (npm ci, no lifecycle scripts).
# Node itself is not pinned by the lockfile; it determines the ICU/tz data used
# by every impl except moment-timezone.  Results were produced with node 22.23.4
# (icu 78.3, tz 2026e).  Override the interpreter with NODE=/path/to/node.
set -eu
cd "$(dirname "$0")"
NODE="${NODE:-node}"
want=22.23.4
have=$("$NODE" -p process.versions.node)
[ "$have" = "$want" ] || echo "warning: node $have (results were pinned against $want; tz data comes from node's ICU)" >&2
nice -n 19 npm ci --no-audit --no-fund --ignore-scripts --loglevel=error
for i in node-intl node-date temporal luxon moment-tz date-fns-tz; do
  printf '%s\t' "$i"; echo '{"op":"version"}' | nice -n 19 "$NODE" harness.js "$i"
done
