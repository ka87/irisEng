#!/bin/sh
# Pack irisEng into a single file that runs on any Linux.
#
#   ./appimage/build-appimage.sh                  build, then pack
#   ./appimage/build-appimage.sh --binary PATH    pack one already built
#   ./appimage/build-appimage.sh --appdir-only    stop before packing
#   ./appimage/build-appimage.sh --out FILE       where the pack goes
#
# What goes in is the program and the libraries it brought with it:
# ffmpeg, and whatever those pulled in. What stays out is everything
# that has to come from the machine it runs on -- the C library, the
# graphics drivers, the display server, the sound server. Those are
# the host's half of the contract and a copy of ours would be the
# wrong one.
#
# What does NOT go in is the game: no big file, no data folder, no
# engine.ini. The pack is the engine, and it reads the game from
# beside itself, exactly as the plain build reads it from beside the
# executable. So an install looks like this:
#
#     irisEng-x86_64.AppImage
#     sally_clean.bf
#     engine.ini
#     data/...
#
# and the player's own files -- saves, screenshots -- go where they
# always go, under ~/.local/share/irisEng.
#
# One thing this cannot do for you: the C library is the host's, so a
# pack built on a new distribution will not start on an old one,
# however much is bundled. Build it on the oldest system you mean to
# support and it will run on everything newer.

set -u

HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/.." && pwd)
BUILD="$ROOT/build-appimage"
APPDIR="$ROOT/build-appimage/AppDir"
BINARY=""
OUT=""
APPDIR_ONLY=0
BUNDLE_CXX=0

while [ $# -gt 0 ]; do
    case "$1" in
        --binary)      BINARY=${2:-}; shift 2 ;;
        --out)         OUT=${2:-}; shift 2 ;;
        --build-dir)   BUILD=${2:-}; APPDIR="${2:-}/AppDir"; shift 2 ;;
        --appdir-only) APPDIR_ONLY=1; shift ;;
        # For a pack meant to run on something older than the machine
        # building it: the C++ library then has to travel with it,
        # since the host's is too old for what ffmpeg was built
        # against. Left out by default, because a copy older than the
        # host's breaks the graphics drivers, which use it too.
        --bundle-libstdc++) BUNDLE_CXX=1; shift ;;
        --help|-h)     sed -n '2,36p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done

die() { echo "$*" >&2; exit 1; }

# --------------------------------------------------------- the program

if [ -z "$BINARY" ]; then
    command -v cmake >/dev/null 2>&1 || die "cmake is needed to build; or pass --binary"
    echo "building into $BUILD"
    # Where the program lands has to be said, because left alone it
    # lands in the source directory -- which would both leave a
    # binary in the project root and put it somewhere this does not
    # look. publish.sh says the same thing for the same reason.
    cmake -S "$ROOT" -B "$BUILD" \
        -DCMAKE_BUILD_TYPE=Release \
        -DIRIS_RUNTIME_OUTPUT_DIRECTORY="$BUILD/bin" || exit 1
    cmake --build "$BUILD" --target irisEng -j"$(nproc 2>/dev/null || echo 4)" || exit 1
    BINARY="$BUILD/bin/irisEng"
fi
if [ ! -f "$BINARY" ]; then
    die "no program at $BINARY
If you built it yourself, point at it: --binary path/to/irisEng"
fi
[ -x "$BINARY" ] || die "$BINARY is not executable"

ARCH=$(uname -m)
[ -n "$OUT" ] || OUT="$ROOT/irisEng-$ARCH.AppImage"

# ------------------------------------------------------- the directory

rm -rf "$APPDIR"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/lib" \
         "$APPDIR/usr/share/applications" \
         "$APPDIR/usr/share/icons/hicolor/512x512/apps" || exit 1

cp "$BINARY" "$APPDIR/usr/bin/irisEng" || exit 1
chmod 755 "$APPDIR/usr/bin/irisEng"

# The icon goes in three places because three things look for it: the
# pack itself reads .DirIcon, a desktop that installs the pack reads
# the one beside the desktop file, and the shared directory is where
# it would live in an ordinary install.
cp "$ROOT/iriseng.png" "$APPDIR/irisEng.png" || exit 1
cp "$ROOT/iriseng.png" "$APPDIR/.DirIcon" || exit 1
cp "$ROOT/iriseng.png" \
   "$APPDIR/usr/share/icons/hicolor/512x512/apps/irisEng.png" || exit 1

cp "$HERE/irisEng.desktop" "$APPDIR/irisEng.desktop" || exit 1
cp "$HERE/irisEng.desktop" \
   "$APPDIR/usr/share/applications/irisEng.desktop" || exit 1

# ---------------------------------------------------- what it needs

# The libraries that have to be the host's. A bundled copy of any of
# these is either ignored or actively wrong: the first group is the C
# library and the loader, which cannot be mixed with the host's; the
# second talks to the graphics driver, which is part of the host's
# kernel and userspace; the third is the display server and the
# fourth the sound server, both of which the pack has to speak to
# rather than carry.
is_host_library() {
    case "$1" in
        ld-linux*|ld.so*|libc.so.*|libm.so.*|libdl.so.*|libpthread.so.*) return 0 ;;
        librt.so.*|libresolv.so.*|libnsl.so.*|libutil.so.*|libanl.so.*) return 0 ;;
        libgcc_s.so.*) return 0 ;;
        libGL.so.*|libGLX.so.*|libGLdispatch.so.*|libEGL.so.*|libOpenGL.so.*) return 0 ;;
        libglapi.so.*|libgbm.so.*|libdrm.so.*|libGLESv*.so.*) return 0 ;;
        libX11*.so.*|libxcb*.so.*|libXext.so.*|libXrandr.so.*|libXrender.so.*) return 0 ;;
        libXi.so.*|libXfixes.so.*|libXcursor.so.*|libXinerama.so.*|libXss.so.*) return 0 ;;
        libXau.so.*|libXdmcp.so.*|libXxf86vm.so.*|libxshmfence.so.*) return 0 ;;
        libwayland*.so.*|libxkbcommon*.so.*|libdecor*.so.*) return 0 ;;
        libasound.so.*|libpulse*.so.*|libjack*.so.*|libpipewire*.so.*) return 0 ;;
        libdbus-1.so.*|libsystemd.so.*|libudev.so.*) return 0 ;;
        libfontconfig.so.*|libfreetype.so.*) return 0 ;;
    esac
    if [ "$BUNDLE_CXX" -eq 0 ]; then
        case "$1" in libstdc++.so.*) return 0 ;; esac
    fi
    return 1
}

# Everything the program needs, and everything those need in turn,
# until nothing new turns up. ldd answers for one file at a time, so
# this walks what it has copied as well as the program itself.
echo "collecting libraries"
PENDING="$APPDIR/usr/bin/irisEng"
SKIPPED=""
while [ -n "$PENDING" ]; do
    NEXT=""
    for subject in $PENDING; do
        ldd "$subject" 2>/dev/null | while read -r line; do
            # "name => /path (0x...)" is a resolved library; the other
            # shapes ldd prints -- the loader, "statically linked",
            # "not found" -- have no path to copy.
            case "$line" in *" => /"*) ;; *) continue ;; esac
            name=${line%% =>*}
            name=${name##* }
            path=${line#*=> }
            path=${path%% (*}
            [ -f "$path" ] || continue
            echo "$name|$path"
        done
    done > "$APPDIR/.deps.tmp"

    while IFS='|' read -r name path; do
        [ -n "$name" ] || continue
        if is_host_library "$name"; then
            case " $SKIPPED " in *" $name "*) ;; *) SKIPPED="$SKIPPED $name" ;; esac
            continue
        fi
        [ -f "$APPDIR/usr/lib/$name" ] && continue
        cp -L "$path" "$APPDIR/usr/lib/$name" || exit 1
        chmod 644 "$APPDIR/usr/lib/$name"
        NEXT="$NEXT $APPDIR/usr/lib/$name"
        echo "  bundled $name"
    done < "$APPDIR/.deps.tmp"
    rm -f "$APPDIR/.deps.tmp"
    PENDING=$NEXT
done

if [ -n "$SKIPPED" ]; then
    echo "left to the host:"
    for name in $SKIPPED; do echo "  $name"; done
fi

# ------------------------------------------------------- how it starts

# The pack's own entry point. It puts the bundled libraries first,
# makes sure the working directory is the one the player started from,
# and runs the program. Nothing else: the program finds the game
# beside the pack by itself.
#
# The directory is set back because the pack says where the player
# was and not every version of the thing that unpacks it leaves them
# there. Without it a big file named by a relative path on the command
# line would be looked for somewhere inside the pack, which is not
# where the player pointed.
cat > "$APPDIR/AppRun" <<'APPRUN'
#!/bin/sh
HERE=$(dirname "$(readlink -f "$0")")
export LD_LIBRARY_PATH="$HERE/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
if [ -n "${OWD:-}" ] && [ -d "${OWD:-}" ]; then
    cd "$OWD" || exit 1
fi
exec "$HERE/usr/bin/irisEng" "$@"
APPRUN
chmod 755 "$APPDIR/AppRun"

echo "AppDir ready at $APPDIR"
[ "$APPDIR_ONLY" -eq 1 ] && exit 0

# ---------------------------------------------------------- the pack

# appimagetool makes the single file. It is not a build dependency of
# the engine, so it is looked for rather than assumed, and the three
# places it is looked for are the ones it is usually in.
TOOL=${APPIMAGETOOL:-}
if [ -z "$TOOL" ]; then
    for cand in appimagetool appimagetool-"$ARCH".AppImage; do
        if command -v "$cand" >/dev/null 2>&1; then TOOL=$cand; break; fi
    done
fi
if [ -z "$TOOL" ] && [ -x "$BUILD/appimagetool-$ARCH.AppImage" ]; then
    TOOL="$BUILD/appimagetool-$ARCH.AppImage"
fi
if [ -z "$TOOL" ]; then
    cat >&2 <<MSG
appimagetool was not found, so the AppDir is built but not packed.

Put it on the path, or point APPIMAGETOOL at it, or drop it in
$BUILD as appimagetool-$ARCH.AppImage. It is one file, from
https://github.com/AppImage/appimagetool/releases

Then run this again -- or pack the directory yourself:
    appimagetool "$APPDIR" "$OUT"
MSG
    exit 1
fi

echo "packing with $TOOL"
"$TOOL" "$APPDIR" "$OUT" || exit 1

echo
echo "$OUT"
echo
echo "Put it beside the game's files and run it:"
echo "    irisEng-$ARCH.AppImage        <- the pack"
echo "    sally_clean.bf                <- the game"
echo "    engine.ini                    <- if you have one"
echo "    data/                         <- if you have one"
echo
echo "Saves and screenshots go under ~/.local/share/irisEng as usual."
