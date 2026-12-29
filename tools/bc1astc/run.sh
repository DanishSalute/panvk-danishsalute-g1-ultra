#!/bin/bash
# Host tests of the BC1 and BC3 -> ASTC 4x4 transcoders (patches 0065, 0067). Run in the build container against the Mesa
# tree in the panvk-work volume, so the phone is not needed. Every ASTC block is decoded by Mesa's ASTC decoder.
#   test_bc1astc: exact BC1 colours, per block class. NEAR=<n> makes endpoints n levels apart, as real encoders do.
#   test_bc3astc: BC3 -> ASTC against today's BC3 -> ETC2 transcoder, colour and alpha in dB, on random blocks and pictures.
# Needs the build folder of the variant plain: run driver/all.sh plain first. clean.sh deletes that folder after 7 days.
# usage: tools/bc1astc/run.sh [blocks]
set -e; export MSYS_NO_PATHCONV=1; cd "$(dirname "$0")"; H=$(pwd -W 2>/dev/null || pwd)
docker run --rm -e NEAR -v panvk-work:/work:ro -v "$H:/t:ro" panvk-build bash -c "
set -e; mkdir /b; cd /b; M=/work/mesa; G=/work/out-plain/src; BC=\$M/src/panfrost/vulkan/bc; HB=/work/zb/tests/bc-host
D='-DHAVE_PTHREAD -D_GNU_SOURCE -DHAVE_ENDIAN_H -DHAVE_STRUCT_TIMESPEC -DHAVE_TIMESPEC_GET -DUTIL_ARCH_LITTLE_ENDIAN=1 -DUTIL_ARCH_BIG_ENDIAN=0'
I=\"-I\$M/src -I\$M/include -I\$M/src/util -I\$G -I\$BC -I/t -I\$HB -I\$HB/ref\"
g++ -O2 -std=c++17 \$D \$I -c /t/astc_dec.cpp
for f in texcompress_astc_luts texcompress_astc_luts_wrap; do g++ -O2 -std=c++17 \$D \$I -c \$M/src/util/\$f.cpp; done
gcc -O2 \$D \$I -c \$M/src/util/half_float.c
tail -n +2 \$BC/panvk_bc_etc2.comp > etc2_new.h
gcc -O2 -I. \$I -w -DXC_NEW -DXC_LUT -DXC_BODY='\"etc2_new.h\"' -DXC_FN=xc_new -c \$HB/xc_wrap.c -o xc_new.o
objcopy --keep-global-symbol=xc_new --keep-global-symbol=xc_new_dec xc_new.o
gcc -O2 -Wall -Wno-unused-function -Wno-unused-variable \$I -c /t/test_bc1astc.c -o t1.o
gcc -O2 -Wall -Wno-unused-function -Wno-unused-variable \$I -c /t/test_bc3astc.c -o t3.o
L='astc_dec.o texcompress_astc_luts.o texcompress_astc_luts_wrap.o half_float.o -lm'
g++ t1.o \$L -o test_bc1astc; g++ t3.o xc_new.o \$L -o test_bc3astc
./test_bc1astc ${1:-2000000}; ./test_bc3astc 65536"
