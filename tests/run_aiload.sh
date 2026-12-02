#!/bin/sh
# The behaviour loader against chunks that are not behaviours.
#
#   ./tests/run_aiload.sh [-v]
#
# AI_ul_CallbackLoadFunction reads five lengths out of the chunk it is
# handed and, before the checks this covers, compared none of them with
# how much of the chunk was left. A key the archive does not properly
# hold reports twelve bytes, and the parse read a node block of 544 and
# then a string block of 1601398116 -- the four bytes "des_" out of the
# next file, taken as a length -- which is a crash in memcpy.
#
# The mocks reimplement the four LOA_Read* readers the loader uses,
# measure every access against the chunk and refuse the ones outside it,
# so this reports rather than reproduces. Two of the cases run the other
# way: a binarized world in speed mode carries a legitimately short
# chunk, and that still has to load.

set -e
cd "$(dirname "$0")/.."

CC=${CC:-gcc}
BASE="-std=gnu99 -fcommon -fms-extensions -O0 -g -Itests/stub -Itests"
# The engine source quiet, as everywhere here; the driver and its mocks
# with the implicit-declaration diagnostic on, because -w defeats it and
# an implicitly declared function that returns a pointer truncates it.
ENGINE_CFLAGS="$BASE -w"
DRV_CFLAGS="$BASE -Werror=implicit-function-declaration"
OUT=tests/build
mkdir -p "$OUT"

$CC $ENGINE_CFLAGS -c ai_common.c        -o "$OUT/aiload.sut.o"
$CC $DRV_CFLAGS -c tests/aiload_mocks.c  -o "$OUT/aiload.mocks.o"
$CC $DRV_CFLAGS -c tests/test_aiload.c   -o "$OUT/aiload.drv.o"
$CC "$OUT/aiload.sut.o" "$OUT/aiload.mocks.o" "$OUT/aiload.drv.o" \
    -o "$OUT/aiload" -lm

"$OUT/aiload" "$@"
