#!/bin/sh
# Builds harness/python/.venv from exact, hash-pinned wheels (requirements.lock).
# Interpreter: python3.14 (override with PYTHON=...). Lockfile hashes cover the
# cp314 manylinux x86_64 pendulum wheel; other platforms need a re-lock.
set -eu
cd "$(dirname "$0")"
PY="${PYTHON:-python3.14}"
rm -rf .venv
nice -n 19 "$PY" -m venv .venv
nice -n 19 .venv/bin/pip install -q --disable-pip-version-check \
    --only-binary=:all: --no-deps --require-hashes -r requirements.lock
.venv/bin/python -I -c 'import sys,pytz,dateutil,pendulum,tzdata; print("ok", sys.version.split()[0], pytz.__version__, dateutil.__version__, tzdata.__version__)'
