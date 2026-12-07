#!/bin/sh
# Smoke test: runs version/zones-count/u2l/l2u for every JS impl.
set -eu
cd "$(dirname "$0")"
for i in node-intl node-date temporal luxon moment-tz date-fns-tz; do
  echo "== $i"
  {
    echo '{"op":"version"}'
    for z in America/New_York Europe/Dublin Australia/Lord_Howe Pacific/Apia Asia/Kolkata America/Sao_Paulo; do
      echo "{\"op\":\"u2l\",\"zone\":\"$z\",\"t\":[0,1700000000,2147483648,4102444800]}"
    done
    echo '{"op":"l2u","zone":"America/New_York","local":[[2025,3,9,2,30,0],[2025,11,2,1,30,0]]}'
  } | nice -n 19 node harness.js "$i"
  printf 'zones: '; echo '{"op":"zones"}' | nice -n 19 node harness.js "$i" | node -e 'let s="";process.stdin.on("data",d=>s+=d).on("end",()=>console.log(JSON.parse(s).zones.length))'
done
