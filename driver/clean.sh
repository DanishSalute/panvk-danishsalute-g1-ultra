#!/bin/bash
# Keeps the disk space of the build small.
# usage: driver/clean.sh        shows what takes space, deletes nothing
#        driver/clean.sh auto   deletes build folders of variants that were not built for 7 days, and test packages (-dev) older than 7 days.
#                               The newest 3 test packages always stay. all.sh does this after every build
#        driver/clean.sh all    deletes everything the build has put into Docker: container, sources and compiler cache. Asks first
# DAYS=<n> changes the 7 days. Betas, releases and finished libraries in driver/out are never deleted.
set -uo pipefail
export MSYS_NO_PATHCONV=1; cd "$(dirname "$0")" || exit 1
DAYS=${DAYS:-7}; [[ $DAYS =~ ^[0-9]+$ ]] || { echo "DAYS must be a number"; exit 1; }
volume() { docker volume inspect panvk-work > /dev/null 2>&1; }
image() { docker image inspect panvk-build > /dev/null 2>&1; }
case "${1:-show}" in
show)
  docker image ls panvk-build
  if volume && image; then echo "Sources, build folders and compiler cache (Docker volume panvk-work):"; docker run --rm --network none -v panvk-work:/work:ro panvk-build sh -c 'cd /work && du -shc -- * | sort -rh'; fi
  [ ! -d out ] || echo "Finished builds and logs in driver/out: $(du -sh out | cut -f1)";;
auto)
  if volume && image; then
    docker run --rm --network none -v panvk-work:/work panvk-build bash -c 'cd /work && find out-* -maxdepth 1 -name .last-build -mmin +'$((DAYS * 1440))' 2>/dev/null | while read -r f; do
      d=${f%/.last-build}; rm -rf -- "$d" "$d.log" "$d.cross.ini" && echo "deleted build folder $d, not used for '"$DAYS"' days"; done'
  fi
  ls -t out/panvk_danishsalute_v*-dev*_mali-g1.adpkg.zip 2>/dev/null | tail -n +4 | while read -r f; do
    [ -z "$(find "$f" -mmin +$((DAYS * 1440)))" ] || { rm -f -- "$f" && echo "deleted old test package ${f#out/}"; }; done;;
all)
  if volume; then
    image || { echo "The container image is gone, so the volume cannot be checked. Run driver/all.sh once, or delete it yourself: docker volume rm panvk-work"; exit 1; }
    # The volume may hold work that no script can bring back. Then nothing is deleted.
    OTHER=$(docker run --rm --network none -v panvk-work:/work:ro panvk-build bash -c 'cd /work && ls -A | grep -vxE "zb|zb\.new|mesa|ccache|out-.*|lost\+found"; true') || { echo "cannot read the volume"; exit 1; }
    [ -z "$OTHER" ] || { echo "Nothing deleted. The volume panvk-work holds files that our scripts did not make:"; echo "$OTHER" | head -20; exit 1; }
  fi
  echo "This deletes the Docker volume panvk-work (Mesa source, build folders, compiler cache) and the image panvk-build."
  echo "Patches in driver/patches and files in driver/out stay. The next build downloads everything again."
  read -r -p "Type yes to delete: " A; [ "$A" = yes ] || { echo "nothing deleted"; exit 0; }
  if volume; then docker volume rm panvk-work || exit 1; fi
  if image; then docker image rm panvk-build > /dev/null || exit 1; fi
  echo "Docker still keeps a build cache of several GB. It is shared with your other projects, which only build slower the next time."
  read -r -p "Type yes to delete the build cache of all projects: " A; [ "$A" != yes ] || docker builder prune -f | tail -1
  echo "On Windows the disk file of Docker stays large, see \"Disk space\" in CONTRIBUTING.md.";;
*) sed -n '2,7s/^# \{0,1\}//p' "$0"; exit 1;;
esac
