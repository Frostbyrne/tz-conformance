#!/bin/sh
# Builds the Rust harness into ./bin from the committed Cargo.lock (--locked).
# Pinned crates (exact "=" requirements in Cargo.toml, locked in Cargo.lock):
#   chrono 0.4.45, chrono-tz 0.10.4 (bundled tzdb 2025b), jiff 1.1.0,
#   jiff-tzdb 1.0.0 (bundled tzdb 2026f), tz-rs 0.7.3, time 0.3.55,
#   time-tz 2.0.0 (bundled tz snapshot 2022a+), serde_json 1.0.157.
set -eu
cd "$(dirname "$0")"
export CARGO_TARGET_DIR="$PWD/target"
nice -n 19 cargo build --release --locked -j1
mkdir -p bin
cp target/release/rust-tz-harness bin/rust-tz-harness
echo "built with $(rustc --version)"
