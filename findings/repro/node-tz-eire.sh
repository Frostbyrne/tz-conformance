#!/bin/sh
# Node.js (V8 + bundled ICU): with TZ=Eire, Date uses a fixed UTC+01:00 all year.
for z in Eire Europe/Dublin; do
  TZ=$z node -e 'for (const s of ["2025-01-15T12:00:00Z","2025-07-15T12:00:00Z"]) console.log(process.env.TZ, s, new Date(s).toString(), new Date(s).getTimezoneOffset())'
done
# expected (both IDs): Jan -> 12:00 GMT+0000, offset 0;  Jul -> 13:00 GMT+0100, offset -60
# actual for Eire:     Jan -> 13:00 GMT+0100 (Greenwich Mean Time), offset -60
