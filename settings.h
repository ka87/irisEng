#pragma once

#include <limits.h>

/*
    Where the game's data files live and how the display is set up,
    read from ini files rather than compiled in or kept in the
    registry.

    **Two files, because they belong to different people.** What the
    install is is one thing and what this player has chosen is
    another, and they want keeping apart: an install can be copied or
    replaced without taking somebody's resolution with it, and a
    player's choices survive it.

    - **engine.ini**, beside the executable: where the data is, and
      which renderer the install would rather have. Part of the
      install, and read-only as far as the game is concerned.
    - **settings.ini**, in the player's own directory beside the
      saves: how the display is set up, and which renderer this
      player wants. This is the file the settings application writes,
      which is why it is where the game can certainly write -- an
      install folder under Program Files is not that, and the saves
      are already there.

    **[render] is the one section both files may carry**, and the
    player's wins. Which renderer to draw through is a choice a player
    makes and changes -- it is the one display setting that is not
    really about the display -- while an install still wants to be
    able to say what it was built to run on. So engine.ini's backend
    is the install's preference and settings.ini's is the player's
    answer to it, and a player who has not chosen gets the install's.

    Both are optional. When one is not there, or cannot be read,
    nothing is set from it and the game runs on its command line
    alone -- that is not an error and is not reported as one.

    Command line parameters take precedence. The settings here are
    applied before the command line is parsed, so anything given on
    the command line is what ends up in force.

        ; engine.ini
        [data]
        bigfile      = sally_clean.bf
        specialarray = jade.spe
        binarized    = 1

        [video]
        0x3001978F = BGEMakingOf.bik

        ; settings.ini, beside the saves
        [render]
        backend    = gl

        [display]
        adapter    = 0
        mode       = 0
        zbuffer    = 77
        mipmapping = 1
        windowed   = 0
        borderless = 1
        width      = 640
        height     = 480
        refresh    = 60

    Under [video] the key is the id the script passes to the
    fullscreen video function and the value is the file to play. What
    is pushed is a 32-bit resource key rather than a small index, so
    an id may be written in hex with a 0x prefix or in decimal, and
    the whole 32-bit range is matched. An id with no entry plays
    nothing.
*/

#define SET_INIFILE   "engine.ini"
/* The player's own, beside the saves. Named here so the settings
   application and this agree on one spelling. */
#define SET_USERFILE  "settings.ini"

/* Long enough for MAI_gst_BIGFileName, which is the longest thing
   read out of here. */
#define SET_NAMEMAX   288

/* Reads SET_INIFILE from beside the executable and SET_USERFILE from
   the player's own directory, in that order. Safe to call when either
   or both are missing. */
void SET_InitModule(void);

/* The big file the ini names, or NULL if it named none. */
const char* SET_pc_BigFile(void);

/* The special array's file, which is jade.spe unless the ini says
   otherwise. Never NULL: the default is what the game has always
   opened. */
const char* SET_pc_SpecialArray(void);

/* Non-zero when the ini asked for binarized world files. */
int SET_b_Binarized(void);

/* The renderer that was asked for, by name, or NULL if neither file
   named one. The player's choice if there is one, and the install's
   preference otherwise.

   What the names are is the renderer's business, not this module's:
   it carries the string across and gdi.c decides what it means. A
   name no renderer answers to is not an error here or there -- the
   preference is simply not met, which gdi.c says in the log. */
const char* SET_pc_Backend(void);

/* The video file for an id, or NULL when the ini has no entry for
   it. The caller decides what to do about that; this module does not
   treat it as an error. */
const char* SET_pc_Video(int id);

/* What [display] says, which is what the registry used to hold.
 *
 * Each of these answers whether the ini said anything at all, and
 * writes the value only when it did -- so a caller keeps whatever
 * default it already had for a setting the player has not set. That
 * is how the registry read behaved: a missing value left the default
 * standing rather than zeroing it.
 *
 * windowed is the engine's flag rather than a property of the window:
 * it is what the renderer reads when it decides whether to take an
 * exclusive display mode.
 *
 * refresh is in whole hertz and belongs to the mode the renderer
 * takes when it is not windowed. Only the OpenGL path reads it: the
 * Direct3D one looks its mode up by the stored index, and that index
 * already carries a refresh rate with it.
 *
 * borderless says which kind of fullscreen, and **is on when the file
 * says nothing**: a window with no border covering the screen at the
 * desktop's own resolution, which is what a player expects of
 * fullscreen now and what alt-tabs without a mode change. Nought
 * means the exclusive mode the game shipped with. It is read only
 * where windowed is off, and not at all where a debugger is attached;
 * PLT_i_HowToShow puts those three together, so both renderers decide
 * the same way.
 */
int SET_b_DisplayAdapter(int* out);
int SET_b_DisplayMode(int* out);
int SET_b_DisplayZBuffer(int* out);
int SET_b_DisplayMipMapping(int* out);
int SET_b_DisplayWindowed(int* out);
int SET_b_DisplayWidth(int* out);
int SET_b_DisplayHeight(int* out);
int SET_b_DisplayRefresh(int* out);
int SET_b_DisplayBorderless(int* out);
/* Whether to take relative mouse mode, which is what lets the
   pointer go on turning the camera once the cursor would be
   against the edge of the screen. The mode is taken unless this
   says nought; one and a file that says nothing both take it.

   It is a setting rather than something the engine works out
   because the case it is for cannot be worked out: a refusal is
   reported, but a mode granted over a pointer that reports
   position rather than movement -- a virtual machine's, whose host
   hands the guest absolute positions -- is a locked pointer with
   nothing arriving and nothing to see. */
int SET_b_DisplayRelativeMouse(int* out);
/* Which window-system backend SDL is to use -- "x11" or
   "wayland" on Linux. Nothing said leaves the choice to SDL,
   which is the normal case; it is here for a machine where the
   one SDL picks does not serve. SDL_VIDEODRIVER in the
   environment wins over it. */
const char* SET_pc_VideoDriver(void);

/* The answer when a [texture.<id>] section does not name a usable
   platform id. No platform is this, so nothing is substituted for it. */
#define SET_NO_PLATFORM INT_MIN

/* Texture keys a platform asks for in place of the ones the world
   names, from the [texture.<platform id>] sections.
 *
 * Two kinds of substitution live there and both are per platform:
 *
 *   - whole keys, written out as a pair, for the handful of textures a
 *     platform ships its own copy of;
 *   - a number added to a reserved key, the ones of the form 0xN0 with
 *     the low nibble clear, which are a family with one member per
 *     platform rather than four named exceptions.
 *
 * Neither the engine nor these functions know which platforms exist. A
 * platform with no section of its own substitutes nothing, which is the
 * answer for every platform the install has not been told about --
 * including the one the game runs as by default. */
unsigned SET_ul_TextureKey(int platform, unsigned key);
int SET_i_TextureVariant(int platform);
