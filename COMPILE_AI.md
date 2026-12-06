# AI compile: fast batch + logs

## How to run

From the **running install** (after the new compiler is in `tools\`):

```bat
cd C:\Users\Dan\Desktop\iris_eng_2\iris_eng_running
compile_ai_sources.bat
```

One behaviour:

```bat
compile_ai_sources.bat 04000745
```

With gold hashes:

```bat
compile_ai_sources.bat --verify
```

## Logs (same folder as the script)

| File | Contents |
| --- | --- |
| `compile_ai_sources.log` | Header + every `OK`/`FAIL` line |
| `compile_ai_failures.log` | `FAIL` lines only |

## What changed (speed)

`irisEngAiCompiler` now has **`batch`**: one process compiles all `.var` then
all `.fct` from `behaviours.txt`. The CLR stays warm and `Sources` reuses
parsed model tables.

The old way started the single-file .NET exe **once per file** (~12,537
processes). That was slow with almost no CPU.

`var` and `func` still exist for one file.

Measured on this machine (2026-12-06): **12,537 files in 59 seconds**, 10009/10009 vars and 2528/2528 behaviours, zero failures. The old process-per-file path was hours with idle CPU.

The published tool here is **framework-dependent** (needs the .NET 10 runtime that built it). NuGet would not restore the self-contained runtime packs in this environment.

## Rebuild the compiler

```bat
cd C:\Users\Dan\Desktop\iris_eng_2\iris_eng_source
dotnet publish tools\AiCompiler\BgeAi.Cli\BgeAi.Cli.csproj -c Release -r win-x64 --self-contained true -o publish-aicompiler
copy /Y publish-aicompiler\irisEngAiCompiler.exe tools\
copy /Y publish-aicompiler\irisEngAiCompiler.exe ..\iris_eng_running\tools\
```
