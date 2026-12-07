#include "gamepad.h"
#include "../dbg.h"
#include "overlay.h"
#include "inputbackend.h"

#include <SDL3/SDL.h>

/* Open pads, in the order they were plugged in. The game reads one
   pad, so the lowest slot still connected is the one answered with. */
static SDL_Gamepad*   pad_l_open[PAD_SLOTS];
static SDL_JoystickID pad_l_id[PAD_SLOTS];
static int            pad_l_b_ready;
static int            pad_l_b_activity;

/* A trigger counts as pressed once it is this far down, and stick
   travel below the dead zone is rest. Both are fractions of full
   deflection. */
#define PAD_TRIGGER_ON 0.0627f
#define PAD_DEAD_ZONE  0.24f

/* Which SDL button each of the sixteen slots reads. The two trigger
   slots are -1: a trigger is an axis, not a button, and is compared
   against PAD_TRIGGER_ON instead. */
static const int pad_l_slotButton[PAD_BUTTONS] = {
    SDL_GAMEPAD_BUTTON_SOUTH,
    SDL_GAMEPAD_BUTTON_EAST,
    SDL_GAMEPAD_BUTTON_WEST,
    SDL_GAMEPAD_BUTTON_NORTH,
    SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
    SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
    -1,
    -1,
    SDL_GAMEPAD_BUTTON_BACK,
    SDL_GAMEPAD_BUTTON_START,
    SDL_GAMEPAD_BUTTON_RIGHT_STICK,
    SDL_GAMEPAD_BUTTON_LEFT_STICK,
    SDL_GAMEPAD_BUTTON_DPAD_UP,
    SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
    SDL_GAMEPAD_BUTTON_DPAD_DOWN,
    SDL_GAMEPAD_BUTTON_DPAD_LEFT
};

/* Which family a pad's names come from.
 *
 * SDL names the four face buttons itself, and it is right where
 * guessing from the maker would not be: the button in the south
 * position is labelled B on a Nintendo pad and A on an Xbox one, so
 * the position cannot be turned into a name without asking.
 *
 * What SDL does not name is the shoulders, the triggers, the stick
 * clicks and the menu pair, and those differ by family as well. The
 * rows below are those, with the face buttons left out because the
 * label answers for them, and the D-pad the same everywhere. */
typedef enum ePadFamily
{
    PAD_FAMILY_STANDARD = 0,
    PAD_FAMILY_PLAYSTATION,
    PAD_FAMILY_NINTENDO,
    PAD_FAMILY_COUNT
} tPadFamily;

static const char* const pad_l_slotName[PAD_FAMILY_COUNT][PAD_BUTTONS] = {
    { "A", "B", "X", "Y", "LB", "RB", "LT", "RT",
      "BACK", "START", "RS", "LS", "DU", "DR", "DD", "DL" },
    { "X", "O", "SQ", "TR", "L1", "R1", "L2", "R2",
      "SHARE", "OPTIONS", "R3", "L3", "DU", "DR", "DD", "DL" },
    { "B", "A", "Y", "X", "L", "R", "ZL", "ZR",
      "-", "+", "RS", "LS", "DU", "DR", "DD", "DL" }
};

/* What the face buttons are called with no pad to ask. */
static const char* const pad_l_faceFallback[4] = { "A", "B", "X", "Y" };

/* Which button stands for each of the eighteen named actions, in the
   order the actions are held. -1 marks the four movement actions:
   those are a stick push, and the stick is named instead.
   The pairs come from the control-mode handlers, which say which
   button each action's keys stand in for. The last two are the only
   ones the handlers spell differently between modes, so they are the
   ones to change if they read wrong on screen. */
static const int pad_l_actionButton[18] = {
     0,  2,  1,  3,  5, 10,  7,  4, 15, 13,
    -1, -1, -1, -1,  8,  9,  3,  1
};

/* The four movement actions are a stick push, so they are named by
   direction instead: up, down, left and right, in that order, which is
   the order the actions themselves are in. */
static const char* const pad_l_stickName[4] = { "LSU", "LSD", "LSL", "LSR" };

#define PAD_FIRST_STICK_ACTION 10

static int pad_l_i_Slot(SDL_JoystickID id)
{
    int i;

    for (i = 0; i < PAD_SLOTS; i++)
        if (pad_l_open[i] && pad_l_id[i] == id)
            return i;
    return -1;
}

static void pad_l_Open(SDL_JoystickID id)
{
    SDL_Gamepad* pad;
    int          i;

    if (!pad_l_b_ready || pad_l_i_Slot(id) >= 0)
        return;
    for (i = 0; i < PAD_SLOTS; i++)
    {
        if (pad_l_open[i])
            continue;
        pad = SDL_OpenGamepad(id);
        if (!pad)
        {
            DBG_OutputDebugString("pad: device %u would not open: %s\n",
                                  (unsigned)id, SDL_GetError());
            return;
        }
        pad_l_open[i] = pad;
        pad_l_id[i] = id;
        DBG_OutputDebugString("pad: opened device %u in slot %d (%s), type %d\n",
                              (unsigned)id, i,
                              SDL_GetGamepadNameForID(id) ? SDL_GetGamepadNameForID(id)
                                                          : "no name",
                              (int)SDL_GetGamepadType(pad));
        return;
    }
    /* More pads than slots: the extra one is left closed rather than
       pushing a pad the player may be holding out of its slot. */
}

static void pad_l_Close(int slot)
{
    if (slot < 0 || slot >= PAD_SLOTS || !pad_l_open[slot])
        return;
    SDL_CloseGamepad(pad_l_open[slot]);
    pad_l_open[slot] = NULL;
    pad_l_id[slot] = 0;
}

void PAD_InitModule(void)
{
    SDL_JoystickID* ids;
    int             count = 0;
    int             i;

    for (i = 0; i < PAD_SLOTS; i++)
    {
        pad_l_open[i] = NULL;
        pad_l_id[i] = 0;
    }
    pad_l_b_activity = 0;
    pad_l_b_ready = 0;

    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD))
    {
        /* Not fatal: the keyboard and mouse carry on alone. */
        DBG_OutputDebugString("pad: no gamepad support (%s); pads will not be read\n",
                              SDL_GetError());
        return;
    }
    pad_l_b_ready = 1;

    /* Every stick-like device attached, whether or not it is one this
       can read. A device with no gamepad mapping is a joystick and not
       a gamepad, and is listed here so a pad that goes unread says so
       in the log rather than looking like nothing was plugged in. */
    ids = SDL_GetJoysticks(&count);
    if (ids)
    {
        DBG_OutputDebugString("pad: %d stick device(s) attached\n", count);
        for (i = 0; i < count; i++)
        {
            const char* name = SDL_GetJoystickNameForID(ids[i]);

            DBG_OutputDebugString("pad:   device %u \"%s\" %s\n",
                                  (unsigned)ids[i], name ? name : "no name",
                                  SDL_IsGamepad(ids[i]) ? "has a gamepad mapping"
                                                        : "has NO gamepad mapping");
        }
        SDL_free(ids);
    }
    else
    {
        DBG_OutputDebugString("pad: no stick devices attached\n");
    }

    /* Whatever is already plugged in. Anything later arrives as an
       event instead. */
    count = 0;
    ids = SDL_GetGamepads(&count);
    if (ids)
    {
        DBG_OutputDebugString("pad: %d of them readable as gamepads\n", count);
        for (i = 0; i < count; i++)
            pad_l_Open(ids[i]);
        SDL_free(ids);
    }
    else
    {
        DBG_OutputDebugString("pad: none of them readable as gamepads\n");
    }
}

void PAD_CloseModule(void)
{
    int i;

    for (i = 0; i < PAD_SLOTS; i++)
        pad_l_Close(i);
    if (pad_l_b_ready)
    {
        SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
        pad_l_b_ready = 0;
    }
    pad_l_b_activity = 0;
}

void PAD_Added(uint32_t joystickId)
{
    DBG_OutputDebugString("pad: device %u plugged in\n", (unsigned)joystickId);
    pad_l_Open((SDL_JoystickID)joystickId);
    /* Said only once the pad is one this can read. A device that
       arrives without a gamepad mapping cannot be played with, so
       announcing it would be telling the player something untrue. */
    if (pad_l_i_Slot((SDL_JoystickID)joystickId) >= 0)
    {
        /* The names belong to the pad, not to pads in general, so a
           different one plugged in is a different set of names. */
        pcINO_RefreshButtonNames();
        OVL_Notice("Controller connected");
    }
}

void PAD_Removed(uint32_t joystickId)
{
    int slot;

    slot = pad_l_i_Slot((SDL_JoystickID)joystickId);
    DBG_OutputDebugString("pad: device %u pulled out\n", (unsigned)joystickId);
    /* And only for one that was being read, for the same reason. */
    if (slot >= 0)
    {
        pad_l_Close(slot);
        /* Another pad may still be open, and the names are now its
           own; with none left the next frame puts the keyboard's back
           when it sees there is nothing to read. */
        pcINO_RefreshButtonNames();
        OVL_Notice("Controller disconnected");
    }
}

int PAD_i_Count(void)
{
    int i;
    int n = 0;

    for (i = 0; i < PAD_SLOTS; i++)
        if (pad_l_open[i])
            n++;
    return n;
}

/* One stick, as a direction and a length between 0 and 1. The dead
   zone is taken off the length rather than off each axis, so a push
   along a diagonal is not favoured over one along an axis, and the
   first movement past the dead zone starts from nothing. */
static void pad_l_Stick(SDL_Gamepad* pad, int axisX, int axisY,
                        float* outX, float* outY)
{
    float x;
    float y;
    float len;
    float scaled;

    x = (float)SDL_GetGamepadAxis(pad, axisX) / 32767.0f;
    /* The sticks report downwards as positive and the game wants up. */
    y = -((float)SDL_GetGamepadAxis(pad, axisY) / 32767.0f);

    len = (float)sqrt(x * x + y * y);
    if (len <= PAD_DEAD_ZONE)
    {
        *outX = 0.0f;
        *outY = 0.0f;
        return;
    }
    scaled = (len - PAD_DEAD_ZONE) / (1.0f - PAD_DEAD_ZONE);
    if (scaled > 1.0f)
        scaled = 1.0f;
    *outX = x / len * scaled;
    *outY = y / len * scaled;
}

static int pad_l_b_Trigger(SDL_Gamepad* pad, int axis)
{
    return (float)SDL_GetGamepadAxis(pad, axis) / 32767.0f >= PAD_TRIGGER_ON;
}

int PAD_b_Read(uint8_t buttons[PAD_BUTTONS],
               float* leftX, float* leftY, float* rightX, float* rightY)
{
    SDL_Gamepad* pad = NULL;
    int          slot;
    int          i;

    /* Said once, so the log tells a read that never happens from one
       that happens and finds no pad. */
    {
        static int saidReading;

        if (!saidReading)
        {
            saidReading = 1;
            DBG_OutputDebugString("pad: first read, %s, %d pad(s) open\n",
                                  pad_l_b_ready ? "subsystem up"
                                                : "subsystem DOWN",
                                  PAD_i_Count());
        }
    }

    pad_l_b_activity = 0;

    /* The pad state SDL hands out is refreshed with the events, and
       asking for it here keeps this independent of when the window
       pumps them. */
    if (pad_l_b_ready)
        SDL_UpdateGamepads();

    for (slot = 0; slot < PAD_SLOTS; slot++)
    {
        if (pad_l_open[slot])
        {
            pad = pad_l_open[slot];
            break;
        }
    }

    /* Nothing open: look again, every so often. The devices attached
       at startup are enumerated once and anything later arrives as an
       event, so a pad should already be here -- but neither of those
       is worth depending on alone, and a pad that is attached and
       unread is the one failure a player cannot work around. Looking
       again costs nothing while a pad is open, because this is only
       reached when none is.
       The subsystem is tried again too: if it would not come up when
       the input started, nothing here would ever work again, and the
       look that is meant to recover a missed pad would be skipped
       along with it. */
    if (!pad)
    {
        static int sinceLook;

        if (sinceLook++ % 60 == 0)
        {
            SDL_JoystickID* ids;
            int             count = 0;
            int             i;

            if (!pad_l_b_ready && SDL_InitSubSystem(SDL_INIT_GAMEPAD))
            {
                pad_l_b_ready = 1;
                DBG_OutputDebugString("pad: subsystem came up on a later try\n");
            }
            if (pad_l_b_ready)
            {
                SDL_UpdateGamepads();
                ids = SDL_GetGamepads(&count);
                if (ids)
                {
                    for (i = 0; i < count; i++)
                        pad_l_Open(ids[i]);
                    SDL_free(ids);
                }
            }
            for (slot = 0; slot < PAD_SLOTS; slot++)
            {
                if (pad_l_open[slot])
                {
                    pad = pad_l_open[slot];
                    break;
                }
            }
        }
    }
    if (!pad)
        return 0;

    for (i = 0; i < PAD_BUTTONS; i++)
    {
        int down;

        if (pad_l_slotButton[i] < 0)
        {
            down = pad_l_b_Trigger(pad, i == 6 ? SDL_GAMEPAD_AXIS_LEFT_TRIGGER
                                               : SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
        }
        else
        {
            down = SDL_GetGamepadButton(pad, (SDL_GamepadButton)pad_l_slotButton[i]);
        }
        buttons[i] = down ? 0xFF : 0;
        if (down)
            pad_l_b_activity = 1;
    }

    pad_l_Stick(pad, SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY,
                leftX, leftY);
    pad_l_Stick(pad, SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY,
                rightX, rightY);
    if (*leftX != 0.0f || *leftY != 0.0f || *rightX != 0.0f || *rightY != 0.0f)
        pad_l_b_activity = 1;

    /* What SDL itself said, while pad_trace is on: the axes as they
       arrive, before the dead zone, and the buttons as read. This is
       the line that separates a pad SDL has gone quiet about from one
       whose movement is being discarded further along.
       The axes are compared coarsely so a stick held still, which
       never reports quite the same number twice, is one line rather
       than one a frame. */
    if (pcINO_padTrace)
    {
        static int   lastQ[6] = { 32, 32, 32, 32, 32, 32 };
        static uint32_t lastMask = 0xFFFFFFFFu;
        int          q[6];
        uint32_t     mask = 0;
        int          changed = 0;

        q[0] = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX) / 2048;
        q[1] = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY) / 2048;
        q[2] = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX) / 2048;
        q[3] = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY) / 2048;
        q[4] = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) / 2048;
        q[5] = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) / 2048;
        for (i = 0; i < PAD_BUTTONS; i++)
        {
            if (buttons[i])
                mask |= 1u << i;
        }
        for (i = 0; i < 6; i++)
        {
            if (q[i] != lastQ[i])
                changed = 1;
            lastQ[i] = q[i];
        }
        if (changed || mask != lastMask)
        {
            lastMask = mask;
            DBG_OutputDebugString(
                "pad raw: buttons=%04X axes L=%d,%d R=%d,%d T=%d,%d"
                " -> stick L=%.2f,%.2f R=%.2f,%.2f\n",
                (unsigned)mask, q[0], q[1], q[2], q[3], q[4], q[5],
                *leftX, *leftY, *rightX, *rightY);
        }
    }

    return 1;
}

int PAD_b_Activity(void)
{
    return pad_l_b_activity;
}

/* The pad the names are being asked about: the one being read. */
static SDL_Gamepad* pad_l_p_Active(void)
{
    int i;

    for (i = 0; i < PAD_SLOTS; i++)
        if (pad_l_open[i])
            return pad_l_open[i];
    return NULL;
}

static tPadFamily pad_l_e_Family(SDL_Gamepad* pad)
{
    if (!pad)
        return PAD_FAMILY_STANDARD;
    switch (SDL_GetGamepadType(pad))
    {
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5:
        return PAD_FAMILY_PLAYSTATION;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
        return PAD_FAMILY_NINTENDO;
    default:
        /* Anything else, including a pad SDL knows only as standard,
           gets the names most pads are sold with. */
        return PAD_FAMILY_STANDARD;
    }
}

const char* PAD_sz_ButtonName(int slot)
{
    SDL_Gamepad* pad;
    tPadFamily   family;

    if (slot < 0 || slot >= PAD_BUTTONS)
        return "";
    pad = pad_l_p_Active();
    family = pad_l_e_Family(pad);

    /* The four face buttons: what this pad actually has written on it,
       which is a question only the pad can answer. */
    if (slot < 4)
    {
        if (!pad)
            return pad_l_faceFallback[slot];
        switch (SDL_GetGamepadButtonLabel(
                    pad, (SDL_GamepadButton)pad_l_slotButton[slot]))
        {
        case SDL_GAMEPAD_BUTTON_LABEL_A:        return "A";
        case SDL_GAMEPAD_BUTTON_LABEL_B:        return "B";
        case SDL_GAMEPAD_BUTTON_LABEL_X:        return "X";
        case SDL_GAMEPAD_BUTTON_LABEL_Y:        return "Y";
        case SDL_GAMEPAD_BUTTON_LABEL_CROSS:    return "X";
        case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE:   return "O";
        case SDL_GAMEPAD_BUTTON_LABEL_SQUARE:   return "SQ";
        case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return "TR";
        default:
            /* Nothing written on it that SDL knows, so the family's
               own spelling rather than nothing at all. */
            return pad_l_slotName[family][slot];
        }
    }

    /* The menu pair is the one place the model matters and not just
       the family: the same two buttons have been called three things
       across the PlayStation pads. */
    if (slot == 8 || slot == 9)
    {
        switch (pad ? SDL_GetGamepadType(pad) : SDL_GAMEPAD_TYPE_UNKNOWN)
        {
        case SDL_GAMEPAD_TYPE_PS3:
            return slot == 8 ? "SELECT" : "START";
        case SDL_GAMEPAD_TYPE_PS5:
            return slot == 8 ? "CREATE" : "OPTIONS";
        default:
            break;
        }
    }

    return pad_l_slotName[family][slot];
}

/* 255 is as hard as the pad is asked to shake, and SDL takes a wider
   number, so the one is stretched onto the other: 255 becomes the
   whole of it rather than 255/65536 of it. */
static Uint16 pad_l_ui_Motor(int v)
{
    if (v < 0)
        v = 0;
    if (v > 255)
        v = 255;
    return (Uint16)(v * 257);
}

int PAD_b_CanRumble(void)
{
    SDL_Gamepad* pad;

    pad = pad_l_p_Active();
    if (!pad)
        return 0;
    return SDL_GetBooleanProperty(SDL_GetGamepadProperties(pad),
                                  SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false);
}

int PAD_b_Rumble(int lowMotor, int highMotor, unsigned int durationMs)
{
    SDL_Gamepad* pad;

    pad = pad_l_p_Active();
    if (!pad)
        return 0;
    return SDL_RumbleGamepad(pad, pad_l_ui_Motor(lowMotor),
                             pad_l_ui_Motor(highMotor), durationMs) ? 1 : 0;
}

int PAD_i_ActionButton(int action)
{
    if (action < 0 || action >= 18)
        return -1;
    return pad_l_actionButton[action];
}

const char* PAD_sz_ActionName(int action)
{
    int button;

    if (action < 0 || action >= 18)
        return "";
    button = pad_l_actionButton[action];
    if (button >= 0)
        return PAD_sz_ButtonName(button);
    if (action >= PAD_FIRST_STICK_ACTION
        && action < PAD_FIRST_STICK_ACTION + 4)
    {
        return pad_l_stickName[action - PAD_FIRST_STICK_ACTION];
    }
    return "";
}
