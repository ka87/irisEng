#!/bin/sh
# publish_appimage.sh packs the engine into one file and packages that
# as an install -- the whole install, with the pack where the
# executable was.
#
#   ./tests/appimagecheck.sh
#
# The three programs it leans on cannot be asked for here: the build
# needs cmake, a C compiler and ffmpeg's development files, the two
# tools need the .NET SDK, and packing needs appimagetool to run, which
# wants a filesystem it can unpack itself into. So all three are stood
# in for -- a cmake that writes the binary where it was told to, a
# dotnet that writes one file where a publish would, and an
# appimagetool that writes the file it was asked for. What is checked
# is the part that is this repository's own, which is what ends up in
# the zip.
#
# The list is read off the install rather than written here, so a file
# added to publish.sh's layout and forgotten here fails this rather
# than going missing from the pack's release.
#
# --arch names the pack and the folder, so this runs as check and
# cannot stand on a real publish someone is keeping.

set -e
cd "$(dirname "$0")/.."

OUT=tests/build/appimagecheck
rm -rf "$OUT"
mkdir -p "$OUT/bin"

# The stand-in dotnet writes where a real publish would, which is under
# each project's own bin/. A bin/ that was not there before this ran is
# taken away again; one that was is left alone.
SETTINGS_BIN=tools/SettingsApp/bin
CLI_BIN=tools/AiCompiler/BgeAi.Cli/bin
HAD_SETTINGS_BIN=0
HAD_CLI_BIN=0
if [ -d "$SETTINGS_BIN" ]; then HAD_SETTINGS_BIN=1; fi
if [ -d "$CLI_BIN" ]; then HAD_CLI_BIN=1; fi

fails=0
note() {
    echo "  FAIL $1"
    fails=$((fails + 1))
}

cat > "$OUT/bin/cmake" <<'EOF'
#!/bin/sh
out=
prev=
for a in "$@"; do
    case $a in
    -DIRIS_RUNTIME_OUTPUT_DIRECTORY=*)
        out=${a#-DIRIS_RUNTIME_OUTPUT_DIRECTORY=} ;;
    -B) prev=B ;;
    *) if [ "$prev" = B ]; then mkdir -p "$a"; prev=; fi ;;
    esac
done
if [ -n "$out" ]; then
    mkdir -p "$out"
    # A real program rather than a shell script, because the layout
    # splits the symbols out of it with objcopy and gives it a
    # debuglink, which only works on an executable. Compiled with
    # debug information so there is something to split. A machine with
    # no compiler gets the script, and objcopy is skipped there
    # anyway.
    if command -v cc >/dev/null 2>&1; then
        # Linked against the stand-in libraries when there are some,
        # so the walk that collects them has something to walk.
        lib=
        if [ -n "${APPIMAGECHECK_FAKELIB:-}" ]; then
            # Only the first of the three, so the program names one
            # library and the rest are reached through it, which is
            # the whole point of the chain. The linker is told not to
            # mind what it cannot resolve that way, since the ones
            # further down are found at run time and not here.
            lib="$APPIMAGECHECK_FAKELIB/libfakedec.so.1"
            lib="$lib -Wl,-rpath,$APPIMAGECHECK_FAKELIB"
            lib="$lib -Wl,--allow-shlib-undefined"
            printf 'extern int dec_tick(void);\nint main(void) { return dec_tick(); }\n' \
                > "$out/irisEng.c"
        else
            printf 'int main(void) { return 0; }\n' > "$out/irisEng.c"
        fi
        # shellcheck disable=SC2086
        cc -g -o "$out/irisEng" "$out/irisEng.c" $lib 2>/dev/null || true
        rm -f "$out/irisEng.c"
    fi
    if [ ! -f "$out/irisEng" ]; then
        printf '#!/bin/sh\necho the game\n' > "$out/irisEng"
    fi
    chmod +x "$out/irisEng"
fi
exit 0
EOF

cat > "$OUT/bin/dotnet" <<'EOF'
#!/bin/sh
[ "$1" = publish ] || exit 0
proj=$2
cfg=Release
rid=
while [ $# -gt 0 ]; do
    case $1 in
    -c) cfg=$2 ;;
    -r) rid=$2 ;;
    esac
    shift
done
dir=$(dirname "$proj")/bin/$cfg/net10.0/$rid/publish
mkdir -p "$dir"
name=$(grep -o '<AssemblyName>[^<]*' "$proj" | sed 's/<AssemblyName>//')
printf 'a published single file\n' > "$dir/$name"
chmod +x "$dir/$name"
exit 0
EOF

# The stand-in pack. appimagetool is given the AppDir and the file to
# write; what it would write is a runtime with the directory appended,
# and what matters here is that the script hands it the right directory
# and then packages what came back. So it records the AppDir it was
# given and writes a file in its place.
cat > "$OUT/bin/appimagetool" <<'EOF'
#!/bin/sh
appdir=
dest=
for a in "$@"; do
    case $a in
    -*) ;;
    *) if [ -z "$appdir" ]; then appdir=$a; else dest=$a; fi ;;
    esac
done
printf '%s\n' "$appdir" > "$APPIMAGECHECK_SEEN"
printf 'a packed engine\n' > "$dest"
chmod +x "$dest"
exit 0
EOF

chmod +x "$OUT/bin/cmake" "$OUT/bin/dotnet" "$OUT/bin/appimagetool"

# Three stand-in libraries in a chain, so what goes into the pack and
# what stays out of it can be checked without ffmpeg being here:
#
#   the program -> libfakedec.so.1 -> libglib-2.0.so.0 -> libglibhelper.so.0
#
# which is the shape of the real thing: a decoder of ffmpeg's reaches
# GLib, and GLib reaches its own. The decoder belongs in the pack.
# GLib does not, because the host's window decorations are drawn by
# code built against the host's -- and libglibhelper is the one that
# says whether leaving GLib out took its own with it, since nothing in
# the script names that one.
#
# Each level calls into the next, or the linker records no dependency
# at all and the chain is not a chain.
FAKE=$PWD/$OUT/fakelib
if command -v cc >/dev/null 2>&1; then
    mkdir -p "$FAKE"
    printf 'int gh_tick(void) { return 0; }\n' > "$FAKE/helper.c"
    printf 'extern int gh_tick(void);\nint g_tick(void) { return gh_tick(); }\n' \
        > "$FAKE/glib.c"
    printf 'extern int g_tick(void);\nint dec_tick(void) { return g_tick(); }\n' \
        > "$FAKE/dec.c"
    cc -shared -fPIC -Wl,-soname,libglibhelper.so.0 \
        -o "$FAKE/libglibhelper.so.0" "$FAKE/helper.c" || exit 1
    cc -shared -fPIC -Wl,-soname,libglib-2.0.so.0 \
        -o "$FAKE/libglib-2.0.so.0" "$FAKE/glib.c" \
        "$FAKE/libglibhelper.so.0" -Wl,-rpath,"$FAKE" || exit 1
    cc -shared -fPIC -Wl,-soname,libfakedec.so.1 \
        -o "$FAKE/libfakedec.so.1" "$FAKE/dec.c" \
        "$FAKE/libglib-2.0.so.0" -Wl,-rpath,"$FAKE" || exit 1
    rm -f "$FAKE"/*.c
    export APPIMAGECHECK_FAKELIB=$FAKE
fi

SEEN=$PWD/$OUT/appdir-seen
export APPIMAGECHECK_SEEN=$SEEN
export APPIMAGETOOL=$PWD/$OUT/bin/appimagetool

VERSION=$(sed -n 's/^#define IRISENG_VERSION_MAJOR  *\([0-9][0-9]*\).*/\1/p;
                  s/^#define IRISENG_VERSION_MINOR  *\([0-9][0-9]*\).*/\1/p;
                  s/^#define IRISENG_VERSION_PATCH  *\([0-9][0-9]*\).*/\1/p' \
    version.h | tr '\n' '.' | sed 's/\.$//')

DIR=publish/check-release
PACK=publish/irisEng-check.AppImage
ARCHIVE=publish/irisEng-linux-appimage-release-check-$VERSION.zip

# publish.sh's own --arch is passed through by publish_appimage.sh for
# this, so the install it builds on is the check folder as well.
PATH="$PWD/$OUT/bin:$PATH" ./publish_appimage.sh --arch check > "$OUT/log" 2>&1 || {
    echo "=== publish_appimage.sh ==="
    cat "$OUT/log"
    echo "  FAIL publish_appimage.sh exited non-zero"
    exit 1
}

echo "=== the pack ==="

if [ -f "$PACK" ]; then
    echo "-- $(basename "$PACK")"
else
    note "no pack at $PACK"
fi
if [ -x "$PACK" ]; then
    echo "-- and it is executable, which it has to be to run at all"
else
    note "the pack is not executable"
fi

# The AppDir the tool was handed: the program under usr/bin, the start
# script, the icon where the three things that look for it look, and
# the desktop file.
APPDIR=$(cat "$SEEN" 2>/dev/null || true)
if [ -d "$APPDIR" ]; then
    for f in AppRun usr/bin/irisEng irisEng.png .DirIcon irisEng.desktop \
        usr/share/applications/irisEng.desktop \
        usr/share/icons/hicolor/512x512/apps/irisEng.png; do
        if [ ! -f "$APPDIR/$f" ]; then
            note "$f is missing from the AppDir"
        fi
    done
    echo "-- the AppDir has its program, its start script, its icon and its desktop file"
    if [ -x "$APPDIR/AppRun" ] && [ -x "$APPDIR/usr/bin/irisEng" ]; then
        echo "-- both of those are executable"
    else
        note "AppRun or the program it runs is not executable"
    fi
    # The pack reads the game from beside itself, so nothing of the
    # install may be inside it: a copy in there would be found first
    # and would never be the one the player edited.
    for f in engine.ini data; do
        if [ -e "$APPDIR/$f" ]; then
            note "$f is inside the pack, where the player cannot reach it"
        fi
    done
    echo "-- and the install's own files are not inside it"

    # The libraries: what the program names travels with it, GLib is
    # left to the host, and what GLib alone wanted is left with it.
    if [ -n "${APPIMAGECHECK_FAKELIB:-}" ]; then
        if [ -f "$APPDIR/usr/lib/libfakedec.so.1" ]; then
            echo "-- a library the program names is in it"
        else
            note "libfakedec.so.1 is not in the pack, so nothing was collected"
        fi
        if [ -e "$APPDIR/usr/lib/libglib-2.0.so.0" ]; then
            note "GLib is in the pack, which is what takes the window's title bar away"
        else
            echo "-- GLib is not, and is left to the host"
        fi
        if [ -e "$APPDIR/usr/lib/libglibhelper.so.0" ]; then
            note "a library only GLib wanted came in anyway, so the walk is not pruning"
        else
            echo "-- nor what GLib alone wanted, so the walk prunes what it leaves out"
        fi
        if grep -q "libglib-2.0.so.0" "$OUT/log"; then
            echo "-- and it says so, under what it left to the host"
        else
            note "it left GLib out without saying so"
        fi
    fi
else
    note "publish_appimage.sh did not record an AppDir, so nothing was packed"
fi

echo "=== the archive ==="

if [ -f "$ARCHIVE" ]; then
    echo "-- $(basename "$ARCHIVE")"
else
    note "no archive at $ARCHIVE"
fi

if [ -f "$ARCHIVE" ] && command -v unzip >/dev/null 2>&1; then
    names=$(unzip -Z1 "$ARCHIVE")
    has() { printf '%s\n' "$names" | grep -qx -- "$1"; }

    # Everything publish.sh laid out reaches the zip, read off the
    # install rather than listed here -- except the executable, which
    # is the one thing the pack replaces.
    missing=0
    for f in $(cd "$DIR" && find . -type f | sed 's|^\./||'); do
        case $f in
        irisEng) continue ;;
        esac
        if ! has "$f"; then
            note "$f did not reach the archive"
            missing=$((missing + 1))
        fi
    done
    if [ "$missing" -eq 0 ]; then
        echo "-- everything publish.sh laid out is in it"
    fi

    # And the named few, so an install that quietly stopped holding
    # them fails here too rather than agreeing with itself.
    for want in engine.ini data/shaders/geometry.frag data/fonts/LICENSE.txt \
        LICENSE licenses/SDL3.txt tools/irisEngAiCompiler irisEngSettings \
        compile_ai_sources.sh; do
        if ! has "$want"; then
            note "$want is not in the archive, or not at its root"
        fi
    done
    echo "-- engine.ini, data/, the tools and the licences among them"

    if has "irisEng-check.AppImage"; then
        echo "-- the pack is in it, at the root"
    else
        note "the pack is not in the archive, or not at its root"
    fi
    if has irisEng; then
        note "the executable shipped as well as the pack that replaces it"
    else
        echo "-- and the executable it replaces is not"
    fi
    if printf '%s\n' "$names" | grep -q "^check-release/"; then
        note "the archive holds the folder rather than its contents"
    fi

    # The pack and the AI compiler script have to come out of the
    # archive runnable. unzip -Z prints the mode in the first field.
    for f in irisEng-check.AppImage compile_ai_sources.sh; do
        mode=$(unzip -Z "$ARCHIVE" "$f" 2>/dev/null | head -n 1 | cut -c1-10)
        case $mode in
        *x*) ;;
        *) note "$f comes out of the archive without its executable bit (mode $mode)" ;;
        esac
    done
    echo "-- the pack and the compile script keep their executable bit"
fi

# --no-zip leaves the pack on its own.
echo "=== without the zip ==="
rm -f "$ARCHIVE"
PATH="$PWD/$OUT/bin:$PATH" ./publish_appimage.sh --arch check --no-zip \
    >> "$OUT/log" 2>&1
if [ -f "$ARCHIVE" ]; then
    note "--no-zip packaged it anyway"
else
    echo "-- --no-zip leaves the pack on its own"
fi
if [ -f "$PACK" ]; then
    echo "-- and still packs it"
else
    note "--no-zip left no pack either"
fi

# --appdir-only stops before packing.
echo "=== without the pack ==="
rm -f "$PACK"
PATH="$PWD/$OUT/bin:$PATH" ./publish_appimage.sh --arch check --appdir-only \
    >> "$OUT/log" 2>&1
if [ -f "$PACK" ]; then
    note "--appdir-only packed it anyway"
else
    echo "-- --appdir-only stops at the AppDir"
fi

# --from stands on an install that is already there, and builds
# nothing: a cmake that is not on the path then makes no difference.
echo "=== on an install already laid out ==="
./publish_appimage.sh --from "$DIR" --arch check > "$OUT/log-from" 2>&1 || {
    echo "=== publish_appimage.sh --from ==="
    cat "$OUT/log-from"
    note "--from on publish.sh's own folder exited non-zero"
}
if [ -f "$ARCHIVE" ]; then
    echo "-- --from packaged it without building anything"
else
    note "--from did not package anything"
fi

# A folder with no program in it is the mistake worth a clear word
# rather than a failure further down.
echo "=== on a folder with no program in it ==="
mkdir -p "$OUT/empty"
if ./publish_appimage.sh --from "$OUT/empty" --arch check \
    > "$OUT/log-empty" 2>&1; then
    note "--from on a folder with no program in it carried on"
else
    if grep -q "no program at" "$OUT/log-empty"; then
        echo "-- it says which file it wanted and stops"
    else
        note "it stopped without saying the program was missing"
    fi
fi

rm -rf publish/check-release
rm -f "$PACK" "$ARCHIVE"
rmdir publish 2>/dev/null || true
rm -rf build-appimage
if [ "$HAD_SETTINGS_BIN" -eq 0 ]; then rm -rf "$SETTINGS_BIN"; fi
if [ "$HAD_CLI_BIN" -eq 0 ]; then rm -rf "$CLI_BIN"; fi

echo
if [ "$fails" -eq 0 ]; then
    echo "appimagecheck: the pack is packaged as a whole install"
else
    echo "appimagecheck: $fails failure(s)"
    exit 1
fi
