# Putting an install together

One script per platform, because the two build the game with different
tools: `./publish.sh` on Linux, through CMake, and `.\publish.ps1` on
Windows, through Visual Studio. Both produce the same install in
`publish/<arch>-<config>` — `publish/x64-release` on an ordinary
64-bit machine.

    ./publish.sh                      Linux
    .\publish.ps1                     Windows

| `publish.sh` | `publish.ps1` | |
| --- | --- | --- |
| `--config <name>` | `-Config <name>` | the build configuration; `Release` by default |
| `--arch <name>` | `-Arch x64\|x86` | the width, and what to call the folder |
| `--jobs <n>` | — | parallel compiles; MSBuild is given `/m` and decides for itself |
| `--no-self-contained` | `-NoSelfContained` | tools that need .NET installed, and are 2MB rather than 35MB |
| `--skip-dotnet` | `-SkipDotnet` | the game alone, for a machine with no .NET SDK |
| `--no-zip` | `-NoZip` | leave it as a folder, with no archive |
| — | `-MSBuild <path>` | a particular MSBuild.exe, rather than the one it finds |

`publish.sh` needs cmake, a C compiler and ffmpeg's development files
for the game. `publish.ps1` needs Visual Studio with the C++ workload,
and ffmpeg's import libraries under `thirdparty\ffmpeg`. Both need the
.NET 10 SDK for the two tools.

`-Arch` on Windows is a real choice rather than a label: the solution
carries both platforms and MSBuild is told which to build. On Linux the
width is the toolchain's, so `--arch` only names the folder — a 32-bit
build is asked for with `CC` and `CFLAGS`.

## What comes out

    irisEng                  the game
    irisEngSettings          the display settings
    engine.ini               the install's settings
    data/shaders             the OpenGL renderer's shaders
    data/fonts               the overlay's fonts, and their licence
    tools/irisEngAiCompiler  the AI script and variable compilers

On Windows each program has `.exe` on the end, and the folder carries
the libraries the game loads at run time as well: `SDL3.dll`, built
from the vendored source by the solution, and the ffmpeg DLLs. Neither
is a decision this script makes — they are whatever the build left
beside the executable, which is also how the sanitizer's own runtime
reaches a `DebugWithASAN` install.

Linux has neither, and that is a real difference between the two
builds rather than an oversight: the CMake build links SDL statically
and uses the distribution's ffmpeg.

The layout is not a convention — it is what the game looks for. Shaders
and fonts are read from `data/` **beside the executable**, as are
`engine.ini`, the big file and the special array, because a game
started from a shortcut has whatever working directory the shortcut
says rather than its own. The settings application is in the root
rather than under `tools/` because a player runs it; `tools/` is for
the programs only whoever is working on the engine has any use for.

The player's own settings are not here and should not be: `settings.ini`
lives beside the saves, which is `~/.local/share/irisEng` or
`Documents\irisEng`. [`settings-files.md`](settings-files.md) has the
whole of that, and the reason.

## And an archive beside it

    publish/irisEng-linux-release-x64-0.2.0.zip
    publish/irisEng-windows-release-x64-0.2.0.zip

`irisEng-<platform>-<config>-<arch>-<version>.zip`, holding the
**contents** of the folder at its root rather than the folder itself,
so unpacking it over an install replaces that install rather than
nesting another one inside it. `--no-zip` and `-NoZip` leave the folder
alone.

The version comes out of `version.h`, which is where it lives, so a
release is one edit and there is no number in these scripts to forget.
`tests/versioncheck.sh` holds `irisEng.rc`'s `VERSIONINFO` to the same
number -- the one other place the version is written, since the
resource compiler is not asked to read the header -- and the two had
already drifted: the resource said 1.0.0.0 while the engine said 0.1.0.

On Linux `zip` writes it where there is one, because it keeps the
executable bit; where there is not, python3's `zipfile` does, with the
mode written into each entry by hand, since a game that unpacks without
its executable bit does not run. Windows uses `Compress-Archive`, which
is part of PowerShell.

## What it cannot put there

The game's data. `sally_clean.bf` and `jade.spe` are the player's, and
the script names them at the end of a run rather than pretending an
install is complete without them.

## data/ is also the sideload folder

A compiled `.ofc` or `.ova` dropped into `data/` is loaded in place of
the one in the big file, named with the bare eight hex digits and no
`0x` prefix. So the compiler in `tools/` writes straight into the
install it was published beside.

## A publish is a fresh folder

`publish/<arch>-<config>` is deleted and rebuilt on each run, so a file
that is no longer part of an install cannot linger in one. The CMake
build directory underneath it, `build/publish-<arch>-<config>`, is
kept, so a second publish only compiles what changed.

On Linux the binary goes to that build directory rather than to the
working tree: a developer's own `./irisEng`, built beside `data/` so it
can be run in place, is left alone. That is what
`-DIRIS_RUNTIME_OUTPUT_DIRECTORY` is for, and it is the only thing
`publish.sh` asks of the build that an ordinary one does not. Windows
is the other way round -- the build decides, and the script goes
looking, for the reason below.

`tests/publishcheck.sh` stands cmake and dotnet in and checks the
layout — including that every shader and font in `data/` reaches the
install, so one added with an extension the script does not match fails
a test rather than going missing from a release.

It also checks that the two scripts still agree, which is the thing two
implementations of one layout get wrong: every program, every directory
and every kind of data file the Linux publish produced has to be named
in `publish.ps1`. Not file by file, since both take the shaders and the
fonts by pattern — what the Windows script has to name is the pattern.

The archive is checked too: that it is there, that it is named for the
platform, the configuration, the width and the version in `version.h`,
that the install's files are at its root, and that `--no-zip` really
does leave it out. Both failures were provoked to make sure they fail
-- zipping the folder instead of its contents, and a version only one
of the two files knows about.

`publish.ps1` itself is not run by any test. There is no PowerShell and
no Visual Studio where these tests run, so it has been read rather than
executed.

## Where Windows puts the binary

`publish.ps1` does not tell MSBuild where to put the executable. The
default has moved between Visual Studio versions and differs between
the two platforms, and overriding `OutDir` across a solution has its
own troubles, so the script searches for `irisEng.exe` instead and
takes the one under a path whose components include the configuration
and the platform.

The path decides and the timestamp only breaks a tie, which is the
opposite way round from the obvious reading. A second run with nothing
to do relinks nothing, so a build that is merely up to date leaves an
executable older than the run that asked for it -- insisting on a fresh
one would fail every repeat publish. MSBuild reporting success is what
says the file on disk is this configuration's, and the script prints
the path and the timestamp so an unexpectedly old one is visible rather
than quietly published.
