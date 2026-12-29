#!/bin/bash
# Builds the container, then the drivers named on the command line. usage: all.sh plain kraid
# Results and logs go to out/ next to this script. At the end clean.sh deletes old test builds, KEEP=1 skips that.
export MSYS_NO_PATHCONV=1 BUILDX_NO_DEFAULT_ATTESTATIONS=1; cd "$(dirname "$0")" || exit 1; mkdir -p out
H=$(pwd -W 2>/dev/null || pwd)
OLD=$(docker image inspect -f '{{.Id}}' panvk-build 2>/dev/null)
for t in 1 2 3; do docker build -t panvk-build . > out/docker-build.log 2>&1; r=$?; [ $r = 0 ] && break; sleep 15; done
echo "## container exit $r"; [ $r = 0 ] || { grep -E '^(#[0-9]+ )?(ERROR|E:)' out/docker-build.log | tail -5; exit 1; }
if [ -n "$OLD" ] && [ "$OLD" != "$(docker image inspect -f '{{.Id}}' panvk-build)" ]; then
  docker image rm "$OLD" > /dev/null 2>&1  # some Docker versions have deleted it already
  docker image inspect "$OLD" > /dev/null 2>&1 && echo "## the older container image is still in use, delete it later with: docker image rm ${OLD:7:12}" || echo "## the older container image is deleted"
fi
for v in "$@"; do
  docker run --rm --name panvk-$v -v panvk-work:/work -v "$H/build.sh:/build.sh:ro" -v "$H/patches:/patches:ro" -v "$H/out:/out" panvk-build bash /build.sh $v > out/build-$v.log 2>&1; r=$?
  echo "## $v exit $r"; grep -vE '^APPLY|^Applying' out/build-$v.log | tail -12 | cut -c1-200; [ $r = 0 ] || exit 1
done
[ -n "${KEEP:-}" ] || bash clean.sh auto
