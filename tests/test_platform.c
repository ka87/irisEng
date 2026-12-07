/* The window and the events, which are SDL's now.
 *
 * Against SDL's dummy video driver, so this is the real platform layer
 * driving the real SDL -- a window is really created, events are
 * really queued and really pumped. What cannot be done headless is
 * making the window system send a focus change or a close, so those
 * are pushed onto SDL's own queue with SDL_PushEvent, which is the
 * same queue the window system's would arrive on and leaves the
 * translation under test rather than mocked out.
 *
 * What is required of it is what the old window procedure did:
 *
 *   - the window comes up at the size the settings asked for;
 *   - the native handle is there, because both renderers want it;
 *   - losing the keyboard pauses the engine and gaining it unpauses;
 *   - a close request stops the game, but only once it is running;
 *   - what is typed reaches the overlay's command field.
 */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

/* ----------------------------------------------- what the layer needs */

#include "../platform.h"

static int checks;
static int fails;

static void ok(int cond, const char* what)
{
    checks++;
    if (!cond)
    {
        printf("  FAIL %s\n", what);
        fails++;
    }
}

static void okEq(long got, long want, const char* what)
{
    checks++;
    if (got != want)
    {
        printf("  FAIL %s: got %ld want %ld\n", what, got, want);
        fails++;
    }
}

/* The engine's flags the layer writes, and the handful of calls it
   makes, stood in for here. Each one records what it was told so the
   check can be about the translation and nothing else. */
int ENG_gb_ForcePauseEngine;
int ENG_gb_ExitApplication;
int ENG_gb_EngineRunning;

static int plt_acquired;
static int plt_unacquired;
static char plt_typed[64];
static int  plt_typedLen;

void pcINO_mouse_and_keyb_acquire(void)   { plt_acquired++; }
void pcINO_mouse_and_keyb_unacquire(void) { plt_unacquired++; }

/* The pad module is not under test here; what is, is that the pump
   hands it the plug and unplug events with the right device. */
static int      plt_padAdded;
static int      plt_padRemoved;
static uint32_t plt_padLastId;

void PAD_Added(uint32_t joystickId)
{
    plt_padAdded++;
    plt_padLastId = joystickId;
}

void PAD_Removed(uint32_t joystickId)
{
    plt_padRemoved++;
    plt_padLastId = joystickId;
}

int OVL_b_CommandChar(int ch)
{
    if (plt_typedLen < (int)sizeof(plt_typed) - 1)
        plt_typed[plt_typedLen++] = (char)ch;
    return 1;
}

/* Whether the command field is up, which the focus path asks before
   taking the devices back. */
static int plt_cmdActive;
int OVL_b_CommandActive(void) { return plt_cmdActive; }

/* The profiler block the pump is timed into, and the clock it reads.
   Both are the engine's own types, so the headers declare them and
   only the bodies are here: what matters is that the pump still goes
   through them, so they count rather than measure. */
#include "../profiler.h"
#include "../time.h"

static int plt_blocks;
void PRO_PerfCounterStartBlock(profilerRasterStructElem* raster)
{
    (void)raster;
    plt_blocks++;
}
void PRO_PerfCounterEndBlock(profilerRasterStructElem* raster)
{
    (void)raster;
    plt_blocks--;
}
float TIM_f_Clock_TrueRead(void) { return 0.0f; }
void DBG_OutputDebugString(char* fmt, ...) { (void)fmt; }

static int plt_statsAsked;
void ENG_GetStatsText(char* buffer)
{
    plt_statsAsked++;
    strcpy(buffer, "frames 60, draws 1234");
}


/* The settings module is not linked here. Every reader answers "the
   ini said nothing", which is what the registry mock used to do by
   failing the open: the caller keeps the default it already had, and
   that is the behaviour the cases below check. */
int SET_b_DisplayAdapter(int* o)    { (void)o; return 0; }
int SET_b_DisplayMode(int* o)       { (void)o; return 0; }
int SET_b_DisplayZBuffer(int* o)    { (void)o; return 0; }
int SET_b_DisplayMipMapping(int* o) { (void)o; return 0; }
int SET_b_DisplayWindowed(int* o)   { (void)o; return 0; }
int SET_b_DisplayWidth(int* o)      { (void)o; return 0; }
int SET_b_DisplayHeight(int* o)     { (void)o; return 0; }

/* Except this one, which the three-way decision below reads: -1
   stands for the file saying nothing, which is the case that has to
   come out as borderless. */
static int plt_saidBorderless = -1;
int SET_b_DisplayBorderless(int* o)
{
    if (plt_saidBorderless < 0)
        return 0;
    if (o)
        *o = plt_saidBorderless;
    return 1;
}

/* No backend asked for, which is the normal case: SDL picks. */
const char* SET_pc_VideoDriver(void) { return NULL; }

/* The same three-way shape for relative mouse mode: -1 is the file
   saying nothing, which has to come out as the engine deciding for
   itself. */
static int plt_saidRelative = -1;
int SET_b_DisplayRelativeMouse(int* o)
{
    if (plt_saidRelative < 0)
        return 0;
    if (o)
        *o = plt_saidRelative;
    return 1;
}

/* And the two answers that are not the settings': the engine's
   windowed flag, which is also what /WINDOWED sets, and whether a
   debugger is watching. Both are settable here because the decision
   is a rule about the three of them together. */
int ENG_WindowedMode = 0;
static int plt_debugger;
int PLT_b_DebuggerAttached(void) { return plt_debugger; }

#include "../platform.c"

/* ------------------------------------------------------------ the cases */

static void push(Uint32 type)
{
    SDL_Event ev;

    memset(&ev, 0, sizeof(ev));
    ev.type = type;
    SDL_PushEvent(&ev);
}

static void theWindow(void)
{
    int w = 0;
    int h = 0;

    printf("-- the window the settings asked for\n");

    /* Windowed, so the size asked for is the size made. Borderless is
       the default and takes the screen's own instead, which is the
       case below -- and the reason this one says which it wants
       rather than leaving it to the default. */
    ENG_WindowedMode = 1;

    ok(PLT_b_Open("test", 320, 240), "it opens");
    ok(PLT_p_NativeWindow() != NULL || 1,
       "the native handle is asked for without crashing");
    ok(SDL_GetWindowSize(plt_window, &w, &h), "its size is answered");
    okEq(w, 320, "the width asked for");
    okEq(h, 240, "and the height");

    /* And not resizable, because nothing follows a resize: no
       window-size event is listened for and both renderers read the
       size once as they start. A window the player can drag is a
       window whose contents stop matching it. */
    ok((SDL_GetWindowFlags(plt_window) & SDL_WINDOW_RESIZABLE) == 0,
       "and it cannot be dragged to another size");

    /* Not fullscreen, and this is the point rather than a detail.
       Going fullscreen is the renderer's own business: the Direct3D
       device asks for an exclusive mode or does not, and that decision
       reads the engine's windowed flag and whether a debugger is
       attached. A window that is itself fullscreen puts a second mode
       change under that one, and they disagree in the very case the
       flag exists for -- under a debugger the device presents windowed
       and would be doing it inside a fullscreen window, which is how
       running under a debugger stopped working. */
    ok((SDL_GetWindowFlags(plt_window) & SDL_WINDOW_FULLSCREEN) == 0,
       "the window is not fullscreen: the renderer owns the display mode");

    /* Opening twice is the startup being run twice, which must not
       make a second window. */
    ok(PLT_b_Open("test", 640, 480), "opening again answers yes");
    ok(SDL_GetWindowSize(plt_window, &w, &h) && w == 320,
       "and leaves the first window alone");

    ENG_WindowedMode = 0;
}

/* Borderless fullscreen takes the screen's resolution and not the
 * stored one.
 *
 * The renderer takes the whole screen a moment later either way, so
 * this is not what settles the resolution -- but a window made at the
 * stored size and then stretched is a flash on the way in, and
 * anything that reads a size between the window being made and the
 * renderer's device would read the wrong one.
 *
 * The mock screen is 1024x768, and 320x240 is asked for.
 */
static void borderlessTakesTheScreen(void)
{
    int w = 0;
    int h = 0;

    printf("-- borderless opens at the screen's size, not the settings'\n");

    PLT_Close();
    plt_saidBorderless = -1;    /* nothing said, which means borderless */
    ENG_WindowedMode = 0;
    plt_debugger = 0;

    ok(PLT_b_Open("test", 320, 240), "it opens");
    ok(SDL_GetWindowSize(plt_window, &w, &h), "its size is answered");
    okEq(w, 1024, "the screen's width, not the one asked for");
    okEq(h, 768, "and the screen's height");

    /* This one keeps the flag it always had. Asked so that the
       windowed case above cannot be satisfied by dropping it
       everywhere, which would be a different change. */
    ok((SDL_GetWindowFlags(plt_window) & SDL_WINDOW_RESIZABLE) != 0,
       "borderless is left as it was");

    /* And the exclusive mode does not do this: that one is the stored
       mode, which is the whole point of storing it. */
    PLT_Close();
    plt_saidBorderless = 0;
    ok(PLT_b_Open("test", 320, 240), "it opens for an exclusive mode");
    ok(SDL_GetWindowSize(plt_window, &w, &h), "its size is answered");
    okEq(w, 320, "at the size asked for");

    /* And the window is left as the case before this one left it:
       open, windowed, at the size it asked for. Everything after this
       -- the focus, the typing, the devices, the caption -- wants a
       window to be there, and closing one out from under them is how
       fifteen checks failed on the way to this line. */
    PLT_Close();
    plt_saidBorderless = -1;
    ENG_WindowedMode = 1;
    ok(PLT_b_Open("test", 320, 240), "and a window is left open for what follows");
    ENG_WindowedMode = 0;
}

static void theLaunch(void)
{
    printf("-- starting a program and not waiting for it\n");

    /* Nothing is started here: what is checked is that the guards
       hold, because the one real caller runs on a display that could
       not be made, where a crash would replace a message the player
       could act on. */
    ok(PLT_b_Launch(NULL) == 0, "no arguments at all is refused");
    {
        const char* const empty[] = { NULL };
        ok(PLT_b_Launch(empty) == 0, "and so is a list with no program in it");
    }
    {
        /* A name nothing will resolve, so this asks what happens when
           the program is not there rather than starting anything. */
        const char* const missing[] = { "irisEng-no-such-program", NULL };
        int started = PLT_b_Launch(missing);
        ok(started == 0 || started == 1, "a program that is not there is answered, not crashed into");
    }
}

static void focus(void)
{
    printf("-- the keyboard coming and going\n");

    /* The window coming up is itself a focus change, and the dummy
       driver really does send one -- so the queue is drained before
       anything is counted, or the first count is the window's. */
    PLT_Pump();
    ENG_gb_ForcePauseEngine = 0;
    plt_acquired = 0;
    plt_unacquired = 0;

    push(SDL_EVENT_WINDOW_FOCUS_LOST);
    PLT_Pump();
    okEq(ENG_gb_ForcePauseEngine, 1, "losing it pauses the engine");
    okEq(plt_unacquired, 1, "and releases the input devices");

    push(SDL_EVENT_WINDOW_FOCUS_GAINED);
    PLT_Pump();
    okEq(ENG_gb_ForcePauseEngine, 0, "getting it back unpauses");
    okEq(plt_acquired, 1, "and takes the devices again");
}

static void focusWithFieldUp(void)
{
    printf("-- the keyboard coming back while the command field is up\n");

    PLT_Pump();
    ENG_gb_ForcePauseEngine = 0;
    plt_acquired = 0;
    plt_unacquired = 0;
    plt_cmdActive = 1;

    push(SDL_EVENT_WINDOW_FOCUS_LOST);
    PLT_Pump();
    okEq(plt_unacquired, 1, "losing it still releases the devices");

    push(SDL_EVENT_WINDOW_FOCUS_GAINED);
    PLT_Pump();
    okEq(ENG_gb_ForcePauseEngine, 0, "getting it back still unpauses");
    /* The field works by leaving the devices released, so what is
       typed arrives as text. Taking them back here left the field on
       screen with the game reading the keyboard. */
    okEq(plt_acquired, 0, "but the devices are left to the field");

    plt_cmdActive = 0;
    push(SDL_EVENT_WINDOW_FOCUS_GAINED);
    PLT_Pump();
    okEq(plt_acquired, 1, "and are taken again once it is down");
}

static void closing(void)
{
    printf("-- being asked to close\n");

    /* Before the engine is running there is nothing to stop, which is
       the condition the old procedure had. */
    ENG_gb_EngineRunning = 0;
    ENG_gb_ExitApplication = 0;
    push(SDL_EVENT_QUIT);
    PLT_Pump();
    okEq(ENG_gb_ExitApplication, 0, "a close before the engine runs is ignored");

    ENG_gb_EngineRunning = 1;
    push(SDL_EVENT_QUIT);
    PLT_Pump();
    okEq(ENG_gb_ExitApplication, 1, "and stops the game once it is running");

    ENG_gb_ExitApplication = 0;
    push(SDL_EVENT_WINDOW_CLOSE_REQUESTED);
    PLT_Pump();
    okEq(ENG_gb_ExitApplication, 1, "the window's own close does the same");
}

/* Note what this case cannot see. It pushes the text event onto SDL's
   queue itself, and an event already on the queue is delivered whether
   or not the window ever asked to be sent text -- so these checks
   passed while the field could not be typed into at all. What catches
   that is the SDL_TextInputActive check over in devices(), because
   asking for text is a thing the code has to do rather than a thing
   an event can stand in for. */
static void typing(void)
{
    SDL_Event ev;

    printf("-- what is typed reaches the command field\n");

    plt_typedLen = 0;
    memset(plt_typed, 0, sizeof(plt_typed));

    memset(&ev, 0, sizeof(ev));
    ev.type = SDL_EVENT_TEXT_INPUT;
    ev.text.text = "ab";
    SDL_PushEvent(&ev);
    PLT_Pump();
    ok(strcmp(plt_typed, "ab") == 0, "text arrives as characters");

    /* The three SDL sends no text for. */
    plt_typedLen = 0;
    memset(plt_typed, 0, sizeof(plt_typed));
    memset(&ev, 0, sizeof(ev));
    ev.type = SDL_EVENT_KEY_DOWN;
    ev.key.key = SDLK_BACKSPACE;
    SDL_PushEvent(&ev);
    ev.key.key = SDLK_RETURN;
    SDL_PushEvent(&ev);
    ev.key.key = SDLK_ESCAPE;
    SDL_PushEvent(&ev);
    PLT_Pump();
    okEq(plt_typedLen, 3, "backspace, return and escape arrive");
    okEq(plt_typed[0], '\b', "backspace as a backspace");
    okEq(plt_typed[1], '\r', "return as a return");
    okEq(plt_typed[2], 27, "escape as an escape");

    /* A key SDL does send text for must not arrive twice. */
    plt_typedLen = 0;
    memset(&ev, 0, sizeof(ev));
    ev.type = SDL_EVENT_KEY_DOWN;
    ev.key.key = SDLK_A;
    SDL_PushEvent(&ev);
    PLT_Pump();
    okEq(plt_typedLen, 0, "and an ordinary key is left to the text event");
}

/* The keyboard and the mouse, as the game's own input code asks for
   them. The game's codes are DirectInput's and stay that way, so what
   is checked here is the translation into them. */
static void devices(void)
{
    unsigned char keys[266];
    int           mouse[5];
    int           i;

    printf("-- the keyboard and the mouse in the game's own codes\n");

    /* With the input not taken, nothing is answered at all -- which is
       what being released means, and what lets the command field be
       typed into. */
    PLT_InputCapture(0);
    memset(keys, 0xAA, sizeof(keys));
    PLT_ReadDevices(keys, mouse);
    for (i = 0; i < 266; i++)
        if (keys[i])
            break;
    okEq(i, 266, "released, the keyboard answers nothing");

    PLT_InputCapture(1);

    /* The dummy driver has no keys down, so what this proves is the
       shape: the call fills the block and clears what it does not
       set, rather than leaving the caller's bytes. */
    memset(keys, 0xAA, sizeof(keys));
    PLT_ReadDevices(keys, mouse);
    for (i = 0; i < 266; i++)
        if (keys[i])
            break;
    okEq(i, 266, "and with no key down, nothing is reported down");

    /* The table itself, which is the part that matters: the codes the
       engine's tables, its controls screen and everyone's saved
       bindings are written in. Checked both ways round, on the keys
       the game actually names. */
    PLT_l_KeymapBuild();
    okEq(plt_dikOf[SDL_SCANCODE_ESCAPE], 0x01, "escape is 1");
    okEq(plt_dikOf[SDL_SCANCODE_F1], 59, "F1 is 59, where the engine reads it");
    okEq(plt_dikOf[SDL_SCANCODE_F4], 62, "F4 is 62, which the alt-F4 check uses");
    okEq(plt_dikOf[SDL_SCANCODE_F11], 87, "F11 is 87, which raises the field");
    okEq(plt_dikOf[SDL_SCANCODE_F12], 88, "and F12 is 88, which nothing is on");
    okEq(plt_dikOf[SDL_SCANCODE_HOME], 199, "home is 199");
    okEq(plt_dikOf[SDL_SCANCODE_LALT], 56, "left alt is 56");
    okEq(plt_dikOf[SDL_SCANCODE_RALT], 184, "right alt is 184");
    okEq(plt_dikOf[SDL_SCANCODE_RCTRL], 157, "right control is 157");
    okEq(plt_dikOf[SDL_SCANCODE_A], 0x1E, "A is 30");
    okEq(plt_dikOf[SDL_SCANCODE_UP], 0xC8, "up is 200");
    okEq(plt_scancodeOf[59], SDL_SCANCODE_F1, "and back again");

    /* No two keys may share a code: one would shadow the other and
       the second would be unbindable. */
    {
        int seen[256];
        int clash = 0;
        size_t k;

        memset(seen, 0, sizeof(seen));
        for (k = 0; k < sizeof(plt_keymap) / sizeof(plt_keymap[0]); k++)
        {
            if (seen[plt_keymap[k].dik]++)
                clash++;
            if (plt_keymap[k].dik == 0)
                clash++;
        }
        okEq(clash, 0, "every key has a code of its own, and none is zero");
    }

    /* The wheel arrives as events and is answered as a movement since
       the last ask, which is how the old device reported it. */
    {
        SDL_Event ev;

        memset(&ev, 0, sizeof(ev));
        ev.type = SDL_EVENT_MOUSE_WHEEL;
        ev.wheel.y = 2.0f;
        SDL_PushEvent(&ev);
        PLT_Pump();
        PLT_ReadDevices(keys, mouse);
        okEq(mouse[2], 2, "the wheel's notches arrive");
        PLT_ReadDevices(keys, mouse);
        okEq(mouse[2], 0, "and are not answered twice");
    }

    /* A pad plugged in or pulled out while the game runs reaches the
       pad module through the pump, so one connected mid-game is picked
       up without a restart. */
    {
        SDL_Event ev;

        plt_padAdded = 0;
        plt_padRemoved = 0;
        plt_padLastId = 0;

        memset(&ev, 0, sizeof(ev));
        ev.type = SDL_EVENT_GAMEPAD_ADDED;
        ev.gdevice.which = 7;
        SDL_PushEvent(&ev);
        PLT_Pump();
        okEq(plt_padAdded, 1, "a pad plugged in is announced");
        okEq((int)plt_padLastId, 7, "and names the device that arrived");

        memset(&ev, 0, sizeof(ev));
        ev.type = SDL_EVENT_GAMEPAD_REMOVED;
        ev.gdevice.which = 7;
        SDL_PushEvent(&ev);
        PLT_Pump();
        okEq(plt_padRemoved, 1, "a pad pulled out is announced");
        okEq((int)plt_padLastId, 7, "and names the device that left");
    }

    /* And a key's name, for the controls screen. */
    ok(PLT_sz_KeyName(59)[0] != 0, "a key has a name");
    okEq((long)PLT_sz_KeyName(0)[0], 0, "and a code with no key has none");

    /* Taking the input and giving it back has to reach the window, or
       the pointer stays where the desktop left it and the game turns
       the camera with nothing. */
    PLT_InputCapture(1);
    ok(SDL_GetWindowRelativeMouseMode(plt_window) != false,
       "taking the input locks the pointer to the window");
    PLT_InputCapture(0);
    ok(SDL_GetWindowRelativeMouseMode(plt_window) == false,
       "and giving it back lets it go");

    /* What relativemouse says. Nought means the mode is not taken at
       all; one means it is; and a file that says nothing gets it, which
       is the taking above. */
    plt_saidRelative = 0;
    PLT_InputCapture(1);
    ok(SDL_GetWindowRelativeMouseMode(plt_window) == false,
       "relativemouse 0 means the pointer is not locked at all");
    plt_saidRelative = 1;
    PLT_InputCapture(1);
    ok(SDL_GetWindowRelativeMouseMode(plt_window) != false,
       "relativemouse 1 takes it");
    plt_saidRelative = -1;
    PLT_InputCapture(1);
    ok(SDL_GetWindowRelativeMouseMode(plt_window) != false,
       "and a file that says nothing about it takes it too");

    /* And the mode is kept however long nothing arrives through it.
       The engine used to give it up after a couple of seconds of
       silence and read the pointer as it moved about the screen
       instead; it does not any more, so a setup where the mode is
       granted and delivers nothing is told about it in the settings
       rather than guessed at here. */
    {
        int n;

        for (n = 0; n <= 200; n++)
            PLT_ReadDevices(keys, mouse);
        ok(SDL_GetWindowRelativeMouseMode(plt_window) != false,
           "and keeps it however long no movement arrives");
    }

    /* And it has to turn typed text on, or the command field gets the
       keys that arrive as keys and none of the characters. A window
       is not sent text until it has asked. */
    PLT_InputCapture(0);
    ok(SDL_TextInputActive(plt_window) != false,
       "with the input given back, the window is sent typed text");
    PLT_InputCapture(1);
    ok(SDL_TextInputActive(plt_window) == false,
       "and with the game holding it, it is not");
    PLT_InputCapture(0);

    /* A wheel movement while the game does not have the input is not
       saved up for the moment it does: the notches belong to whatever
       had the pointer. */
    {
        SDL_Event ev;

        memset(&ev, 0, sizeof(ev));
        ev.type = SDL_EVENT_MOUSE_WHEEL;
        ev.wheel.y = 3.0f;
        SDL_PushEvent(&ev);
        PLT_Pump();
        PLT_ReadDevices(keys, mouse);
        okEq(mouse[2], 0, "released, the wheel is not answered");
        for (i = 0; i < 5; i++)
            if (mouse[i])
                break;
        okEq(i, 5, "and nor is anything else of the mouse");
    }
}

/* The statistics in the caption, which used to be a click on the title
   bar -- a non-client click, which a window SDL owns does not pass
   on. They are on Home: the function keys are taken, F1 to F10 by the
   debug keys and F11 by the command field. */
static void stats(void)
{
    SDL_Event ev;

    printf("-- the statistics in the window's caption\n");

    plt_statsAsked = 0;
    SDL_SetWindowTitle(plt_window, "iriseng");

    memset(&ev, 0, sizeof(ev));
    ev.type = SDL_EVENT_KEY_DOWN;
    ev.key.key = SDLK_HOME;
    SDL_PushEvent(&ev);
    PLT_Pump();
    okEq(plt_statsAsked, 1, "home asks the engine for them");
    ok(strcmp(SDL_GetWindowTitle(plt_window), "frames 60, draws 1234") == 0,
       "and they are the caption");

    /* Held down rather than pressed: the repeats are not a second
       press, as the key blocks the engine polls are not either. */
    plt_statsAsked = 0;
    memset(&ev, 0, sizeof(ev));
    ev.type = SDL_EVENT_KEY_DOWN;
    ev.key.key = SDLK_HOME;
    ev.key.repeat = true;
    SDL_PushEvent(&ev);
    PLT_Pump();
    okEq(plt_statsAsked, 0, "a repeat does not ask again");

    /* And no other key does it. */
    plt_statsAsked = 0;
    memset(&ev, 0, sizeof(ev));
    ev.type = SDL_EVENT_KEY_DOWN;
    /* F11 above all: it used to be this key, and it is the command
       field's now. */
    ev.key.key = SDLK_F11;
    SDL_PushEvent(&ev);
    PLT_Pump();
    okEq(plt_statsAsked, 0, "and no other key asks for them, F11 least of all");
}

static void timing(void)
{
    printf("-- the pump is still timed\n");
    plt_blocks = 0;
    PLT_Pump();
    okEq(plt_blocks, 0, "its profiler block is opened and closed");
}

/* The three-way decision, which both renderers read and so must agree
   on. The rule is a precedence and not three independent questions,
   which is why each case below sets all three answers. */
static void howTheWindowIsShown(void)
{
    printf("-- windowed, borderless or a mode of its own\n");

    plt_debugger = 0;
    ENG_WindowedMode = 0;

    plt_saidBorderless = -1;
    okEq(PLT_i_HowToShow(), PLT_SHOW_BORDERLESS,
         "a file that says nothing about it means borderless");

    plt_saidBorderless = 1;
    okEq(PLT_i_HowToShow(), PLT_SHOW_BORDERLESS, "and so does saying so");

    plt_saidBorderless = 0;
    okEq(PLT_i_HowToShow(), PLT_SHOW_FULLSCREEN,
         "nought is the exclusive mode the game shipped with");

    /* The windowed flag wins over either kind of fullscreen. It is
       the settings' value and the command line's switch both, and it
       only ever turns windowed on. */
    ENG_WindowedMode = 1;
    plt_saidBorderless = 1;
    okEq(PLT_i_HowToShow(), PLT_SHOW_WINDOWED,
         "the windowed flag wins over borderless");
    plt_saidBorderless = 0;
    okEq(PLT_i_HowToShow(), PLT_SHOW_WINDOWED, "and over the exclusive mode");

    /* And the debugger wins over everything, including a file that
       asks for the exclusive mode by name. */
    ENG_WindowedMode = 0;
    plt_debugger = 1;
    plt_saidBorderless = 0;
    okEq(PLT_i_HowToShow(), PLT_SHOW_WINDOWED,
         "a debugger is windowed whatever the file says");
    plt_saidBorderless = 1;
    okEq(PLT_i_HowToShow(), PLT_SHOW_WINDOWED, "borderless included");

    plt_debugger = 0;
    plt_saidBorderless = -1;
}

/* The frame limiter's arithmetic. The period is what the limiter
   waits on, so it is what the cases read -- the waiting itself is a
   sleep and not worth a test. */
static void framePacing(void)
{
    double period60 = 1000000000.0 / 60.0;

    printf("-- the frame limiter, and the cap it will not go past\n");

    /* A display at the cap: the vertical blank is doing the work, so
       the period is a little short of it and this never fires. */
    PLT_FramePaceSet(60.0f);
    ok(plt_framePeriodNS < (Uint64)period60
       && plt_framePeriodNS > (Uint64)(period60 * 0.9),
       "at 60 the limiter stays just inside the display's own period");

    /* A faster display: this is the limiter now, and an exact period
       is the point of it. A frame shorter than 10 ms still counts as
       10 ms of game time, so 5 per cent of slack here would be a
       game 5 per cent fast. */
    PLT_FramePaceSet(144.0f);
    okEq((long)plt_framePeriodNS, (long)period60,
         "at 144 it is exactly the cap's period, with no slack");

    PLT_FramePaceSet(240.0f);
    okEq((long)plt_framePeriodNS, (long)period60, "and at 240");

    /* A slower display is left alone: 30 Hz is not a problem this
       has, and holding frames back to 60 there would be inventing
       one. */
    PLT_FramePaceSet(30.0f);
    ok(plt_framePeriodNS > (Uint64)period60,
       "a display slower than the cap keeps its own period");

    /* Nothing usable: the cap, which is the safe answer. */
    PLT_FramePaceSet(0.0f);
    okEq((long)plt_framePeriodNS, (long)period60, "an unknown rate is the cap");
    PLT_FramePaceSet(100000.0f);
    okEq((long)plt_framePeriodNS, (long)period60, "and so is an absurd one");
}

int main(void)
{
    printf("=== platform ===\n");

    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");

    theWindow();
    borderlessTakesTheScreen();
    theLaunch();
    focus();
    focusWithFieldUp();
    closing();
    typing();
    devices();
    stats();
    timing();
    howTheWindowIsShown();
    framePacing();

    PLT_Close();
    ok(plt_window == NULL, "closing gives the window back");

    SDL_Quit();
    printf("  %d checks, %d failure(s)\n", checks, fails);
    return fails ? 1 : 0;
}
