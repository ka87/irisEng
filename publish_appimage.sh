#!/bin/sh
# Pack the game into one file for Linux, and package that the way
# publish.sh packages an install.
#
#   ./publish_appimage.sh                   build, pack, zip
#   ./publish_appimage.sh --from DIR        use an install publish.sh laid out
#   ./publish_appimage.sh --skip-dotnet     the game alone, no .NET needed
#   ./publish_appimage.sh --no-zip          leave the .AppImage on its own
#   ./publish_appimage.sh --appdir-only     stop before packing
#   ./publish_appimage.sh --config Debug
#   ./publish_appimage.sh --arch aarch64     name a cross-built pack
#
# The build and the licences come from publish.sh, which is run first
# unless --from names an install it has already laid out. That keeps
# the list of vendored licences in one place rather than two, and
# means the packed program is the same one publish.sh produced.
#
# Into the pack goes the program and the libraries it brought with it:
# ffmpeg, and whatever those pulled in. Out stays everything that has
# to come from the machine it runs on -- the C library and the loader,
# the graphics driver, the display server, the sound server. Those are
# the host's half of the contract and a copy of ours would be the
# wrong one. The C library cannot be bundled at all: the loader is
# named inside the program and is always the host's, and the two are a
# matched pair, so a bundled one is loaded by a loader that does not
# match it.
#
# What does NOT go in is the game. The pack is the engine, and it
# reads the game from beside itself, exactly as the plain build reads
# it from beside the executable. So an install looks like this:
#
#     irisEng-x86_64.AppImage
#     sally_clean.bf
#     engine.ini
#     data/...
#
# and the player's own files -- saves, screenshots -- go where they
# always go, under ~/.local/share/irisEng.
#
# The zip holds everything publish.sh lays out, with the pack in place
# of the executable it laid out: engine.ini, data/, the tools, the
# licences and the symbols. Its contents are at the root of the archive
# so unpacking it over an install replaces the install, and what comes
# out of it is a folder the game runs from. It is named
# irisEng-linux-appimage-<config>-<arch>-<version>.zip -- publish.sh's
# name with the kind of build in it -- the version read out
# of version.h so there is no second place to bump.
#
# One thing this cannot do for you: the C library is the host's, so a
# pack built on a new distribution will not start on an old one,
# however much is bundled. Build it on the oldest system you mean to
# support and it will run on everything newer.

set -u
cd "$(dirname "$0")"

HERE=$(pwd)
TOOLDIR="$HERE/appimage"
CONFIG=Release
FROM=""
ZIP=1
APPDIR_ONLY=0
BUNDLE_CXX=0
SKIP_DOTNET=0
ARCHNAME=""

while [ $# -gt 0 ]; do
    case "$1" in
        --from)        FROM=${2:-}; shift 2 ;;
        --config)      CONFIG=${2:-}; shift 2 ;;
        --arch)        ARCHNAME=${2:-}; shift 2 ;;
        --skip-dotnet) SKIP_DOTNET=1; shift ;;
        --no-zip)      ZIP=0; shift ;;
        --appdir-only) APPDIR_ONLY=1; shift ;;
        # For a pack meant to run on something older than the machine
        # building it: the C++ library then has to travel with it,
        # since the host's is too old for what ffmpeg was built
        # against. Left out by default, because a copy older than the
        # host's breaks the graphics drivers, which use it too.
        --bundle-libstdc++) BUNDLE_CXX=1; shift ;;
        --help|-h)     sed -n '2,/^$/p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done

die() { echo "publish_appimage.sh: $*" >&2; exit 1; }
say() { printf '\n== %s\n' "$1"; }

# The pack is named for the machine it was built on, the way the rest
# of them are. --arch says what came out when that has been arranged
# with a toolchain instead; it picks the matching appimagetool and is
# passed on to publish.sh, so the folder and the pack agree.
ARCH=${ARCHNAME:-$(uname -m)}
CONFIG_LC=$(printf '%s' "$CONFIG" | tr 'A-Z' 'a-z')

# The version, out of version.h, which is the one place it lives.
VERSION=$(sed -n 's/^#define IRISENG_VERSION_MAJOR  *\([0-9][0-9]*\).*/\1/p;
                  s/^#define IRISENG_VERSION_MINOR  *\([0-9][0-9]*\).*/\1/p;
                  s/^#define IRISENG_VERSION_PATCH  *\([0-9][0-9]*\).*/\1/p' \
    version.h | tr '\n' '.' | sed 's/\.$//')
case $VERSION in
    [0-9]*.[0-9]*.[0-9]*) ;;
    *) die "version.h did not give a version (got '$VERSION')" ;;
esac

# ------------------------------------------------- the build, publish.sh's

if [ -z "$FROM" ]; then
    say "building through publish.sh"
    # With everything it lays out, because that is what the zip at the
    # end holds -- only its own zip is left out, which this one
    # replaces. The .NET programs come too where there is a .NET SDK to
    # build them: they are part of an install and the pack does not
    # carry them.
    DOTNET=
    if [ "$SKIP_DOTNET" -eq 1 ]; then
        DOTNET=--skip-dotnet
    elif ! command -v dotnet >/dev/null 2>&1; then
        echo "   no dotnet on the path, so the settings application and" >&2
        echo "   the AI compiler are left out of this one" >&2
        DOTNET=--skip-dotnet
    fi
    # --arch travels with it, so the folder it lays out is named for
    # the same thing the pack will be.
    ARCHOPT=
    if [ -n "$ARCHNAME" ]; then
        ARCHOPT="--arch $ARCHNAME"
    fi
    # shellcheck disable=SC2086
    ./publish.sh --config "$CONFIG" $DOTNET $ARCHOPT --no-zip || exit 1
    # publish.sh lays out publish/<arch>-<config>, and names the
    # architecture its own way -- x64 where this one says x86_64 --
    # so the name is worked out the same way it works it out, and the
    # glob is only there for an architecture neither of them knows.
    if [ -n "$ARCHNAME" ]; then
        PUBARCH=$ARCHNAME
    else
        case $(uname -m) in
            x86_64|amd64) PUBARCH=x64 ;;
            i386|i486|i586|i686) PUBARCH=x86 ;;
            aarch64|arm64) PUBARCH=arm64 ;;
            *) PUBARCH=$(uname -m) ;;
        esac
    fi
    if [ -f "publish/$PUBARCH-$CONFIG_LC/irisEng" ]; then
        FROM=publish/$PUBARCH-$CONFIG_LC
    else
        for cand in publish/*-"$CONFIG_LC"; do
            [ -d "$cand" ] && [ -f "$cand/irisEng" ] && FROM=$cand
        done
    fi
    [ -n "$FROM" ] || die "publish.sh did not leave an install under publish/"
fi

[ -d "$FROM" ] || die "no install at $FROM"
BINARY="$FROM/irisEng"
[ -f "$BINARY" ] || die "no program at $BINARY
--from wants the folder publish.sh laid out, the one with irisEng in it"

say "packing $BINARY"

BUILD="$HERE/build-appimage"
APPDIR="$BUILD/AppDir"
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
cp iriseng.png "$APPDIR/irisEng.png" || exit 1
cp iriseng.png "$APPDIR/.DirIcon" || exit 1
cp iriseng.png "$APPDIR/usr/share/icons/hicolor/512x512/apps/irisEng.png" || exit 1

cp "$TOOLDIR/irisEng.desktop" "$APPDIR/irisEng.desktop" || exit 1
cp "$TOOLDIR/irisEng.desktop" \
   "$APPDIR/usr/share/applications/irisEng.desktop" || exit 1

# ---------------------------------------------------- what it needs

# The libraries that have to be the host's. A bundled copy of any of
# these is either ignored or actively wrong: the first group is the C
# library and the loader, which cannot be mixed with the host's; the
# second talks to the graphics driver, which is part of the host's
# kernel and userspace; the third is the display server and the
# fourth the sound server, both of which the pack has to speak to
# rather than carry.
#
# The last group is GLib and what is built on it, and it is there for
# a reason worth writing down, because nothing in the pack asks for it
# directly. ffmpeg's decoders reach it -- the SVG one wants librsvg,
# which is a GLib library -- so the walk below finds it and a bundled
# copy lands in usr/lib. That is where it goes wrong: the start script
# puts usr/lib on the library path, and the path is not ours alone.
# The window's title bar on Wayland is drawn by libdecor, which the
# display code loads from the host and which loads a plugin that is
# built on the host's GTK -- and the host's GTK then finds our GLib
# instead of the one it was built against. It asserts, the plugin
# fails, and the window comes up with no decorations at all: no title
# bar, no close button. Which is the whole of the bug this group
# fixes.
#
# So GLib is the host's, along with everything that is loaded on both
# sides of that line -- GTK itself, the drawing and text libraries
# under it, and GLib's own few. librsvg still travels with the pack
# and finds the host's GLib, which every desktop has; GLib's interface
# has not broken in twenty years, so the pairing is a safe one.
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
        libglib-2.0.so.*|libgobject-2.0.so.*|libgio-2.0.so.*) return 0 ;;
        libgmodule-2.0.so.*|libgthread-2.0.so.*|libgirepository*.so.*) return 0 ;;
        libgtk-*.so.*|libgdk-*.so.*|libgdk_pixbuf-2.0.so.*) return 0 ;;
        libatk-*.so.*|libatspi.so.*|libgailutil*.so.*) return 0 ;;
        libcairo.so.*|libcairo-gobject.so.*|libpixman-1.so.*) return 0 ;;
        libpango-*.so.*|libpangocairo-*.so.*|libpangoft2-*.so.*) return 0 ;;
        libharfbuzz*.so.*|libfribidi.so.*|libthai.so.*|libdatrie.so.*) return 0 ;;
        libepoxy.so.*|libgraphene-*.so.*|libgsk-*.so.*) return 0 ;;
        # GLib's own, loaded by the host's GLib once that is the one in
        # use. Three of them have to be the host's in any case: the two
        # that read its disks and the one that asks it about security
        # policy.
        libffi.so.*|libpcre2-*.so.*|libpcre.so.*) return 0 ;;
        libselinux.so.*|libmount.so.*|libblkid.so.*|libuuid.so.*) return 0 ;;
    esac
    if [ "$BUNDLE_CXX" -eq 0 ]; then
        case "$1" in libstdc++.so.*) return 0 ;; esac
    fi
    return 1
}

# Everything the program names, and everything those name in turn,
# until nothing new turns up.
#
# What each file names itself, rather than the flat list ldd prints.
# ldd gives the program's whole closure in one go, and a flat list
# cannot be pruned: leaving GLib to the host would still copy the
# libraries that are in the list only because GLib asked for them, and
# the host's GLib would then load ours of those instead of its own --
# the same bug one layer down. Walked a file at a time, a library left
# out takes its subtree with it. ldd is still what resolves a name to
# a path, since that is a question about this machine's configuration
# and not about the file.
NEEDED_TOOL=""
if command -v readelf >/dev/null 2>&1; then
    NEEDED_TOOL=readelf
elif command -v objdump >/dev/null 2>&1; then
    NEEDED_TOOL=objdump
fi

# The libraries named in one file's own header.
needed_of() {
    case "$NEEDED_TOOL" in
        readelf)
            readelf -d "$1" 2>/dev/null |
                sed -n 's/.*Shared library: \[\(.*\)\].*/\1/p' ;;
        objdump)
            objdump -p "$1" 2>/dev/null |
                sed -n 's/^ *NEEDED *\([^ ]*\) *$/\1/p' ;;
        *)
            # Neither tool on the machine: back to the flat closure,
            # which still honours the list above but cannot prune.
            ldd "$1" 2>/dev/null | sed -n 's/^[[:space:]]*\([^ ]*\) =>.*/\1/p' ;;
    esac
}

say "collecting libraries"
if [ -z "$NEEDED_TOOL" ]; then
    echo "   no readelf or objdump here, so this reads the whole closure" >&2
    echo "   at once and will bundle more than it needs to" >&2
fi
PENDING="$APPDIR/usr/bin/irisEng"
SKIPPED=""
MISSED=""
while [ -n "$PENDING" ]; do
    NEXT=""
    : > "$BUILD/deps.tmp"
    for subject in $PENDING; do
        # ldd's answer for this one file, which is where the paths
        # come from: "name => /path (0x...)".
        ldd "$subject" 2>/dev/null > "$BUILD/ldd.tmp" || : > "$BUILD/ldd.tmp"
        needed_of "$subject" | while read -r name; do
            [ -n "$name" ] || continue
            path=$(sed -n "s|^[[:space:]]*$name => \(/[^ ]*\).*|\1|p" \
                "$BUILD/ldd.tmp" | head -n 1)
            echo "$name|$path"
        done >> "$BUILD/deps.tmp"
    done

    while IFS='|' read -r name path; do
        [ -n "$name" ] || continue
        if is_host_library "$name"; then
            case " $SKIPPED " in *" $name "*) ;; *) SKIPPED="$SKIPPED $name" ;; esac
            continue
        fi
        [ -f "$APPDIR/usr/lib/$name" ] && continue
        if [ -z "$path" ] || [ ! -f "$path" ]; then
            # Named but not on this machine. Worth saying rather than
            # passing over: it is a library the pack will want and a
            # build that is missing one is better found here.
            case " $MISSED " in *" $name "*) ;; *) MISSED="$MISSED $name" ;; esac
            continue
        fi
        cp -L "$path" "$APPDIR/usr/lib/$name" || exit 1
        chmod 644 "$APPDIR/usr/lib/$name"
        NEXT="$NEXT $APPDIR/usr/lib/$name"
        echo "   bundled $name"
    done < "$BUILD/deps.tmp"
    rm -f "$BUILD/deps.tmp" "$BUILD/ldd.tmp"
    PENDING=$NEXT
done

if [ -n "$SKIPPED" ]; then
    echo "   left to the host:"
    for name in $SKIPPED; do echo "      $name"; done
fi
if [ -n "$MISSED" ]; then
    echo "   named but not found on this machine:" >&2
    for name in $MISSED; do echo "      $name" >&2; done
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

echo "   AppDir ready at $APPDIR"
if [ "$APPDIR_ONLY" -eq 1 ]; then
    exit 0
fi

# ---------------------------------------------------------- the pack

# appimagetool ships in appimage/, so a pack needs nothing fetched.
# APPIMAGETOOL points somewhere else if you would rather use your own.
TOOL=${APPIMAGETOOL:-$TOOLDIR/appimagetool-$ARCH.AppImage}
[ -f "$TOOL" ] || die "no appimagetool at $TOOL"
[ -x "$TOOL" ] || chmod +x "$TOOL" 2>/dev/null

say "packing with $(basename "$TOOL")"
mkdir -p publish || exit 1
PACK="publish/irisEng-$ARCH.AppImage"
rm -f "$PACK"

# Unpacked and run rather than mounted, because mounting wants FUSE and
# a machine that builds need not have it. appimagetool uses the same
# path for the runtime it puts in what it builds.
APPIMAGE_EXTRACT_AND_RUN=1 "$TOOL" "$APPDIR" "$PACK" || exit 1
[ -f "$PACK" ] || die "$PACK was not written"
chmod 755 "$PACK"
echo "   $(wc -c < "$PACK" | tr -d ' ') bytes"

# ----------------------------------------------------------- the zip

if [ "$ZIP" -eq 0 ]; then
    echo
    echo "$PACK"
    exit 0
fi

# What travels with the pack is the install publish.sh laid out, whole:
# engine.ini and data/ because the game reads them from beside itself
# and the pack is no exception; the settings application and the AI
# compiler because they are programs of their own and the pack does not
# carry them; the licences and the symbols because an install has them.
# Only the executable is left behind, since that is the thing the pack
# replaces. The game's own data is the player's and is not ours to
# package.
#
# tar rather than cp, so the modes come across as they are -- the AI
# script compiler and compile_ai_sources.sh have to stay executable,
# and cp without -p would hand them to the umask.
STAGE="$BUILD/zip"
rm -rf "$STAGE"
mkdir -p "$STAGE" || exit 1
(cd "$FROM" && tar cf - .) | (cd "$STAGE" && tar xf -) || exit 1
rm -f "$STAGE/irisEng"
cp "$PACK" "$STAGE/" || exit 1
chmod 755 "$STAGE/$(basename "$PACK")"
[ -f "$STAGE/LICENSE" ] || echo "   LICENSE is not there, so the engine's own licence is missing" >&2
[ -f "$STAGE/engine.ini" ] || echo "   engine.ini is not there, so the install's settings are missing" >&2
echo "   $(find "$STAGE" -type f | wc -l | tr -d ' ') file(s) to package"

# Named the way publish.sh names its own, with appimage after the
# platform to say which kind of Linux build it is. The platform is
# written out rather than asked of the machine, because a pack is a
# Linux thing whatever is building it.
ARCHIVE=publish/irisEng-linux-appimage-$CONFIG_LC-$ARCH-$VERSION.zip
say "packaging $ARCHIVE"
rm -f "$ARCHIVE"

# The contents at the root of the archive rather than the folder
# itself, so unpacking it over an install replaces the install.
#
# zip where there is one, because it keeps the executable bit, which
# the pack has to have to run at all; python3's zipfile otherwise, with
# the mode written into the entry by hand for the same reason.
if command -v zip >/dev/null 2>&1; then
    (cd "$STAGE" && zip -q -r -X "$HERE/$ARCHIVE" .) || exit 1
else
    echo "   no zip on this machine, so python3 is writing it"
    python3 - "$STAGE" "$ARCHIVE" <<'PYZIP' || exit 1
import os
import stat
import sys
import zipfile

src, dest = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(dest, 'w', zipfile.ZIP_DEFLATED) as z:
    for root, dirs, files in os.walk(src):
        dirs.sort()
        for name in sorted(files):
            full = os.path.join(root, name)
            rel = os.path.relpath(full, src)
            info = zipfile.ZipInfo.from_file(full, rel)
            # The top half of external_attr is the Unix mode, which is
            # where the executable bit has to go for an unpack to keep
            # it. With the file-type bits as well, or a listing shows
            # the type as unknown.
            info.external_attr = (
                (stat.S_IFREG | stat.S_IMODE(os.stat(full).st_mode)) << 16)
            info.compress_type = zipfile.ZIP_DEFLATED
            with open(full, 'rb') as f:
                z.writestr(info, f.read())
PYZIP
fi
[ -f "$ARCHIVE" ] || die "$ARCHIVE was not written"
echo "   $(wc -c < "$ARCHIVE" | tr -d ' ') bytes"

echo
echo "$ARCHIVE"
echo
echo "Unpacked, that is an install, and the game's own files go in it:"
echo "    irisEng-$ARCH.AppImage        <- the pack"
echo "    engine.ini                    <- the install's settings"
echo "    data/                         <- the shaders and the fonts"
echo "    sally_clean.bf                <- the game, which is yours"
echo
echo "Saves and screenshots go under ~/.local/share/irisEng as usual."
