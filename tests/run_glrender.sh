#!/bin/sh
# What the shipped shaders actually compute.
#
#   ./tests/run_glrender.sh
#
# Unlike every other test of the OpenGL renderer, this one does not
# mock OpenGL. It brings up a real 4.5 core context with no window --
# Mesa's software renderer answers for it -- aims platform/glcore.h's
# function pointers at that, draws through platform/glrender.c's own entry
# points and reads the pixels back. So it covers the renderer and the
# shaders together: a mock harness can say which call was made, and
# only this can say what came out.
#
# It is allowed to be unavailable. A machine with no libEGL, no
# software renderer or no 4.5 core profile prints why and passes --
# which is the whole point of keeping it separate from
# tests/run_gloverlay.sh, whose cases run anywhere.
#
# No AddressSanitizer here: it would be instrumenting the graphics
# driver rather than the code under test, and llvmpipe allocates and
# frees in ways that are its business.

set -e
cd "$(dirname "$0")/.."

CC=${CC:-gcc}
# datapath.c asks SDL where the executable is. Only the headers
# are wanted here: the entry points it uses are defined by the
# harness (tests/sdlpath.h), so a case can point the install at a
# fixture directory and there is no library to link.
SDL3_INC="$PWD/thirdparty/SDL3/include"
# MEM_PTR_BYTES=4: an array of pointers takes four bytes an element in
# the 32-bit build the engine ships as, and the frozen copies here
# write that out. Five of them are compared on the figure the
# allocator was asked for -- the mock logs it -- so the rewrite has
# to ask for the same thing, and the mock's own double headroom
# covers the shortfall. The game build gets the real width.
CFLAGS="-std=gnu11 -fcommon -fms-extensions -O0 -g -w -DMEM_PTR_BYTES=4 -I"$SDL3_INC" -Itests/stub -Itests"
OUT=tests/build
mkdir -p "$OUT"
# where the screenshot case writes its file
mkdir -p "$OUT/player/screenshots"

# zlib and libpng, which the screenshot writer is built on. Built
# once into an archive rather than per harness.
./tests/build_png.sh

$CC $CFLAGS -c tests/test_glrender.c -o "$OUT/glr.drv.o"
$CC $CFLAGS -c tests/eglheadless.c -o "$OUT/glr.egl.o"
$CC $CFLAGS -c platform/glload.c -o "$OUT/glr.load.o"
$CC $CFLAGS -c platform/glshader.c -o "$OUT/glr.shader.o"
# memory.c's two system-heap wrappers, which the renderer, the shader
# loader and the screenshot writer all ask for memory through. The real
# ones live in memory.c, which would bring most of the engine with it.
$CC $CFLAGS -c tests/memsys_mocks.c -o "$OUT/glr.memsys.o"
$CC $CFLAGS -c datapath.c -o "$OUT/glr.datapath.o"
# The same real arithmetic the other GL harness links: the camera
# fitting, the vertex building, the flags decode and the matrix
# helpers, with math.c for MATH_MakeOGLMatrix. gdi.c would pull the
# whole engine in, so the two display settings it holds are defined by
# the driver.
$CC $CFLAGS -c projection.c -o "$OUT/glr.proj.o"
$CC $CFLAGS -c geovertex.c -o "$OUT/glr.gvx.o"
# pngsave.c is the screenshot's file format, shared with the other
# renderer. Linked rather than mocked: the case reads the file back --
# with libpng's own reader, which is why the library is linked twice
# over, once for the writer and once for the case.
$CC $CFLAGS -Ithirdparty/zlib -Ithirdparty/libpng -c pngsave.c -o "$OUT/glr.pngsave.o"
$CC $CFLAGS -c rasterstate.c -o "$OUT/glr.rst.o"
$CC $CFLAGS -c depthblur.c -o "$OUT/glr.dpb.o"
$CC $CFLAGS -c fog.c -o "$OUT/glr.fog.o"
$CC $CFLAGS -c cinebands.c -o "$OUT/glr.cbd.o"
# aftereffects/aemaster.c holds which effects are running, how hard
# each one runs, and the two getters that read that back. All of it is
# the scripts' state and neither renderer's, so one copy serves both.
$CC $CFLAGS -c aftereffects/aemaster.c -o "$OUT/glr.aem.o"
$CC $CFLAGS -c aftereffects/aecolor.c -o "$OUT/glr.aec.o"
$CC $CFLAGS -c aftereffects/aeframe.c -o "$OUT/glr.aef.o"
# watermesh.c builds the water surface for both renderers. Pure, so
# linked rather than mocked; tests/run_d3drender.sh is where it is
# compared against the other renderer byte for byte.
$CC $CFLAGS -c watermesh.c -o "$OUT/glr.wms.o"
# waterreflect.c is the reflection pass's own share: the mirrored
# transform, the size threshold and the clip plane. Also a move out
# of platform/d3drender.c, so the frozen copy still has all three inline.
$CC $CFLAGS -c waterreflect.c -o "$OUT/glr.wrf.o"
# watersmooth.c holds the surface smoothing's rectangles, steps and
# taps for both renderers; tests/run_d3daftereffects.sh is where it is
# compared against the other renderer.
$CC $CFLAGS -c watersmooth.c -o "$OUT/glr.wsm.o"
# aftereffects/aefade.c holds the fade's timer -- the step, the truncation and the
# finish -- for both renderers; tests/run_d3daftereffects.sh is where it is
# compared against the other renderer.
$CC $CFLAGS -c aftereffects/aefade.c -o "$OUT/glr.afd.o"
# aftereffects/aehue.c holds the hue sweep's wave and the packing of its three
# channels into one colour; tests/run_d3daftereffects.sh is where it is
# compared against the other renderer.
$CC $CFLAGS -c aftereffects/aehue.c -o "$OUT/glr.ahu.o"
# aftereffects/aemotion.c holds the motion smooth's camera-movement test and its
# four taps; tests/run_d3daftereffects.sh is where both are compared against
# the other renderer.
$CC $CFLAGS -c aftereffects/aemotion.c -o "$OUT/glr.amo.o"
# aftereffects/aezoom2.c holds the second zoom smooth: the stage split, the walk of
# eight angles it decides, the weight, and the per-sample transform --
# which is written as a rotation and is not one. Both renderers take
# all of that from here.
$CC $CFLAGS -c aftereffects/aezoom2.c -o "$OUT/glr.az2.o"
$CC $CFLAGS -c geosprite.c -o "$OUT/glr.gsp.o"
$CC $CFLAGS -c matrixmath.c -o "$OUT/glr.wgmath.o"
$CC $CFLAGS -c math.c -o "$OUT/glr.math.o"
# -ldl for the EGL lookup: the library is opened by name because there
# are no EGL headers to link against.
$CC "$OUT/glr.drv.o" "$OUT/glr.egl.o" "$OUT/glr.load.o" \
    "$OUT/glr.shader.o" "$OUT/glr.datapath.o" "$OUT/glr.proj.o" \
    "$OUT/glr.gvx.o" "$OUT/glr.pngsave.o" "$OUT/libpng.a" "$OUT/glr.rst.o" "$OUT/glr.dpb.o" "$OUT/glr.fog.o" "$OUT/glr.cbd.o" "$OUT/glr.aem.o" "$OUT/glr.aec.o" "$OUT/glr.aef.o" "$OUT/glr.wms.o" "$OUT/glr.wrf.o" "$OUT/glr.wsm.o" "$OUT/glr.afd.o" "$OUT/glr.ahu.o" "$OUT/glr.amo.o" "$OUT/glr.az2.o" "$OUT/glr.gsp.o" \
    "$OUT/glr.wgmath.o" \
    "$OUT/glr.math.o" "$OUT/glr.memsys.o" -o "$OUT/glr" -lm -ldl
# Software rendering, so the answer does not depend on whose card the
# machine has.
LIBGL_ALWAYS_SOFTWARE=1 "$OUT/glr"
