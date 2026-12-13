#!/system/bin/sh
# Reproduces the long waits of a real game: runs swaptest while a second program keeps the GPU busy.
# usage: stalltest.sh <driver .so to test> <driver .so for the busy program>     Run it in /data/local/tmp/vkt.
# The busy program's driver matters. With g1fix2 as the busy one on the Find X9, g1fix2 averages 6 to 7 ms with a slowest frame of 100 to 200 ms. v0.1.0-dev4 averages 64 to 93 ms, slowest 1.2 s.
# A build of v0.1.0-dev4 plus patch 0004, tested against itself as the busy one, averages 10 to 21 ms, slowest 115 ms.
cp swaptest busytest; chmod 755 swaptest busytest
./busytest "$2" 1000000 40 1 0 > /dev/null 2>&1 & BG=$!
sleep 1; for r in 1 2 3; do timeout 60 ./swaptest "$1" 200 40 1 0 2>/dev/null | tail -1; done
kill -0 $BG 2>/dev/null || echo "the busy program stopped early, result not valid"; kill $BG 2>/dev/null; rm -f busytest
