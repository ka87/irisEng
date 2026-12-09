#!/bin/sh
# publish.sh lays out everything the game needs to run, and nothing it
# does not.
#
#   ./tests/publishcheck.sh
#
# The script's own two steps -- the build and the two .NET publishes --
# need cmake, a C compiler, ffmpeg's development files and the .NET
# SDK, which is more than this check can ask for. So they are stood in
# for: a cmake that writes the binary where it was told to, and a
# dotnet that writes one file where a publish would. What is checked is
# the part that is this repository's own, which is the layout.
#
# The shaders and the fonts are compared against data/ rather than
# against a list written here, so a shader added with an extension the
# script's globs do not match fails this rather than going missing from
# an install. The archive's name is checked against version.h for the
# same reason: so the two cannot disagree about which release this is.
#
# The stand-in dotnet writes where a real publish would, which is under
# each project's own bin/. A bin/ that was not there before this ran is
# taken away again; one that was is left alone, and the single file in
# it is a stub until the next real publish.

set -e
cd "$(dirname "$0")/.."

OUT=tests/build/publishcheck
rm -rf "$OUT"
mkdir -p "$OUT/bin"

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
        printf 'int main(void) { return 0; }\n' > "$out/irisEng.c"
        cc -g -o "$out/irisEng" "$out/irisEng.c" 2>/dev/null || true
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

chmod +x "$OUT/bin/cmake" "$OUT/bin/dotnet"

# --arch names the folder, so this runs in publish/check-release and
# cannot stand on a real publish someone is keeping.
PATH="$PWD/$OUT/bin:$PATH" ./publish.sh --arch check > "$OUT/log" 2>&1 || {
    echo "=== publish.sh ==="
    cat "$OUT/log"
    echo "  FAIL publish.sh exited non-zero"
    exit 1
}

DIR=publish/check-release

# What the archive should be called, built from the same file the script
# reads rather than from a number written here.
VERSION=$(sed -n 's/^#define IRISENG_VERSION_MAJOR  *\([0-9][0-9]*\).*/\1/p;
                  s/^#define IRISENG_VERSION_MINOR  *\([0-9][0-9]*\).*/\1/p;
                  s/^#define IRISENG_VERSION_PATCH  *\([0-9][0-9]*\).*/\1/p' \
    version.h | tr '\n' '.' | sed 's/\.$//')
case $(uname -s) in
MINGW* | MSYS* | CYGWIN*) PLATFORM=windows ;;
Darwin) PLATFORM=macos ;;
Linux) PLATFORM=linux ;;
*) PLATFORM=$(uname -s | tr 'A-Z' 'a-z') ;;
esac
ARCHIVE=publish/irisEng-$PLATFORM-release-check-$VERSION.zip

echo "=== the published layout ==="

for f in irisEng engine.ini irisEngSettings tools/irisEngAiCompiler; do
    if [ -f "$DIR/$f" ]; then
        echo "-- $f is there"
    else
        note "$f is missing from $DIR"
    fi
done

# Every shader and font in the repository reaches the install. The
# READMEs beside them do not: they explain the files to whoever is
# working on the engine and are no use to a player.
for src in data/shaders/* data/fonts/*; do
    [ -f "$src" ] || continue
    base=$(basename "$src")
    case $base in
    README.md) continue ;;
    esac
    if [ ! -f "$DIR/$src" ]; then
        note "$src did not reach the install"
    fi
done
echo "-- every shader and font in data/ reached the install"

if [ -f "$DIR/data/shaders/README.md" ] || [ -f "$DIR/data/fonts/README.md" ]; then
    note "a README that explains the files to the engine's own readers shipped"
else
    echo "-- and none of the READMEs did"
fi

if [ -f "$DIR/data/fonts/LICENSE.txt" ]; then
    echo "-- the fonts' licence travels with them"
else
    note "the fonts shipped without their licence"
fi

# The archive beside the folder: named for the platform, the
# configuration, the width and the version, and holding the install's
# contents at its root so unpacking it over an install replaces one.
echo "=== the archive ==="
if [ -f "$ARCHIVE" ]; then
    echo "-- $(basename "$ARCHIVE")"
else
    note "no archive at $ARCHIVE"
fi
if [ -f "$ARCHIVE" ] && command -v unzip >/dev/null 2>&1; then
    names=$(unzip -Z1 "$ARCHIVE")
    for want in irisEng engine.ini data/shaders/geometry.frag \
        data/fonts/LICENSE.txt tools/irisEngAiCompiler; do
        if ! printf '%s\n' "$names" | grep -qx -- "$want"; then
            note "$want is not in the archive, or not at its root"
        fi
    done
    echo "-- the install's contents are at the root of it"
    if printf '%s\n' "$names" | grep -q "^check-release/"; then
        note "the archive holds the folder rather than its contents"
    fi
fi

# --no-zip leaves the folder alone.
rm -f "$ARCHIVE"
PATH="$PWD/$OUT/bin:$PATH" ./publish.sh --arch check --no-zip \
    >> "$OUT/log" 2>&1
if [ -f "$ARCHIVE" ]; then
    note "--no-zip packaged it anyway"
else
    echo "-- --no-zip leaves it as a folder"
fi

# The folder is named for what is in it.
echo "=== the folder's name ==="
PATH="$PWD/$OUT/bin:$PATH" ./publish.sh --arch check --config Debug \
    >> "$OUT/log" 2>&1
if [ -d publish/check-debug ]; then
    echo "-- the configuration names the folder, in lower case"
else
    note "a Debug publish did not land in publish/check-debug"
fi

# The .NET half is skippable, and skipping it still lays out the game.
echo "=== without the .NET SDK ==="
PATH="$PWD/$OUT/bin:$PATH" ./publish.sh --arch check --skip-dotnet \
    >> "$OUT/log" 2>&1
if [ -f "$DIR/irisEng" ] && [ -f "$DIR/data/shaders/geometry.frag" ]; then
    echo "-- the game and its data are laid out"
else
    note "--skip-dotnet did not lay out the game"
fi
if [ -f "$DIR/irisEngSettings" ]; then
    note "--skip-dotnet published the settings application anyway"
else
    echo "-- and the two .NET programs are left out"
fi

# A publish is a fresh folder rather than a copy over the last one, so
# a file that is no longer part of an install does not linger in it.
touch "$DIR/leftover"
PATH="$PWD/$OUT/bin:$PATH" ./publish.sh --arch check --skip-dotnet \
    >> "$OUT/log" 2>&1
if [ -f "$DIR/leftover" ]; then
    note "the last publish's files survive into the next one"
else
    echo "-- each publish starts from an empty folder"
fi

# Windows is published by publish.ps1, which cannot be run here -- so
# what is checked is that the two scripts still agree about what an
# install holds: every program, every directory and every kind of data
# file this one laid out has to be named in that one. A file added to
# the install on one side and forgotten on the other then fails here
# rather than being missing from half the releases.
#
# Not file by file: both scripts take the shaders and the fonts by
# pattern, so what the Windows one has to name is the pattern. The
# extension is that name, and it is read off what was published rather
# than written here.
echo "=== and the same list on Windows ==="
for f in "$DIR"/* "$DIR"/tools/*; do
    [ -f "$f" ] || continue
    base=$(basename "$f")
    case $base in
    # The symbols are the one file whose name is the platform's own:
    # Windows has the .pdb the linker wrote and publish.ps1 names
    # that, while here they are split out of the binary into
    # irisEng.debug. Neither script has any business naming the
    # other's.
    irisEng.debug) continue ;;
    esac
    if ! grep -q -- "$base" publish.ps1; then
        note "the install holds $base and publish.ps1 does not name it"
    fi
done
for d in shaders fonts tools; do
    if ! grep -q -- "$d" publish.ps1; then
        note "the install has a $d directory and publish.ps1 does not name it"
    fi
done
for f in $(cd "$DIR/data" && find . -type f | sed 's|^\./||'); do
    base=$(basename "$f")
    case $base in
    *.*) want=".${base##*.}" ;;
    *) want=$base ;;
    esac
    case $base in
    LICENSE.txt) want=LICENSE.txt ;;
    esac
    if ! grep -q -- "$want" publish.ps1; then
        note "data/ holds a $want and publish.ps1 does not name that"
    fi
done
echo "-- publish.ps1 names every program, directory and kind of data file"

rm -rf publish/check-release publish/check-debug
rm -f "$ARCHIVE" publish/irisEng-"$PLATFORM"-debug-check-"$VERSION".zip
rmdir publish 2>/dev/null || true
if [ "$HAD_SETTINGS_BIN" -eq 0 ]; then rm -rf "$SETTINGS_BIN"; fi
if [ "$HAD_CLI_BIN" -eq 0 ]; then rm -rf "$CLI_BIN"; fi

if [ "$fails" -ne 0 ]; then
    echo "  $fails failure(s)"
    exit 1
fi
echo "  publish.sh lays out an install"
