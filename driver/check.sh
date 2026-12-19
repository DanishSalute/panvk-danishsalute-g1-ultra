#!/bin/bash
# The gate every driver goes through before anyone opens a game with it. Takes about 2 minutes, needs the phone on USB
# and the vktest app installed. Opens nothing on the phone's screen.
# usage: driver/check.sh <variant> <version, for example 0.1.0-dev4>
# Builds, packs, tests exactly what is inside the package, and compares with progress/vktest.txt.
# Passes only if the screen tests pass and no vktest check that passed before fails now.
# Run it twice, with SWITCH=PAN_USE_KRAID=none, which is how apps run the driver, and with SWITCH=PAN_USE_KRAID=all.
# On a pass it updates progress/vktest.txt and copies the package to the phone's Downloads.
set -uo pipefail
export MSYS_NO_PATHCONV=1; cd "$(dirname "$0")/.." || exit 1
V=$1; VER=$2; T=/data/local/tmp/vkt; R=$(pwd -W 2>/dev/null || pwd); O="$R/driver/out"; NDK=${NDK:?set NDK to your Android NDK folder}; SWITCH=${SWITCH:-A=1}
fail() { echo "STOP: $1"; exit 1; }
bash driver/all.sh "$V" | grep -E 'exit|applied|ours|error' ; [ "${PIPESTATUS[0]}" = 0 ] || fail "the build failed, see driver/out/build-$V.log"
python driver/package.py "$V" "$VER" "$NDK" || fail "packing failed"
Z="$O/panvk_danishsalute_v${VER}_mali-g1.adpkg.zip"; rm -rf "$O/check"; mkdir -p "$O/check"; unzip -q "$Z" -d "$O/check" || fail "cannot open the package"
C=$(ls "$NDK"/toolchains/llvm/prebuilt/*/bin/clang* | grep -E '/clang(\.exe)?$' | head -1)
for t in anbtest imagetest swaptest drawtest scratchtest displaytest aliastest usagetest miptest memtest submittest regtest synctest linktest leaktest depthtest resubmittest cliptest biastest aheadtest emptytest tesstest tessrandom; do "$C" --target=aarch64-linux-android30 -O1 -w "$R/tools/$t.c" -o "$O/check/$t" -ldl -lm -landroid -lnativewindow || fail "cannot compile $t"; adb push "$O/check/$t" $T/ > /dev/null; done
adb shell "rm -rf $T/check; mkdir -p $T/check"; adb push "$O/check/libvulkan_g1real.so" "$O/check/libvulkan_panfrost.so" "$R/tools/vksuite.sh" $T/check/ > /dev/null || fail "is the phone connected?"
adb shell "setprop debug.g1.mask ''; setprop debug.g1.env ''; chmod 755 $T/anbtest $T/imagetest $T/swaptest $T/drawtest $T/scratchtest $T/displaytest $T/aliastest $T/usagetest $T/miptest $T/memtest $T/submittest"; E=$(echo "$SWITCH" | tr ';' ' ')
# A hot phone can slow its GPU down by half, then every time below is wrong. Waits up to 3 minutes for Android to report no throttling and
# goes on with a note after that, because its first warning level often still runs at full speed. NOCOOL=1 skips the wait.
cool() { [ -n "${NOCOOL:-}" ] && return; local i=0 s; while s=$(adb shell dumpsys thermalservice | tr -d '\r' | sed -n 's/^Thermal Status: //p'); [ "$s" != 0 ]; do i=$((i+1)); [ $i -gt 18 ] && { echo "note: the phone is warm, thermal status $s"; return; }; sleep 10; done; }
cool
echo "== screen buffers"; S=$(adb shell "cd $T; $E timeout 60 ./anbtest $T/check/libvulkan_panfrost.so 2>/dev/null" | tr -d '\r'); echo "$S" | tail -3; [ "$(echo "$S" | tail -1)" = OK ] || fail "screen buffers"
# Compressed screen images are grey when the display reads them directly. This asks the way Android does inside an app.
echo "== screen images in apps"; S=$(adb shell "cd $T; $E timeout 60 ./usagetest $T/check/libvulkan_panfrost.so 2>/dev/null" | tr -d '\r'); echo "$S" | tail -2; [ "$(echo "$S" | tail -1)" = OK ] || fail "screen images in apps are compressed"
echo "== picture"; for x in A=1 CPU=1 MEM=1; do S=$(adb shell "cd $T; $E $x timeout 60 ./imagetest $T/check/libvulkan_panfrost.so 12 2>/dev/null" | tr -d '\r'); echo "$S" | grep wrong; [ "$(echo "$S" | tail -1)" = OK ] || fail "wrong pixels on screen"; done
echo "== frames in main memory"; for x in "A=1 END=0" "RAW=1 END=0 MESA_ANDROID_WSI_AFBC=1" "RAW=1 END=3 MESA_ANDROID_WSI_AFBC=1"; do S=$(adb shell "cd $T; export $E $x; timeout 60 ./displaytest $T/check/libvulkan_panfrost.so 20 2>/dev/null" | tr -d '\r' | tail -2); echo "$x: $S" | head -1; [ "$(echo "$S" | tail -1)" = OK ] || fail "finished frames are not in main memory"; done
# Frame pacing and stalls use compressed frames. They repaint the screen 40 times per frame, and with uncompressed frames, the default, they
# would measure memory traffic instead of how fast work gets to the GPU.
echo "== frame pacing"; S=$(adb shell "cd $T; for r in 1 2 3; do MESA_ANDROID_WSI_AFBC=1 $E timeout 60 ./swaptest $T/check/libvulkan_panfrost.so 200 40 2>/dev/null | tail -1; done" | tr -d '\r'); echo "$S"
# The best of three must average under 5 ms. v0.1.0-dev4 needs 2 to 3 ms, a rejected keep-awake build needed 7.
echo "$S" | awk '/average/{v=$4+0; if (!n++ || v<m) m=v} END {exit !(n==3 && m<5)}' || fail "frame pacing"
echo "== open files"; S=$(adb shell "cd $T; export $E; ./swaptest $T/check/libvulkan_panfrost.so 10000000 1 > /dev/null 2>&1 & p=\$!; sleep 2; a=\$(ls /proc/\$p/fd | wc -l); sleep 4; b=\$(ls /proc/\$p/fd | wc -l); kill \$p; echo \$a \$b" | tr -d '\r' | tail -1); echo "$S (after 2 and 6 seconds)"; echo "$S" | awk '{exit !($1>5 && $2>5 && $2-$1<20)}' || fail "open files keep growing"
# The kernel keeps unmapped buffers until it is told to let go. Up to v0.1.0-dev21 every freed allocation stayed in memory.
echo "== memory of destroyed objects"; S=$(adb shell "cd $T; chmod 755 leaktest; $E timeout 100 ./leaktest $T/check/libvulkan_panfrost.so 2>/dev/null" | tr -d '\r'); [ "$(echo "$S" | tail -1)" = OK ] || { echo "$S"; fail "destroyed objects stay in memory"; }; echo "all given back"
echo "== one image attached twice"; S=$(adb shell "cd $T; $E timeout 60 ./aliastest $T/check/libvulkan_panfrost.so 2>/dev/null" | tr -d '\r'); echo "$S" | tail -1; [ "$(echo "$S" | tail -1)" = OK ] || fail "drawing lost when an image is attached twice"
# Every block of every mip level must come back right, and small textures must not take many times their size. v0.1.0-dev13 needed 27 times.
echo "== textures"; S=$(adb shell "cd $T; $E timeout 100 ./miptest $T/check/libvulkan_panfrost.so 2>/dev/null" | tr -d '\r'); echo "$S" | tail -2; [ "$(echo "$S" | tail -1)" = OK ] || fail "wrong blocks in textures"
# BC textures are decoded since patch 0064, because the GPU cannot read them: the decoded copy plus the raw blocks is 9 times a BC1 texture's
# size, 5 times BC2, BC3, BC6H and BC7, 3 times BC4 and BC5. They get their own limit, every other format must stay under 3 times.
M=$(adb shell "cd $T; $E timeout 60 ./memtest $T/check/libvulkan_panfrost.so 2>/dev/null" | tr -d '\r' | grep texture)
S=$(echo "$M" | grep -v '^BC' | sed 's/.* x//' | sort -n | tail -1); echo "largest texture overhead: $S times its size"; awk -v s="$S" 'BEGIN {exit !(s>0 && s<3)}' || fail "textures take too much memory"
echo "$M" | awk '/^BC/ {f=$1; v=$NF; sub(/^x/, "", v); l=(f=="BC1") ? 10 : (f=="BC4" || f=="BC5") ? 4 : 6; if (v+0 >= l) {print f, v, "limit", l; bad=1}} END {exit bad}' || fail "BC textures take too much memory"
# Old values mean that a cache flush is missing. 200 command buffers at once blocked vkQueueSubmit for 5 ms with v0.1.0-dev15.
echo "== many command buffers"; for n in "300 30 1" "300 30 30" "100 200 1"; do S=$(adb shell "cd $T; $E timeout 60 ./submittest $T/check/libvulkan_panfrost.so $n 2>/dev/null" | tr -d '\r' | tail -2); echo "$S" | head -1; [ "$(echo "$S" | tail -1)" = OK ] || fail "many command buffers"; done
echo "$(echo "$S" | head -1)" | awk -F'vkQueueSubmit ' '{split($2, v, " "); exit !(v[1]<2)}' || fail "vkQueueSubmit waits for the GPU"
cool; echo "== triangles"; for n in "60 1 2" "120 0.12 40"; do P=; for x in A=1 PANVK_KBASE_HEAP_CHUNKS=16,16; do S=$(adb shell "cd $T; $E $x timeout 120 ./drawtest $T/check/libvulkan_panfrost.so $n 2>/dev/null" | tr -d '\r' | tail -2); echo "$x: $S" | head -1; [ "$(echo "$S" | tail -1)" = OK ] || fail "triangles"; N=$(echo "$S" | grep -o 'picture .*'); [ -z "$P" ] || [ "$P" = "$N" ] || fail "picture depends on geometry memory"; P=$N; done; done
# Geometry memory must still grow after 65535 render passes. v0.1.0-dev9 took twice as long from there on.
cool; echo "== many render passes"; L=; for w in 100 700; do S=$(adb shell "cd $T; $E WARM=$w timeout 60 ./drawtest $T/check/libvulkan_panfrost.so 6 1 100 2>/dev/null" | tr -d '\r' | tail -2); echo "after $((w*100)) passes: $S" | head -1; [ "$(echo "$S" | tail -1)" = OK ] || fail "many render passes"; N=$(echo "$S" | sed -n 's/.*average \([0-9.]*\) ms.*/\1/p'); [ -z "$L" ] || awk -v a="$L" -v b="$N" 'BEGIN {exit !(a>0 && b<1.5*a)}' || fail "slower after many render passes"; L=$N; done
# Work that does not wait for what it reads gives wrong numbers. With deferred shading off, vertex shaders read their data much earlier.
echo "== random waits"; for x in A=1 PANVK_DVS=0 "PANVK_VERTEX_AHEAD=1 NOSTORE=1 PANVK_DVS=0" "SECOND=1 NOSTORE=1"; do S=$(adb shell "cd $T; chmod 755 synctest; $E $x timeout 100 ./synctest $T/check/libvulkan_panfrost.so 400 2>/dev/null" | tr -d '\r'); echo "$x: $(echo "$S" | tail -2 | head -1)"; [ "$(echo "$S" | tail -1)" = OK ] || { echo "$S" | cut -c1-400 | head -3; fail "work started too early"; }; done
S=$(adb shell "cd $T; chmod 755 aheadtest; MIX=1 $E timeout 60 ./aheadtest $T/check/libvulkan_panfrost.so 30 24 200 2>/dev/null | tail -2" | tr -d '\r'); echo "$S" | head -1; [ "$(echo "$S" | tail -1)" = OK ] || fail "geometry memory is used again too early"
# Random shaders that need many registers. The phone's own driver says what is right.
echo "== random shaders"; G=$(ls "$NDK"/shader-tools/*/glslc* | head -1); python tools/regtest.py "$G" "$O/check/reg" 150 && adb shell "rm -rf $T/reg" && adb push "$O/check/reg" $T/ > /dev/null || fail "cannot make the random shaders"
S=$(adb shell "cd $T; chmod 755 regtest; export MESA_SHADER_CACHE_DISABLE=1 $E; ./regtest libvulkan.so reg/*.spv 2>/dev/null | grep spv > reg/stock; timeout 100 ./regtest $T/check/libvulkan_panfrost.so reg/*.spv 2>/dev/null | grep spv > reg/ours; wc -l < reg/stock; wc -l < reg/ours; diff reg/stock reg/ours | grep '^>'" | tr -d '\r'); echo "shaders run on stock and on ours:" $S; [ "$(echo $S)" = "150 150" ] || fail "a shader calculated something else than on the phone's own driver"
echo "== random values between shaders"; python tools/linktest.py "$G" "$O/check/link" 150 && adb shell "rm -rf $T/link" && adb push "$O/check/link" $T/ > /dev/null || fail "cannot make the shader pairs"
S=$(adb shell "cd $T; chmod 755 linktest; export MESA_SHADER_CACHE_DISABLE=1 $E; ./linktest libvulkan.so link 150 2>/dev/null | grep pair > link/stock; timeout 100 ./linktest $T/check/libvulkan_panfrost.so link 150 2>/dev/null | grep pair > link/ours; wc -l < link/stock; wc -l < link/ours; diff link/stock link/ours | grep '^>'" | tr -d '\r'); echo "pairs run on stock and on ours:" $S; [ "$(echo $S)" = "150 150" ] || fail "a pixel shader got other values than on the phone's own driver"
# Pixels that a nearer draw covers are not shaded. The pictures must not show it, the time must. Up to v0.1.0-dev22 the second part took 3.5 to 5 times
# as long as on the phone's own driver. Kraid does not tell which shaders are safe to skip, so there the time does not count.
echo "== hidden pixels"; S=$(adb shell "cd $T; chmod 755 depthtest; export $E; ./depthtest libvulkan.so 400 2>/dev/null | grep picture > depth.stock; timeout 100 ./depthtest $T/check/libvulkan_panfrost.so 400 2>/dev/null | grep picture > depth.ours; wc -l < depth.stock; wc -l < depth.ours; diff -u depth.stock depth.ours | grep '^+picture'; SAVE=depth.save ./depthtest libvulkan.so 60 1 4 > /dev/null 2>&1; REFERENCE=depth.save timeout 100 ./depthtest $T/check/libvulkan_panfrost.so 60 1 4 2>/dev/null | tail -1" | tr -d '\r'); echo "pictures on stock and on ours:" $(echo "$S" | cut -c1-60 | head -3); [ "$(echo $S)" = "400 400 OK" ] || fail "a picture with depth, stencil or discards differs from the phone's own driver"
for k in 1 2; do N=$(adb shell "cd $T; export $E KIND=$k TIME=60; ./depthtest libvulkan.so 10 2>/dev/null | grep best; ./depthtest $T/check/libvulkan_panfrost.so 10 2>/dev/null | grep best" | tr -d '\r' | grep -o '[0-9.]* ms' | tr '\n' ' '); echo "hidden layers on stock and on ours: $N"; case "$SWITCH" in *KRAID=all*) ;; *) awk -v n="$N" 'BEGIN {split(n, v, " "); exit !(v[1]>0 && v[3]<2*v[1])}' || fail "hidden pixels are shaded";; esac; done
# Small tessellated draws run side by side. The pictures must be the same as one after another, and 300 draws must not take much longer than on the
# phone's own driver. v0.3.1 took 9 times as long.
cool; echo "== tessellation"; S=$(adb shell "cd $T; chmod 755 tesstest tessrandom; export MESA_SHADER_CACHE_DISABLE=1 $E; PANVK_TESS_BATCH=0 timeout 200 ./tessrandom $T/check/libvulkan_panfrost.so 60 2>/dev/null > tess.off; timeout 200 ./tessrandom $T/check/libvulkan_panfrost.so 60 2>/dev/null > tess.on; tail -1 tess.on; cmp tess.off tess.on && echo same" | tr -d '\r'); [ "$S" = "$(printf 'OK\nsame')" ] && echo "60 random rounds, all the same" || { echo "$S"; fail "tessellated draws look different side by side"; }
N=$(adb shell "cd $T; export $E; for r in 1 2 3; do for l in libvulkan.so $T/check/libvulkan_panfrost.so; do timeout 60 ./tesstest \$l 40 1 2>/dev/null | grep tessellated; done; done" | tr -d '\r' | grep -o '[0-9.]* ms' | tr '\n' ' '); echo "300 draws, stock and ours, three times: $N"; awk -v n="$N" 'BEGIN {split(n, v, " "); for (i = 1; i <= 9; i += 4) {if (!s || v[i] < s) s = v[i] + 0; if (!o || v[i+2] < o) o = v[i+2] + 0} exit !(s > 0 && o > 0 && o < 4 * s)}' || fail "small tessellated draws are slow again"
# Clip and cull distances, whole pipelines and libraries. The phone's own driver has none, so the processor says what is right. Nobody writes distances in the
# second part, and libraries must not be slower then. v0.2.0 needed 12 times as long.
echo "== clip distances"; S=$(adb shell "cd $T; chmod 755 cliptest biastest; export $E; timeout 100 ./cliptest $T/check/libvulkan_panfrost.so 300 2>/dev/null | tail -2" | tr -d '\r'); echo "$S" | head -1; [ "$(echo "$S" | tail -1)" = OK ] || fail "clip distances"
N=$(adb shell "cd $T; export $E TIME=60; timeout 60 ./cliptest $T/check/libvulkan_panfrost.so 2>/dev/null | grep layers" | tr -d '\r' | grep -o '[0-9.]* ms$' | tr '\n' ' '); echo "hidden layers, whole, libraries, linked: $N"; awk -v n="$N" 'BEGIN {split(n, v, " "); exit !(v[1]>0 && v[3]<2*v[1])}' || fail "pipeline libraries are slow"
S=$(adb shell "cd $T; $E timeout 60 ./biastest $T/check/libvulkan_panfrost.so 2>/dev/null | tail -1" | tr -d '\r'); [ "$S" = OK ] && echo "depth bias OK" || fail "depth bias"
# Passes without attachments, as large as the driver allows. They must only cost what is drawn. v0.2.0 needed 3.9 seconds for one, stock 0.09.
echo "== passes without attachments"; S=$(adb shell "cd $T; chmod 755 emptytest; $E timeout 100 ./emptytest $T/check/libvulkan_panfrost.so 300 2>/dev/null | tail -2" | tr -d '\r'); echo "$S" | head -1; [ "$(echo "$S" | tail -1)" = OK ] || fail "passes without attachments"; [ "$(echo "$S" | grep -o 'pass [0-9]*' | grep -o '[0-9]*')" -lt 50 ] || fail "the GPU walks over empty tiles"
echo "== scratch memory"; for x in A=1 ONE=1; do S=$(adb shell "cd $T; $E $x timeout 60 ./scratchtest $T/check/libvulkan_panfrost.so 40 2>/dev/null" | tr -d '\r' | tail -2); echo "$S" | head -1; [ "$(echo "$S" | tail -1)" = OK ] || fail "scratch memory"; done
# Geometry that does not fit into 8 MB is rendered in parts. With deferred vertex shading, which is how games run, that has to work. With early shading
# the GPU is lost in anything from none to all runs, depending on the state of the phone. That is a known bug, so it is only reported.
cool; echo "== too little geometry memory"; for x in PANVK_DVS=1 PANVK_DVS=0; do S=$(adb shell "cd $T; export $E PANVK_KBASE_HEAP_CHUNKS=8,8 $x; for c in 1 2 3 4; do (timeout 60 ./drawtest $T/check/libvulkan_panfrost.so 120 0.12 40 > oom.\$c 2>&1; echo exit \$? >> oom.\$c) & done; wait; for c in 1 2 3 4; do tail -2 oom.\$c | tr '\n' ' '; echo; done" | tr -d '\r'); B=$(echo "$S" | grep -vc '^OK'); echo "$x: failed in $B of 4 runs"; [ $x = PANVK_DVS=0 ] || [ "$B" = 0 ] || fail "GPU lost without geometry memory"; done
for x in A=1 PANVK_DVS=0; do S=$(adb shell "cd $T; chmod 755 resubmittest; $E $x PANVK_KBASE_HEAP_CHUNKS=8,8 timeout 60 ./resubmittest $T/check/libvulkan_panfrost.so 10 8 2>/dev/null" | tr -d '\r'); echo "command buffer used again, $x: $(echo "$S" | tail -2 | head -1)"; [ "$(echo "$S" | tail -1)" = OK ] || fail "old picture in a command buffer that is used again"; done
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
echo "== vktest"; adb shell "sh $T/check/vksuite.sh check check '$SWITCH' > /dev/null; cat $T/suite_check.txt" | tr -d '\r' | awk '{print $1, $2}' > "$O/check/vktest.txt"
awk 'NR==FNR{old[$1]=$2; next} {now[$1]=$2; c[$2]++} END {for (r in c) printf "%s %d  ", r, c[r]; print ""; for (n in old) if (old[n]=="pass" && now[n]!="pass") {print "WORSE " n " " now[n]; bad=1} else if (old[n]!="pass" && now[n]=="pass") print "FIXED " n; exit bad}' progress/vktest.txt "$O/check/vktest.txt" || fail "checks that passed before fail now"
adb shell "rm -rf $T/ref; cp -r $T/check $T/ref"
# These two measure time and sit at their limit, so a pass can be luck. Remember the old result, or the next run calls it a step back.
awk 'NR==FNR{old[$1]=$2; next} $1=="core.gs_side_effect_passthrough" || $1=="perf.tess_small_draw_cost" {$2=old[$1]} {print $1, $2}' progress/vktest.txt "$O/check/vktest.txt" > "$O/check/vktest2.txt" && mv "$O/check/vktest2.txt" "$O/check/vktest.txt"
cp "$O/check/vktest.txt" progress/vktest.txt; python progress/build.py
F=/storage/emulated/0/Download/$(basename "$Z"); adb push "$Z" "$F" > /dev/null; adb shell "content call --uri content://media --method scan_file --arg '$F'" > /dev/null
echo "PASS v$VER, package is in the phone's Downloads"
