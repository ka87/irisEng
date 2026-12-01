# engine.ini and settings.ini

Everything the game is told before it starts. Some of it used to be
compiled in — the big file name, binarized mode, and the one video the
fullscreen video function could play. The rest came out of the Windows
registry, where the settings application put it, which is a place only
Windows has and only an installer fills.

**Two files, because they belong to different people.** What the
install is is one thing and what this player has chosen is another.

```ini
; engine.ini, beside the executable
[data]
bigfile      = sally_clean.bf
binarized    = 1
specialarray = jade.spe

[render]
backend = gl

[video]
0x490294C0 = BGEMakingOf.bik
```

```ini
; settings.ini, in the player's own folder beside the saves
[render]
backend = gl

[display]
adapter    = 0
mode       = 0
zbuffer    = 75
mipmapping = 1
windowed   = 0
borderless = 1
width      = 640
height     = 480
refresh    = 60
```

A copy of `engine.ini` ships in the repository root. **It belongs
beside the executable**, which is where the game looks for it — not
the working directory, because a game started from a shortcut has
whatever working directory the shortcut says, and not the source tree.

`settings.ini` ships nowhere, because it is not the install's to
ship. It is written by the settings application, into the folder the
saves are in:

| | |
| --- | --- |
| Windows | `Documents\irisEng\settings.ini` |
| anywhere else | `~/.local/share/irisEng/settings.ini` |

The folder is created if it is not there yet, by whichever of the game
and the settings application gets there first. Two reasons for it
being there rather than beside the executable: it is a file that gets
**written**, and an install folder under Program Files is not somewhere
either program can count on writing — the game has already had to
write to the saves folder in order to save at all. And keeping the two
apart means replacing or copying an install does not take somebody's
resolution with it, and that their choices survive one.

A `[display]` section left in `engine.ini` by an older install is
ignored, and the reader says so by name in the debug output rather
than quietly obeying it. The install's sections in `settings.ini` are
ignored the same way, and for a sharper reason: a file in the player's
folder has no business saying where the game reads its data from.

**`[render]` is the one exception, and both files may carry it.**
Which renderer to draw through is a choice a player makes and changes
— it is the one display setting that is not about the display — while
an install still wants to say what it was built to run on. So
`engine.ini`'s `backend` is the install's preference and
`settings.ini`'s is the player's answer to it, and the player's wins.
A player who has never chosen gets the install's. The reader keeps the
two apart rather than letting the later file overwrite the earlier, so
the precedence is its own rule and not an accident of which file is
opened first.

Everything the game only reads is found that way: the big file, the
special array, this file itself, and `data/<folder>/` for the
scripts, the shaders and the fonts. The two things it writes — saves
and screenshots — go somewhere else, under the player's own
directory, because the install may be read-only and the saves are
the player's rather than the game's. `datapath.h` holds both rules
and nothing else does.

## The display

`[display]` lives in `settings.ini` and is the one section the game
cannot do without. The
Direct3D renderer needs `adapter`, `mode`, `zbuffer` and
`mipmapping`, and stops with a message box naming the file if any of
the four is missing — it has no idea which video card or display mode
to ask for otherwise. The settings application is what normally
writes them.

**`zbuffer` is a surface format, not a number of bits.** It is handed
to the device as the automatic depth-stencil format, so it carries a
Direct3D `D3DFORMAT` value: 75 is D24S8, 77 is D24X8, 80 is D16, 71
is D32. A format the card will not give is a device that will not come
up, which is why the settings application lists only the ones the card
reports. The shipped file says 75.

`windowed`, `borderless`, `width`, `height`, `refresh` and
`relativemouse` are optional. Without them the game runs **borderless
fullscreen**, and creates its window at 640x480 on the way there.

**`relativemouse` is for a pointer that has no movement to give.**
Relative mouse mode is what lets the pointer go on turning the camera
once the cursor would be against the edge of the screen, and the mode
is taken whenever the game has the input.

| `relativemouse` | |
| --- | --- |
| unset | take the mode — the default |
| 1 | the same, said out loud |
| 0 | do not take it |

**A virtual machine is the case this exists for.** VirtualBox with
mouse integration on, and other hypervisors that do the same, give the
guest an *absolute* pointing device: the host says where the pointer
now is, and no stream of movements exists for the mode to carry. The
mode is granted, the pointer is locked, and nothing arrives -- so no
ordinary movement arrives either, while the buttons and the wheel go
on working.

Turning the integration off at the host is the better fix, because the
guest then has a real relative mouse and the camera works as it does
anywhere else; in VirtualBox that is Host+I, or Input, Mouse
Integration. `relativemouse = 0` is the answer when the host cannot be
changed: ordinary pointer movement comes back, at the cost of the
camera stopping once the cursor is against an edge of the screen.

The engine can see a refusal -- SDL puts the window flag back and
answers no when a backend turns the mode down, which is what happens
on X11 without XInput2. What it cannot see is the case above, where
the mode is granted and then silent, and that is why this is a setting
and not something decided for the player.

`IRISENG_NORELATIVE` in the environment does the same thing without
editing the file, and wins over it.

**`videodriver` picks the window system.** It is a way out of a
backend that behaves badly on a particular machine rather than a fix
for anything in particular: a Wayland desktop can run the game through
XWayland with `x11`, and a Wayland session that SDL did not choose can
be asked for by name. It does not help with the pointer above -- an
absolute device is absolute through either backend.

| `videodriver` | |
| --- | --- |
| unset | SDL chooses — the default, and normally right |
| `x11` | X11, which on a Wayland desktop means XWayland |
| `wayland` | Wayland, asked for by name |

It is read before the video system starts, because afterwards it is
too late to choose. `SDL_VIDEODRIVER` in the environment is left alone
where it is set, so that stays the way to try one without editing a
file.

Two things to know about running through XWayland: relative mouse mode
there needs XInput2, which the build warns about if its headers were
missing; and window decorations come from the window manager rather
than from the game, so a windowed game has a title bar even where a
Wayland one would not.

**There are three ways the window can be shown**, written as two keys
because `windowed` is the engine's own flag and has always been:

| `windowed` | `borderless` | |
| --- | --- | --- |
| 0 | 1 or unset | borderless fullscreen — the default |
| 0 | 0 | the exclusive mode the game shipped with |
| 1 | either | an ordinary window at `width` x `height` |

Borderless is the default because it is what fullscreen means to a
player now: it alt-tabs without a mode change, it does not black the
screen on the way in or out, and a second monitor carries on working.

**It takes the chosen screen's own resolution, asked for at the time,
and `width`, `height` and `refresh` are not read under it at all** —
not even to size the window on the way in, which `PLT_b_Open` takes
from the screen's current mode instead. They are still written, and
mean something again the moment one of the other two is chosen: the
window's size in windowed mode, and the mode to take in an exclusive
one.

`refresh` belongs to an exclusive mode alone. A window is drawn on the
desktop's own vertical blank and has no mode of its own, so the
settings application writes no rate for it, and nothing reads one.

`PLT_i_HowToShow` is the one place the three come together, and both
renderers ask it, so they cannot disagree. A debugger being attached
is windowed before any of this is read — an exclusive mode under a
debugger wedges the machine and a borderless window over the
debugger's own is not much better — and `windowed` only ever turns
windowed mode *on*, so a zero there does not overrule `/WINDOWED`.

**`adapter` and `refresh` are what the OpenGL renderer reads**, and it
is the only one that reads `refresh` — the Direct3D renderer gets a
rate along with the mode it looks up by index. The window is opened on
the screen `adapter` names, and in the exclusive mode that renderer
takes the mode nearest `width` x `height` at `refresh` on that screen.

`adapter` matters in borderless too: it is the screen the window is
taken over.

**The stored `adapter` number means whatever the renderer that reads
it means.** It is a Direct3D adapter ordinal under that renderer and
an index into SDL's display list under the OpenGL one, and the two are
the same number only by luck. That is why the settings application
enumerates the screens through the renderer that has been chosen.

**Nothing above 60 Hz is asked for**, whatever `refresh` says. The
engine's clock floors a frame at 10 ms because that is as fast as a
frame ever came, so a frame shorter than that still counts as 10 ms of
game time and a faster display runs the game fast rather than smooth.
`PLT_C_MAXREFRESH` is the cap, a hand-edited file is capped at it, and
a player who has chosen no rate at all is asked for at it rather than
at whatever the screen's fastest mode happens to be. A screen with
nothing at or below it gets its slowest mode, with a line in the log
saying so.

**And the frame limiter is the other half of that**, because in a
window and in borderless fullscreen there is no mode to cap: frames
arrive on the desktop's vertical blank, and the desktop may be running
at 144 Hz or 240. `PLT_FramePaceSet` is told the rate the display is
actually running at and decides from it which of the two is holding
the frame rate down:

- **at or below the cap** the blank is doing it, and the limiter keeps
  a period a little shorter than the display's so that the two never
  fight;
- **above the cap** the limiter *is* what holds the rate, and its
  period is exact — a 5 per cent slack there would be a game 5 per
  cent fast, which is the whole fault being avoided.

Both renderers call it, and both wait on it after presenting. In an
exclusive mode at a rate the player chose it never fires.

## The special array

`specialarray` names the special array file, `jade.spe` by default,
and it is looked for beside the executable like the rest of the
install. It is named here rather than compiled in so a build of that
file under another name can be tried without rebuilding the game.

## Either file is optional

If one is not there, or cannot be opened, nothing is set from it and
the game runs on what the other and the command line say. That is not
an error and nothing is written about it, which is the one case where
the reader says nothing at all: everything else it cannot make sense
of, it names in the debug output and carries on past.

A missing `settings.ini` does stop the Direct3D renderer, but not as a
reader error — it is the four settings above being absent, and the
message the player gets is the one the game has always given when they
were.

## The command line wins

The ini is applied **before** `ENG_ParseCommandLine` runs, and the
parser is what makes that enough:

- it only ever *sets* the flags it finds, so `/B` on the command line
  can add binarized mode but no parameter has ever been able to take
  it away;
- its closing `sscanf` writes `MAI_gst_BIGFileName` only when the
  line actually carries a bare file name, so a name given there
  replaces the ini's and no name leaves the ini's in place.

So the precedence falls out of the existing parser rather than being
arranged on top of it, and **no new command line parameters were
added** — which also means there is no way to turn *off* something
the ini turned on. `binarized = 0` in the file is how to not have it.

## The videos

`[video]` keys are ids and the values are files. The id is the one
the script passes to the fullscreen video function —
`AI_EvalFunc_GFX_FS_VideoStart` already took an int off the stack and
passed it on, where it had been ignored.

**The id is a 32-bit resource key, not a small index.** That is worth
being plain about because it decides how the file is written and what
the reader has to accept: an id may be given in hex with a `0x`
prefix or in decimal, the whole 32-bit range is matched, and a key
with the top bit set — which arrives as a negative `int` — matches
the key as written. `0x9E006771`, `2650826609` and `-1644140687` are
the same id and all three find the same entry.

The trailer launcher asks for `0x490294C0`, **confirmed from the
running game** rather than inferred. It chooses between two ids on a
global it tests and only this one has been seen, so if the other
branch is ever taken the log will name what it wanted. Some callers
pass a key held in a variable, so the id they ask for comes from
world data rather than from the script at all — which is the other
reason the log names the id. Run it, read the line, add that key.

**The log gives the id in hex as well as decimal**, because hex is
what gets pasted back into the file:

```
GFX_FS_VideoStart: no video for id 0x490294C0 (1224905920) in engine.ini
```

The first version printed only the decimal, which left whoever read
it doing the conversion by hand before they could use it.

An id with no entry, or an entry naming a file that will not open,
**plays nothing**. Both are written to the debug output and the video
simply does not start:

```
GFX_FS_VideoStart: no video for id 0x490294C0 (1224905920) in engine.ini
GFX_FS_VideoStart: cannot open "missing.bik" for id 0x490294C0
```

Returning without starting was already a supported path — the open
could fail before — so nothing downstream had to change for it.

## What the reader accepts

Sections and keys ignore case. Blank lines are skipped and `;` or `#`
begins a comment. Whitespace is trimmed from both the key and the
value. A value may be wrapped in double quotes, which is how to give
a name with spaces, or with a trailing space; a quote on only one end
is part of the name, and so is one in the middle.

`binarized` takes `1`, `yes`, `true`, `on`, or any non-zero number;
anything else is off.

A repeated video id takes the last value given. A setting with no
value counts as not set.

A `[video]` key that is not a valid id is reported rather than taken
as id 0, which is what `atoi` alone would have done — `making_of =
...` silently becoming id 0 is exactly the sort of thing that looks
like it works. So are an id past 32 bits in either base, a bare `0x`,
a negated hex id, and hex with anything after it.

## The tests

`tests/run_settings.sh`, 128 checks. New code with no earlier copy,
so it is a direct check. The driver includes `settings.c` so it can
point the reader at files it writes itself, and **one case reads the
shipped `engine.ini`** — so a typo in that file fails here rather
than in game.

Twenty-two defects were injected one at a time and twenty-one were
caught. For the ids: the 32-bit range unchecked, a `0x` prefix read
as decimal, hex not accepted at all, only the low half of the key
compared, a negative id not negated, a negated hex id accepted, and a
bare `0x` accepted.

**The range check for hex was a real gap found this way**, not just a
mutation: `strtoul` is 64 bits wide here, so the first version — which
only range-checked decimal — kept the low eight digits of a nine-digit
hex id and said nothing. The check now covers both bases.

**The twenty-second is not observable.** Narrowing the local the id is
parsed into from `unsigned` back to `int` changes nothing: the bit
pattern is the same and so is the comparison. It is a type-tidiness
point rather than a defect, and gcc does not warn about it here
either, so it is recorded rather than tested.

For the rest of the reader: a
missing file reported, a second read not starting clean, a key that
only starts with digits taken as an id, any key at all taken as an
id, the video table overrun, an over-long name not truncated, the
tail of an over-long line read as a setting, an unset big file and an
unset video returned as empty strings rather than nothing, one quote
enough to unquote, every `[data]` key taken as the big file, every
section taken as `[data]`, and comments read as settings.

**Two of those needed the case strengthening before they were
caught**, and both are worth recording because the first version
passed:

- The over-long line. The padding has to be sized so the read's cut
  falls *exactly* where a real setting begins. Any other length
  leaves the remainder starting mid-padding, which is rejected as an
  unknown key whether it was skipped or not — so the case passed
  either way.
- The unbalanced quote. The first case put the quote in the middle of
  the name, which the mutant does not touch. It takes a quote on
  exactly one end to tell the two apart.

**Not covered:** the precedence of the command line over the ini.
That lives in `WinMain` and no harness owns `main.c`. The two
properties it rests on are the parser's, and they are quoted above
from the code rather than assumed, but the ordering itself is checked
by inspection.
