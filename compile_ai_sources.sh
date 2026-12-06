#!/bin/sh
# Compile the bundled AI sources and put the behaviours where the engine
# will load them.
#
#   ./compile_ai_sources.sh                 everything
#   ./compile_ai_sources.sh 5E0063B4 ...    only these keys
#   ./compile_ai_sources.sh --verify        also check each .ofc's hash
#
# Logs (same folder as this script, overwritten each run):
#   compile_ai_sources.log      every compiler stdout/stderr
#   compile_ai_failures.log     only failed compiles, with the reason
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
# The compiler is started once (irisEngAiCompiler batch).

set -u

HERE=$(cd "$(dirname "$0")" && pwd)
SRC="$HERE/data/bge_ai_sourcecode_full"
BUILD="$HERE/build-ai"
DEST="$HERE/data"
LOG="$HERE/compile_ai_sources.log"
FAILLOG="$HERE/compile_ai_failures.log"
VERIFY=0
ONLY=""

for arg in "$@"; do
    case "$arg" in
        --verify) VERIFY=1 ;;
        --help|-h) sed -n '2,26p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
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

now() { date '+%Y-%m-%d %H:%M:%S'; }

{
    echo "compile_ai_sources log"
    echo "started $(now)"
    echo "HERE=$HERE"
    echo "compiler=$AIC"
    echo "SRC=$SRC"
    echo "BUILD=$BUILD"
    echo "DEST=$DEST"
    echo "VERIFY=$VERIFY"
    echo "ONLY=$ONLY"
    echo
    echo "FAST PATH: irisEngAiCompiler batch (one process, many files)"
    echo
} > "$LOG"

{
    echo "compile_ai_sources failures"
    echo "started $(now)"
    echo "compiler=$AIC"
    echo
} > "$FAILLOG"

echo "Logs will be written to:"
echo "  $LOG"
echo "  $FAILLOG"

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
            echo "[$(now)] no behaviour with key $bare" >> "$LOG"
            echo "[$(now)] no behaviour with key $bare" >> "$FAILLOG"
        fi
    done
else
    tr -d '\r' < "$SRC/behaviours.txt" > "$PLAN"
fi

total=$(wc -l < "$PLAN" | tr -d ' ')
if [ "$total" -eq 0 ]; then
    echo "no behaviours selected" >&2
    echo "[$(now)] no behaviours selected" >> "$LOG"
    exit 1
fi

: > "$BUILD/built.txt"
SKIPVARS=""
[ -n "$ONLY" ] && SKIPVARS="--skip-vars"
VERIFYARG=""
[ "$VERIFY" -eq 1 ] && VERIFYARG="--verify"
echo "[$(now)] irisEngAiCompiler batch  $total behaviour(s)" >> "$LOG"
"$AIC" batch --vars "$SRC/var" --keys "$SRC/keys.tsv" \
    --var-out "$BUILD/ova" --fct-dir "$SRC/fct" --ofc-out "$BUILD/ofc" \
    --plan "$PLAN" --log "$LOG" --fail-log "$FAILLOG" \
    --built-list "$BUILD/built.txt" --progress 100 $SKIPVARS $VERIFYARG
BATCHRC=$?

# ------------------------------------------------- only the .ofc go out

# Only what this run built, so a selective run does not quietly push
# out whatever an earlier one left in the build directory.
copied=0
while read -r key; do
    [ -f "$BUILD/ofc/$key.ofc" ] || continue
    cp "$BUILD/ofc/$key.ofc" "$DEST/" && copied=$((copied + 1))
done < "$BUILD/built.txt"

echo
echo "copied to data/ : $copied .ofc"
echo "logs            : $LOG"
echo "failures        : $FAILLOG"
echo
echo "data/ is where the engine looks for a key's file instead of the big"
echo "file, so those behaviours now run from these sources. Delete them"
echo "from data/ to go back to the archive's own."

echo "[$(now)] done copied=$copied batch_rc=$BATCHRC" >> "$LOG"
[ "$BATCHRC" -ne 0 ] && exit 1
exit 0
