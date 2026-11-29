/* A unit test for cinebands.c.
 *
 * The cutscene letterbox is two numbers and a gate, and the gate is
 * the part worth testing: it has two halves -- the engine's own switch
 * and the tweak that turns the whole thing off -- and dropping either
 * is invisible until a cutscene runs.
 *
 * The decision is also the one place both renderers are supposed to
 * agree. They do not share the code: the other renderer's copy is
 * spelled out in its after-effects, because calling this would remove
 * a call its differential test records. So the numbers here are the
 * ones that file has to match, and that is written down rather than
 * assumed.
 */

#include "../cinebands.h"

#include <stdio.h>
#include <string.h>

/* The switch and the band height belong to the module now and are
   declared by its header; only the tweak is still somebody else's. */
int   tweak_ae_nobands;

/* The module reads this now: without it a window's shape cannot
   decide anything. On for these cases, so that the shape passed in is
   what separates banded from zoomed. */
int   GDI_gi_Widescreen = 1;

/* Height over width, the engine's way round. The first is 4:3, which
   is not wide enough for the zoom; the second is exactly 16:9, which
   is; the third is wider still. */
#define YX_4_3   0.75f
#define YX_16_9  0.5625f
#define YX_21_9  (9.0f / 21.0f)

static long checks;
static long fails;

static void ok(int cond, const char* what)
{
    checks++;
    if (!cond)
    {
        printf("  FAIL %s\n", what);
        fails++;
    }
}

static void okF(float got, float want, const char* what)
{
    checks++;
    if (got != want)
    {
        printf("  FAIL %s: got %.9g, wanted %.9g\n", what, got, want);
        fails++;
    }
}

int main(void)
{
    tCbd_Bands b;

    /* The game's own value, which is what the other renderer's
       after-effects use too. */
    CIN_gf_BandHeight = 0.10416666f;

    printf("-- the gate\n");

    CIN_Bands = 0;
    tweak_ae_nobands = 0;
    CBD_Decide(&b, YX_4_3);
    ok(!b.b_on, "no letterbox when the engine has not asked for one");
    okF(b.top, 0.0f, "and the strip is the whole screen");
    okF(b.bottom, 1.0f, "top to bottom");
    okF(b.reachTop, 0.0f, "with the reach the same");
    okF(b.reachBottom, 1.0f, "both ends");

    CIN_Bands = 1;
    CBD_Decide(&b, YX_4_3);
    ok(b.b_on, "the engine's switch turns it on");

    tweak_ae_nobands = 1;
    CBD_Decide(&b, YX_4_3);
    ok(!b.b_on, "and the tweak turns it off again");
    okF(b.top, 0.0f, "giving the whole screen back");
    okF(b.bottom, 1.0f, "both ends");
    tweak_ae_nobands = 0;

    printf("-- the strip\n");

    CBD_Decide(&b, YX_4_3);
    okF(b.top, 0.10416666f, "the strip starts one band down");
    okF(b.bottom, 1.0f - 0.10416666f, "and ends one band up");
    ok(b.bottom > b.top, "which leaves something in between");

    /* The reach is wider than the strip at both ends, because a filter
       sampling across the edge needs something to sample. */
    ok(b.reachTop < b.top, "the reach starts above the strip");
    ok(b.reachBottom > b.bottom, "and ends below it");

    printf("-- the reach is clamped to the screen\n");

    /* A band narrower than the reach, which pushes both ends of the
       reach off the screen -- both, because a narrow band puts the top
       of the strip near nought and the bottom near one. Asking about
       the bottom with a *wide* band instead was the first draft's
       mistake: a wide band moves the bottom of the strip towards the
       middle, which is where the reach has the most room. */
    CIN_gf_BandHeight = 0.01f;
    CBD_Decide(&b, YX_4_3);
    okF(b.reachTop, 0.0f, "the reach stops at the top of the screen");
    okF(b.reachBottom, 1.0f, "and at the bottom");

    /* And a band with room either side is not clamped, so the clamps
       above are the clamps and not the arithmetic. */
    CIN_gf_BandHeight = 0.25f;
    CBD_Decide(&b, YX_4_3);
    ok(b.reachTop > 0.0f && b.reachBottom < 1.0f,
       "a band with room either side keeps its whole reach");

    /* A band of half the screen leaves no strip at all, which is a
       thing to answer rather than to divide by. */
    CIN_gf_BandHeight = 0.5f;
    CBD_Decide(&b, YX_4_3);
    ok(b.bottom <= b.top, "half a screen each way leaves no strip");

    printf("-- the switch a script asks for\n");

    /* CIN_CutsceneMode is what a script calls when a cutscene starts
       and stops, and it moved in here with the switch it sets. The
       gate is the whole of it: a script gets the switch only where
       CIN_NoBands says it may have it, and that is the half it would
       be easy to drop on the way. */
    CIN_NoBands = 0;
    CIN_Bands = 1;
    CIN_CutsceneMode(0);
    ok(CIN_Bands == 1, "a script cannot turn it off unless allowed to");
    CIN_CutsceneMode(1);
    ok(CIN_Bands == 1, "nor on, which is the same gate");

    CIN_NoBands = 1;
    CIN_CutsceneMode(0);
    ok(CIN_Bands == 0, "allowed, a script turns it off");
    CIN_CutsceneMode(1);
    ok(CIN_Bands == 1, "and on again");

    /* Any non-zero is on, which is what an int from a script is. */
    CIN_CutsceneMode(2);
    ok(CIN_Bands == 1, "any non-zero is on");
    CIN_NoBands = 0;

    printf("-- a window wide enough takes the zoom instead\n");

    CIN_Bands = 1;
    tweak_ae_nobands = 0;
    GDI_gi_Widescreen = 1;
    /* The section above leaves the band covering half the screen. */
    CIN_gf_BandHeight = 0.10416666f;

    {
        float zoom = -1.0f;
        float strip = 1.0f - 2.0f * CIN_gf_BandHeight;

        ok(!CIN_b_StripFill(YX_4_3, &zoom), "4:3 is not wide enough");
        okF(zoom, 1.0f, "so the zoom it writes is none");

        ok(CIN_b_StripFill(YX_16_9, &zoom), "16:9 is, exactly");
        okF(zoom, 1.0f / strip, "and the zoom fills the strip");

        /* The zoom is the strip's reciprocal and not a function of the
           window, which is the whole of the clamp: wider screens are
           zoomed the same and show more at the sides. */
        ok(CIN_b_StripFill(YX_21_9, &zoom), "and so is wider than 16:9");
        okF(zoom, 1.0f / strip, "with the same zoom, not a larger one");

        /* The band is 10.4166% top and bottom, so the strip is 79.17%
           of the height and the zoom that fills it is 1.263. Written
           out so a change to the band height has to come past it. */
        okF(zoom, 1.2631578f, "which is 1.263 at the game's band height");

        ok(!CIN_b_StripFill(0.0f, &zoom), "a surface with no shape is not wide");
        ok(!CIN_b_StripFill(-1.0f, &zoom), "nor is a nonsense one");

        /* The gate is the letterbox's own: no cutscene, nothing to
           reclaim, and zooming then would crop gameplay. */
        CIN_Bands = 0;
        ok(!CIN_b_StripFill(YX_16_9, &zoom), "outside a cutscene it does not apply");
        CIN_Bands = 1;
        tweak_ae_nobands = 1;
        ok(!CIN_b_StripFill(YX_16_9, &zoom),
           "nor when the tweak has turned the letterbox off");
        tweak_ae_nobands = 0;

        GDI_gi_Widescreen = 0;
        ok(!CIN_b_StripFill(YX_16_9, &zoom),
           "nor when the projection does not follow the window");
        GDI_gi_Widescreen = 1;

        /* And the bands give way to it, which is the point: the same
           shape that gets a zoom gets no letterbox. */
        CBD_Decide(&b, YX_16_9);
        ok(!b.b_on, "at 16:9 there is no letterbox");
        okF(b.top, 0.0f, "the strip is the whole screen");
        okF(b.bottom, 1.0f, "top to bottom");
        CBD_Decide(&b, YX_21_9);
        ok(!b.b_on, "nor wider than that");
        CBD_Decide(&b, YX_4_3);
        ok(b.b_on, "while 4:3 still gets one");
        okF(b.top, CIN_gf_BandHeight, "with the band where it was");

        /* A zero band height would make the zoom a division by nought.
           It cannot happen with the game's value, and the guard is
           cheaper than finding out. */
        CIN_gf_BandHeight = 0.5f;
        ok(!CIN_b_StripFill(YX_16_9, &zoom), "a band covering everything is declined");
        CIN_gf_BandHeight = 0.10416666f;
    }

    printf("-- a point in the un-zoomed frame, moved to follow the picture\n");

    {
        /* 1280x720: the middle at 640,360, and the band edges at
           0.10417 and 0.89583 of 720, which is 75 and 645. What the
           letterbox strip held has to arrive at the edges of the
           screen, so those two have to come out as 0 and 720. */
        float x;
        float y;

        x = 640.0f;
        y = 360.0f;
        CIN_StripFillPoint(&x, &y, 640.0f, 360.0f, YX_16_9);
        okF(x, 640.0f, "the middle does not move");
        okF(y, 360.0f, "in either axis");

        x = 640.0f;
        y = 75.0f;
        CIN_StripFillPoint(&x, &y, 640.0f, 360.0f, YX_16_9);
        okF(y, 0.0f, "the top band's edge reaches the top of the screen");

        x = 640.0f;
        y = 645.0f;
        CIN_StripFillPoint(&x, &y, 640.0f, 360.0f, YX_16_9);
        okF(y, 720.0f, "and the bottom band's edge the bottom");

        /* Across as well as down, by the same factor: a quarter of the
           width out from the middle becomes 1.2632 of that. */
        x = 320.0f;
        y = 360.0f;
        CIN_StripFillPoint(&x, &y, 640.0f, 360.0f, YX_16_9);
        okF(x, 640.0f - 320.0f * 1.2631578f, "across it moves out by the same zoom");

        /* 4:3 earns no zoom, so the point is where it was -- the one
           thing that keeps a window of the authored shape untouched. */
        x = 200.0f;
        y = 75.0f;
        CIN_StripFillPoint(&x, &y, 640.0f, 360.0f, YX_4_3);
        okF(x, 200.0f, "at 4:3 a point is left alone");
        okF(y, 75.0f, "in either axis");

        /* One axis at a time, for a caller that only has one. */
        y = 75.0f;
        CIN_StripFillPoint(NULL, &y, 640.0f, 360.0f, YX_16_9);
        okF(y, 0.0f, "down the screen on its own");
        x = 75.0f;
        CIN_StripFillPoint(&x, NULL, 640.0f, 360.0f, YX_16_9);
        okF(x, 640.0f - 565.0f * 1.2631578f, "and across on its own");

        /* And back out of the zoomed frame, which is what a reported
           position needs: the edges of the screen are where the band
           edges were, and the pair is the identity. */
        x = 640.0f;
        y = 0.0f;
        CIN_StripFillPointBack(&x, &y, 640.0f, 360.0f, YX_16_9);
        okF(y, 75.0f, "back the other way, the top of the screen is the band edge");

        x = 123.0f;
        y = 456.0f;
        CIN_StripFillPoint(&x, &y, 640.0f, 360.0f, YX_16_9);
        CIN_StripFillPointBack(&x, &y, 640.0f, 360.0f, YX_16_9);
        okF(x, 123.0f, "there and back leaves a point where it was");
        okF(y, 456.0f, "in either axis");

        x = 123.0f;
        y = 456.0f;
        CIN_StripFillPointBack(&x, &y, 640.0f, 360.0f, YX_4_3);
        okF(x, 123.0f, "and at 4:3 the way back is the identity too");
        okF(y, 456.0f, "in either axis");
    }

    printf("-- what it declines to do\n");
    CBD_Decide(NULL, YX_16_9);
    ok(1, "no output, no crash");
    CIN_StripFillPoint(NULL, NULL, 640.0f, 360.0f, YX_16_9);
    ok(1, "a point with neither axis is no crash either");

    printf("\n  %ld checks, %ld failure(s)\n", checks, fails);
    return fails ? 1 : 0;
}
