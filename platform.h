#pragma once

#include "common.h"

/* The window and the events, which are SDL's rather than Windows' own.
 *
 * The game used to register a window class, create a window, and run a
 * message loop with a procedure of its own. All three were Windows and
 * nothing else, and they were in the Direct3D renderer's file -- which
 * is not where a window belongs, since the other renderer needs the
 * same one.
 *
 * SDL owns both now: it creates the window and it is what the engine
 * pumps once a frame. What the engine's own procedure used to do with
 * the messages it cared about is done here with the events that mean
 * the same thing.
 *
 * The renderers still want the native handle -- Direct3D takes an HWND
 * and so does the OpenGL context -- so it is asked for rather than
 * assumed, and it is the only part of this that is platform-shaped.
 */

/* Opens the window, on the screen the display settings name. Returns
   zero and says why in the log if SDL or the window will not come up,
   which is fatal rather than something to carry on past. */
int PLT_b_Open(const char* title, int width, int height);

/* The most this will ask a screen for, in whole hertz.
 *
 * The engine's clock floors a frame at 10 ms because that is as fast
 * as a frame ever came, and a faster display runs the game fast
 * rather than smooth -- see the pacing in the OpenGL renderer, which
 * is the other half of the same problem. So the mode taken here is
 * capped, and the settings application offers nothing above it: the
 * two agree on this number, which is written in both.
 */
#define PLT_C_MAXREFRESH 60

/* How the window is to be shown, which is one decision and so lives
 * in one place: both renderers ask, and they must agree.
 *
 *   PLT_SHOW_WINDOWED     an ordinary window at the chosen size
 *   PLT_SHOW_BORDERLESS   no border, covering the chosen screen at
 *                         the desktop's own resolution
 *   PLT_SHOW_FULLSCREEN   the exclusive mode the game shipped with
 *
 * Borderless is the answer when the settings say nothing, because it
 * is what fullscreen means to a player now: it alt-tabs without a
 * mode change, it does not black the screen on the way in or out, and
 * a second monitor keeps working.
 *
 * A debugger being attached answers windowed before anything else is
 * read. An exclusive mode under a debugger wedges the machine, and a
 * borderless window over the debugger's own is not much better.
 */
enum { PLT_SHOW_WINDOWED, PLT_SHOW_BORDERLESS, PLT_SHOW_FULLSCREEN };

int PLT_i_HowToShow(void);

/* Takes the whole of the chosen screen with no border and no mode
   change, at whatever the desktop is running. Zero and a line in the
   log if the system refuses, which leaves the window as it was rather
   than being fatal. */
int PLT_b_Borderless(void);

/* Takes a fullscreen mode on the chosen screen: the one nearest the
   given size, at the given refresh rate or the cap above, whichever
   is lower. Zero and a line in the log when the screen has no mode
   near it or the system refuses the change, which leaves the window
   as it was rather than being fatal. */
int PLT_b_Fullscreen(int width, int height, int refresh);

/* The frame limiter, which both renderers share because both need it
 * for the same reason.
 *
 * The engine's clock floors a frame's dt at 10 ms, so a display that
 * presents faster than 100 Hz runs the *game* fast rather than
 * drawing it smoothly -- a frame that really took 7 ms still counts
 * as 10 ms of game time. Presenting on the vertical blank is what
 * used to keep that in hand, and it stops keeping it the moment the
 * screen is faster than the game was written for.
 *
 * PLT_FramePaceSet is told the rate the display is actually running
 * at, and works out from it whether the blank is enough:
 *
 *   at or below the cap   the blank is doing it, and this stays a
 *                         little looser than the period so that it
 *                         never fights it
 *   above the cap         this is the limiter, and is exact: a frame
 *                         does not finish before 1/cap has passed
 *
 * PLT_FramePaceWait is called at the end of a frame, after the
 * present. A rate of nought or an absurd one is read as unknown and
 * the cap is used.
 */
void PLT_FramePaceSet(float displayHz);
void PLT_FramePaceWait(void);

void PLT_Close(void);

/* The window's native handle: an HWND on Windows, and what the
   renderers are handed. Null before the window is open. */
void* PLT_p_NativeWindow(void);

/* The same handle, kept where the engine can reach it without asking:
   the sound backend hands it to the device, the joystick is opened on
   it, and the renderer destroys the window with it.
 *
 * It is not the same thing as MAI_gst_MainHandles.hwnd, which is set
 * from the same window at the same moment and looks interchangeable.
 * The engine zeroes that one when it shuts the world down and leaves
 * this one standing, and the sound backend tests exactly that
 * difference, so the two are not one variable spelled twice.
 *
 * It was declared in the Direct3D renderer's header, and declared
 * there without extern -- so every file that included that header got
 * storage of its own and a linker willing to merge them made it look
 * like one. Here it is a declaration, and platform.c has the one
 * definition. */
extern HWND MAI_gh_MainWindow;

/* Once a frame, from the engine's loop. Everything the old window
   procedure did -- the engine paused when the window loses focus, the
   exit flag set when it is closed, the overlay's command field fed the
   keys it is typed into -- happens in here now. */
void PLT_Pump(void);

/* Start a program and do not wait for it: the arguments, the first of
   them the program, and a null to end the list. True if it started.

   Nothing in the engine calls it any more. Its one caller handed off
   to the settings application when the display could not be made, and
   that now ends in an assertion saying what failed instead. It is kept
   because it is a platform primitive with tests of its own rather than
   a piece of that hand-off. */
int PLT_b_Launch(const char* const* args);

/* What the settings ask for. Left in one place so the rest of the
   startup does not have to know where they come from. */
void PLT_WindowSettings(int* width, int* height, int* windowed);

/* A message in front of the player, for the handful of things worth
   stopping them over: settings that cannot be made sense of, a device
   that will not come up, no memory left, a failed assertion.
   
   The game asked Windows for these directly, which is a dialog on one
   platform and nothing at all on the others. SDL puts up the system's
   own box wherever it runs, and knows about the game's window -- so a
   box raised while the game holds an exclusive display mode comes up
   in front of it rather than behind.
   
   error says which box it is: an error when something has gone wrong,
   and otherwise a plain notice. */
void PLT_Message(const char* title, const char* text, int error);

/* The keyboard and the mouse, as the game's own input code wants them:
   a 266-byte block indexed by **DirectInput's** key codes, and the
   five words the mouse device used to answer with. The game's tables,
   its controls screen and everyone's saved bindings are all written in
   those codes, so they stay -- see the table in platform.c. */
void PLT_ReadDevices(unsigned char* keys, int* mouse);

/* Two keys the engine asks after outside that block, because neither
   is a key being pressed in the game.

   Shift is a developer's modifier: held while something happens, it
   turns extra logging on. Num lock is remembered when the game takes
   the input, because it is a lamp on the keyboard and a state the
   player had before the game started, not a key at all.

   They are here rather than read out of the block above because the
   block is what the game's own input code reads, and these two are
   asked at moments when it has not been filled -- and because shift
   is one key to the player and two in that block. */
/* The window, as the library that made it knows it.
 *
 * PLT_p_NativeWindow below hands out the system's own handle, which
 * is what the Direct3D renderer wants. The OpenGL renderer wants this
 * one, because the context is made through the same library as the
 * window. Null before the window exists. */
void* PLT_p_Window(void);

int PLT_b_ShiftHeld(void);
int PLT_b_CtrlHeld(void);
int PLT_b_NumLockOn(void);

/* Whether one key is down, by the code the engine's own tables use --
   the same codes PLT_ReadDevices fills a block with.
 *
 * For the debug keys, which are asked about outside the block because
 * they are read where the block has not been filled.
 */
int PLT_b_KeyHeld(int key);

/* Waits for a key to come back up, which is what the debug keys do to
   act once per press rather than once per frame.
 *
 * Here rather than written as a loop at each site, because the loop
 * needs the key state refreshed inside it: the state the question
 * above reads is a snapshot the library updates, so a bare spin on it
 * would never see the key released and would hang the game. The call
 * it replaced asked the system afresh every time and had no such
 * problem, which is exactly the kind of difference that turns a
 * faithful transcription into a lock-up. */
void PLT_WaitKeyRelease(int key);

/* Whether the game has the input. Taking it locks the pointer to the
   window and hides it, which is what the exclusive device did; giving
   it back is what lets the overlay's command field be typed into. */
void PLT_InputCapture(int on);

/* What a key is called, for the controls screen. Empty for a code the
   keyboard has no key for. */
const char* PLT_sz_KeyName(int dik);
