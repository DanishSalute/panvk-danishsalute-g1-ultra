#!/bin/bash
# Turns a source edit into the next patch. usage: driver/edit.sh <edit.py> <commit message file>
# edit.py runs inside the Mesa tree with our patches applied. The result lands in driver/patches/.
set -e; export MSYS_NO_PATHCONV=1; D=$(cd "$(dirname "$0")" && pwd); mkdir -p "$D/out/edit"
cp "$1" "$D/out/edit/edit.py"; cp "$2" "$D/out/edit/msg"; cd "$D"; H=$(pwd -W 2>/dev/null || pwd)
N=$((10#$(ls patches | tail -1 | cut -c1-4) + 1))  # numbers of removed patches are not used again
docker run --rm -i -v panvk-work:/work -v "$H/patches:/patches" -v "$H/out/edit:/e:ro" panvk-build bash -s <<S
set -e; git config --global --add safe.directory '*'; git config --global user.name build; git config --global user.email build@localhost; cd /work/mesa
git am --abort 2>/dev/null || true; git checkout -q -f -B ours ours-base; git clean -fdq src; for f in /patches/*.patch; do git am -q "\$f"; done
python3 /e/edit.py; git add -A src; git commit -q -F /e/msg; git format-patch -1 --start-number $N -o /patches; git show --stat HEAD | tail -3; rm -f .git/ours-applied
S
