# The AI script and variable compilers

Two compilers for the game's AI scripting format, and one program that
drives them:

- **the script compiler** — a `.fct` source file to a `.ofc` binary;
- **the variable compiler** — a `.var` source file to a `.ova` binary.

Nothing here reads a compiled file back. There is no decompiler and no
disassembler.

## Building

    dotnet build tools/AiCompiler/BgeAi.Cli/BgeAi.Cli.csproj

`publish.sh` builds it as one file and puts it in
`publish/<arch>-<config>/tools/`. **No project references a NuGet
package**, so a build needs nothing but the .NET 10 SDK — which is
also why Windows-1252 is a table in `BgeAi.Core` rather than a call to
`Encoding.GetEncoding(1252)`.

## Running

    irisEngAiCompiler var  <in.var> <out.ova>
    irisEngAiCompiler func <in.fct> <out.ofc> [options]

A variable table compiles on its own. A behaviour does not: its names
have to be resolved against the variable layout of the model it belongs
to, so `func` is told which model that is and where the `.var` sources
live.

| option | |
| --- | --- |
| `--model <key>` | the model this behaviour's own names resolve against |
| `--ref <key>=<model>` | an object it reaches names through, and that object's model; repeatable |
| `--vars <dir>` | the directory holding the `.var` sources |
| `--keys <file>` | a table whose first column lists the behaviour keys |

`--vars` and `--keys` can be left out and given as `IRISENG_AI_VARS`
and `IRISENG_AI_KEYS` instead. Neither is searched for: a directory
found by guesswork would resolve a name against the wrong variable
table, and every figure a compiled file can be checked on would still
match, so there is nothing to notice afterwards.

A key is eight hex digits, with or without a `0x` prefix. A `.var`
source is looked for as `0x<KEY>.var` first and `<KEY>.var` second.

    irisEngAiCompiler var 0x5E006325.var 5E006325.ova
    irisEngAiCompiler func behaviour.fct 5E0063B4.ofc \
        --model 0x5E006325 --vars ../vars --keys ../keys.tsv

Output goes where it is told, and a sideload folder wants the bare
eight digits with no `0x` — which is what `data/` in a published
install is, so a file compiled straight into there is loaded in place
of the one in the big file.

## Where this code comes from

**This directory is a copy, and it is generated rather than
maintained.** It is the compiler from the toolchain the scripts are
written with, carried here so that an install can compile a source
without that toolchain present, and stripped of its commentary on the
way: the reasoning behind each decision lives with the original, where
it can be read beside the evidence for it.

So do not fix anything here. A change made in this copy is lost the
next time it is refreshed, and worse, it makes the two disagree about
what a source compiles to while both still produce a file. Fix it in
the toolchain and copy it again.

`BgeAi.Core/Tables.g.cs` is generated even there — 859 function
signatures, the fields, the categories, the keywords, the types and the
five operator tables. It is emitted because one wrong id in it would
produce a file that looks right and is not: the node count, the local
pool and the string block all match while the bytes differ.

## What a compiled file is checked against

Nothing in this directory checks itself. The original is held to the
bytes of every source there is — 2,528 behaviours and 10,009 variable
tables, byte for byte — and that is the test this copy inherits by
being a copy rather than a rewrite.

Which is the other half of the rule above: the value of this code is
that it agrees with that corpus, and an edit made here has not been
held to it.
