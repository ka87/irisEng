#!/bin/sh
# Build the game and its two tools, and lay them out as an install.
#
#   ./publish.sh                        a release build for this machine
#   ./publish.sh --config Debug         a debug one, in its own folder
#   ./publish.sh --no-self-contained    tools that need .NET installed
#   ./publish.sh --skip-dotnet          the game alone, no .NET needed
#   ./publish.sh --no-zip               leave it as a folder
#   ./publish.sh --jobs 4
#
# Everything lands in publish/<arch>-<config>, laid out the way the
# game expects to be run: the executable, engine.ini and data/ beside
# each other, because the game asks for its shaders, its fonts and its
# special array next to the executable rather than in the working
# directory.
#
#   irisEng                 the game
#   irisEngSettings         the display settings
#   engine.ini              the install's settings
#   data/shaders            the OpenGL renderer's shaders
#   data/fonts              the overlay's fonts, and their licence
#   tools/irisEngAiCompiler the AI script and variable compilers
#   irisEng.pdb / irisEng.debug  the symbols a crash dump needs
#   LICENSE                 the engine's own licence
#   licenses/               one file per vendored library
#   data/bge_ai_sourcecode_full  the AI sources, in source form
#   compile_ai_sources.sh / .bat compile them into data/
#
# What it cannot put there is the game's own data: the big file and the
# special array are the player's and are named at the end of a run.
#
# The folder is then packaged beside itself as
# irisEng-<platform>-<config>-<arch>-<version>.zip, with its contents
# at the root of the archive, and the version read out of version.h so
# there is no second place to bump.
#
# Needs cmake and a C compiler, and the .NET SDK for the two tools.

set -e
cd "$(dirname "$0")"

CONFIG=Release
ARCH=
JOBS=
SELF_CONTAINED=true
SKIP_DOTNET=0
ZIP=1

# An option that takes a value and was given none would otherwise fail
# on the shift, which under set -e ends the script without saying why.
wants_value() {
    if [ $# -lt 2 ]; then
        echo "publish.sh: $1 wants a value" >&2
        exit 2
    fi
}

while [ $# -gt 0 ]; do
    case $1 in
    --config)
        wants_value "$@"
        CONFIG=$2
        shift 2
        ;;
    --arch)
        wants_value "$@"
        ARCH=$2
        shift 2
        ;;
    --jobs | -j)
        wants_value "$@"
        JOBS=$2
        shift 2
        ;;
    --no-self-contained)
        SELF_CONTAINED=false
        shift
        ;;
    --skip-dotnet)
        SKIP_DOTNET=1
        shift
        ;;
    --no-zip)
        ZIP=0
        shift
        ;;
    -h | --help)
        sed -n '2,/^$/p' "$0" | sed 's/^# \{0,1\}//'
        exit 0
        ;;
    *)
        echo "publish.sh: unknown option $1" >&2
        echo "publish.sh: --help says what it takes" >&2
        exit 2
        ;;
    esac
done

# The folder is named for what is in it, so the width comes from the
# machine rather than from a word in the name: a 32-bit build is a
# toolchain question and is asked for with CC/CFLAGS, and --arch is for
# saying what came out when that has been done.
case $(uname -m) in
x86_64 | amd64) HOSTARCH=x64 ;;
i386 | i486 | i586 | i686) HOSTARCH=x86 ;;
aarch64 | arm64) HOSTARCH=arm64 ;;
*) HOSTARCH=$(uname -m) ;;
esac
if [ -z "$ARCH" ]; then
    ARCH=$HOSTARCH
fi

case $(uname -s) in
MINGW* | MSYS* | CYGWIN*)
    HOST=win
    EXE=.exe
    ;;
Darwin)
    HOST=osx
    EXE=
    ;;
*)
    HOST=linux
    EXE=
    ;;
esac

# What to call the platform in the archive's name. The .NET runtime
# identifiers below want their own spelling, which is why this is a
# second name for the same thing rather than the same one.
case $(uname -s) in
MINGW* | MSYS* | CYGWIN*) PLATFORM=windows ;;
Darwin) PLATFORM=macos ;;
Linux) PLATFORM=linux ;;
*) PLATFORM=$(uname -s | tr 'A-Z' 'a-z') ;;
esac

# The version, out of version.h, which is the one place it lives.
VERSION=$(sed -n 's/^#define IRISENG_VERSION_MAJOR  *\([0-9][0-9]*\).*/\1/p;
                  s/^#define IRISENG_VERSION_MINOR  *\([0-9][0-9]*\).*/\1/p;
                  s/^#define IRISENG_VERSION_PATCH  *\([0-9][0-9]*\).*/\1/p' \
    version.h | tr '\n' '.' | sed 's/\.$//')
case $VERSION in
[0-9]*.[0-9]*.[0-9]*) ;;
*)
    echo "publish.sh: version.h did not give a version (got '$VERSION')" >&2
    exit 1
    ;;
esac

# The runtime identifier the two .NET programs are published for.
# Single-file publishing needs one. It follows --arch where that names
# a width .NET knows, and the machine otherwise -- so a folder named
# for something else still gets tools that run here.
case $ARCH in
x64 | x86 | arm64) RID=$HOST-$ARCH ;;
*) RID=$HOST-$HOSTARCH ;;
esac

if [ -z "$JOBS" ]; then
    JOBS=$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 2)
fi

# Lower case, so the folder reads publish/x64-release whatever case the
# configuration was given in. CMake wants it as it was given.
CONFIG_LC=$(printf '%s' "$CONFIG" | tr 'A-Z' 'a-z')
OUT=publish/$ARCH-$CONFIG_LC
BUILD=build/publish-$ARCH-$CONFIG_LC

# The .NET side takes Debug or Release and nothing else, so a CMake
# configuration with debug information in it publishes the tools as
# Release.
case $CONFIG_LC in
debug) DOTNET_CONFIG=Debug ;;
*) DOTNET_CONFIG=Release ;;
esac

if [ "$SKIP_DOTNET" -eq 0 ] && ! command -v dotnet >/dev/null 2>&1; then
    echo "publish.sh: dotnet is not on the path, so the settings" >&2
    echo "    application and the AI compiler cannot be built." >&2
    echo "    Install the .NET 10 SDK, or pass --skip-dotnet to" >&2
    echo "    publish the game on its own." >&2
    exit 1
fi

say() { printf '\n== %s\n' "$1"; }

# ---------------------------------------------------------------- the game

say "the game: $CONFIG, $ARCH"

# The binary is asked for in a directory of its own rather than in the
# staging folder, so that a failed build leaves the last good publish
# alone.
cmake -S . -B "$BUILD" \
    -DCMAKE_BUILD_TYPE="$CONFIG" \
    -DIRIS_RUNTIME_OUTPUT_DIRECTORY="$PWD/$BUILD/bin"
cmake --build "$BUILD" --config "$CONFIG" --parallel "$JOBS"

GAME=$BUILD/bin/irisEng$EXE
if [ ! -f "$GAME" ]; then
    # A generator that insisted on its own layout after all.
    GAME=$(find "$BUILD/bin" -name "irisEng$EXE" -type f 2>/dev/null | head -n 1)
fi
if [ ! -f "$GAME" ]; then
    echo "publish.sh: the build produced no irisEng$EXE under $BUILD/bin" >&2
    exit 1
fi

# ------------------------------------------------------------- the layout

say "laying out $OUT"

rm -rf "$OUT"
mkdir -p "$OUT/data/shaders" "$OUT/data/fonts" "$OUT/tools"

cp "$GAME" "$OUT/"
cp engine.ini "$OUT/"

# The debug information, so a crash dump from a player's machine can be
# read. On Windows that is the .pdb the linker already wrote. On Linux
# the symbols are inside the binary, so they are split out into
# irisEng.debug and the binary is given a debuglink to it: gdb and
# `coredumpctl debug` then find it on their own as long as the two stay
# in the same folder.
if [ "$PLATFORM" = windows ]; then
    PDB=${GAME%.exe}.pdb
    if [ -f "$PDB" ]; then
        cp "$PDB" "$OUT/"
        echo "   irisEng.pdb:  $(du -h "$PDB" | cut -f1)"
    else
        echo "   no .pdb beside the build, so none was published" >&2
    fi
elif command -v objcopy >/dev/null 2>&1; then
    objcopy --only-keep-debug "$GAME" "$OUT/irisEng.debug"
    # Only the DWARF comes out. The symbol table stays, because that is
    # what backtrace_symbols_fd prints in the crash file itself.
    objcopy --strip-debug "$OUT/irisEng"
    (cd "$OUT" && objcopy --add-gnu-debuglink=irisEng.debug irisEng)
    chmod 644 "$OUT/irisEng.debug"
    echo "   irisEng.debug: $(du -h "$OUT/irisEng.debug" | cut -f1)"
else
    echo "   no objcopy, so the binary ships unsplit with its symbols" >&2
fi

# The shaders and the fonts, and nothing that only explains them: the
# READMEs beside them are for whoever is working on the engine. The
# fonts' licence is not an explanation and ships with them.
for f in data/shaders/*.vert data/shaders/*.frag; do
    if [ -f "$f" ]; then cp "$f" "$OUT/data/shaders/"; fi
done
for f in data/fonts/*.ttf; do
    if [ -f "$f" ]; then cp "$f" "$OUT/data/fonts/"; fi
done
if [ -f data/fonts/LICENSE.txt ]; then
    cp data/fonts/LICENSE.txt "$OUT/data/fonts/"
fi

SHADERS=$(ls "$OUT/data/shaders" | wc -l | tr -d ' ')
FONTS=$(ls "$OUT/data/fonts" | wc -l | tr -d ' ')
echo "   data/shaders: $SHADERS file(s)"
echo "   data/fonts:   $FONTS file(s)"

# The licences. The engine's own goes to the root, where a LICENSE is
# looked for; the vendored libraries' go in licenses/ beside it, one
# file per library and each one verbatim.
#
# libjpeg's terms are the LEGAL ISSUES section of its README and it has
# no separate licence file, so the README ships whole rather than being
# sliced. freetype is the author's choice of two licences, so its own
# LICENSE.TXT explaining the choice travels with both texts it names.
# minilzo is GPL v2 "or (at your option) any later version", which the
# root LICENSE is, so it needs no second copy.
if [ -f LICENSE ]; then
    cp LICENSE "$OUT/"
else
    echo "   LICENSE is not there, so the engine's own licence is missing" >&2
fi

case $ARCH in
x64) FFLIC=thirdparty/ffmpeg/x64/LICENSE.txt ;;
*)   FFLIC=thirdparty/ffmpeg/x32/LICENSE.txt ;;
esac

mkdir -p "$OUT/licenses"
LICN=0
for pair in \
    "thirdparty/SDL3/LICENSE.txt:SDL3.txt" \
    "thirdparty/freetype/LICENSE.TXT:freetype.txt" \
    "thirdparty/freetype/docs/FTL.TXT:freetype-FTL.txt" \
    "thirdparty/freetype/docs/GPLv2.TXT:freetype-GPLv2.txt" \
    "thirdparty/libpng/LICENSE:libpng.txt" \
    "thirdparty/zlib/LICENSE:zlib.txt" \
    "thirdparty/jpeg-6b/README:libjpeg.txt" \
    "$FFLIC:ffmpeg.txt"
do
    src=${pair%:*}
    dst=${pair#*:}
    if [ -f "$src" ]; then
        cp "$src" "$OUT/licenses/$dst"
        LICN=$((LICN + 1))
    else
        echo "   $src is not there, so licenses/$dst is missing" >&2
    fi
done
echo "   licenses:     $LICN file(s), and LICENSE beside the game"

# The AI sources, and the two scripts that compile them. The scripts go
# beside the executable because that is where they look for data/ and
# tools/, and the sources travel with them so a published install can
# rebuild a behaviour with nothing else fetched.
AISRC=data/bge_ai_sourcecode_full
if [ -d "$AISRC" ]; then
    mkdir -p "$OUT/$AISRC/fct" "$OUT/$AISRC/var"
    cp "$AISRC"/fct/*.fct "$OUT/$AISRC/fct/"
    cp "$AISRC"/var/*.var "$OUT/$AISRC/var/"
    for f in "$AISRC"/keys.tsv "$AISRC"/behaviours.txt "$AISRC"/README.md; do
        if [ -f "$f" ]; then cp "$f" "$OUT/$AISRC/"; fi
    done
    for f in compile_ai_sources.sh compile_ai_sources.bat; do
        if [ -f "$f" ]; then cp "$f" "$OUT/"; fi
    done
    chmod +x "$OUT/compile_ai_sources.sh" 2>/dev/null || true
    echo "   $AISRC: $(ls "$OUT/$AISRC/fct" | wc -l | tr -d ' ') behaviour(s), $(ls "$OUT/$AISRC/var" | wc -l | tr -d ' ') variable table(s)"
else
    echo "   $AISRC is not there, so no AI sources were copied" >&2
fi

# ffmpeg is the distribution's own off Windows and is linked against
# the system's; on Windows it is a shared build in thirdparty and its
# DLLs have to travel with the game.
if [ "$HOST" = win ]; then
    case $ARCH in
    x64) FFBIN=thirdparty/ffmpeg/x64/bin ;;
    *) FFBIN=thirdparty/ffmpeg/x32/bin ;;
    esac
    if [ -d "$FFBIN" ]; then
        for f in "$FFBIN"/*.dll; do
            if [ -f "$f" ]; then cp "$f" "$OUT/"; fi
        done
        echo "   ffmpeg: $(ls "$FFBIN"/*.dll 2>/dev/null | wc -l | tr -d ' ') DLL(s)"
    else
        echo "   ffmpeg: $FFBIN is not there, so no DLLs were copied" >&2
    fi
fi

# ---------------------------------------------------------------- the tools

# One file each rather than an executable and a heap of assemblies.
# Self-contained by default: a player changing their resolution should
# not have to install a runtime first, and it costs about 35MB a
# program. --no-self-contained is the small build for a machine that
# already has .NET.
publish_tool() {
    proj=$1
    name=$2
    dest=$3

    say "$name: $DOTNET_CONFIG, $RID, self-contained $SELF_CONTAINED"
    dotnet publish "$proj" \
        -c "$DOTNET_CONFIG" \
        -r "$RID" \
        -p:SelfContained=$SELF_CONTAINED \
        --nologo
    built=$(find "$(dirname "$proj")/bin/$DOTNET_CONFIG" -type f \
        -name "$name$EXE" -path '*publish*' 2>/dev/null | head -n 1)
    if [ -z "$built" ]; then
        echo "publish.sh: $name was built but not found to copy" >&2
        exit 1
    fi
    cp "$built" "$dest/"
    echo "   $dest/$name$EXE"
}

if [ "$SKIP_DOTNET" -eq 0 ]; then
    publish_tool tools/SettingsApp/SettingsApp.csproj irisEngSettings "$OUT"
    publish_tool tools/AiCompiler/BgeAi.Cli/BgeAi.Cli.csproj \
        irisEngAiCompiler "$OUT/tools"
else
    say "skipping the .NET programs"
fi

# ------------------------------------------------------------- the archive

# The contents at the root of the archive rather than the folder
# itself, so unpacking it over an install replaces the install.
#
# zip where there is one, because it keeps the executable bit and
# nothing else here has to; python3's zipfile otherwise, with the mode
# written into the entry by hand, since a game that unpacks without its
# executable bit does not run.
if [ "$ZIP" -eq 1 ]; then
    ARCHIVE=publish/irisEng-$PLATFORM-$CONFIG_LC-$ARCH-$VERSION.zip
    say "packaging $ARCHIVE"
    rm -f "$ARCHIVE"
    if command -v zip >/dev/null 2>&1; then
        (cd "$OUT" && zip -q -r -X "$OLDPWD/$ARCHIVE" .)
    else
        echo "   no zip on this machine, so python3 is writing it"
        python3 - "$OUT" "$ARCHIVE" <<'PYZIP'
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
    if [ ! -f "$ARCHIVE" ]; then
        echo "publish.sh: $ARCHIVE was not written" >&2
        exit 1
    fi
    echo "   $(wc -c < "$ARCHIVE" | tr -d ' ') bytes"
fi

# ---------------------------------------------------------------- the word

say "$OUT"
echo
echo "   The game's own data is not here and cannot be: put the big"
echo "   file and the special array named in engine.ini -- by default"
echo "   sally_clean.bf and jade.spe -- beside the executable."
echo
echo "   data/ is also the sideload folder, so a compiled .ofc or .ova"
echo "   dropped there is loaded in place of the one in the big file."
echo
