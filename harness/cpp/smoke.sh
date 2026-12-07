#!/bin/sh
# Smoke test: ./smoke.sh <impl-name>   (optionally with TZ_CONFORMANCE_ZONEINFO set)
cd "$(dirname "$0")"
argv=$(python3 -I -c 'import json,sys; print(" ".join(json.load(open("impls.json"))[sys.argv[1]]))' "$1")
{
  echo '{"op":"version"}'
  for z in America/New_York Europe/Dublin Australia/Lord_Howe Pacific/Apia Asia/Kolkata America/Sao_Paulo; do
    echo "{\"op\":\"u2l\",\"zone\":\"$z\",\"t\":[0,1700000000,2147483648,4102444800]}"
  done
  echo '{"op":"l2u","zone":"America/New_York","local":[[2025,3,9,2,30,0],[2025,11,2,1,30,0]]}'
} | nice -n 19 $argv
