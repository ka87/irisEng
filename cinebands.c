#include "cinebands.h"

#include <string.h>

/* The engine's own switch, the tweak that overrides it, and how much
   of the screen one band covers.
 *
 * The first and the third were in the Direct3D renderer's files --
 * the switch in the after-effects, the height in the renderer -- and
 * both are the engine's: the switch is set by a script, the height is
 * a constant about the picture, and both renderers read them. They
 * are here now, with the one function that sets the switch.

   The tweak stays where the other tweaks are. */
extern int tweak_ae_nobands;

/* Whether a projection is built from the window's shape at all. Taken
   by name rather than by including the display settings, as the tweak
   above is: this file is arithmetic about the picture and is linked
   into a test that wants neither. */
extern int GDI_gi_Widescreen;

/* The shape at which the letterbox gives way to the zoom, as height
   over width. Sixteen to nine, written as the division it is. */
#define CIN_STRIP_YOVERX (9.0f / 16.0f)

/* On while a cutscene is playing, which is what confines the picture
   to the strip. Set to one at startup, as the engine has it. */
int CIN_Bands = 1;

/* Whether a script may change that. The two together are the
   engine's: a script asks for cutscene mode and gets it only where
   this says it may. */
int CIN_NoBands = 0;

/* How much of the screen's height one band covers. */
float CIN_gf_BandHeight = 0.10416666f;

void CIN_CutsceneMode(int on)
{
    if (CIN_NoBands)
        CIN_Bands = on ? 1 : 0;
}

/* How far past the strip the effects reach. */
static const float CBD_MARGIN = 0.020833334f;

int CIN_b_StripFill(float yOverX, float* zoom)
{
    float strip;

    if (zoom)
        *zoom = 1.0f;

    /* Only in place of a letterbox that would otherwise be drawn. */
    if (tweak_ae_nobands || !CIN_Bands)
        return 0;
    if (!GDI_gi_Widescreen)
        return 0;
    /* Height over width, so at least as wide as 16:9 means at most
       its ratio. A surface with no shape yet is not wide enough. */
    if (yOverX <= 0.0f || yOverX > CIN_STRIP_YOVERX)
        return 0;

    strip = 1.0f - 2.0f * CIN_gf_BandHeight;
    if (strip <= 0.0f)
        return 0;
    if (zoom)
        *zoom = 1.0f / strip;
    return 1;
}

void CIN_StripFillPoint(float* x, float* y, float centreX, float centreY,
                        float yOverX)
{
    float zoom;

    if (!CIN_b_StripFill(yOverX, &zoom))
        return;

    if (x)
        *x = centreX + (*x - centreX) * zoom;
    if (y)
        *y = centreY + (*y - centreY) * zoom;
}

void CIN_StripFillPointBack(float* x, float* y, float centreX, float centreY,
                            float yOverX)
{
    float zoom;

    if (!CIN_b_StripFill(yOverX, &zoom) || zoom <= 0.0f)
        return;

    if (x)
        *x = centreX + (*x - centreX) / zoom;
    if (y)
        *y = centreY + (*y - centreY) / zoom;
}

void CBD_Decide(tCbd_Bands* out, float yOverX)
{
    if (!out)
        return;

    memset(out, 0, sizeof(*out));
    out->bottom = 1.0f;
    out->reachBottom = 1.0f;

    if (tweak_ae_nobands || !CIN_Bands)
        return;
    /* Wide enough, and the picture is zoomed into the strip rather
       than banded down to it. */
    if (CIN_b_StripFill(yOverX, NULL))
        return;

    out->b_on = 1;
    out->top = CIN_gf_BandHeight;
    out->bottom = 1.0f - CIN_gf_BandHeight;
    out->reachTop = out->top > CBD_MARGIN ? out->top - CBD_MARGIN : 0.0f;
    out->reachBottom = out->bottom + CBD_MARGIN < 1.0f
                           ? out->bottom + CBD_MARGIN : 1.0f;
}
