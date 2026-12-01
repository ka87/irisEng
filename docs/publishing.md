# Putting an install together

    ./publish.sh

builds the game, the settings application and the AI compiler, and lays
them out in `publish/<arch>-<config>` — `publish/x64-release` on an
ordinary 64-bit machine.

| option | |
| --- | --- |
| `--config <name>` | the CMake build type; `Release` by default |
| `--arch <name>` | what to call the folder; the machine's width by default |
| `--jobs <n>` | parallel compiles; every core by default |
| `--no-self-contained` | tools that need .NET installed, and are 2MB rather than 35MB |
| `--skip-dotnet` | the game alone, for a machine with no .NET SDK |

It needs cmake, a C compiler and ffmpeg's development files for the
game, and the .NET 10 SDK for the two tools.

## What comes out

    irisEng                  the game
    irisEngSettings          the display settings
    engine.ini               the install's settings
    data/shaders             the OpenGL renderer's shaders
    data/fonts               the overlay's fonts, and their licence
    tools/irisEngAiCompiler  the AI script and variable compilers

The layout is not a convention — it is what the game looks for. Shaders
and fonts are read from `data/` **beside the executable**, as are
`engine.ini`, the big file and the special array, because a game
started from a shortcut has whatever working directory the shortcut
says rather than its own. On Windows the game also offers to launch
`irisEngSettings.exe` from beside itself when it runs out of video
memory, which is why the settings application is in the root rather
than under `tools/`.

The player's own settings are not here and should not be: `settings.ini`
lives beside the saves, which is `~/.local/share/irisEng` or
`Documents\irisEng`. [`settings-files.md`](settings-files.md) has the
whole of that, and the reason.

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

The binary goes to that build directory rather than to the working
tree: a developer's own `./irisEng`, built beside `data/` so it can be
run in place, is left alone. That is what
`-DIRIS_RUNTIME_OUTPUT_DIRECTORY` is for, and it is the only thing the
script asks of the build that an ordinary one does not.

`tests/publishcheck.sh` stands cmake and dotnet in and checks the
layout — including that every shader and font in `data/` reaches the
install, so one added with an extension the script does not match fails
a test rather than going missing from a release.
