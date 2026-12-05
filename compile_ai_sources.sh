#!/bin/sh
# Compile the bundled AI sources and put the behaviours where the engine
# will load them.
#
#   ./compile_ai_sources.sh                 everything
#   ./compile_ai_sources.sh 5E0063B4 ...    only these keys
#   ./compile_ai_sources.sh --verify        also check each .ofc's hash
#
# The sources live in data/bge_ai_sourcecode_full: a .fct per behaviour,
# a .var per variable table, the key table, and behaviours.txt saying
# which model each behaviour's names resolve against.
#
# Both kinds are compiled. Only the .ofc are copied into data/, which is
# the folder the engine reads a key's file from instead of the big file;
# the .ova stay in the build directory, since nothing is replacing a
# variable table by default. Move one in by hand to do that.
#
# It is a process per file and there are 12,537 of them, so this takes a
# while. The progress line says where it is.

set -u

HERE=$(cd "$(dirname "$0")" && pwd)
SRC="$HERE/data/bge_ai_sourcecode_full"
BUILD="$HERE/build-ai"
DEST="$HERE/data"
VERIFY=0
ONLY=""

for arg in "$@"; do
    case "$arg" in
        --verify) VERIFY=1 ;;
        --help|-h) sed -n '2,20p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        -*) echo "unknown option: $arg" >&2; exit 2 ;;
        *) ONLY="$ONLY $arg" ;;
    esac
done

# The compiler: beside the exe in an install, or a dotnet build in a
# source tree. Nothing is searched for beyond these two.
if [ -x "$HERE/tools/irisEngAiCompiler" ]; then
    AIC="$HERE/tools/irisEngAiCompiler"
elif [ -x "$HERE/tools/irisEngAiCompiler.exe" ]; then
    AIC="$HERE/tools/irisEngAiCompiler.exe"
elif command -v dotnet >/dev/null 2>&1 \
     && [ -f "$HERE/tools/AiCompiler/BgeAi.Cli/BgeAi.Cli.csproj" ]; then
    echo "no built compiler beside the exe; building it with dotnet"
    dotnet build -v q --nologo \
        "$HERE/tools/AiCompiler/BgeAi.Cli/BgeAi.Cli.csproj" || exit 1
    AIC=$(find "$HERE/tools/AiCompiler/BgeAi.Cli" -name irisEngAiCompiler \
          -type f 2>/dev/null | head -1)
    [ -z "$AIC" ] && AIC=$(find "$HERE/tools/AiCompiler/BgeAi.Cli" \
          -name 'BgeAi.Cli' -type f 2>/dev/null | head -1)
else
    echo "cannot find irisEngAiCompiler, and no dotnet to build it" >&2
    echo "expected $HERE/tools/irisEngAiCompiler" >&2
    exit 1
fi

[ -d "$SRC/fct" ] || { echo "no sources at $SRC" >&2; exit 1; }

mkdir -p "$BUILD/ova" "$BUILD/ofc" "$DEST" || exit 1

# One rewriting line on a terminal; a fresh line per tick when the
# output is a file, because a carriage return turns a redirected log
# into a single ten-kilobyte line.
if [ -t 1 ]; then NL=''; CR='\r'; else NL='
'; CR=''; fi

IRISENG_AI_VARS="$SRC/var"
IRISENG_AI_KEYS="$SRC/keys.tsv"
export IRISENG_AI_VARS IRISENG_AI_KEYS

# ---------------------------------------------------------------- vars

if [ -z "$ONLY" ]; then
    total=$(ls "$SRC/var" | wc -l | tr -d ' ')
    echo "compiling $total variable tables"
    n=0; bad=0
    for f in "$SRC/var"/*.var; do
        key=$(basename "$f" .var)
        key=${key#0x}
        if ! "$AIC" var "$f" "$BUILD/ova/$key.ova" >/dev/null 2>&1; then
            bad=$((bad + 1))
            printf '%b  FAILED %s\n' "$CR" "$key"
        fi
        n=$((n + 1))
        if [ $((n % 100)) -eq 0 ] || [ "$n" -eq "$total" ]; then
            printf '%b  %d/%d  (%d%%)  %d failed%s' "$CR" \
                "$n" "$total" $((n * 100 / total)) "$bad" "$NL"
        fi
    done
    [ -n "$CR" ] && printf '\n'
    VARS_BAD=$bad
else
    echo "only the named keys, so the variable tables are left alone"
    VARS_BAD=0
fi

# ----------------------------------------------------------- behaviours

# One `func` invocation per behaviour, with the model and the reference
# map that behaviour needs. behaviours.txt is that table, one row per
# behaviour and four `;`-separated fields:
#
#   KEY;source.fct;sha256;--model 0x… --ref 0x…=0x… …
#
# It is written with CRLF so the .bat can read it too, so the carriage
# returns come off once here rather than once per row.
PLAN="$BUILD/plan.txt"
if [ -n "$ONLY" ]; then
    # A key that names nothing is a typo, and compiling the rest without
    # saying so is how someone ends up believing a behaviour was rebuilt.
    : > "$PLAN"
    for want in $ONLY; do
        bare=$(printf '%s' "${want#0x}" | tr '[:lower:]' '[:upper:]')
        bare=$(printf '%s' "${bare#0X}")
        # grep's status, not the pipeline's: piping into tr would
        # always succeed and a typo'd key would pass unremarked.
        row=$(grep -i "^$bare;" "$SRC/behaviours.txt" | tr -d '\r')
        if [ -n "$row" ]; then
            printf '%s\n' "$row" >> "$PLAN"
        else
            echo "no behaviour with key $bare" >&2
        fi
    done
else
    tr -d '\r' < "$SRC/behaviours.txt" > "$PLAN"
fi

total=$(wc -l < "$PLAN" | tr -d ' ')
if [ "$total" -eq 0 ]; then
    echo "no behaviours selected" >&2
    exit 1
fi

[ "$total" -eq 1 ] && echo "compiling 1 behaviour" \
                   || echo "compiling $total behaviours"
: > "$BUILD/built.txt"
n=0; bad=0; wrong=0
while IFS=';' read -r key src sha args; do
    # shellcheck disable=SC2086
    if "$AIC" func "$SRC/fct/$src" "$BUILD/ofc/$key.ofc" $args \
            >/dev/null 2>&1; then
        echo "$key" >> "$BUILD/built.txt"
        if [ "$VERIFY" -eq 1 ]; then
            got=$(sha256sum "$BUILD/ofc/$key.ofc" 2>/dev/null | cut -d' ' -f1)
            if [ "$got" != "$sha" ]; then
                wrong=$((wrong + 1))
                printf '%b  HASH  %s\n' "$CR" "$key"
            fi
        fi
    else
        bad=$((bad + 1))
        printf '%b  FAILED %s  (%s)\n' "$CR" "$key" "$src"
    fi
    n=$((n + 1))
    if [ $((n % 100)) -eq 0 ] || [ "$n" -eq "$total" ]; then
        printf '%b  %d/%d  (%d%%)  %d failed%s' "$CR" \
            "$n" "$total" $((n * 100 / total)) "$bad" "$NL"
    fi
done < "$PLAN"
[ -n "$CR" ] && printf '\n'

# ------------------------------------------------- only the .ofc go out

# Only what this run built, so a selective run does not quietly push
# out whatever an earlier one left in the build directory.
copied=0
while read -r key; do
    [ -f "$BUILD/ofc/$key.ofc" ] || continue
    cp "$BUILD/ofc/$key.ofc" "$DEST/" && copied=$((copied + 1))
done < "$BUILD/built.txt"

echo
if [ -z "$ONLY" ]; then
    echo "variable tables : $(ls "$BUILD/ova" 2>/dev/null | wc -l | tr -d ' ') built, $VARS_BAD failed (kept in build-ai/ova)"
fi
echo "behaviours      : $((total - bad)) built, $bad failed"
[ "$VERIFY" -eq 1 ] && echo "hash mismatches : $wrong"
echo "copied to data/ : $copied .ofc"
echo
echo "data/ is where the engine looks for a key's file instead of the big"
echo "file, so those behaviours now run from these sources. Delete them"
echo "from data/ to go back to the archive's own."

[ "$bad" -gt 0 ] || [ "$VARS_BAD" -gt 0 ] || [ "$wrong" -gt 0 ] && exit 1
exit 0
