#!/bin/bash
# Makes stalecache.inc from stalecache_write.glsl and stalecache_read.glsl. usage: stalecache.sh <glslc>
set -e; cd "$(dirname "$0")"; G=$1; T=$(mktemp -d); O="$T/all"; : > "$O"
add() { # name, stage, file, defines
  local n=$1 s=$2 f=$3; shift 3; "$G" -O -fshader-stage=$s "$@" -mfmt=c "$f" -o "$T/one"
  { echo "static const uint32_t $n[] ="; cat "$T/one"; echo ";"; } >> "$O"
}
for t in 0 1 2; do
  add pixel_write$t frag stalecache_write.glsl -DPIXEL -DTO=$t; add compute_write$t comp stalecache_write.glsl -DTO=$t
done
for f in 0 1; do for h in 0 1 2; do
  add pixel_read$f$h frag stalecache_read.glsl -DPIXEL -DFMT=$f -DHOW=$h; add compute_read$f$h comp stalecache_read.glsl -DFMT=$f -DHOW=$h
done; done
tr -d '\r' < "$O" > stalecache.inc; rm -r "$T"
