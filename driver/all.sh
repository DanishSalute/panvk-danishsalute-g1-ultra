#!/bin/bash
# Builds the container, then the drivers named on the command line. usage: all.sh plain kraid
# Results and logs go to out/ next to this script.
export MSYS_NO_PATHCONV=1; cd "$(dirname "$0")" || exit 1; mkdir -p out
H=$(pwd -W 2>/dev/null || pwd)
for t in 1 2 3; do docker build -t panvk-build . > out/docker-build.log 2>&1; r=$?; [ $r = 0 ] && break; sleep 15; done
echo "## container exit $r"; [ $r = 0 ] || { grep -E '^(#[0-9]+ )?(ERROR|E:)' out/docker-build.log | tail -5; exit 1; }
for v in "$@"; do
  docker run --rm --name panvk-$v -v panvk-work:/work -v "$H/build.sh:/build.sh:ro" -v "$H/patches:/patches:ro" -v "$H/out:/out" panvk-build bash /build.sh $v > out/build-$v.log 2>&1; r=$?
  echo "## $v exit $r"; grep -vE '^APPLY|^Applying' out/build-$v.log | tail -12 | cut -c1-200; [ $r = 0 ] || exit 1
done
