#!/system/bin/sh
# Runs every vktest check, each in its own process. usage: vksuite.sh <driver folder> <tag> [ENV=VAL[;ENV=VAL]]
T=/data/local/tmp/vkt; cd $T; F=$(dirname $(pm path com.faux.vktest | head -1 | cut -d: -f2))/lib/arm64/libvkvalidate.so
O=suite_$2.txt; : > $O
for c in $($F --list 2>/dev/null | cut -f1); do
  env $(echo "${3:-A=1}" | tr ';' ' ') timeout 60 $F --check $c --driver-dir $T/$1/ --driver-lib libvulkan_panfrost.so --direct-icd --out $T/s.json > $T/s.txt 2>&1
  x=$?; v=$(grep -oE '"verdict": "[a-z_]*"' s.json 2>/dev/null | cut -d'"' -f4)
  e=$(grep -oE '"error": "[^"]*"' s.json 2>/dev/null | cut -c11-90); [ -z "$v" ] && e=$(grep -iE 'panic|assert|unsupported|abort|fatal' s.txt | head -1 | cut -c1-140)
  echo "$c ${v:-none} $x $e" >> $O; rm -f s.json
done
echo "$2 | $(cut -d' ' -f2 $O | sort | uniq -c | tr -s ' \n' ' ')"; grep -vE '^[^ ]+ (pass|unsupported) ' $O | head -${MAX:-14}
