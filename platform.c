#include "platform.h"
#include "settings.h"
#include <SDL3/SDL_process.h>

#include "common.h"
#include "engine.h"
#include "inputoutput.h"
#include "profiler.h"
#include "time.h"
#include "dbg.h"
#include "platform/overlay.h"
#include "platform/inputbackend.h"

#include <SDL3/SDL.h>
#include <string.h>

/* The window, and the events that used to be window messages.
 *
 * Which events stand in for which message is the whole of the
 * interesting part, so each one says so where it is handled below.
 */

static SDL_Window* plt_window;
static int         plt_up;

/* The native handle, for the engine to reach without asking. main.c
   sets it from the window once it is open -- see platform.h for what
   it is and what it is not. */
HWND MAI_gh_MainWindow;

/* The screen the settings name, as the id SDL knows it by, or 0 when
   they name none or name one that is not there.
 *
   The stored number is an index into whatever list the renderer that
   reads it enumerates -- a Direct3D adapter ordinal under that
   renderer and a display index here -- and the two are the same
   number only by luck. That is why the settings application
   enumerates through the renderer that has been chosen rather than
   through whichever one the platform happens to offer: the index it
   writes has to mean something to the renderer that will read it. */
static SDL_DisplayID PLT_l_ChosenDisplay(void)
{
    SDL_DisplayID* list;
    SDL_DisplayID  id = 0;
    int            count = 0;
    int            want;

    if (!SET_b_DisplayAdapter(&want) || want < 0)
        return 0;

    list = SDL_GetDisplays(&count);
    if (!list)
        return 0;
    if (want < count)
        id = list[want];
    else
        DBG_OutputDebugString("PLT: the settings ask for screen %d, and there "
                              "%s %d\n", want,
                              count == 1 ? "is only" : "are only", count);
    SDL_free(list);
    return id;
}

void PLT_WindowSettings(int* width, int* height, int* windowed)
{
    int value;

    /* The defaults the game has always started from, kept for
       anything the settings do not mention. */
    if (width)
        *width = 640;
    if (height)
        *height = 480;
    if (windowed)
        *windowed = 0;

    /* The settings come out of [display] in settings.ini, in the
       player's own folder beside the saves, where they used to come
       out of the registry and then out of engine.ini. A value the
       file does not carry leaves the default standing, which is how
       the registry read behaved too -- a missing value left the
       default rather than zeroing it. */
    if (windowed && SET_b_DisplayWindowed(&value) && value)
        *windowed = 1;
    if (width && SET_b_DisplayWidth(&value) && value > 0)
        *width = value;
    if (height && SET_b_DisplayHeight(&value) && value > 0)
        *height = value;
}

int PLT_b_Open(const char* title, int width, int height)
{
    SDL_WindowFlags flags = 0;

    if (plt_window)
        return 1;

    /* Which backend to draw through, before the video system is
       started, because afterwards it is too late to choose.
       SDL_VIDEODRIVER in the environment is left alone where it is
       set, so it goes on being the way to try one without editing a
       file. */
    {
        const char* driver = SET_pc_VideoDriver();

        if (driver && !SDL_getenv("SDL_VIDEODRIVER"))
        {
            SDL_SetHint(SDL_HINT_VIDEO_DRIVER, driver);
            DBG_OutputDebugString(
                "PLT: the display settings ask for the %s backend\n",
                driver);
        }
    }

    /* Video and events only. The gamepads come up with the input work
       and the audio with the sound work, each where it is used. */
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
    {
        DBG_OutputDebugString("PLT: SDL video would not start: %s\n",
                              SDL_GetError());
        return 0;
    }
    plt_up = 1;

    /* An ordinary window with a sizing border, which is the only kind
       the game has ever made: the style it asked Windows for was
       border, dialogue frame, system menu, minimise, maximise and
       thick frame, at a size out of the settings.
       
       Deliberately not fullscreen. Going fullscreen is the renderer's
       own business and always has been -- the Direct3D device asks for
       an exclusive mode, or does not, and that decision reads the
       engine's windowed flag and whether a debugger is attached. A
       window that is itself fullscreen puts a second mode change
       underneath that one, and the two disagree in exactly the case
       the flag exists for: under a debugger the device wants a
       windowed presentation and would get it inside a fullscreen
       window.
       
       When the OpenGL renderer becomes the way the game runs off
       Windows, SDL's own fullscreen is what replaces the device's
       mode change. It is not a second route to it while Direct3D is
       still doing it. */
    flags = SDL_WINDOW_RESIZABLE;

    /* Except for its size in borderless fullscreen, which is the
       screen's own and not the one in the settings.
     *
       The renderer takes the whole screen a moment later either way,
       so this is not what settles the resolution -- but a window made
       at 640x480 and then stretched is a visible flash on the way in,
       and anything that reads a size between here and the renderer's
       device would read the wrong one. The stored width and height
       belong to the other two ways of showing the window: they are
       the window's size in windowed mode and the mode to take in an
       exclusive one. */
    if (PLT_i_HowToShow() == PLT_SHOW_BORDERLESS)
    {
        SDL_DisplayID          id = PLT_l_ChosenDisplay();
        const SDL_DisplayMode* mode;

        if (!id)
            id = SDL_GetPrimaryDisplay();
        mode = id ? SDL_GetCurrentDisplayMode(id) : NULL;
        if (mode && mode->w > 0 && mode->h > 0)
        {
            width = mode->w;
            height = mode->h;
            DBG_OutputDebugString("PLT: borderless, so %dx%d from the screen "
                                  "rather than the settings\n", width, height);
        }
    }

    /* A window a GL context can go on, and the format that context
       will want: eight bits a channel, a 24-bit depth buffer and
       eight of stencil, which is what both renderers draw against.
       Asked for here and not in the renderer because a window's
       format is settled when the window is made, and the renderer is
       not chosen until afterwards -- it is chosen by asking each one
       whether it can run, and the OpenGL one answers that by making a
       context, which needs a window of some kind to exist first.

       Costing the Direct3D path nothing is the reason it is asked for
       this way round rather than refused: a format good for GL is no
       worse for a Direct3D device, which does not look at it. But a
       machine with no GL at all can refuse the window outright, and
       that must not stop a game that was going to use Direct3D, so a
       refusal is retried without it. */
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    plt_window = SDL_CreateWindow(title ? title : "IRISEngine",
                                  width > 0 ? width : 640,
                                  height > 0 ? height : 480,
                                  flags | SDL_WINDOW_OPENGL);
    if (!plt_window)
    {
        DBG_OutputDebugString("PLT: no window that can carry a GL "
                              "context (%s); trying without\n",
                              SDL_GetError());
        plt_window = SDL_CreateWindow(title ? title : "IRISEngine",
                                      width > 0 ? width : 640,
                                      height > 0 ? height : 480,
                                      flags);
    }
    if (!plt_window)
    {
        DBG_OutputDebugString("PLT: no window: %s\n", SDL_GetError());
        return 0;
    }

    /* On the screen the settings name. SDL puts a new window on the
       primary display, so a player who has set the game to their
       second monitor had it open on the first -- and a renderer that
       then takes a mode does it on whichever screen the window turned
       out to be on. */
    {
        SDL_DisplayID id = PLT_l_ChosenDisplay();

        if (id)
            SDL_SetWindowPosition(plt_window,
                                  SDL_WINDOWPOS_CENTERED_DISPLAY(id),
                                  SDL_WINDOWPOS_CENTERED_DISPLAY(id));
    }

    /* The old procedure hid the cursor on the first mouse message it
       saw. Said once here instead, which is the same thing without
       waiting for a mouse to move. */
    SDL_HideCursor();
    SDL_ShowWindow(plt_window);
    return 1;
}

/* The frame limiter. See platform.h for why there is one at all; what
   is here is the arithmetic.

   The slack is what keeps this out of the way of the vertical blank
   when the blank is already doing the work: a period a little shorter
   than the display's means a frame is never held back by this, so the
   two cannot fight. It is only applied in that case. Where the
   display is faster than the game was written for, this *is* the
   limiter and an exact period is the whole point of it -- a 5 per
   cent slack there would be a 5 per cent fast game. */
#define PLT_C_PACESLACK 0.95

static Uint64 plt_framePeriodNS;
static Uint64 plt_lastFrameEndNS;

void PLT_FramePaceSet(float displayHz)
{
    double hz = (double)displayHz;
    double slack = PLT_C_PACESLACK;

    /* Nought, a negative, or a number no display runs at: taken as
       not knowing. The cap then, and exactly -- the slack is only
       right where the blank is known to be doing the work, and an
       unknown rate is not that. */
    if (!(hz > 1.0) || hz > 1000.0 || hz > (double)PLT_C_MAXREFRESH)
    {
        hz = (double)PLT_C_MAXREFRESH;
        slack = 1.0;
    }

    plt_framePeriodNS = (Uint64)(1000000000.0 / hz * slack);
    plt_lastFrameEndNS = 0;
    DBG_OutputDebugString("PLT: frames paced to at most %.1f per second\n",
                          hz / slack);
}

void PLT_FramePaceWait(void)
{
    Uint64 now = SDL_GetTicksNS();

    if (plt_lastFrameEndNS && plt_framePeriodNS
        && now - plt_lastFrameEndNS < plt_framePeriodNS)
    {
        SDL_DelayPrecise(plt_framePeriodNS - (now - plt_lastFrameEndNS));
        now = SDL_GetTicksNS();
    }
    plt_lastFrameEndNS = now;
}

int PLT_i_HowToShow(void)
{
    int borderless = 1;    /* the answer when the file says nothing */

    /* Before anything else is read: an exclusive mode under a
       debugger wedges the machine, and a borderless window over the
       debugger's own window is not much better. This is the rule the
       Direct3D renderer has always had, asked here so that the other
       one cannot disagree with it. */
    if (PLT_b_DebuggerAttached())
        return PLT_SHOW_WINDOWED;

    /* The engine's flag, which is the settings' windowed value and
       the command line's /WINDOWED both. It only ever turns windowed
       mode on, so a zero in the file does not overrule the switch. */
    if (ENG_WindowedMode)
        return PLT_SHOW_WINDOWED;

    SET_b_DisplayBorderless(&borderless);
    return borderless ? PLT_SHOW_BORDERLESS : PLT_SHOW_FULLSCREEN;
}

int PLT_b_Borderless(void)
{
    if (!plt_window)
        return 0;

    /* The chosen screen, if the window is not already on it: SDL
       takes the display the window is on, so moving it is how the
       screen gets chosen. PLT_b_Open has already done this, and doing
       it again costs nothing and covers a window that has since been
       dragged. */
    {
        SDL_DisplayID id = PLT_l_ChosenDisplay();

        if (id)
            SDL_SetWindowPosition(plt_window,
                                  SDL_WINDOWPOS_CENTERED_DISPLAY(id),
                                  SDL_WINDOWPOS_CENTERED_DISPLAY(id));
    }

    /* No mode: that is what makes this the borderless kind. SDL takes
       the whole screen at whatever the desktop is running, with no
       mode change -- so alt-tab is instant, the screen does not go
       black on the way in or out, and a second monitor carries on. */
    if (!SDL_SetWindowFullscreenMode(plt_window, NULL)
        || !SDL_SetWindowFullscreen(plt_window, true))
    {
        DBG_OutputDebugString("PLT: borderless fullscreen was refused: %s\n",
                              SDL_GetError());
        return 0;
    }

    /* A request rather than a change, as below. */
    SDL_SyncWindow(plt_window);

    {
        int w = 0;
        int h = 0;

        SDL_GetWindowSizeInPixels(plt_window, &w, &h);
        DBG_OutputDebugString("PLT: borderless fullscreen, %dx%d\n", w, h);
    }
    return 1;
}

int PLT_b_Fullscreen(int width, int height, int refresh)
{
    SDL_DisplayID   id;
    SDL_DisplayMode mode;

    if (!plt_window)
        return 0;

    /* The screen the settings name, and the one the window is on when
       they name none. */
    id = PLT_l_ChosenDisplay();
    if (!id)
        id = SDL_GetDisplayForWindow(plt_window);
    if (!id)
    {
        DBG_OutputDebugString("PLT: no screen to go fullscreen on: %s\n",
                              SDL_GetError());
        return 0;
    }

    /* The ceiling, whatever the file says. The settings application
       offers nothing above it either, so this is for a file that was
       edited by hand -- and for the player who has chosen no refresh
       rate at all, who gets asked for at the ceiling rather than at
       whatever the screen's fastest mode happens to be. */
    if (refresh <= 0 || refresh > PLT_C_MAXREFRESH)
    {
        if (refresh > PLT_C_MAXREFRESH)
            DBG_OutputDebugString("PLT: %d Hz asked for; %d is the most this "
                                  "asks for\n", refresh, PLT_C_MAXREFRESH);
        refresh = PLT_C_MAXREFRESH;
    }

    if (!SDL_GetClosestFullscreenDisplayMode(id, width > 0 ? width : 640,
                                             height > 0 ? height : 480,
                                             (float)refresh, false, &mode))
    {
        DBG_OutputDebugString("PLT: that screen has no mode near %dx%d at "
                              "%d Hz: %s\n", width, height, refresh,
                              SDL_GetError());
        return 0;
    }

    if (!SDL_SetWindowFullscreenMode(plt_window, &mode)
        || !SDL_SetWindowFullscreen(plt_window, true))
    {
        DBG_OutputDebugString("PLT: %dx%d at %.0f Hz was refused: %s\n",
                              mode.w, mode.h, mode.refresh_rate,
                              SDL_GetError());
        return 0;
    }

    /* Both of those are requests rather than changes: the window
       takes the mode when the system gets round to it, and the size
       the renderer is about to read its viewport from would otherwise
       still be the window's old one. */
    SDL_SyncWindow(plt_window);

    DBG_OutputDebugString("PLT: fullscreen %dx%d at %.0f Hz\n",
                          mode.w, mode.h, mode.refresh_rate);
    /* A screen with nothing at or below the ceiling gets its slowest
       mode and is worth a line, because the pacing that follows is
       then not what was asked for. */
    if (mode.refresh_rate > (float)PLT_C_MAXREFRESH + 0.5f)
        DBG_OutputDebugString("PLT: that screen offers nothing at or below "
                              "%d Hz\n", PLT_C_MAXREFRESH);
    return 1;
}

void PLT_Close(void)
{
    if (plt_window)
    {
        SDL_DestroyWindow(plt_window);
        plt_window = NULL;
    }
    if (plt_up)
    {
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        plt_up = 0;
    }
}

int PLT_b_ShiftHeld(void)
{
    /* Either shift, which is what the one question about it means. */
    return (SDL_GetModState() & SDL_KMOD_SHIFT) != 0;
}

int PLT_b_CtrlHeld(void)
{
    /* Either control, as with shift. */
    return (SDL_GetModState() & SDL_KMOD_CTRL) != 0;
}

int PLT_b_NumLockOn(void)
{
    /* The lamp, not the key: this is the toggle's state. */
    return (SDL_GetModState() & SDL_KMOD_NUM) != 0;
}

void PLT_Message(const char* title, const char* text, int error)
{
    /* The window if there is one, so the box belongs to it. Before it
       is made -- which is when the settings and the device complain --
       there is nothing to belong to and SDL puts up a box of its own
       anyway. */
    SDL_ShowSimpleMessageBox(error ? SDL_MESSAGEBOX_ERROR
                                   : SDL_MESSAGEBOX_INFORMATION,
                             title ? title : "IRISEngine",
                             text ? text : "",
                             plt_window);
}

void* PLT_p_Window(void)
{
    return plt_window;
}

void* PLT_p_NativeWindow(void)
{
    if (!plt_window)
        return NULL;
#ifdef SDL_PLATFORM_WIN32
    return SDL_GetPointerProperty(SDL_GetWindowProperties(plt_window),
                                  SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);
#else
    /* Nothing else needs a native handle yet: the renderers that do
       are both Windows'. */
    return NULL;
#endif
}

/* The window losing and gaining the keyboard, which the engine pauses
   on. The old procedure did this on WM_ACTIVATEAPP, and released the
   input devices with it so that another window could have them. */
static void PLT_l_Focus(int gained)
{
    ENG_gb_ForcePauseEngine = gained ? 0 : 1;
    if (gained)
        pcINO_mouse_and_keyb_acquire();
    else
        pcINO_mouse_and_keyb_unacquire();
}

/* Asked to close, from the window's button or from the system. The old
   procedure set this flag on WM_CLOSE, WM_QUIT and a close from the
   system menu, and only while the engine was running -- before that
   there is nothing to ask to stop. */
static void PLT_l_CloseAsked(void)
{
    if (ENG_gb_EngineRunning)
        ENG_gb_ExitApplication = 1;
}

/* A character typed while the overlay's command field has the
   keyboard. SDL delivers text as UTF-8 rather than as a character at a
   time, and the field takes the plain ones, so the bytes below seven
   bits are handed over and anything else is dropped rather than
   mangled. */
static void PLT_l_Text(const char* text)
{
    const unsigned char* p = (const unsigned char*)text;

    for (; p && *p; p++)
        if (*p < 0x80u)
            OVL_b_CommandChar((int)*p);
}


/* ------------------------------------------------- keyboard and mouse */

/* The game's key codes are **DirectInput's**, and they stay that way.
 *
 * Every table in the engine is written in them -- which action is on
 * which key, the names shown on the controls screen, and the bindings
 * in a saved game. Changing the engine to SDL's numbering would mean
 * rewriting all of that and invalidating everyone's saved bindings, to
 * no end: what the game needs is which physical key is down, and the
 * two numberings are two spellings of the same thing.
 *
 * So the translation lives here, and nothing above this file knows
 * that SDL has replaced anything. DirectInput's codes are PS/2 set 1
 * scan codes and SDL's are USB usage codes; this is the
 * correspondence. A key the table does not name is a key the game has
 * never had a code for.
 */
static const struct
{
    SDL_Scancode  sdl;
    unsigned char dik;
} plt_keymap[] = {
    { SDL_SCANCODE_ESCAPE,       0x01 },
    { SDL_SCANCODE_1,            0x02 },
    { SDL_SCANCODE_2,            0x03 },
    { SDL_SCANCODE_3,            0x04 },
    { SDL_SCANCODE_4,            0x05 },
    { SDL_SCANCODE_5,            0x06 },
    { SDL_SCANCODE_6,            0x07 },
    { SDL_SCANCODE_7,            0x08 },
    { SDL_SCANCODE_8,            0x09 },
    { SDL_SCANCODE_9,            0x0A },
    { SDL_SCANCODE_0,            0x0B },
    { SDL_SCANCODE_MINUS,        0x0C },
    { SDL_SCANCODE_EQUALS,       0x0D },
    { SDL_SCANCODE_BACKSPACE,    0x0E },
    { SDL_SCANCODE_TAB,          0x0F },
    { SDL_SCANCODE_Q,            0x10 },
    { SDL_SCANCODE_W,            0x11 },
    { SDL_SCANCODE_E,            0x12 },
    { SDL_SCANCODE_R,            0x13 },
    { SDL_SCANCODE_T,            0x14 },
    { SDL_SCANCODE_Y,            0x15 },
    { SDL_SCANCODE_U,            0x16 },
    { SDL_SCANCODE_I,            0x17 },
    { SDL_SCANCODE_O,            0x18 },
    { SDL_SCANCODE_P,            0x19 },
    { SDL_SCANCODE_LEFTBRACKET,  0x1A },
    { SDL_SCANCODE_RIGHTBRACKET, 0x1B },
    { SDL_SCANCODE_RETURN,       0x1C },
    { SDL_SCANCODE_LCTRL,        0x1D },
    { SDL_SCANCODE_A,            0x1E },
    { SDL_SCANCODE_S,            0x1F },
    { SDL_SCANCODE_D,            0x20 },
    { SDL_SCANCODE_F,            0x21 },
    { SDL_SCANCODE_G,            0x22 },
    { SDL_SCANCODE_H,            0x23 },
    { SDL_SCANCODE_J,            0x24 },
    { SDL_SCANCODE_K,            0x25 },
    { SDL_SCANCODE_L,            0x26 },
    { SDL_SCANCODE_SEMICOLON,    0x27 },
    { SDL_SCANCODE_APOSTROPHE,   0x28 },
    { SDL_SCANCODE_GRAVE,        0x29 },
    { SDL_SCANCODE_LSHIFT,       0x2A },
    { SDL_SCANCODE_BACKSLASH,    0x2B },
    { SDL_SCANCODE_Z,            0x2C },
    { SDL_SCANCODE_X,            0x2D },
    { SDL_SCANCODE_C,            0x2E },
    { SDL_SCANCODE_V,            0x2F },
    { SDL_SCANCODE_B,            0x30 },
    { SDL_SCANCODE_N,            0x31 },
    { SDL_SCANCODE_M,            0x32 },
    { SDL_SCANCODE_COMMA,        0x33 },
    { SDL_SCANCODE_PERIOD,       0x34 },
    { SDL_SCANCODE_SLASH,        0x35 },
    { SDL_SCANCODE_RSHIFT,       0x36 },
    { SDL_SCANCODE_KP_MULTIPLY,  0x37 },
    { SDL_SCANCODE_LALT,         0x38 },
    { SDL_SCANCODE_SPACE,        0x39 },
    { SDL_SCANCODE_CAPSLOCK,     0x3A },
    { SDL_SCANCODE_F1,           0x3B },
    { SDL_SCANCODE_F2,           0x3C },
    { SDL_SCANCODE_F3,           0x3D },
    { SDL_SCANCODE_F4,           0x3E },
    { SDL_SCANCODE_F5,           0x3F },
    { SDL_SCANCODE_F6,           0x40 },
    { SDL_SCANCODE_F7,           0x41 },
    { SDL_SCANCODE_F8,           0x42 },
    { SDL_SCANCODE_F9,           0x43 },
    { SDL_SCANCODE_F10,          0x44 },
    { SDL_SCANCODE_NUMLOCKCLEAR, 0x45 },
    { SDL_SCANCODE_SCROLLLOCK,   0x46 },
    { SDL_SCANCODE_KP_7,         0x47 },
    { SDL_SCANCODE_KP_8,         0x48 },
    { SDL_SCANCODE_KP_9,         0x49 },
    { SDL_SCANCODE_KP_MINUS,     0x4A },
    { SDL_SCANCODE_KP_4,         0x4B },
    { SDL_SCANCODE_KP_5,         0x4C },
    { SDL_SCANCODE_KP_6,         0x4D },
    { SDL_SCANCODE_KP_PLUS,      0x4E },
    { SDL_SCANCODE_KP_1,         0x4F },
    { SDL_SCANCODE_KP_2,         0x50 },
    { SDL_SCANCODE_KP_3,         0x51 },
    { SDL_SCANCODE_KP_0,         0x52 },
    { SDL_SCANCODE_KP_PERIOD,    0x53 },
    { SDL_SCANCODE_F11,          0x57 },
    { SDL_SCANCODE_F12,          0x58 },
    { SDL_SCANCODE_KP_ENTER,     0x9C },
    { SDL_SCANCODE_RCTRL,        0x9D },
    { SDL_SCANCODE_KP_DIVIDE,    0xB5 },
    { SDL_SCANCODE_PRINTSCREEN,  0xB7 },
    { SDL_SCANCODE_RALT,         0xB8 },
    { SDL_SCANCODE_PAUSE,        0xC5 },
    { SDL_SCANCODE_HOME,         0xC7 },
    { SDL_SCANCODE_UP,           0xC8 },
    { SDL_SCANCODE_PAGEUP,       0xC9 },
    { SDL_SCANCODE_LEFT,         0xCB },
    { SDL_SCANCODE_RIGHT,        0xCD },
    { SDL_SCANCODE_END,          0xCF },
    { SDL_SCANCODE_DOWN,         0xD0 },
    { SDL_SCANCODE_PAGEDOWN,     0xD1 },
    { SDL_SCANCODE_INSERT,       0xD2 },
    { SDL_SCANCODE_DELETE,       0xD3 },
    { SDL_SCANCODE_LGUI,         0xDB },
    { SDL_SCANCODE_RGUI,         0xDC },
    { SDL_SCANCODE_APPLICATION,  0xDD },
};

/* Built once from the table above, so a frame of translation is a
   lookup per key rather than a search. */
static unsigned char plt_dikOf[SDL_SCANCODE_COUNT];
static SDL_Scancode  plt_scancodeOf[256];
static int           plt_keymapReady;

static void PLT_l_KeymapBuild(void)
{
    size_t i;

    if (plt_keymapReady)
        return;
    for (i = 0; i < sizeof(plt_keymap) / sizeof(plt_keymap[0]); i++)
    {
        plt_dikOf[plt_keymap[i].sdl] = plt_keymap[i].dik;
        plt_scancodeOf[plt_keymap[i].dik] = plt_keymap[i].sdl;
    }
    plt_keymapReady = 1;
}

/* The wheel is the one part of the mouse that arrives as events rather
   than as state: SDL reports a movement, and the game asks how far it
   has moved since it last looked. */
static int plt_wheel;

/* Whether the game has the input at all. The old device was taken
   exclusively and released while the overlay's command field had the
   keyboard; relative mouse mode does the taking now and this does the
   releasing. */
static int plt_inputHeld;

/* How long relative mode has been on with no movement arriving, and
   whether that has been settled one way or the other already. Two
   seconds at the frame rate the limiter aims for: long enough that a
   player who simply has not touched the mouse yet is the only false
   reading left, and short enough that one does not play through it. */
#define PLT_C_MOTIONSTALL 120
static int plt_motionStall;
static int plt_motionSaidNothing;

/* Whether to ask for relative mouse mode at all.
 *
 * Three answers, and the player's file is the middle one.
 * IRISENG_NORELATIVE in the environment is the diagnostic way past it
 * and wins; then the relativemouse setting, where nought means never
 * take the mode; and otherwise it is taken. */
static int PLT_l_b_RelativeAsked(void)
{
    static int envNo = -1;
    int        said = 0;

    /* The environment is read once, because it cannot change under a
       running program. The setting is read each time: this is asked
       at startup and when the command field takes the keyboard, not
       per frame, so there is nothing to save by holding on to it, and
       holding on to it would mean the first answer were the only one
       the engine could ever give. */
    if (envNo < 0)
        envNo = SDL_getenv("IRISENG_NORELATIVE") ? 1 : 0;
    if (envNo)
        return 0;
    if (SET_b_DisplayRelativeMouse(&said) && !said)
        return 0;
    return 1;
}

/* Whether to keep the mode whatever happens, which is relativemouse
   set to one. Without it the engine gives the mode up if no movement
   arrives through it. */
static int PLT_l_b_RelativeForced(void)
{
    int said = 0;

    return SET_b_DisplayRelativeMouse(&said) && said;
}

void PLT_InputCapture(int on)
{
    plt_inputHeld = on ? 1 : 0;
    if (plt_window)
    {
        /* Relative mode keeps the pointer delivering movement once the
           cursor would otherwise be against the edge of the screen.
           Whether the window system actually gave it cannot be asked:
           SDL sets a window flag and answers true whichever way the
           backend went, so there is nothing here to test. What the
           engine can see is the result -- no movement arriving while
           the mode is on -- and PLT_ReadDevices says so.

           IRISENG_NORELATIVE asks for the mode not to be taken. On
           Wayland ordinary pointer movement is delivered whenever the
           window has the pointer, with nothing about relative mode in
           the way, so going without it gives the movement back at the
           cost of the cursor stopping at the edge of the screen. */
        if (plt_inputHeld && !PLT_l_b_RelativeAsked())
        {
            SDL_SetWindowRelativeMouseMode(plt_window, false);
            DBG_OutputDebugString(
                "PLT: IRISENG_NORELATIVE is set, so relative mouse mode "
                "is not being taken; the pointer will stop turning the "
                "camera at the edge of the screen\n");
        }
        else
        {
            SDL_SetWindowRelativeMouseMode(plt_window,
                                           plt_inputHeld ? true : false);
        }
        /* Each taking of the input is judged on its own: whether the
           mode is delivering is a fact about the window system as it
           is now, and the game takes the input again every time the
           command field gives the keyboard back. */
        if (plt_inputHeld)
        {
            plt_motionStall = 0;
            plt_motionSaidNothing = 0;
        }
        /* Typed text is delivered only to a window that has asked for
           it, and a window has not asked by default -- so without
           this the command field saw the keys that arrive as keys,
           which is why its Enter worked, and none of the characters.
           The game having the input and the field having it are the
           same switch, so this is the place for it: while the game is
           being read the keyboard as game keys there is nothing that
           wants text, and while it is not, the field does. */
        if (plt_inputHeld)
            SDL_StopTextInput(plt_window);
        else
            SDL_StartTextInput(plt_window);
    }
    if (!plt_inputHeld)
        plt_wheel = 0;
}

const char* PLT_sz_KeyName(int dik)
{
    PLT_l_KeymapBuild();
    if (dik < 0 || dik > 255 || plt_scancodeOf[dik] == SDL_SCANCODE_UNKNOWN)
        return "";
    return SDL_GetScancodeName(plt_scancodeOf[dik]);
}

int PLT_b_KeyHeld(int key)
{
    const bool*  state;
    int          numKeys = 0;
    SDL_Scancode scan;

    if (key < 0 || key > 255)
        return 0;
    PLT_l_KeymapBuild();
    /* The same table the key names are read through: one map, built
       once, in both directions. */
    scan = plt_scancodeOf[key];
    if (scan == SDL_SCANCODE_UNKNOWN)
        return 0;
    state = SDL_GetKeyboardState(&numKeys);
    if (!state || (int)scan >= numKeys)
        return 0;
    return state[scan] ? 1 : 0;
}

void PLT_WaitKeyRelease(int key)
{
    while (PLT_b_KeyHeld(key))
    {
        /* The state the question above reads is only as new as the
           last time events were taken off the system, so the pump has
           to be in here or the key is held forever. A millisecond
           between looks rather than none: the call this replaced spun
           as fast as the processor would go. */
        SDL_PumpEvents();
        SDL_Delay(1);
    }
}

/* Everything this layer knows about the mouse, for a pointer that does
   not move. Set IRISENG_MOUSETRACE in the environment to turn it on.
   A pointer that is dead can be any one of these -- the game not
   holding the input, no window, the compositor not giving the window
   the pointer, relative mode refused, or SDL reporting no motion --
   and they are not distinguishable from the symptom. */
static void PLT_l_MouseTrace(const char* where, float dx, float dy,
                             SDL_MouseButtonFlags buttons, const int* mouse)
{
    static int  on = -1;
    static int  frame;
    const char* driver;
    float       ax = 0.0f;
    float       ay = 0.0f;

    if (on < 0)
        on = SDL_getenv("IRISENG_MOUSETRACE") ? 1 : 0;
    if (!on)
        return;
    frame++;
    /* The first call, every frame it moved, and one in sixty when it
       did not -- so a dead pointer still says what it looks like
       without filling the log sixty times a second, and the first
       line proves the trace is on. */
    if (frame != 1 && dx == 0.0f && dy == 0.0f && (frame % 60) != 0)
        return;
    /* The pointer's own position as well as the movement, because the
       two answer different questions. Relative movement arriving as
       nothing while this changes means the relative reading is empty
       and not that the pointer is still; both staying put means no
       pointer motion is reaching the window at all. */
    SDL_GetMouseState(&ax, &ay);
    /* Which backend, because the two reach the pointer differently and
       a Wayland desktop may still be running the game through
       XWayland, where the X11 answer is the one that applies.

       Keyboard focus as well as pointer focus, because it is the one
       that decides whether relative mode is really on: SDL turns the
       mode on for the window that has the keyboard, so the window flag
       this reports as `relative` can be set while the mode itself is
       not active. Without the mode there is no pointer lock, and
       ordinary movement should then be arriving. */
    driver = SDL_GetCurrentVideoDriver();
    DBG_OutputDebugString(
        "PLT mouse: %s driver %s frame %d window %s held %d relative %d "
        "focus %d kbfocus %d sdl %+.3f %+.3f at %.1f %.1f -> %+d %+d "
        "wheel %d buttons %02x\n",
        where, driver ? driver : "none",
        frame, plt_window ? "yes" : "none", plt_inputHeld,
        plt_window ? (int)SDL_GetWindowRelativeMouseMode(plt_window) : -1,
        plt_window ? (int)(SDL_GetMouseFocus() == plt_window) : -1,
        plt_window ? (int)(SDL_GetKeyboardFocus() == plt_window) : -1,
        (double)dx, (double)dy, (double)ax, (double)ay,
        mouse ? mouse[0] : 0, mouse ? mouse[1] : 0,
        mouse ? mouse[2] : 0, (unsigned int)buttons);
}

void PLT_ReadDevices(unsigned char* keys, int* mouse)
{
    const bool* state;
    int         numKeys = 0;
    int         i;
    float       dx = 0.0f;
    float       dy = 0.0f;
    SDL_MouseButtonFlags buttons;

    if (keys)
        memset(keys, 0, 266);
    if (mouse)
        memset(mouse, 0, 5 * sizeof(int));
    if (!plt_window || !plt_inputHeld)
    {
        PLT_l_MouseTrace("gated", 0.0f, 0.0f, 0, mouse);
        return;
    }

    PLT_l_KeymapBuild();

    /* The keyboard as a block, which is how the game reads it: what is
       down now, rather than what has been pressed since last time. */
    state = SDL_GetKeyboardState(&numKeys);
    if (state && keys)
    {
        if (numKeys > SDL_SCANCODE_COUNT)
            numKeys = SDL_SCANCODE_COUNT;
        for (i = 0; i < numKeys; i++)
            if (state[i] && plt_dikOf[i])
                keys[plt_dikOf[i]] = 0x80;
    }

    /* The mouse: how far it has moved since the last frame, which is
       what relative mode answers, and which buttons are down. The five
       slots are the ones the old device filled -- the pointer, the
       wheel, and two words of buttons. */
    buttons = SDL_GetRelativeMouseState(&dx, &dy);
    if (mouse)
    {
        mouse[0] = (int)dx;
        mouse[1] = (int)dy;
        mouse[2] = plt_wheel;
        mouse[3] = (int)(((buttons & SDL_BUTTON_LMASK) ? 0x80u : 0u)
                       | ((buttons & SDL_BUTTON_RMASK) ? 0x8000u : 0u)
                       | ((buttons & SDL_BUTTON_MMASK) ? 0x800000u : 0u)
                       | ((buttons & SDL_BUTTON_X1MASK) ? 0x80000000u : 0u));
        mouse[4] = (buttons & SDL_BUTTON_X2MASK) ? 0x80 : 0;
    }
    PLT_l_MouseTrace("read", dx, dy, buttons, mouse);
    /* Relative mode can be on and deliver nothing at all, and the
       engine has no way to ask whether the window system really gave
       it. What it can see is this: the mode on, the window holding the
       pointer, and not one count of movement arriving. Said once,
       because it is either a fault worth knowing about or a player who
       has not touched the mouse for ten seconds. */
    if (plt_inputHeld && !plt_motionSaidNothing
        && SDL_GetWindowRelativeMouseMode(plt_window))
    {
        if (dx != 0.0f || dy != 0.0f)
        {
            /* It works here, so stop watching for good. */
            plt_motionStall = 0;
            plt_motionSaidNothing = 1;
        }
        else if (++plt_motionStall >= PLT_C_MOTIONSTALL)
        {
            plt_motionSaidNothing = 1;
            if (PLT_l_b_RelativeForced())
            {
                DBG_OutputDebugString(
                    "PLT: relative mouse mode has delivered no movement "
                    "in %d frames, and relativemouse in the settings "
                    "asks for it to be kept, so it is kept\n",
                    PLT_C_MOTIONSTALL);
            }
            else
            {
                SDL_SetWindowRelativeMouseMode(plt_window, false);
                DBG_OutputDebugString(
                    "PLT: relative mouse mode delivered no movement in "
                    "%d frames, so it has been given up and the pointer "
                    "is being read as it moves about the screen instead. "
                    "The camera will stop turning once the cursor is "
                    "against an edge. Set relativemouse to 1 in the "
                    "display settings to keep the mode regardless\n",
                    PLT_C_MOTIONSTALL);
            }
        }
    }
    plt_wheel = 0;
}

/* The engine's statistics in the window's caption, on Home.
 *
 * They used to arrive by clicking the title bar, which was a
 * non-client click and is not something a window SDL owns passes on.
 * The function keys are taken -- F1 to F10 are the debug keys and F11
 * raises the command field -- so these are on Home, which nothing in
 * the game is bound to. */
static void PLT_l_ShowStats(void)
{
    char stats[512];

    if (!plt_window)
        return;
    stats[0] = 0;
    ENG_GetStatsText(stats);
    SDL_SetWindowTitle(plt_window, stats);
}

int PLT_b_Launch(const char* const* args)
{
    SDL_Process* child;

    if (!args || !args[0])
        return 0;
    child = SDL_CreateProcess(args, false);
    if (!child)
    {
        DBG_OutputDebugString("PLT: could not start %s: %s\n",
                              args[0], SDL_GetError());
        return 0;
    }
    /* Let go of it rather than waiting: destroying the handle does not
       stop what was started. */
    SDL_DestroyProcess(child);
    return 1;
}

void PLT_Pump(void)
{
    SDL_Event ev;
    float     startTimeStamp;

    /* Timed into the raster the message loop was timed into, so the
       performance display goes on meaning what it meant. */
    PRO_PerfCounterStartBlock(&PRO_WinMsg);
    startTimeStamp = TIM_f_Clock_TrueRead();

    while (SDL_PollEvent(&ev))
    {
        switch (ev.type)
        {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            PLT_l_CloseAsked();
            break;
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            PLT_l_Focus(1);
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            PLT_l_Focus(0);
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            /* Whole notches, kept until the game asks. The old device
               reported the wheel the same way: a movement since the
               last read rather than a position. */
            plt_wheel += (int)ev.wheel.y;
            break;
        case SDL_EVENT_TEXT_INPUT:
            PLT_l_Text(ev.text.text);
            break;
        case SDL_EVENT_KEY_DOWN:
            /* The three the field reads as keys rather than as text:
               SDL sends no text for them. Return and escape put the
               line away, backspace takes a character off it. */
            if (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER)
                OVL_b_CommandChar('\r');
            else if (ev.key.key == SDLK_BACKSPACE)
                OVL_b_CommandChar('\b');
            else if (ev.key.key == SDLK_ESCAPE)
                OVL_b_CommandChar(27);
            else if (ev.key.key == SDLK_HOME && !ev.key.repeat)
                PLT_l_ShowStats();
            break;
        default:
            break;
        }
    }

    TIM_SpentTimeWithHandlingWinMessages += TIM_f_Clock_TrueRead() - startTimeStamp;
    PRO_PerfCounterEndBlock(&PRO_WinMsg);
}
