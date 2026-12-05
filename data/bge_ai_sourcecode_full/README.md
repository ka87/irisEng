# The AI sources

The game's AI scripts and variable tables, in the source form the
compilers in `tools/AiCompiler` read.

    fct/            2,528 behaviours, one `.fct` each
    var/            10,009 variable tables, one `.var` each
    keys.tsv        the behaviour keys
    behaviours.txt  what each behaviour needs to compile

Compile them with the script beside the executable:

    ./compile_ai_sources.sh           # or compile_ai_sources.bat
    ./compile_ai_sources.sh 720056D9  # one behaviour
    ./compile_ai_sources.sh --verify  # check each result's hash

Both kinds are compiled, into `build-ai/`. Only the `.ofc` are copied
up into `data/`, which is the folder the engine reads a key's file from
in place of the big file — so a behaviour compiled from here runs
instead of the archive's own, and deleting it from `data/` goes back.
The `.ova` stay in `build-ai/ova`; move one into `data/` by hand to
replace a variable table too.

## behaviours.txt

One row per behaviour, four `;`-separated fields:

    KEY;source.fct;sha256;--model 0x… --ref 0x…=0x… …

A behaviour's names are resolved against the variable table of the
model it belongs to, and against another object's table wherever it
reaches through one, so neither the model nor the references can be
worked out from the source alone. The row carries them.

The `sha256` is what the source compiles to, which is what `--verify`
checks. It is a property of the source and the compiler agreeing, not
of the file being correct.

The file has CRLF line endings so that `compile_ai_sources.bat` can
read it; the shell script strips them.

## Editing a source

A `.fct` or a `.var` opens with three comment lines. The second and the
third say that the `name = key` and `flags` comments must not be
stripped, and they mean it: a reference is written as a name with its
key in the trailing comment, and the comment is what the compiler
resolves the name through. A name on its own does not identify an
asset — several assets can share one — so a source whose comments have
been tidied away no longer compiles to the same bytes, or at all.

The `flags` comment on a variable records its own flag word, which the
source form has nowhere else to put.
