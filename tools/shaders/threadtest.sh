#!/bin/bash
# Makes threadtest.inc from threadtest.comp. usage: threadtest.sh <glslc>
set -e; cd "$(dirname "$0")"; G=$1; T=$(mktemp -d); O="$T/all"; : > "$O"
for k in ARITHMETIC REGISTERS SCRATCH SHARED MEMORY COPY TEXTURE IDS RESOURCES ATOMICS LOCALS ALONE; do
  "$G" -O -D$k -mfmt=c threadtest.comp -o "$T/one"; { echo "static const uint32_t code_$k[] ="; cat "$T/one"; echo ";"; } >> "$O"
done
tr -d '\r' < "$O" > threadtest.inc; rm -r "$T"
