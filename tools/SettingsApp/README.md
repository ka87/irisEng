# irisEng settings

Writes the settings the engine reads when it starts that belong to the
player rather than to the install: the `[display]` section of
`settings.ini` in the player's own folder beside the saves, and the
renderer to draw through. Without the display settings the Direct3D
renderer stops with "Application settings not correctly set or invalid"
before opening a window, and a wrong depth format or display mode shows
up later as "IDirect3D9_CreateDevice failed".

It used to write these as registry values under
`HKEY_CURRENT_USER\Software\IRISEng`, and then into `engine.ini`
beside the game. Nothing in the engine reads the registry any more,
and `engine.ini` is the install's file rather than the player's -- a
`[display]` section left in it is ignored.

## Build

    dotnet build -c Release

Produces `irisEngSettings`, or `irisEngSettings.exe` on Windows. It is
an Avalonia program on .NET 10 and runs on Windows and on Linux.

No bitness is pinned. It used to build x86 on Windows, because an
adapter can offer a different mode list to a 32-bit caller and the
engine was 32-bit -- the stored mode is an index into that list. The
engine runs as 64-bit now, and the default build is the same bitness as
the machine, which is the engine's.

A build leaves the program as an executable and a heap of Avalonia
DLLs beside it, which is what a build is for: the assemblies are loose
and the symbols are next to them.

## One file to ship

    dotnet publish -c Release -r win-x64 -p:SelfContained=true

Produces **one** `irisEngSettings.exe` in
`bin/Release/net10.0/win-x64/publish/`, with no DLLs, no `.pdb`, no
`.deps.json` and no runtime to install. `linux-x64` instead of
`win-x64` for the Linux build. Everything else that single-file
publishing needs is in the csproj, so the runtime identifier and that
one flag are all the command carries.

It is about 35 MB, which is the whole .NET runtime compressed inside
it. If the machine already has the **.NET 10 desktop runtime**, leave
the flag off:

    dotnet publish -c Release -r win-x64

and the same one file comes out at about 2 MB, needing that runtime
present. Which of the two to ship is a question about who is running
it: a player should not have to install a runtime to change their
resolution, and whoever is working on the engine already has one.

(The .NET Framework 4.8 version this replaced ran on what Windows
already had, and needed neither.)

Not trimmed, in either case. Avalonia finds its own types by
reflection, so a trimmed build of it fails by throwing when the window
opens rather than by failing to build, which is the worst way for this
to go wrong.

## The renderer decides what the rest of the window shows

The first control is the renderer, and it is not just another setting
to write: the screens and the resolutions are enumerated through the
renderer that has been chosen, because the numbers that get written are
only meaningful to the renderer that will read them. A `mode` is an
index into Direct3D's own list; a depth format is Direct3D's idea
rather than a property of the screen.

Direct3D is offered on Windows only. It is not built anywhere else, and
asking the engine for a renderer that cannot run leaves it drawing
through OpenGL anyway.

The choice goes into `[render]` in the player's own file, and wins over
the `backend` in the install's `engine.ini` -- so a player changes
renderer here without an installed file being edited, and a player who
has never chosen gets whatever the install asked for.

A file naming a renderer this machine has not got -- `d3d` read on
Linux -- shows as the one it does have, and saving writes that. This is
the one setting a dual boot cannot keep both halves of, the key holding
one name; the depth format and the mip-mapping flag are written back
untouched instead, which is what that is for.

## Where the modes come from

**Direct3D 9**, when that renderer is chosen, which is also where the
depth-buffer formats and the mip-mapping flag come from. The `mode`
stored is an index into Direct3D's own list of X8R8G8B8 modes.

**OpenGL** asks three things in turn:

- **SDL** is the same library the engine opens its window with, so its
  list is the one that will actually be honoured, and it is the only
  one of the three that speaks both X11 and Wayland. Wayland has no
  protocol for a client to ask a monitor what modes it has -- the
  compositor tells the toolkit, and SDL is the toolkit.
- **The system's own list** is next, which is what SDL is reading when
  it answers: Windows' display settings, through `EnumDisplayDevices`
  and `EnumDisplaySettings`. The adapter's description there is the
  card, which is what the window shows for a screen. Only the 32-bit
  modes are offered, because that is the format the engine's window
  asks for.
- **`/sys/class/drm`** on Linux, which is the driver's own mode list,
  needs nothing installed and is readable with no display server
  running at all. It carries sizes but no refresh rates.

The last two are not fallbacks for a broken machine. The engine links
SDL statically and so leaves no `libSDL3.so` or `SDL3.dll` about for
this program to load, so most machines reach one of them.

The depth-buffer and mip-mapping controls are hidden when OpenGL is
chosen. They are not shy about being unsupported -- that renderer never
reads them. Whatever those two keys already held is written back
untouched rather than cleared, so changing renderer, or a dual boot,
does not lose the other one's settings.

## Nothing above 60 Hz

No mode faster than 60 Hz is offered, and 60 is the most that is ever
written.

The engine's clock floors a frame at 10 ms, because under Direct3D a
frame never came faster than that: a frame shorter than 10 ms still
counts as 10 ms of game time, so a faster display runs the game fast
rather than smooth. The engine caps the mode it takes at the same
number -- `PLT_C_MAXREFRESH` in `platform.h` -- and the two sides agree
on the value by it being written in both, there being nowhere for a
program in another language to read it from.

A screen with nothing at or below 60 Hz keeps its whole list rather
than being left with none, and what gets written is still capped. The
engine does the same: it takes the slowest mode the screen has and says
so in its log.

## Where it writes

The player's own folder, the same one the saves and the screenshots
are in, and where the engine looks -- which is two different places,
because the engine has two:

| | |
| --- | --- |
| Windows | `Documents\irisEng\settings.ini` |
| anywhere else | `$XDG_DATA_HOME/irisEng/settings.ini`, or `~/.local/share/irisEng/settings.ini` when that is not set |

The folder is created if it is not there yet, which it will not be if
this is run before the game ever has been; the engine creates it too,
on its way to the same file, so whichever runs first does it.

Not the folder this application is in. That folder is the install, and
these settings are not what the install is: they are what this player
has chosen. Keeping them apart means an install can be replaced or
copied without taking somebody's resolution with it, and that their
choices survive one. It also means the file is somewhere that can
certainly be written -- the game has already had to write there to
save at all, where an install folder under Program Files is not
somewhere either program can count on.

On Windows the engine asks SDL for the documents folder and puts
`irisEng` under it, and this asks .NET for the same folder. Off
Windows the engine does not use a documents folder at all -- the
convention there is a data directory under the user's home, and it
takes SDL's preference path, which is `$XDG_DATA_HOME` or
`~/.local/share`. This spells that out rather than asking
`Environment.SpecialFolder` for it, so that the two can be read
against each other.

**This used to use the documents folder on every platform**, which on
Linux is the home directory or `~/Documents` depending on the machine.
Neither is where the engine reads, so the application wrote a file in
a folder of its own and the engine went on reading the one it had
always read, with nothing to say they were different files.

The folder's name is the one thing the two sides have to agree on, and
it is a constant in `Settings.cs` here and `DPT_GAMENAME` in
`datapath.c` there.

## What it writes

Nine keys under `[display]`:

| Key | Meaning |
|---|---|
| `adapter` | the screen, as the chosen renderer numbers them |
| `mode` | **index** into the adapter's X8R8G8B8 display-mode list |
| `zbuffer` | a `D3DFORMAT`, used directly as the auto depth-stencil format |
| `mipmapping` | 0 or 1 |
| `windowed` | 0 or 1; run in a window rather than fullscreen |
| `borderless` | 0 or 1; which kind of fullscreen. 1, and the default |
| `width` | the chosen mode's width, used to size the window |
| `height` | the chosen mode's height, used to size the window |
| `refresh` | the chosen mode's refresh rate in whole hertz, never above 60; nought for a window, which has none |

and one under `[render]`:

| Key | Meaning |
|---|---|
| `backend` | `d3d` or `gl` |

`mode` is a list position, not a resolution, so it only means anything
next to the adapter it was enumerated from, under the renderer that
enumerated it. Changing the adapter re-reads the list and re-picks the
mode; changing the renderer re-reads everything.

`adapter`, `mode`, `zbuffer` and `mipmapping` are all required by the
Direct3D renderer: it checks each one is there and a number, and exits
if any is missing.

`windowed`, `borderless`, `width`, `height` and `refresh` are
optional. Without them the engine runs borderless fullscreen and
creates its window at 640x480 on the way there.

The **Display** control writes the two of them together, because three
ways need two keys — `windowed` is the engine's own flag and has
always been:

| | `windowed` | `borderless` |
|---|---|---|
| Borderless fullscreen | 0 | 1 |
| Fullscreen, exclusive mode | 0 | 0 |
| Windowed | 1 | 1 |

**Borderless is the default**, and is what the engine assumes when the
file says nothing: it is what fullscreen means to a player now. It
alt-tabs without a mode change, it does not black the screen on the
way in or out, and a second monitor carries on working.

The **Display** control comes before the resolution because it decides
whether there is a resolution to choose and what it would mean:

- **Borderless fullscreen** takes the screen's own resolution, asked
  for when the game starts. There is nothing to choose, so the
  resolution row is hidden; whatever the file already held is written
  back, so switching away from borderless finds the resolution that
  was chosen before it.
- **Fullscreen, exclusive mode** is a display mode: a resolution and a
  refresh rate, nothing above 60 Hz.
- **Windowed** is a size. The row says "Windowed resolution" and the
  refresh rates are gone from it, because a window is drawn on the
  desktop's own vertical blank and has no mode of its own. The sizes
  offered are the screen's, plus 640x480 — the size the engine opens
  at by itself, and the default here — since a window can be any size
  and the mode list is only a menu.

`windowed` only ever turns windowed mode on: a debugger being
attached, and the `/WINDOWED` command line switch, each still force it
on by themselves, and a zero here does not override them. Neither is
this program's to write.

`adapter` and `refresh` are what the OpenGL renderer reads to place its
window and take its fullscreen mode; the Direct3D one gets the refresh
rate with the mode it looks up by index.

Only the modes and depth formats the chosen screen actually reports are
offered, so a saved configuration should not fail device creation.
`mode` is only consulted for fullscreen. Windowed mode takes its size
from the window, which is created at `width` x `height` -- the same
resolution the mode names, written out separately so the engine can
size the window before a renderer exists.

## The rest of the file is left alone

`settings.ini` may be hand-edited, and anything in it that is not one
of these keys is none of this application's business -- its comments
above all. Saving therefore edits the file rather than writing it out
afresh. Each key already in its section has its value replaced where it
stands, keeping any comment on the end of that line; only the ones that
are not there yet are added, at the end of the section. Nothing else is
touched, down to the file's line endings. A section that is not in the
file gets appended, and a file that is not there at all is created.

Values are read the way the engine reads them: section and key names
without regard to case, whitespace trimmed, a line beginning with `;`
or `#` a comment, decimal or `0x` hex accepted, and the last value
given for a repeated key. A key that is absent or is not a number
counts as not set, and the form then offers its own default for it.

## The audio device is not chosen here

The sound backend picks its own output device, so the two values this
used to write under `Software\IRISEng\Sound` -- `Sound FX` and
`Audio board GUID` -- have no reader left. The sound device and sound
effects controls are gone from the form with them.
