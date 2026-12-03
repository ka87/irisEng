#!/bin/sh
# The shift keywords, against what the compiled game does.
#
#   ./tests/run_aikeywords.sh
#
# Drives the interpreter's own stack: pushes two typed values, calls the
# keyword, and reads back what it left. Both `<<` and `>>` have an int
# path and a float path, and the float path is reached only by an
# interpreted behaviour -- a sideloaded .ofc -- so nothing in a compiled
# build exercises it.

set -e
cd "$(dirname "$0")/.."

CC=${CC:-gcc}
BASE="-std=gnu99 -fcommon -fms-extensions -O0 -g -Itests/stub -Itests"
ENGINE_CFLAGS="$BASE -w"
DRV_CFLAGS="$BASE -Werror=implicit-function-declaration"
OUT=tests/build
mkdir -p "$OUT"

$CC $ENGINE_CFLAGS -c ai/ai_keywords.c   -o "$OUT/aikw.kw.o"
$CC $ENGINE_CFLAGS -c ai_common.c        -o "$OUT/aikw.common.o"
$CC $DRV_CFLAGS -c tests/aiload_mocks.c  -o "$OUT/aikw.mocks.o"
$CC $DRV_CFLAGS -c tests/test_aikeywords.c -o "$OUT/aikw.drv.o"
$CC "$OUT/aikw.kw.o" "$OUT/aikw.common.o" "$OUT/aikw.mocks.o" \
    "$OUT/aikw.drv.o" -o "$OUT/aikeywords" -lm

"$OUT/aikeywords"
