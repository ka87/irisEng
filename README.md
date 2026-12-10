<p align="center">
  <img src="iriseng.png" width="140" alt="IRIS Engine logo">
</p>

<h1 align="center">IRIS Engine (IRISEng)</h1>

<p align="center">
  An open-source reimplementation of Ubisoft's Jade Engine and the game built on it,
  <em>Beyond Good &amp; Evil</em>.
</p>

<p align="center">
  <img src="docs/img/main-menu.png" width="760" alt="The Beyond Good &amp; Evil main menu running in IRIS Engine, in a window">
</p>

## TL;DR

### What you need

- A computer running Windows 10/11 or Ubuntu 26.04 LTS
- **Windows:** the Visual Studio 2026 runtime
- **Linux:** the libav libraries (codec, filter, format, util), libswscale and libswresample
- A GPU capable of 3D graphics
- A sound device
- A keyboard and a mouse or a gamepad

### How to run

<p align="center">
  <a href="https://github.com/ka87/irisEng/releases/latest"><img src="https://img.shields.io/github/v/release/ka87/irisEng?label=latest%20release" alt="Latest release"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/licence-GPL%20v3-blue" alt="GPL v3"></a>
</p>

1. Download and extract the [latest release](https://github.com/ka87/irisEng/releases/latest)
   zip into a directory.
2. You must legally own the **GOG version** of the game.
   The Steam and Ubisoft Connect (UPlay) versions are **not** compatible, and neither
   is the 20th Anniversary Edition.
3. Copy `sally_clean.bf`, `jade.spe` and `BGEMakingOf.bik` into the same folder as the
   IRIS Engine binary (for example `irisEng.exe`).
4. Run `compile_ai_sources.bat` (Windows) or `compile_ai_sources.sh` (Linux).
5. Start `irisEngSettings.exe` / `irisEngSettings` and configure the renderer and display.
6. Run `irisEng.exe` / `irisEng`.
7. Enjoy.

## Troubleshooting

> [!IMPORTANT]
> If you want to attach `debug.log`, copy it **after the crash and before restarting the
> game**. IRIS Engine overwrites `debug.log` on startup.

**The screen or window is black, nothing happens, and there is no sound.**
Did you run `compile_ai_sources.bat` / `compile_ai_sources.sh`? Did it report any
compilation errors?

**The game crashes at startup, or after starting a new game.**
Is `jade.spe` present?

**The game crashes at some point while playing.**
This is still beta, so crashes can happen at any time. Please open an issue on GitHub
and attach `debug.log` — see [File locations](#file-locations) for where to find it.
Attach the crash files written beside it too: `crash_<date>_<time>.dmp` and `.what` on
Windows, `crash_<date>_<time>.txt` on Linux. They are what makes a crash readable
rather than guessable, and `irisEng.pdb` / `irisEng.debug` in the release is what they
resolve against.

**I found a game-breaking bug, or a small divergence from the original game.**
Please file a bug report for that as well.

Two things that are not bugs yet, because they are not implemented:

- Controls cannot be remapped.

## File locations

Where IRIS Engine stores its files, including `debug.log` and screenshots:

| Platform | Path |
|---|---|
| Windows | `Documents\irisEng\` |
| Linux / Unix | `~/.local/share/irisEng/` |

Screenshots go to a `screenshots/` folder inside that directory, named by the time they
were taken — for example `20261205_091239_856.png`.

## Premise

<p align="center">
  <img src="docs/img/widescreen.png" width="900" alt="Gameplay on an ultrawide display, showing the profiler's display-data panel in the top right">
</p>

<p align="center"><sub>Running at 5120×1440 on an ultrawide display, with the display-data panel up.</sub></p>

It all began back in 2015, when I started reversing the game — I was curious about how
the engine worked, and no tool was available. For that I wrote
[IrisTool](https://github.com/ka87/iristool), which became the basis for exploring the
engine's file formats and binarization, and which gained more and more features over the
years as I became familiar with the engine.

Around 2020 I started reversing the *Beyond Good & Evil* demo with debuggers and
decompilers. I chose the demo because it seemed feature-complete, it shipped with
profiling tools, and it was not heavily optimised, so far fewer functions were inlined.
I reversed the demo's compiled-in scripts too, and at one point the demo was completable
on IRIS Engine. All of this happened before the AI era, and once I was done I had no
motivation left for reversing scripts by hand.

So a few years later, when agentic AI tools became available, I started reversing the
scripts with their help. Ubisoft had been kind enough over the years — accidentally, I
should say — to leave not just AI bytecode but AI *source* code for other games inside
the archives of some Jade Engine titles; and when the *Beyond Good & Evil* 20th
Anniversary Edition came out, they forgot to strip the script bytecode from its archives.
All of a sudden there was a great deal available for script decompilation, instead of
having to work it out of the native executable.

Long story short: IRIS Engine became a full runtime for *Beyond Good & Evil*, and the
scripts are now in plain text. It needs only three files from the original game — and
only the GOG version is supported at this point:

| File | SHA-1 | |
|---|---|---|
| `sally_clean.bf` | `74d8e6fe454d02182cc844147a3e805603243b01` | required |
| `jade.spe` | `1964445ca4cf774925fd069d8ae2c71a9a026005` | required |
| `BGEMakingOf.bik` | | optional — only for the "Making of" bonus video |

### Where it stands now

- Multi-platform: runs on Windows and Linux
- 64-bit
- Uses SDL for video, input and sound
- Has an OpenGL renderer alongside the original Direct3D 9 one
- Proper fullscreen support, both exclusive and borderless
- Can also run in a window
- Proper widescreen support (on an ultrawide monitor you will occasionally see things
  that were never meant to be on screen)
- Screenshots
- An in-game command line for debugging
- Its own configuration tool for renderer, resolution and screen mode
- Gamepad (+ Rumble support)

## Gamepad support limitation
Since PC game assets don not include glyphs for controller buttons, only button name abreviations are shown as if they were keyboard buttons.
Dpad buttons: DL, DU, DD, DR
Left Stick: LSL, LSU, LSR, LSD
Playstation specific: Square : SQ, Triangle: TR

## Hotkeys and console commands

### Function keys

These act once per press and work while the game is running.

| Key | What it does |
|---|---|
| <kbd>F1</kbd> | Cycles the profiler's raster view: on, to the detail page, then off |
| <kbd>F2</kbd> | Toggles backface culling |
| <kbd>F3</kbd> | Toggles wireframe rendering |
| <kbd>F4</kbd> | On the raster detail page, steps to the previous profiler module |
| <kbd>F5</kbd> | Toggles the GFX element list debug overlay |
| <kbd>F6</kbd> | Reinitialises the AI universe and every loaded world |
| <kbd>F7</kbd> | Takes a screenshot |
| <kbd>F8</kbd> | Toggles the free camera, which takes over the view and the input |
| <kbd>F9</kbd> | Moves the free camera to where the game's camera is looking |
| <kbd>F11</kbd> | Opens the console command field |
| <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>F10</kbd> | Toggles compiled AI on and off |

While the command field is open the game gives the input back, so the pointer is free and
what you type arrives as text rather than as game controls. <kbd>Enter</kbd> runs the
line and hands the input back to the game; <kbd>Esc</kbd> closes the field.

### Console commands

Every command takes a name and a value: `name value`. A flag takes `1` or `0`; the rest
take a number.

| Command | Value | What it does |
|---|---|---|
| `ae_no` | flag | Turns off all after-effects |
| `ae_nobands` | flag | Turns off the after-effect bands |
| `ae_noflare` | flag | Turns off lens flares |
| `ae_d2x` | flag | Controls the 2× diffuse after-effect |
| `ae_view` | flag | Shows the panel listing which after-effects are running |
| `zonalpha_no` | flag | Turns off alpha zones |
| `shadow` | flag | Whether objects are drawn with shadows on them. Shadows keep being gathered either way, so turning it back on needs no reload |
| `memstat` | flag | Shows the pool panel. It samples the allocator's accounting about twice a second, so it is a sample rather than a per-frame figure |
| `perf` | flag | Shows the performance display |
| `perf_fps` | flag | Shows the frame rate |
| `perf_fps_min` | number | The frame rate below which the display bands |
| `perf_fps_target` | number | The frame rate the display treats as the target |
| `mipmaplodbias` | number | Mipmap level-of-detail bias |
| `water_clip` | flag | Clips geometry at the water plane |
| `water_clip_off` | number | Offset for that clip plane |
| `water_min_bv` | number | The smallest bounding volume still worth reflecting |
| `water_smooth` | flag | Smooths the water reflection |
| `water_smoothx` | number | Smoothing step across |
| `water_smoothy` | number | Smoothing step down |
| `water_blur_normal` | flag | Blurs the water's normals |

## License

IRIS Engine is released under the **GNU General Public License, version 3**. You may use,
study, change and redistribute it, including commercially; if you distribute it, modified
or not, you must pass on the same freedoms — source included, under the same licence, with
the copyright and licence notices intact. It comes with no warranty. The full text is in
[LICENSE](LICENSE), and the summary here is a convenience, not a substitute for it.

The engine builds on several third-party libraries, each under its own licence:

| Library | Licence |
|---|---|
| [SDL3](https://libsdl.org/) | [zlib](thirdparty/SDL3/LICENSE.txt) |
| [FFmpeg](https://ffmpeg.org/) (libav*, libswscale, libswresample) | [LGPL v3](thirdparty/ffmpeg/x64/LICENSE.txt) |
| [FreeType](https://freetype.org/) | [FTL or GPL v2](thirdparty/freetype/LICENSE.TXT) — this project relies on the [FTL](thirdparty/freetype/docs/FTL.TXT) |
| [libpng](http://www.libpng.org/pub/png/libpng.html) | [libpng licence](thirdparty/libpng/LICENSE) |
| [zlib](https://zlib.net/) | [zlib](thirdparty/zlib/LICENSE) |
| [libjpeg](https://www.ijg.org/) (IJG, release 6b) | [IJG — see LEGAL ISSUES](thirdparty/jpeg-6b/README) |
| [miniLZO](https://www.oberhumer.com/opensource/lzo/) | GPL v2 or later, so [LICENSE](LICENSE) covers it |

A published build carries all of these: `LICENSE` sits beside the game and the rest are
in a `licenses/` folder next to it.

## How to compile

### Windows

You need PowerShell, Visual Studio 2026 with C++ support, the Windows 10/11 SDK and
.NET 10.0.

```powershell
.\publish.ps1
```

### Linux

You need a working GCC environment (`build-essential`), the development headers SDL
needs to build — `publish.sh` will tell you which are missing — and the FFmpeg
development files (`libav*`, `libswscale`, `libswresample`).

```sh
./publish.sh
```

Either way the finished build lands under `publish/`, in a folder named for the
architecture and configuration, such as `publish/x64-release`.

### A single file for Linux

```sh
./publish_appimage.sh
```

This builds through `publish.sh`, packs the engine into one
`irisEng-x86_64.AppImage`, and zips that as
`publish/irisEng-linux-appimage-release-x86_64-<version>.zip`. The zip is the whole
install with the pack where the executable was — `engine.ini`, `data/`, the
settings application, the AI compiler, the licences and the symbols — so
unpacking it gives you a folder the game runs from. `appimagetool` ships in
`appimage/`, so nothing is fetched. GLib and GTK are deliberately left to the
host: the window's title bar on Wayland is drawn by the host's own GTK, and a
bundled GLib for it to find instead of its own costs you the decorations. `--from` takes an install `publish.sh` has
already laid out, `--skip-dotnet` leaves out the two .NET programs, `--no-zip`
leaves the pack on its own, and `--help` lists the rest.

It bundles the libraries the engine brought with it and leaves the host's own —
the C library, the graphics drivers, the display and sound servers — where they
belong. The C library cannot be bundled at all: the loader is named inside the
executable and is always the host's, and the two are a matched pair.

The game is **not** inside the pack. The pack reads it from beside itself, the
same way the plain build reads it from beside the executable, so an install is
the `.AppImage` with `sally_clean.bf`, `engine.ini` and `data/` next to it.
Saves and screenshots go to `~/.local/share/irisEng` as always.

Because the C library is the host's, a pack built on a new distribution will not
start on an old one however much is bundled. Build it on the oldest system you
mean to support.

## Contributing

If you would like to help with this project, pull requests are welcome.

## Disclaimer

IRIS Engine is an unofficial fan project. It is not endorsed by or affiliated with
Ubisoft. *Beyond Good & Evil*, *Beyond Good and Evil* and *Beyond Good & Evil 20th
Anniversary Edition* are trademarks of Ubisoft. No game data is included — you must
provide your own copy of the game (the GOG version).
