#pragma once

/* The cutscene letterbox, with no renderer in it.
 *
 * During a cutscene the picture is confined to a strip down the middle
 * of the screen and the rest is left black. The bands are not drawn:
 * the after-effects copy their finished frame back to the screen and,
 * when the letterbox is on, copy only the strip -- so the bands are
 * whatever the screen already held, which is black.
 *
 * Both renderers need the same two answers -- whether it is on, and
 * where the strip is -- and the gate has two parts, the engine's own
 * switch and the tweak that turns the whole thing off. Forgetting the
 * second is the easy mistake, which is why this is a function rather
 * than two globals read at each site.
 */

/* The engine's cutscene switch, whether a script may change it, and
   how much of the screen one band covers. Here rather than in a
   renderer's file: a script sets the first, the third is a constant
   about the picture, and both renderers read them. */
extern int   CIN_Bands;
extern int   CIN_NoBands;
extern float CIN_gf_BandHeight;

/* What a script asks for when a cutscene starts and stops. Honoured
   only while CIN_NoBands says it may be. */
void CIN_CutsceneMode(int on);

typedef struct sCbd_Bands
{
    int   b_on;

    /* The strip the picture is confined to, as fractions of the
       screen's height from the top. With the letterbox off these are
       0 and 1 -- the whole screen -- so a caller can use them without
       asking whether it is on. */
    float top;
    float bottom;

    /* The same strip widened by a margin and clamped to the screen.
       The effects reach a little past the strip so that a filter
       kernel sampling across the edge has something to sample; the
       copy itself uses the strip above. */
    float reachTop;
    float reachBottom;
} tCbd_Bands;

/* A window at least as wide as 16:9 does not get the letterbox. It
   gets the picture zoomed until the strip fills the screen instead,
   which is the same composition without the black.

   yOverX is the surface's height over its width, which is how the
   engine carries an aspect everywhere else -- so wider is smaller, and
   16:9 is 0.5625.

   The zoom is the strip's reciprocal and nothing else: it does not
   grow with the window. A screen wider than 16:9 is zoomed the same
   amount and simply shows more at the sides, which is what widescreen
   mode does anyway. Returns 0 and writes a zoom of 1 when it does not
   apply, so a caller can multiply by it unconditionally.

   It applies only where the letterbox would otherwise have been --
   during a cutscene, and not when the tweak has turned the whole
   thing off. Outside one there is no band to reclaim, and zooming
   then would crop gameplay that was never meant to be cropped. */
int CIN_b_StripFill(float yOverX, float* zoom);

/* Where the zoom above puts a point given in the surface's own pixels:
   out from the middle by the zoom, so that something laid out in the
   un-zoomed frame follows a picture that has been zoomed. The identity
   wherever the zoom does not apply, so every point can be handed
   through it.

   For the 2D work that reaches the screen through an unprojection
   rather than through a projection matrix: that pair cancels, so the
   place asked for is the place drawn, and this is where the zoom has
   to be asked for. What goes through the flat layer's own projection
   needs none of this -- the bounds there carry it. */
void CIN_StripFillPoint(float* x, float* y, float centreX, float centreY,
                        float yOverX);

/* The same point the other way: out of the zoomed frame and back into
   the one the 2D layer is laid out in.

   For what reports a screen position rather than consuming one. A
   projection through the camera's own factors already carries the
   zoom, and a caller that hands the answer to the 2D layer would have
   it applied a second time. */
void CIN_StripFillPointBack(float* x, float* y, float centreX, float centreY,
                            float yOverX);

/* Needs the surface's shape, because a window wide enough takes the
   zoom above instead of the bands and this is where the two are told
   apart. */
void CBD_Decide(tCbd_Bands* out, float yOverX);
