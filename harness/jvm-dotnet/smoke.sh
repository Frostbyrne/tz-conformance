#!/bin/sh
# Smoke test: runs every impl in impls.json on a fixed request set and prints the responses.
set -eu
cd "$(dirname "$0")"
REQ='{"op":"version"}'
for z in America/New_York Europe/Dublin Australia/Lord_Howe Pacific/Apia Asia/Kolkata America/Sao_Paulo; do
  REQ="$REQ
{\"op\":\"u2l\",\"zone\":\"$z\",\"t\":[0,1700000000,2147483648,4102444800]}"
done
REQ="$REQ
{\"op\":\"l2u\",\"zone\":\"America/New_York\",\"local\":[[2025,3,9,2,30,0],[2025,11,2,1,30,0]]}"
for impl in $(python3 -I -c 'import json;print(" ".join(json.load(open("impls.json"))))'); do
  argv=$(python3 -I -c 'import json,sys,shlex;print(shlex.join(json.load(open("impls.json"))[sys.argv[1]]))' "$impl")
  echo "== $impl"
  printf '%s\n' "$REQ" | eval nice -n 19 $argv
  printf '{"op":"zones"}\n' | eval nice -n 19 $argv | python3 -I -c 'import json,sys;z=json.loads(sys.stdin.read())["zones"];print("zones:",len(z))'
done
