#!/bin/bash
# Host test of the BC1 -> ASTC 4x4 transcoder (patch 0065). Runs in the build container against the Mesa tree in the
# panvk-work volume, so the phone is not needed. Every block is decoded by Mesa's ASTC decoder and compared with the
# exact BC1 colours. usage: tools/bc1astc/run.sh [blocks]   NEAR=<n> makes endpoints n levels apart, as real encoders do.
set -e; export MSYS_NO_PATHCONV=1; cd "$(dirname "$0")"; H=$(pwd -W 2>/dev/null || pwd)
docker run --rm -e NEAR -v panvk-work:/work -v "$H:/t:ro" panvk-build bash -c "
set -e; mkdir /b; cd /b; M=/work/mesa; G=/work/out-plain/src
D='-DHAVE_PTHREAD -D_GNU_SOURCE -DHAVE_ENDIAN_H -DHAVE_STRUCT_TIMESPEC -DHAVE_TIMESPEC_GET -DUTIL_ARCH_LITTLE_ENDIAN=1 -DUTIL_ARCH_BIG_ENDIAN=0'
I=\"-I\$M/src -I\$M/include -I\$M/src/util -I\$G -I\$M/src/panfrost/vulkan/bc -I/t\"
g++ -O2 -std=c++17 \$D \$I -c /t/astc_dec.cpp
for f in texcompress_astc_luts texcompress_astc_luts_wrap; do g++ -O2 -std=c++17 \$D \$I -c \$M/src/util/\$f.cpp; done
gcc -O2 \$D \$I -c \$M/src/util/half_float.c
gcc -O2 -Wall -Wno-unused-function \$I -c /t/test_bc1astc.c
g++ *.o -lm -o test_bc1astc; ./test_bc1astc ${1:-2000000}"
