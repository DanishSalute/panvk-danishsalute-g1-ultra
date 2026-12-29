#!/bin/bash
# Builds our driver inside the panvk-build container: Mesa, the Android patches of zenithblue-oss, and then patches/. The source tree lives in the Docker volume at /work.
# usage: build.sh <variant> [extra meson options]
#   plain   Mesa's older Mali shader compiler only
#   kraid   also builds Kraid, Mesa's Rust shader compiler
# Every build starts from the clean base and applies patches/*.patch in order, so removing a patch rolls it back.
# The finished library goes to /out/<variant>/.
# APPLY_ONLY=1 stops before the build. It only shows that every patch applies.
set -euo pipefail
V=$1; shift; ZB_REV=cf70e02b918e1864cbcd746a7fefa57b96c673ce; MESA_REV=5a07217f034b3e50d8c7c7794f97a2df1742613b
cd /work; git config --global user.name build; git config --global user.email build@localhost; git config --global --add safe.directory '*'
# Only this one version and only the folders the build needs: about 50 MB instead of 4 GB. An older full copy is replaced, its built tools stay.
if [ "$(git -C zb rev-parse -q --verify HEAD 2>/dev/null)" != "$ZB_REV" ] || [ ! -f zb/.git/shallow ]; then
  rm -rf zb.new; git init -q zb.new; git -C zb.new remote add origin https://github.com/zenithblue-oss/panvk-kbase-android
  git -C zb.new sparse-checkout set --no-cone '/*' '!/apps/' '!/validation/' '!/worklogs/'
  git -C zb.new fetch -q --depth 1 --filter=blob:none origin "$ZB_REV"; git -C zb.new checkout -q --detach FETCH_HEAD
  for d in build work; do [ ! -d zb/$d ] || mv zb/$d zb.new/; done
  rm -rf zb; mv zb.new zb
fi
if ! git -C mesa rev-parse -q --verify refs/tags/ours-base >/dev/null 2>&1; then
  rm -rf mesa; git init -q mesa; git -C mesa remote add origin https://gitlab.freedesktop.org/mesa/mesa.git
  git -C mesa fetch -q --depth 1 origin "$MESA_REV"; git -C mesa checkout -q --detach FETCH_HEAD
  sh zb/scripts/prepare-rc5-tree.sh --mesa /work/mesa
  git -C mesa tag ours-base
fi
git -C mesa am --abort 2>/dev/null || true
# Only touch the tree when the patches changed, so unchanged builds stay quick.
WANT=$(cat /patches/*.patch 2>/dev/null | sha256sum | cut -d' ' -f1)
if [ "$(cat mesa/.git/ours-applied 2>/dev/null)" != "$WANT" ]; then
  git -C mesa checkout -q -f -B ours ours-base
  for f in /patches/*.patch; do [ -e "$f" ] || continue; git -C mesa am -q "$f"; echo "applied $(basename "$f")"; done
  echo "$WANT" > mesa/.git/ours-applied
fi
echo "base $(git -C mesa rev-parse --short ours-base), our patches: $(git -C mesa rev-list --count ours-base..HEAD)"
[ -n "${APPLY_ONLY:-}" ] && exit 0
OPTS="$*"; [ "$V" = kraid ] && OPTS="-Dpanfrost-rust=true $OPTS"; [ "$V" = plain ] && OPTS="-Dpanfrost-rust=false $OPTS"
# The base's build script has no hook for extra options, so add them in a copy.
sed "s|-Dcpp_link_args=-static-libstdc++|-Dcpp_link_args=-static-libstdc++ $OPTS|" zb/scripts/build-android.sh > zb/scripts/build-android-ours.sh
if [ "$V" = kraid ]; then
  grep -q '^rust' zb/meson/android-aarch64.ini || sed -i "s|^strip = .*|&\nrust = ['rustc', '--target=aarch64-linux-android', '-Clinker=aarch64-linux-android29-clang']|" zb/meson/android-aarch64.ini
fi
export MESA=/work/mesa BDIR=/work/out-$V DDIR=/out/$V PATH="/usr/lib/ccache:$PATH" CCACHE_MAXSIZE=1G
mkdir -p "$BDIR"; touch "$BDIR/.last-build"  # clean.sh deletes build folders by the age of this file
rm -f "$DDIR"/*.so
time sh zb/scripts/build-android-ours.sh --profile g615-v11-csf --api 29 --ndk /opt/android-sdk/ndk
ls -la "$DDIR"; sha256sum "$DDIR"/*.so
