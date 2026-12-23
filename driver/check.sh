#!/bin/bash
# The gate a driver goes through after it has shown in a game that it works, and before it is committed. Takes about 10 minutes, needs the phone on USB
# and the vktest app installed. Opens nothing on the phone's screen.
# usage: driver/check.sh <variant> <version, for example 0.1.0-dev4>
# Builds, packs, tests exactly what is inside the package, and compares with progress/vktest.txt.
# Passes only if the screen tests pass and no vktest check that passed before fails now.
# Run it with SWITCH=PAN_USE_KRAID=none, which is how apps run the driver. With SWITCH=PAN_USE_KRAID=all only before a release, or when a patch
# changes the shader compiler.
# QUICK=1 stops after the first checks (screen, picture, memory) and copies the package to the phone, to try a patch in a game. That is not a pass.
# ONLY="<names>" is the small gate for betas and minor versions: the first checks always run, after them only the parts named here, for example
# ONLY="shaders vktest". Names: triangles passes waits shaders links hidden blend tess clip depth texdata readback empty scratch compute oom stalls vktest.
# It copies the package to the phone, but keeps progress/vktest.txt and the reference driver as they are. That is not a pass either.
# LIB=<file> tests this finished library and builds nothing. Use a variant name of its own, its folder in driver/out is overwritten.
# PAUSE=<seconds> lets the phone rest that long whenever the gate has worked for 90 seconds or the skin sensor shows 37 degrees or more (COOL=<degrees>),
# and goes on only when it is cooler. The gate then takes about 2 hours, but the phone stays cool.
# On a pass it updates progress/vktest.txt and copies the package to the phone's Downloads.
set -uo pipefail
export MSYS_NO_PATHCONV=1; cd "$(dirname "$0")/.." || exit 1
V=$1; VER=$2; T=/data/local/tmp/vkt; R=$(pwd -W 2>/dev/null || pwd); O="$R/driver/out"; NDK=${NDK:?set NDK to your Android NDK folder}; SWITCH=${SWITCH:-A=1}; [ -n "${QUICK:-}" ] && NOCOOL=1
deliver() { local F=/storage/emulated/0/Download/$(basename "$Z"); adb push "$Z" "$F" > /dev/null && adb shell "content call --uri content://media --method scan_file --arg '$F'" > /dev/null; }
fail() { echo "STOP: $1"; exit 1; }
PARTS="triangles passes waits shaders links hidden blend tess clip depth texdata readback empty scratch compute oom stalls vktest"
want() { [ -z "${ONLY:-}" ] || [[ " $ONLY " == *[[:space:]]"$1"[[:space:]]* ]]; }
[ -z "${ONLY:-}" ] || [ -z "${QUICK:-}" ] || fail "use QUICK or ONLY, not both"
for p in ${ONLY:-}; do case " $PARTS " in *" $p "*) ;; *) fail "unknown name $p in ONLY, valid names: $PARTS";; esac; done
if [ -n "${LIB:-}" ]; then mkdir -p "$O/$V" && cp "$LIB" "$O/$V/libvulkan_panfrost.so" || fail "cannot copy $LIB"; echo "not built, the finished library $(sha256sum "$LIB" | cut -c1-16) is tested"
else bash driver/all.sh "$V" | grep -E 'exit|applied|ours|error' ; [ "${PIPESTATUS[0]}" = 0 ] || fail "the build failed, see driver/out/build-$V.log"
fi
python driver/package.py "$V" "$VER" "$NDK" || fail "packing failed"
Z="$O/panvk_danishsalute_v${VER}_mali-g1.adpkg.zip"; rm -rf "$O/check"; mkdir -p "$O/check"; unzip -q "$Z" -d "$O/check" || fail "cannot open the package"
C=$(ls "$NDK"/toolchains/llvm/prebuilt/*/bin/clang* | grep -E '/clang(\.exe)?$' | head -1)
for t in anbtest imagetest swaptest drawtest scratchtest displaytest aliastest usagetest miptest memtest submittest regtest synctest linktest leaktest depthtest resubmittest cliptest biastest aheadtest emptytest zsloadtest stalecache threadtest tesstest tessrandom pixeltest blendtest hosttest fartest; do "$C" --target=aarch64-linux-android30 -O1 -w "$R/tools/$t.c" -o "$O/check/$t" -ldl -lm -landroid -lnativewindow || fail "cannot compile $t"; adb push "$O/check/$t" $T/ > /dev/null; done
adb shell "rm -rf $T/check; mkdir -p $T/check"; adb push "$O/check/libvulkan_g1real.so" "$O/check/libvulkan_panfrost.so" "$R/tools/vksuite.sh" $T/check/ > /dev/null || fail "is the phone connected?"
adb shell "setprop debug.g1.mask ''; setprop debug.g1.env ''; chmod 755 $T/anbtest $T/imagetest $T/swaptest $T/drawtest $T/scratchtest $T/displaytest $T/aliastest $T/usagetest $T/miptest $T/memtest $T/submittest"; E=$(echo "$SWITCH" | tr ';' ' ')
# A hot phone can slow its GPU down by half, then every time below is wrong. Waits up to 3 minutes for Android to report no throttling and
# goes on with a note after that, because its first warning level often still runs at full speed. NOCOOL=1 skips the wait.
skin() { adb shell dumpsys thermalservice | tr -d '\r' | sed -n '/from HAL/,$s/.*mValue=\([0-9]*\).*mName=SKIN,.*/\1/p' | head -1; }
RESTED=$(date +%s)
rest() { # only with PAUSE
  local k n=0; k=$(skin); [ $(($(date +%s) - RESTED)) -lt 90 ] && [ "${k:-99}" -lt "${COOL:-37}" ] && return
  echo "rest at $(date +%H:%M), skin ${k:-unknown}"; sleep "$PAUSE"
  while k=$(skin); [ "${k:-99}" -ge "${COOL:-37}" ]; do n=$((n+1)); [ $n -gt 90 ] && fail "the phone does not cool down, skin ${k:-unknown}"; sleep 20; done
  RESTED=$(date +%s)
}
cool() { [ -n "${PAUSE:-}" ] && { rest; return; }; [ -n "${NOCOOL:-}" ] && return; local i=0 s; while s=$(adb shell dumpsys thermalservice | tr -d '\r' | sed -n 's/^Thermal Status: //p'); [ "$s" != 0 ]; do i=$((i+1)); [ $i -gt 18 ] && { echo "note: the phone is warm, thermal status $s"; return; }; sleep 10; done; }
cool
cool; echo "== screen buffers"; S=$(adb shell "cd $T; $E timeout 60 ./anbtest $T/check/libvulkan_panfrost.so 2>/dev/null" | tr -d '\r'); echo "$S" | tail -3; [ "$(echo "$S" | tail -1)" = OK ] || fail "screen buffers"
# Compressed screen images are grey when the display reads them directly. This asks the way Android does inside an app.
cool; echo "== screen images in apps"; S=$(adb shell "cd $T; $E timeout 60 ./usagetest $T/check/libvulkan_panfrost.so 2>/dev/null" | tr -d '\r'); echo "$S" | tail -2; [ "$(echo "$S" | tail -1)" = OK ] || fail "screen images in apps are compressed"
cool; echo "== picture"; for x in A=1 CPU=1 MEM=1; do S=$(adb shell "cd $T; $E $x timeout 60 ./imagetest $T/check/libvulkan_panfrost.so 12 2>/dev/null" | tr -d '\r'); echo "$S" | grep wrong; [ "$(echo "$S" | tail -1)" = OK ] || fail "wrong pixels on screen"; done
cool; echo "== frames in main memory"; for x in "A=1 END=0" "RAW=1 END=0 MESA_ANDROID_WSI_AFBC=1" "RAW=1 END=3 MESA_ANDROID_WSI_AFBC=1"; do S=$(adb shell "cd $T; export $E $x; timeout 60 ./displaytest $T/check/libvulkan_panfrost.so 20 2>/dev/null" | tr -d '\r' | tail -2); echo "$x: $S" | head -1; [ "$(echo "$S" | tail -1)" = OK ] || fail "finished frames are not in main memory"; done
# Frame pacing and stalls use compressed frames. They repaint the screen 40 times per frame, and with uncompressed frames, the default, they
# would measure memory traffic instead of how fast work gets to the GPU.
cool; echo "== frame pacing"; S=$(adb shell "cd $T; for r in 1 2 3; do MESA_ANDROID_WSI_AFBC=1 $E timeout 60 ./swaptest $T/check/libvulkan_panfrost.so 200 40 2>/dev/null | tail -1; done" | tr -d '\r'); echo "$S"
# The best of three must average under 5 ms. v0.1.0-dev4 needs 2 to 3 ms, a rejected keep-awake build needed 7.
echo "$S" | awk '/average/{v=$4+0; if (!n++ || v<m) m=v} END {exit !(n==3 && m<5)}' || fail "frame pacing"
cool; echo "== open files"; S=$(adb shell "cd $T; export $E; ./swaptest $T/check/libvulkan_panfrost.so 10000000 1 > /dev/null 2>&1 & p=\$!; sleep 2; a=\$(ls /proc/\$p/fd | wc -l); sleep 4; b=\$(ls /proc/\$p/fd | wc -l); kill \$p; echo \$a \$b" | tr -d '\r' | tail -1); echo "$S (after 2 and 6 seconds)"; echo "$S" | awk '{exit !($1>5 && $2>5 && $2-$1<20)}' || fail "open files keep growing"
# The kernel keeps unmapped buffers until it is told to let go. Up to v0.1.0-dev21 every freed allocation stayed in memory.
cool; echo "== memory of destroyed objects"; S=$(adb shell "cd $T; chmod 755 leaktest; $E timeout 100 ./leaktest $T/check/libvulkan_panfrost.so 2>/dev/null" | tr -d '\r'); [ "$(echo "$S" | tail -1)" = OK ] || { echo "$S"; fail "destroyed objects stay in memory"; }; echo "all given back"
cool; echo "== one image attached twice"; S=$(adb shell "cd $T; $E timeout 60 ./aliastest $T/check/libvulkan_panfrost.so 2>/dev/null" | tr -d '\r'); echo "$S" | tail -1; [ "$(echo "$S" | tail -1)" = OK ] || fail "drawing lost when an image is attached twice"
# Every block of every mip level must come back right, and small textures must not take many times their size. v0.1.0-dev13 needed 27 times.
cool; echo "== textures"; S=$(adb shell "cd $T; $E timeout 100 ./miptest $T/check/libvulkan_panfrost.so 2>/dev/null" | tr -d '\r'); echo "$S" | tail -2; [ "$(echo "$S" | tail -1)" = OK ] || fail "wrong blocks in textures"
# BC textures are decoded since patch 0064, because the GPU cannot read them: the decoded copy plus the raw blocks is 9 times a BC1 texture's
# size, 5 times BC2, BC3, BC6H and BC7, 3 times BC4 and BC5. They get their own limit, every other format must stay under 3 times.
M=$(adb shell "cd $T; $E timeout 60 ./memtest $T/check/libvulkan_panfrost.so 2>/dev/null" | tr -d '\r' | grep texture)
S=$(echo "$M" | grep -v '^BC' | sed 's/.* x//' | sort -n | tail -1); echo "largest texture overhead: $S times its size"; awk -v s="$S" 'BEGIN {exit !(s>0 && s<3)}' || fail "textures take too much memory"
echo "$M" | awk '/^BC/ {f=$1; v=$NF; sub(/^x/, "", v); l=(f=="BC1") ? 10 : (f=="BC4" || f=="BC5") ? 4 : 6; if (v+0 >= l) {print f, v, "limit", l; bad=1}} END {exit bad}' || fail "BC textures take too much memory"
# Old values mean that a cache flush is missing. 200 command buffers at once blocked vkQueueSubmit for 5 ms with v0.1.0-dev15.
cool; echo "== many command buffers"; for n in "300 30 1" "300 30 30" "100 200 1"; do S=$(adb shell "cd $T; $E timeout 60 ./submittest $T/check/libvulkan_panfrost.so $n 2>/dev/null" | tr -d '\r' | tail -2); echo "$S" | head -1; [ "$(echo "$S" | tail -1)" = OK ] || fail "many command buffers"; done
echo "$(echo "$S" | head -1)" | awk -F'vkQueueSubmit ' '{split($2, v, " "); exit !(v[1]<2)}' || fail "vkQueueSubmit waits for the GPU"
[ -n "${QUICK:-}" ] && { deliver || fail "cannot copy the package to the phone"; echo "QUICK OK v$VER, package is in the phone's Downloads. Not a pass, the gate comes after the game"; exit 0; }
if want triangles; then
cool; echo "== triangles"; for n in "60 1 2" "120 0.12 40"; do P=; for x in A=1 PANVK_KBASE_HEAP_CHUNKS=16,16; do S=$(adb shell "cd $T; $E $x timeout 120 ./drawtest $T/check/libvulkan_panfrost.so $n 2>/dev/null" | tr -d '\r' | tail -2); echo "$x: $S" | head -1; [ "$(echo "$S" | tail -1)" = OK ] || fail "triangles"; N=$(echo "$S" | grep -o 'picture .*'); [ -z "$P" ] || [ "$P" = "$N" ] || fail "picture depends on geometry memory"; P=$N; done; done
fi
# Geometry memory must still grow after 65535 render passes. v0.1.0-dev9 took twice as long from there on.
if want passes; then
cool; echo "== many render passes"; L=; for w in 100 700; do S=$(adb shell "cd $T; $E WARM=$w timeout 60 ./drawtest $T/check/libvulkan_panfrost.so 6 1 100 2>/dev/null" | tr -d '\r' | tail -2); echo "after $((w*100)) passes: $S" | head -1; [ "$(echo "$S" | tail -1)" = OK ] || fail "many render passes"; N=$(echo "$S" | sed -n 's/.*average \([0-9.]*\) ms.*/\1/p'); [ -z "$L" ] || awk -v a="$L" -v b="$N" 'BEGIN {exit !(a>0 && b<1.5*a)}' || fail "slower after many render passes"; L=$N; done
fi
# Work that does not wait for what it reads gives wrong numbers. With deferred shading off, vertex shaders read their data much earlier.
if want waits; then
cool; echo "== random waits"; for x in A=1 PANVK_DVS=0 "PANVK_VERTEX_AHEAD=1 NOSTORE=1 PANVK_DVS=0" "SECOND=1 NOSTORE=1"; do S=$(adb shell "cd $T; chmod 755 synctest; $E $x timeout 100 ./synctest $T/check/libvulkan_panfrost.so 400 2>/dev/null" | tr -d '\r'); echo "$x: $(echo "$S" | tail -2 | head -1)"; [ "$(echo "$S" | tail -1)" = OK ] || { echo "$S" | cut -c1-400 | head -3; fail "work started too early"; }; done
S=$(adb shell "cd $T; chmod 755 aheadtest; MIX=1 $E timeout 60 ./aheadtest $T/check/libvulkan_panfrost.so 30 24 200 2>/dev/null | tail -2" | tr -d '\r'); echo "$S" | head -1; [ "$(echo "$S" | tail -1)" = OK ] || fail "geometry memory is used again too early"
fi
# Random shaders that need many registers. The phone's own driver says what is right.
G=$(ls "$NDK"/shader-tools/*/glslc* | head -1)
if want shaders; then
cool; echo "== random shaders"; python tools/regtest.py "$G" "$O/check/reg" 150 && adb shell "rm -rf $T/reg" && adb push "$O/check/reg" $T/ > /dev/null || fail "cannot make the random shaders"
S=$(adb shell "cd $T; chmod 755 regtest; export MESA_SHADER_CACHE_DISABLE=1 $E; ./regtest libvulkan.so reg/*.spv 2>/dev/null | grep spv > reg/stock; timeout 100 ./regtest $T/check/libvulkan_panfrost.so reg/*.spv 2>/dev/null | grep spv > reg/ours; wc -l < reg/stock; wc -l < reg/ours; diff reg/stock reg/ours | grep '^>'" | tr -d '\r'); echo "shaders run on stock and on ours:" $S; [ "$(echo $S)" = "150 150" ] || fail "a shader calculated something else than on the phone's own driver"
fi
if want links; then
cool; echo "== random values between shaders"; python tools/linktest.py "$G" "$O/check/link" 150 && adb shell "rm -rf $T/link" && adb push "$O/check/link" $T/ > /dev/null || fail "cannot make the shader pairs"
S=$(adb shell "cd $T; chmod 755 linktest; export MESA_SHADER_CACHE_DISABLE=1 $E; ./linktest libvulkan.so link 150 2>/dev/null | grep pair > link/stock; timeout 100 ./linktest $T/check/libvulkan_panfrost.so link 150 2>/dev/null | grep pair > link/ours; wc -l < link/stock; wc -l < link/ours; diff link/stock link/ours | grep '^>'" | tr -d '\r'); echo "pairs run on stock and on ours:" $S; [ "$(echo $S)" = "150 150" ] || fail "a pixel shader got other values than on the phone's own driver"
fi
# Pixels that a nearer draw covers are not shaded. The pictures must not show it, the time must. Up to v0.1.0-dev22 the second part took 3.5 to 5 times
# as long as on the phone's own driver. Kraid does not tell which shaders are safe to skip, so there the time does not count.
if want hidden; then
cool; echo "== hidden pixels"; S=$(adb shell "cd $T; chmod 755 depthtest; export $E; ./depthtest libvulkan.so 400 2>/dev/null | grep picture > depth.stock; timeout 100 ./depthtest $T/check/libvulkan_panfrost.so 400 2>/dev/null | grep picture > depth.ours; wc -l < depth.stock; wc -l < depth.ours; diff -u depth.stock depth.ours | grep '^+picture'; SAVE=depth.save ./depthtest libvulkan.so 60 1 4 > /dev/null 2>&1; REFERENCE=depth.save timeout 100 ./depthtest $T/check/libvulkan_panfrost.so 60 1 4 2>/dev/null | tail -1" | tr -d '\r'); echo "pictures on stock and on ours:" $(echo "$S" | cut -c1-60 | head -3); [ "$(echo $S)" = "400 400 OK" ] || fail "a picture with depth, stencil or discards differs from the phone's own driver"
fi
# Up to v0.5.0 a blended draw lost what was below it when only the blend constants changed, an event was set before the draws in front of it were done, and
# a sky exactly on the far plane had holes. Single pixels on the seams between triangles are fine, the phone's own driver has them too.
if want blend; then
cool; echo "== blend constants, events, far plane"; S=$(adb shell "cd $T; chmod 755 blendtest hosttest fartest; export $E; SAVE=blend.save ./blendtest libvulkan.so constants 20 1 > /dev/null 2>&1; REFERENCE=blend.save timeout 60 ./blendtest $T/check/libvulkan_panfrost.so constants 20 3 2>/dev/null | tail -2; EVENT=1 timeout 100 ./hosttest $T/check/libvulkan_panfrost.so 100 2>/dev/null | tail -1; timeout 60 ./fartest $T/check/libvulkan_panfrost.so 300 2>/dev/null | tail -2 | head -1; CROSS=1 timeout 60 ./fartest $T/check/libvulkan_panfrost.so 100 2>/dev/null | tail -2 | head -1" | tr -d '\r'); echo "$S"
echo "$S" | awk '/^OK$/ {ok++} /pictures wrong, [0-9]+ pixels$/ {far++; if ($6 > 10) bad=1} END {exit !(ok==2 && far==2 && !bad)}' || fail "blend constants, events or the far plane"
fi
if want hidden; then
# The time counts against our own driver with the search switched off (16 to 22 ms). The phone's own driver is only shown: it swings between 2.3 and 6.9 ms,
# and on 2026-12-24 a gate stopped because of that. With the search we need 3 to 10 ms, at most half of the time without.
for k in 1 2; do N=$(adb shell "cd $T; export $E KIND=$k TIME=60; ./depthtest libvulkan.so 10 2>/dev/null | grep best; ./depthtest $T/check/libvulkan_panfrost.so 10 2>/dev/null | grep best; PANVK_HSR=0 ./depthtest $T/check/libvulkan_panfrost.so 10 2>/dev/null | grep best" | tr -d '\r' | grep -o '[0-9.]* ms' | tr '\n' ' '); echo "hidden layers on stock, on ours, on ours without the search: $N"; case "$SWITCH" in *KRAID=all*) ;; *) awk -v n="$N" 'BEGIN {split(n, v, " "); exit !(v[3]>0 && v[5]>0 && v[3]<0.7*v[5])}' || fail "hidden pixels are shaded";; esac; done
# In a pass with one or two draws there is nothing to hide, so looking for it must not cost time. Pictures with so few draws must still be right. Each
# round measures without and with patch 0071 right after each other. The time with 0071 jumps between about 6 and 9 ms from run to run, without it
# stays at 9 to 10, so the best of five decides. 0071 needs about 0.6 to 0.8, without it nothing gets under 0.9. Shaders that Kraid compiled never run twice, so there the time does not count.
S=$(adb shell "cd $T; chmod 755 pixeltest; export LIMIT=2 $E; ./depthtest libvulkan.so 200 2>/dev/null | grep picture > depth.stock; timeout 100 ./depthtest $T/check/libvulkan_panfrost.so 200 2>/dev/null | grep picture > depth.ours; wc -l < depth.ours; cmp depth.stock depth.ours && echo same" | tr -d '\r'); [ "$(echo $S)" = "200 same" ] && echo "200 pictures with two draws, all the same" || fail "a picture with two draws differs from the phone's own driver"
N=$(adb shell "cd $T; export MESA_SHADER_CACHE_DISABLE=1 $E; for r in 1 2 3 4 5; do for f in 0 1; do PANVK_HSR_FEW_DRAWS=\$f timeout 60 ./pixeltest $T/check/libvulkan_panfrost.so 300 60 18 2>/dev/null | grep ' ms '; done; done" | tr -d '\r' | grep -o '[0-9.]* ms' | cut -d' ' -f1 | paste - - | awk '$1>0 && $2>0 {n++; if (!a || $1<a) a=$1; if (!b || $2<b) b=$2; r=r $1 "/" $2 " "} END {print n, b/a, r}'); echo "passes with one draw, rounds, best time with the rule against best without, all times: $N"; case "$SWITCH" in *KRAID=all*) ;; *) awk -v n="$N" 'BEGIN {c=split(n, v, " "); exit !(v[1]==5 && v[2]<0.85)}' || fail "the hidden pixel search runs in passes with few draws";; esac
fi
# Small tessellated draws run side by side. The pictures must be the same as one after another, and 300 draws must not take much longer than on the
# phone's own driver. v0.3.1 took 9 times as long.
if want tess; then
cool; echo "== tessellation"; S=$(adb shell "cd $T; chmod 755 tesstest tessrandom; export MESA_SHADER_CACHE_DISABLE=1 $E; PANVK_TESS_BATCH=0 timeout 200 ./tessrandom $T/check/libvulkan_panfrost.so 60 2>/dev/null > tess.off; timeout 200 ./tessrandom $T/check/libvulkan_panfrost.so 60 2>/dev/null > tess.on; tail -1 tess.on; cmp tess.off tess.on && echo same" | tr -d '\r'); [ "$S" = "$(printf 'OK\nsame')" ] && echo "60 random rounds, all the same" || { echo "$S"; fail "tessellated draws look different side by side"; }
N=$(adb shell "cd $T; export $E; for r in 1 2 3; do for l in libvulkan.so $T/check/libvulkan_panfrost.so; do timeout 60 ./tesstest \$l 40 1 2>/dev/null | grep tessellated; done; done" | tr -d '\r' | grep -o '[0-9.]* ms' | tr '\n' ' '); echo "300 draws, stock and ours, three times: $N"; awk -v n="$N" 'BEGIN {split(n, v, " "); for (i = 1; i <= 9; i += 4) {if (!s || v[i] < s) s = v[i] + 0; if (!o || v[i+2] < o) o = v[i+2] + 0} exit !(s > 0 && o > 0 && o < 4 * s)}' || fail "small tessellated draws are slow again"
# Large tessellated draws share their memory and their threads. The pictures must be the same as with one reservation per patch, and a few patches with a
# very high level must not hold up thousands of others, as god rays do. v0.4.0-beta1 took 29 times as long as the phone's own driver, 0070 takes 4 times.
S=$(adb shell "cd $T; export MESA_SHADER_CACHE_DISABLE=1 BIG=1 $E; PANVK_TESS_CHUNK=0 timeout 200 ./tessrandom $T/check/libvulkan_panfrost.so 20 2>/dev/null > tess.off; timeout 200 ./tessrandom $T/check/libvulkan_panfrost.so 20 2>/dev/null > tess.on; tail -1 tess.on; cmp tess.off tess.on && echo same" | tr -d '\r'); [ "$S" = "$(printf 'OK\nsame')" ] && echo "20 rounds of large draws, all the same" || { echo "$S"; fail "large tessellated draws look different"; }
N=$(adb shell "cd $T; export $E; for r in 1 2 3; do for l in libvulkan.so $T/check/libvulkan_panfrost.so; do timeout 60 ./tesstest \$l 40 9 2>/dev/null | grep tessellated; done; done" | tr -d '\r' | grep -o '[0-9.]* ms' | tr '\n' ' '); echo "4096 patches, a few at level 64, stock and ours, three times: $N"; awk -v n="$N" 'BEGIN {split(n, v, " "); for (i = 1; i <= 9; i += 4) {if (!s || v[i] < s) s = v[i] + 0; if (!o || v[i+2] < o) o = v[i+2] + 0} exit !(s > 0 && o > 0 && o < 8 * s)}' || fail "a few patches with a high level hold up the others"
fi
# Clip and cull distances, whole pipelines and libraries. The phone's own driver has none, so the processor says what is right. Nobody writes distances in the
# second part, and libraries must not be slower then. v0.2.0 needed 12 times as long.
if want clip; then
cool; echo "== clip distances"; S=$(adb shell "cd $T; chmod 755 cliptest biastest; export $E; timeout 100 ./cliptest $T/check/libvulkan_panfrost.so 300 2>/dev/null | tail -2" | tr -d '\r'); echo "$S" | head -1; [ "$(echo "$S" | tail -1)" = OK ] || fail "clip distances"
N=$(adb shell "cd $T; export $E TIME=60; timeout 60 ./cliptest $T/check/libvulkan_panfrost.so 2>/dev/null | grep layers" | tr -d '\r' | grep -o '[0-9.]* ms$' | tr '\n' ' '); echo "hidden layers, whole, libraries, linked: $N"; awk -v n="$N" 'BEGIN {split(n, v, " "); exit !(v[1]>0 && v[3]<2*v[1])}' || fail "pipeline libraries are slow"
S=$(adb shell "cd $T; $E timeout 60 ./biastest $T/check/libvulkan_panfrost.so 2>/dev/null | tail -1" | tr -d '\r'); [ "$S" = OK ] && echo "depth bias OK" || fail "depth bias"
fi
# Old depth is only loaded in tiles that are drawn to (patch 0079). An untouched pixel must keep exactly what it had, in every kind of pass. The cases
# with 4 samples also check resolves, with and without draws. The expected pixels are known, so the phone's own driver is not needed here.
if want depth; then
cool; echo "== depth that stays"; adb shell "chmod 755 $T/zsloadtest"; for x in ZTEST=1 "CLOAD=1 ZTEST=1" "FMT=2 STENCIL=1" "FMT=1 SLOADCLEAR=1" "FMT=2 ZCLEAR=1" "PARTIAL=1 ZTEST=1" LAYERS=2 "SECONDARY=1 ZTEST=1" "NOCOLOR=1 ZTEST=1" NODRAW=1 FULL=1 SAMPLES=4 "SAMPLES=4 ZSTORE=1" "SAMPLES=4 NODRAW=1" "SAMPLES=4 PARTIAL=1"; do S=$(adb shell "cd $T; $E $x ROUNDS=30 timeout 60 ./zsloadtest $T/check/libvulkan_panfrost.so 320x180 2>/dev/null" | tr -d '\r'); [ "$(echo "$S" | tail -1)" = OK ] || { echo "$S" | head -5; fail "wrong pixels in a pass with old depth ($x)"; }; done; echo "all pixels exact"
fi
# A pixel shader must see what the pass or the compute work before it wrote (patch 0083).
if want texdata; then
cool; echo "== old texture data"; S=$(adb shell "cd $T; chmod 755 stalecache; $E SECS=1 timeout 60 ./stalecache $T/check/libvulkan_panfrost.so 2>/dev/null | tail -2" | tr -d '\r'); echo "$S" | head -1; [ "$(echo "$S" | tail -1)" = OK ] || fail "pixel shaders read old texture data"
fi
# The processor must see what the GPU wrote as soon as the fence says so, also when its caches still hold the old values. Checked with coherent pools (patch
# 0088) and without. The control expects 5 wrong words per frame and must find exactly those.
if want readback; then
cool; echo "== data from the GPU"; adb shell "chmod 755 $T/hosttest"; for x in A=1 PANVK_KBASE_COHERENT_POOLS=0; do S=$(adb shell "cd $T; $E $x READ=1 timeout 60 ./hosttest $T/check/libvulkan_panfrost.so 200 2>/dev/null" | tr -d '\r'); echo "$x: $(echo "$S" | tail -2 | head -1)"; [ "$(echo "$S" | tail -1)" = OK ] || { echo "$S" | head -5; fail "the processor reads old data"; }; done
S=$(adb shell "cd $T; $E READ=1 CONTROL=1 timeout 60 ./hosttest $T/check/libvulkan_panfrost.so 20 2>/dev/null" | tr -d '\r'); echo "control: $(echo "$S" | tail -2 | head -1)"; echo "$S" | awk '/words wrong/ {n++; if (/: 100 of .* 0 of them old, in 20 of 20 frames$/) k++} {last=$0} END {exit !(n>0 && k==n && last=="FAIL")}' || fail "the test for old data does not find wrong words"
# The same at addresses the program chooses, as emulators map their memory, in both directions. The type that is cached and coherent must be among them.
# Then two tests that must fail: memory from the cached heap without coherence, and data that is overwritten after the submit.
for x in A=1 READ=1; do S=$(adb shell "cd $T; $E PLACED=1 $x timeout 60 ./hosttest $T/check/libvulkan_panfrost.so 100 2>/dev/null" | tr -d '\r'); echo "placed, $x:"; echo "$S" | grep -E "(words|frames) wrong"; [ "$(echo "$S" | tail -1)" = OK ] || { echo "$S" | head -5; fail "memory at a chosen address"; }; echo "$S" | grep -q ", cached, coherent" || fail "no memory type is cached and coherent"; done
for x in "KIND=7 PANVK_KBASE_UNCACHED_HEAP=0" "KIND=7 PANVK_KBASE_UNCACHED_HEAP=0 READ=1" "KIND=15 BREAK=1"; do S=$(adb shell "cd $T; $E PLACED=1 $x timeout 60 ./hosttest $T/check/libvulkan_panfrost.so 20 2>/dev/null" | tr -d '\r'); echo "control, $x: $(echo "$S" | tail -2 | head -1)"; echo "$S" | grep -qE "[1-9][0-9]* of [0-9]+ (words|frames) wrong" || fail "the test at chosen addresses does not find wrong data"; done
fi
# Passes without attachments, as large as the driver allows. They must only cost what is drawn. v0.2.0 needed 3.9 seconds for one, stock 0.09.
if want empty; then
cool; echo "== passes without attachments"; S=$(adb shell "cd $T; chmod 755 emptytest; $E timeout 100 ./emptytest $T/check/libvulkan_panfrost.so 300 2>/dev/null | tail -2" | tr -d '\r'); echo "$S" | head -1; [ "$(echo "$S" | tail -1)" = OK ] || fail "passes without attachments"; [ "$(echo "$S" | grep -o 'pass [0-9]*' | grep -o '[0-9]*')" -lt 50 ] || fail "the GPU walks over empty tiles"
fi
if want scratch; then
cool; echo "== scratch memory"; for x in A=1 ONE=1; do S=$(adb shell "cd $T; $E $x timeout 60 ./scratchtest $T/check/libvulkan_panfrost.so 40 2>/dev/null" | tr -d '\r' | tail -2); echo "$S" | head -1; [ "$(echo "$S" | tail -1)" = OK ] || fail "scratch memory"; done
fi
# Compute shaders with small workgroups. Every value is known. Up to v0.6.0 a workgroup of one thread took 14 times as long as it should, because
# the GPU was not allowed to put several workgroups into one warp (patches 0084 to 0086).
if want compute; then
cool; echo "== compute with small workgroups"; adb shell "chmod 755 $T/threadtest"; for x in A=1 ROBUST=1; do S=$(adb shell "cd $T; $E $x timeout 60 ./threadtest $T/check/libvulkan_panfrost.so values 2>/dev/null | tail -2" | tr -d '\r'); echo "$x: $(echo "$S" | head -1)"; [ "$(echo "$S" | tail -1)" = OK ] || fail "wrong values in compute shaders"; done
S=$(adb shell "cd $T; $E ONLY=arithmetic timeout 60 ./threadtest $T/check/libvulkan_panfrost.so 5 2>/dev/null" | tr -d '\r' | awk '/^arithmetic, (1 thread|256)/ {for (i=1;i<NF;i++) if ($i=="best") print $(i+1)}' | tr '\n' ' '); echo "1 thread per workgroup and 256: $S ms"; echo "$S" | awk '{exit !(NF==2 && $1>0 && $1<3*$2)}' || fail "small workgroups are slow"
fi
# Geometry that does not fit into 8 MB is rendered in parts. With deferred vertex shading, which is how games run, that has to work. With early shading
# the GPU is lost in anything from none to all runs, depending on the state of the phone. That is a known bug, so it is only reported.
if want oom; then
cool; echo "== too little geometry memory"; for x in PANVK_DVS=1 PANVK_DVS=0; do S=$(adb shell "cd $T; export $E PANVK_KBASE_HEAP_CHUNKS=8,8 $x; for c in 1 2 3 4; do (timeout 60 ./drawtest $T/check/libvulkan_panfrost.so 120 0.12 40 > oom.\$c 2>&1; echo exit \$? >> oom.\$c) & done; wait; for c in 1 2 3 4; do tail -2 oom.\$c | tr '\n' ' '; echo; done" | tr -d '\r'); B=$(echo "$S" | grep -vc '^OK'); echo "$x: failed in $B of 4 runs"; [ $x = PANVK_DVS=0 ] || [ "$B" = 0 ] || fail "GPU lost without geometry memory"; done
for x in A=1 PANVK_DVS=0; do S=$(adb shell "cd $T; chmod 755 resubmittest; $E $x PANVK_KBASE_HEAP_CHUNKS=8,8 timeout 60 ./resubmittest $T/check/libvulkan_panfrost.so 10 8 2>/dev/null" | tr -d '\r'); echo "command buffer used again, $x: $(echo "$S" | tail -2 | head -1)"; [ "$(echo "$S" | tail -1)" = OK ] || fail "old picture in a command buffer that is used again"; done
fi
if want stalls; then
cool; echo "== stalls with a busy GPU"; adb push "$R/tools/stalltest.sh" $T/ > /dev/null
L=$(adb shell "cd $T; for r in 1 2 3; do MESA_ANDROID_WSI_AFBC=1 $E timeout 60 ./swaptest $T/check/libvulkan_panfrost.so 200 40 2>/dev/null | tail -1; done" | tr -d '\r' | awk '/average/{v=$4+0; if (!n++ || v<m) m=v} END {print m+0}')
S=$(adb shell "cd $T; export MESA_ANDROID_WSI_AFBC=1 $E; sh stalltest.sh $T/check/libvulkan_panfrost.so $T/check/libvulkan_panfrost.so" | tr -d '\r'); echo "$S"; echo "without the busy program: $L ms"
# Compared with the speed right now, because the tests above heat the phone up. The best of three may take 3 times as long as without the
# busy program. v0.1.0-dev8 takes about 2 times, cool or hot. Separate queue groups took almost 6 times.
echo "$S" | awk -v l="$L" '/not valid/{bad=1} /average/{v=$4+0; if (!n++ || v<m) m=v} END {exit !(!bad && n==3 && l>0 && m<3*l)}' || {
  # A warm phone can double this for every driver. Then the last driver that passed, measured now, decides.
  R2=$(adb shell "cd $T; [ -f ref/libvulkan_panfrost.so ] && export MESA_ANDROID_WSI_AFBC=1 $E && sh stalltest.sh $T/ref/libvulkan_panfrost.so $T/ref/libvulkan_panfrost.so" | tr -d '\r'); echo "the last driver that passed, now:"; echo "$R2"
  printf '%s\n--\n%s\n' "$S" "$R2" | awk '/not valid/{bad=1} /^--/{o=1} /average/{v=$4+0; if (!n[o+0]++ || v<m[o+0]) m[o+0]=v} END {exit !(!bad && n[0]==3 && n[1]==3 && m[0]<1.3*m[1])}' || fail "stalls with a busy GPU"
}
fi
if want vktest; then
cool; echo "== vktest"; adb shell "sh $T/check/vksuite.sh check check '$SWITCH' > /dev/null; cat $T/suite_check.txt" | tr -d '\r' | awk '{print $1, $2}' > "$O/check/vktest.txt"
awk 'NR==FNR{old[$1]=$2; next} {now[$1]=$2; c[$2]++} END {for (r in c) printf "%s %d  ", r, c[r]; print ""; for (n in old) if (old[n]=="pass" && now[n]!="pass") {print "WORSE " n " " now[n]; bad=1} else if (old[n]!="pass" && now[n]=="pass") print "FIXED " n; exit bad}' progress/vktest.txt "$O/check/vktest.txt" || fail "checks that passed before fail now"
fi
if [ -n "${ONLY:-}" ]; then
  RAN=; LEFT=; for p in $PARTS; do if want "$p"; then RAN="$RAN $p"; else LEFT="$LEFT $p"; fi; done
  deliver || fail "cannot copy the package to the phone"
  echo "SMALL GATE OK v$VER"; echo "ran: first checks$RAN"; echo "left out:${LEFT:- nothing}"; exit 0
fi
adb shell "rm -rf $T/ref; cp -r $T/check $T/ref"
# This one measures time and sits at its limit, so a pass can be luck. Remember the old result, or the next run calls it a step back.
awk 'NR==FNR{old[$1]=$2; next} $1=="core.gs_side_effect_passthrough" {$2=old[$1]} {print $1, $2}' progress/vktest.txt "$O/check/vktest.txt" > "$O/check/vktest2.txt" && mv "$O/check/vktest2.txt" "$O/check/vktest.txt"
cp "$O/check/vktest.txt" progress/vktest.txt; python progress/build.py
deliver
echo "PASS v$VER, package is in the phone's Downloads"
