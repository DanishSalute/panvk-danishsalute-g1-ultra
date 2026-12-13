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
for t in anbtest imagetest swaptest drawtest scratchtest displaytest; do "$C" --target=aarch64-linux-android30 -O1 -w "$R/tools/$t.c" -o "$O/check/$t" -ldl -landroid -lnativewindow || fail "cannot compile $t"; adb push "$O/check/$t" $T/ > /dev/null; done
adb shell "rm -rf $T/check; mkdir -p $T/check"; adb push "$O/check/libvulkan_g1real.so" "$O/check/libvulkan_panfrost.so" "$R/tools/vksuite.sh" $T/check/ > /dev/null || fail "is the phone connected?"
adb shell "setprop debug.g1.mask ''; setprop debug.g1.env ''; chmod 755 $T/anbtest $T/imagetest $T/swaptest $T/drawtest $T/scratchtest $T/displaytest"; E=$(echo "$SWITCH" | tr ';' ' ')
echo "== screen buffers"; S=$(adb shell "cd $T; $E timeout 60 ./anbtest $T/check/libvulkan_panfrost.so 2>/dev/null" | tr -d '\r'); echo "$S" | tail -3; [ "$(echo "$S" | tail -1)" = OK ] || fail "screen buffers"
echo "== picture"; for x in A=1 CPU=1 MEM=1; do S=$(adb shell "cd $T; $E $x timeout 60 ./imagetest $T/check/libvulkan_panfrost.so 12 2>/dev/null" | tr -d '\r'); echo "$S" | grep wrong; [ "$(echo "$S" | tail -1)" = OK ] || fail "wrong pixels on screen"; done
echo "== frames in main memory"; for x in "A=1 END=0" "RAW=1 END=0" "RAW=1 END=3"; do S=$(adb shell "cd $T; export $E $x; timeout 60 ./displaytest $T/check/libvulkan_panfrost.so 20 2>/dev/null" | tr -d '\r' | tail -2); echo "$x: $S" | head -1; [ "$(echo "$S" | tail -1)" = OK ] || fail "finished frames are not in main memory"; done
echo "== frame pacing"; S=$(adb shell "cd $T; for r in 1 2 3; do $E timeout 60 ./swaptest $T/check/libvulkan_panfrost.so 200 40 2>/dev/null | tail -1; done" | tr -d '\r'); echo "$S"
# The best of three must average under 5 ms. v0.1.0-dev4 needs 2 to 3 ms, a rejected keep-awake build needed 7.
echo "$S" | awk '/average/{v=$4+0; if (!n++ || v<m) m=v} END {exit !(n==3 && m<5)}' || fail "frame pacing"
echo "== open files"; S=$(adb shell "cd $T; export $E; ./swaptest $T/check/libvulkan_panfrost.so 10000000 1 > /dev/null 2>&1 & p=\$!; sleep 2; a=\$(ls /proc/\$p/fd | wc -l); sleep 4; b=\$(ls /proc/\$p/fd | wc -l); kill \$p; echo \$a \$b" | tr -d '\r' | tail -1); echo "$S (after 2 and 6 seconds)"; echo "$S" | awk '{exit !($1>5 && $2>5 && $2-$1<20)}' || fail "open files keep growing"
echo "== triangles"; for n in "60 1 2" "120 0.12 40"; do P=; for x in A=1 PANVK_KBASE_HEAP_CHUNKS=8,8; do S=$(adb shell "cd $T; $E $x timeout 120 ./drawtest $T/check/libvulkan_panfrost.so $n 2>/dev/null" | tr -d '\r' | tail -2); echo "$x: $S" | head -1; [ "$(echo "$S" | tail -1)" = OK ] || fail "triangles"; N=$(echo "$S" | grep -o 'picture .*'); [ -z "$P" ] || [ "$P" = "$N" ] || fail "picture depends on geometry memory"; P=$N; done; done
echo "== scratch memory"; for x in A=1 ONE=1; do S=$(adb shell "cd $T; $E $x timeout 60 ./scratchtest $T/check/libvulkan_panfrost.so 40 2>/dev/null" | tr -d '\r' | tail -2); echo "$S" | head -1; [ "$(echo "$S" | tail -1)" = OK ] || fail "scratch memory"; done
echo "== stalls with a busy GPU"; adb push "$R/tools/stalltest.sh" $T/ > /dev/null; S=$(adb shell "cd $T; export $E; sh stalltest.sh $T/check/libvulkan_panfrost.so $T/check/libvulkan_panfrost.so" | tr -d '\r'); echo "$S"
# The best of three must average under 6 ms. v0.1.0-dev5 needs 2 to 3 ms, separate queue groups needed 10 or more.
echo "$S" | awk '/not valid/{bad=1} /average/{v=$4+0; if (!n++ || v<m) m=v} END {exit !(!bad && n==3 && m<6)}' || fail "stalls with a busy GPU"
echo "== vktest"; adb shell "sh $T/check/vksuite.sh check check '$SWITCH' > /dev/null; cat $T/suite_check.txt" | tr -d '\r' | awk '{print $1, $2}' > "$O/check/vktest.txt"
awk 'NR==FNR{old[$1]=$2; next} {now[$1]=$2; c[$2]++} END {for (r in c) printf "%s %d  ", r, c[r]; print ""; for (n in old) if (old[n]=="pass" && now[n]!="pass") {print "WORSE " n " " now[n]; bad=1} else if (old[n]!="pass" && now[n]=="pass") print "FIXED " n; exit bad}' progress/vktest.txt "$O/check/vktest.txt" || fail "checks that passed before fail now"
cp "$O/check/vktest.txt" progress/vktest.txt; python progress/build.py
F=/storage/emulated/0/Download/$(basename "$Z"); adb push "$Z" "$F" > /dev/null; adb shell "content call --uri content://media --method scan_file --arg '$F'" > /dev/null
echo "PASS v$VER, package is in the phone's Downloads"
