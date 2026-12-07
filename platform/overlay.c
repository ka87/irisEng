#include "overlay.h"
#include "../font.h"
#include "../gdi.h"
#include "../memory.h"
#include "../loadstat.h"
#include "../profiler.h"
#include "../time.h"
#include "../dbg.h"
#include "../version.h"
#include "inputbackend.h"
#include <stdio.h>
#include <string.h>

// Everything the overlay draws goes through these two: a quad batch of
// its own, so the profiler bars' batch is left alone, and the debug
// font the rasters code already creates.

#define OVL_MAXQUADS   512
#define OVL_CMDMAX     128

#define OVL_ROWHEIGHT  13
#define OVL_PANELMARGIN 8.0f
#define OVL_PANELY     60.0f
#define OVL_PANELW     320.0f
/* The backdrop is drawn in floats, so its width is one. The two
   columns inside it are pixels and ints, which is what the call that
   places text takes -- no cast at the call sites, and nothing for the
   warning sweep to find. */
#define OVL_PANELW_AE  215.0f
#define OVL_PANELW_MEM 250.0f
#define OVL_MEM_NUMX   112      /* where the figures line up */
#define OVL_MEM_SUBX   176      /* and the share beside them */
/* Half a second, which is what the pool panel samples at. Any faster
   and the figures move while they are being read; the allocator is not
   polled every frame on purpose. */
#define OVL_MEM_PERIOD 0.5f
#define OVL_AE_STATEX  118
#define OVL_AE_VALUEX  146

#define OVL_STAMPPAD   6.0f     /* inside the stamp's backdrop */
#define OVL_FIELDTOP   10.0f
#define OVL_FIELDPAD   6.0f     /* above and below the line of text */
#define OVL_RADIUS     8.0f
#define OVL_BORDER     2.0f
#define OVL_CORNERSEG  5

#define OVL_GREEN      0xFF40FF40
#define OVL_BACKDROP   0xB0000000
#define OVL_TEXT       0xFFFFFFFF
#define OVL_CARET      0xFF40FF40
/* an effect that is not running: there, but not shouting */
#define OVL_DIM        0xFF808080

static tGdi_Vertex ovl_verts[OVL_MAXQUADS * 6];
static int ovl_vertCount = 0;

// The font draws straight through its own sprite, so a string issued
// while quads are still batched would be painted over when the batch
// flushes. The strings are queued here and emitted after it.
#define OVL_MAXTEXT  192
#define OVL_TEXTLEN  96
typedef struct { int x, y; unsigned int color; int big; char s[OVL_TEXTLEN]; } tOvlText;
static tOvlText ovl_text[OVL_MAXTEXT];
static int ovl_textCount = 0;

static int  ovl_cmdActive = 0;
static char ovl_cmdText[OVL_CMDMAX];
static int  ovl_cmdLen = 0;
static int  ovl_caretTick = 0;

// ---------------------------------------------------------------- shapes

static void OVL_l_Quad(unsigned int color, float x, float y, float w, float h)
{
    tGdi_Vertex* q;
    float right;
    float bottom;
    int i;

    if (ovl_vertCount + 6 > OVL_MAXQUADS * 6 || w <= 0.0f || h <= 0.0f)
        return;

    q = &ovl_verts[ovl_vertCount];
    right = x + w;
    bottom = y + h;

    q[0].pos.x = x;      q[0].pos.y = y;
    q[1].pos.x = right;  q[1].pos.y = y;
    q[2].pos.x = x;      q[2].pos.y = bottom;
    q[3].pos.x = x;      q[3].pos.y = bottom;
    q[4].pos.x = right;  q[4].pos.y = y;
    q[5].pos.x = right;  q[5].pos.y = bottom;
    for (i = 0; i < 6; i++)
    {
        q[i].pos.z = 0.0f;
        q[i].color = (int)color;
    }
    ovl_vertCount += 6;
}

// A rounded rectangle, filled, as a centre block plus the two side
// blocks plus one horizontal strip per corner step. The steps come
// from the circle equation, so there is nothing to load.
static void OVL_l_RoundRectFill(unsigned int color, float x, float y,
                                float w, float h, float r)
{
    float step;
    float dy;
    float inset;
    int i;

    if (r * 2.0f > w) r = w * 0.5f;
    if (r * 2.0f > h) r = h * 0.5f;
    if (r < 1.0f)
    {
        OVL_l_Quad(color, x, y, w, h);
        return;
    }

    OVL_l_Quad(color, x, y + r, w, h - 2.0f * r);

    step = r / (float)OVL_CORNERSEG;
    for (i = 0; i < OVL_CORNERSEG; i++)
    {
        dy = r - ((float)i + 0.5f) * step;
        inset = r - (float)sqrt((double)(r * r - dy * dy));
        OVL_l_Quad(color, x + inset, y + (float)i * step,
                   w - 2.0f * inset, step);
        OVL_l_Quad(color, x + inset, y + h - (float)(i + 1) * step,
                   w - 2.0f * inset, step);
    }
}

// The outline is the fill minus a smaller fill, which keeps the corner
// maths in one place and needs no line primitive.
static void OVL_l_RoundRectOutline(unsigned int color, unsigned int inner,
                                   float x, float y, float w, float h,
                                   float r, float t)
{
    OVL_l_RoundRectFill(color, x, y, w, h, r);
    OVL_l_RoundRectFill(inner, x + t, y + t, w - 2.0f * t, h - 2.0f * t,
                        r - t > 1.0f ? r - t : 1.0f);
}

// The panel keeps the small rasters font, which is what its column
// positions were laid out for; the command line takes the overlay's
// own, which is larger and scaled to the viewport.
static void OVL_l_QueueText(const char* s, int x, int y, unsigned int color, int big)
{
    tOvlText* t;

    if (ovl_textCount >= OVL_MAXTEXT || !s)
        return;
    t = &ovl_text[ovl_textCount++];
    t->x = x;
    t->y = y;
    t->color = color;
    t->big = big;
    strncpy(t->s, s, OVL_TEXTLEN - 1);
    t->s[OVL_TEXTLEN - 1] = 0;
}

static void OVL_l_Text(const char* s, int x, int y, unsigned int color)
{
    OVL_l_QueueText(s, x, y, color, 0);
}

static void OVL_l_BigText(const char* s, int x, int y, unsigned int color)
{
    OVL_l_QueueText(s, x, y, color, 1);
}

static void OVL_l_FlushText(void)
{
    int i;

    for (i = 0; i < ovl_textCount; i++)
    {
        if (ovl_text[i].big)
            FNT_DrawText(FNT_OVERLAY, ovl_text[i].s, ovl_text[i].x,
                         ovl_text[i].y, ovl_text[i].color);
        else
            FNT_DrawText(FNT_RASTERS, ovl_text[i].s, ovl_text[i].x,
                         ovl_text[i].y, ovl_text[i].color);
    }
    ovl_textCount = 0;
}

// ------------------------------------------------------------ the panel

// The panel sits against the right edge, so its left is a runtime
// value rather than a constant; at a viewport narrower than the panel
// it falls back to the left edge rather than going off-screen.
// Which side the panel being drawn sits on. The rasters have always
// been on the right; the after-effects go on the left so the two can
// be up together.
static int ovl_panelLeft = 0;

/* Where the panel being drawn starts. The rasters and the
   after-effects both begin at OVL_PANELY; the pool panel goes below
   whichever of them is on its side. */
static float ovl_panelTop = OVL_PANELY;

static float OVL_l_PanelX(void)
{
    float x;
    int   w = 0;
    int   h = 0;

    if (ovl_panelLeft)
        return OVL_PANELMARGIN;
    gpst_DX_stDD->GetDrawingSize(&w, &h);
    x = (float)w - OVL_PANELW - OVL_PANELMARGIN;
    if (x < OVL_PANELMARGIN)
        x = OVL_PANELMARGIN;
    return x;
}

// Panel-local coordinates, so the rows below keep the column positions
// the rasters window used.
static void OVL_l_PanelText(const char* s, int x, int y, unsigned int color)
{
    OVL_l_Text(s, (int)OVL_l_PanelX() + x, (int)ovl_panelTop + y, color);
}

// One raster, drawn the way the window drew it: a subgroup heading when
// this is the first of its subgroup, the module name, and the value in
// whichever of the five forms the raster carries. The default form is a
// time, and reading it clears the accumulator, so this walk is what
// advances the raster from one frame to the next.
static int OVL_l_RasterRow(int y, profilerRasterStructElem* raster, int withSubgroup)
{
    char text[512];
    int ticks;
    int x;
    int lineY;

    x = 10;
    lineY = y;
    if (PRO_CurrSubgroup)
    {
        OVL_l_PanelText(raster->module, 10, y, OVL_TEXT);
    }
    else
    {
        if (withSubgroup)
        {
            OVL_l_PanelText(raster->subgroup, 10, y, OVL_GREEN);
            if (!PRO_CurrRaster)
                lineY = y + OVL_ROWHEIGHT;
        }
        x = 20;
        if (PRO_CurrRaster)
            x = 80;
        OVL_l_PanelText(raster->module, x, lineY, OVL_TEXT);
    }

    switch (raster->kind)
    {
    case 1:
        /* A count, and read as the number rather than as the slot's
           bits: every writer in the engine stores it through
           valueFloat, so the bits of a count of one are 0x3F800000 and
           would show as 1065353216. */
        sprintf(text, "%d", (int)raster->valueFloat);
        break;
    case 2:
        strncpy(text, raster->valueText, sizeof(text) - 1);
        text[sizeof(text) - 1] = 0;
        break;
    case 3:
        return lineY + OVL_ROWHEIGHT;
    case 4:
        sprintf(text, "%.5f", raster->valueFloat);
        break;
    default:
        ticks = raster->sumTime;
        if (ticks)
        {
            raster->lastSumTime = ticks;
            raster->sumTime = 0;
        }
        else
        {
            ticks = raster->lastSumTime;
        }
        sprintf(text, "%.3f",
                gfDBGRasterSetTo60 * ((double)ticks / (double)TIM_gul_TicksPerSecond));
        break;
    }
    OVL_l_PanelText(text, x + 150, lineY, OVL_TEXT);
    raster->pending = 0;
    return lineY + OVL_ROWHEIGHT;
}

// Whether the raster list is a list and not a ring.
//
// The detail walk follows prev three times over, so a ring makes every
// one of those loops run forever and the game stops with nothing on
// screen to say why -- which is exactly what happened.
//
// The cause is always the same: a raster registered twice. PRO_RasterAdd
// memsets what it is given and links it as the head, so an element that
// is already in the chain ends up with its prev pointing at itself, or
// forward into the chain. Two of the ray builtins shared a raster
// behind two separate flags and did just that.
//
// Tortoise and hare, so this cannot loop either. A line on the panel is
// a better answer than a frozen game, and it names the fault rather
// than hiding it: the walk below would otherwise be the thing that
// looks broken.
static int OVL_l_b_RasterListIsSane(void)
{
    profilerRasterStructElem* slow = DBG_profiler_first_raster;
    profilerRasterStructElem* fast = DBG_profiler_first_raster;

    while (fast && fast->prev)
    {
        slow = slow->prev;
        fast = fast->prev->prev;
        if (slow == fast)
            return 0;
    }
    return 1;
}

// The detail page: the same group, subgroup and module walk the window
// did, with the rows going to the overlay instead of a device context.
static int OVL_l_RastersDetail(void)
{
    profilerRasterStructElem* start;
    profilerRasterStructElem* head;
    profilerRasterStructElem* scan;
    int displayed;
    int isSubgroupHead;
    int y;

    y = 24;
    if (!PRO_FirstRasterPtr)
        return y;
    if (!OVL_l_b_RasterListIsSane())
    {
        OVL_l_PanelText("raster list is a ring: one was registered twice",
                        10, y, OVL_TEXT);
        return y + OVL_ROWHEIGHT;
    }
    displayed = 0;
    for (start = DBG_profiler_first_raster; start; start = start->prev)
    {
        if (start->pending && !strcasecmp(start->group, PRO_FirstRasterPtr->group))
        {
            for (head = start; head; head = head->prev)
            {
                if (!head->pending
                    || strcasecmp(head->group, PRO_FirstRasterPtr->group)
                    || PRO_CurrSubgroup
                       && strcasecmp(head->subgroup, PRO_CurrSubgroup->subgroup))
                {
                    continue;
                }
                for (scan = head; scan; scan = scan->prev)
                {
                    if (!scan->pending
                        || strcasecmp(scan->group, PRO_FirstRasterPtr->group)
                        || strcasecmp(scan->subgroup, head->subgroup))
                    {
                        continue;
                    }
                    if (PRO_CurrRaster && strcasecmp(scan->module, PRO_CurrRaster->module))
                        continue;
                    isSubgroupHead = PRO_CurrRaster != NULL || scan == head;
                    y = OVL_l_RasterRow(y, scan, isSubgroupHead);
                    if (PRO_CurrRaster)
                    {
                        displayed = 1;
                        break;
                    }
                }
                if (displayed)
                    break;
            }
            if (displayed)
                return y;
        }
        start->pending = 1;
    }
    return y;
}

// The first page: the frame time and the tick delta, both scaled the
// way the window scaled them.
static int OVL_l_RastersSummary(void)
{
    char text[64];

    sprintf(text, "%f", gfDBGRasterSetTo60 * TIM_gf_dt);
    OVL_l_PanelText(text, 10, 24, OVL_TEXT);
    sprintf(text, "%f", TIM_dtTicks * gfDBGRasterSetTo60);
    OVL_l_PanelText(text, 10, 44, OVL_TEXT);
    return 60;
}

// The group the detail page is to show after this one: the next raster
// walking back through the list whose group name differs, or NULL once
// the list runs out.
//
// The detail walk filters everything by PRO_FirstRasterPtr->group, so
// that pointer is which page is up, and moving it to the next group is
// what turns the page.
static profilerRasterStructElem* OVL_l_pst_NextRasterGroup(void)
{
    profilerRasterStructElem* scan;

    if (!PRO_FirstRasterPtr)
        return DBG_profiler_first_raster;

    for (scan = PRO_FirstRasterPtr->prev; scan; scan = scan->prev)
    {
        if (!scan->group || !PRO_FirstRasterPtr->group)
            continue;
        if (strcasecmp(scan->group, PRO_FirstRasterPtr->group))
            return scan;
    }
    return NULL;
}

// F1 steps the panel through its views and then off again: nothing,
// the summary, then one detail page per group of rasters, then nothing.
//
// It used to alternate between the summary and *one* detail page --
// whichever group the newest raster belonged to -- because nothing
// moved PRO_FirstRasterPtr off the head of the list, and the detail
// walk shows the group that pointer names and no other. The groups the
// engine registers ("Display Bench", "Display Rasters", "Trame Loop")
// were there the whole time with no way to reach them.
//
// A raster that was drilled into with F4 does not survive a step, and
// neither does a chosen subgroup: a new page is a new walk.
void OVL_RastersCycleView(void)
{
    if (!PRO_rasterWindowIsOn)
    {
        /* On, at the summary. */
        PRO_rasterWindowIsOn = 1;
        PRO_rasterDetailPage = 0;
        PRO_FirstRasterPtr = DBG_profiler_first_raster;
    }
    else if (!PRO_rasterDetailPage)
    {
        /* The first detail page, which is the group the newest raster
           belongs to. */
        PRO_rasterDetailPage = 1;
        PRO_FirstRasterPtr = DBG_profiler_first_raster;
    }
    else
    {
        /* The next group, and off again when there is none left. */
        profilerRasterStructElem* next = OVL_l_pst_NextRasterGroup();

        if (next)
        {
            PRO_FirstRasterPtr = next;
        }
        else
        {
            PRO_rasterWindowIsOn = 0;
            PRO_rasterDetailPage = 0;
            PRO_FirstRasterPtr = DBG_profiler_first_raster;
        }
    }
    PRO_CurrSubgroup = NULL;
    PRO_CurrRaster = NULL;
}

// ------------------------------------------------------- command field

int OVL_b_CommandActive(void)
{
    return ovl_cmdActive;
}

void OVL_CommandShow(void)
{
    ovl_cmdActive = 1;
    ovl_cmdLen = 0;
    ovl_cmdText[0] = 0;
    ovl_caretTick = 0;
}

void OVL_CommandHide(void)
{
    ovl_cmdActive = 0;
    ovl_cmdLen = 0;
    ovl_cmdText[0] = 0;
}

/* A character typed into the field, whoever delivered it. The window
   is SDL's, so what arrives is an SDL text or key event rather than a
   Windows message; this is what both of those come down to, and it is
   what the field was always doing with a WM_CHAR. */
int OVL_b_CommandChar(int ch)
{
    unsigned int wParam = (unsigned int)ch;

    if (!ovl_cmdActive)
        return 0;

    {
        if (wParam == '\r' || wParam == '\n')
        {
            // Enter runs the line, puts the field away and takes the
            // keyboard and mouse back for the game.
            pcINO_RunTweakCommand(ovl_cmdText);
            OVL_CommandHide();
            pcINO_mouse_and_keyb_acquire();
            return 1;
        }
        if (wParam == '\b')
        {
            if (ovl_cmdLen > 0)
                ovl_cmdText[--ovl_cmdLen] = 0;
            return 1;
        }
        if (wParam == 27)                       // escape: abandon the line
        {
            OVL_CommandHide();
            pcINO_mouse_and_keyb_acquire();
            return 1;
        }
        if (wParam >= 32 && wParam < 127 && ovl_cmdLen < OVL_CMDMAX - 1)
        {
            ovl_cmdText[ovl_cmdLen++] = (char)wParam;
            ovl_cmdText[ovl_cmdLen] = 0;
        }
        return 1;
    }
}

static void OVL_l_CommandField(void)
{
    float viewWidth;
    float x;
    float w;
    float fieldH;
    float textTop;
    int fontH;
    int caretX;
    int drawW = 0;
    int drawH = 0;
    char line[OVL_CMDMAX + 4];

    gpst_DX_stDD->GetDrawingSize(&drawW, &drawH);
    viewWidth = (float)drawW;
    w = viewWidth - 2.0f * OVL_FIELDTOP;
    x = OVL_FIELDTOP;

    // The box is as tall as the line of text it holds, so it follows
    // the font rather than the font having to fit a fixed box.
    fontH = FNT_i_Height(FNT_OVERLAY);
    fieldH = (float)fontH + 2.0f * OVL_FIELDPAD;
    textTop = OVL_FIELDTOP + OVL_FIELDPAD;

    OVL_l_RoundRectOutline(OVL_GREEN, OVL_BACKDROP, x, OVL_FIELDTOP, w,
                           fieldH, OVL_RADIUS, OVL_BORDER);

    sprintf(line, "> %s", ovl_cmdText);
    OVL_l_BigText(line, (int)x + 8, (int)textTop, OVL_TEXT);

    // The caret goes where the text actually ends. Measuring the
    // string is the only way to put it there: an estimate per
    // character drifts further from the text with every one typed,
    // and the face is proportional, so no single width is right.
    caretX = (int)x + 8 + FNT_i_TextWidth(FNT_OVERLAY, line);

    ovl_caretTick++;
    if (((ovl_caretTick / 20) & 1) == 0)
    {
        OVL_l_Quad(OVL_CARET, (float)caretX + 1.0f, textTop,
                   2.0f, (float)fontH);
    }
}

// ------------------------------------------------------------- the pass


// ---------------------------------------------------------------- the
// after-effects, and which of them are running
//
// The engine keeps them in one word, PC_AE_MASTER, a bit to an effect,
// and both renderers read that same word -- so this list says what is
// running whichever renderer is drawing it.
//
// The names are what the chain does with each bit rather than what the
// engine's own getter calls it, and the two disagree once: the getter
// names bit 0 "colorbalance", and the bit runs the grayscale pass.
// Colour balance is one of the two effects below that have no bit at
// all -- they run when their parameter is away from a half -- so
// naming this one after the getter would have put the same name on two
// different rows, one of which never runs for that reason.

typedef struct sOvlEffect
{
    const char*  name;
    unsigned int bit;        /* 0 for the two with no bit of their own */
    int          id;         /* what the parameter getters call it */
    int          hasValue;   /* whether the value getter answers for it */
} tOvlEffect;

/* The id is the effect number the engine's getters take, and it is not
   the bit's position: AEM_i_OnOff and AEM_f_Param
   are two switches over the same ids, and some ids appear in only one
   of them. So a row's value comes from the value getter by id, and the
   rows that getter has no case for are marked as having none rather
   than printing the zero it returns for anything it does not know.

   The last two have no bit at all: they run when their parameter is
   away from a half, and their ids are in the value getter only. */
static const tOvlEffect ovl_effects[] = {
    { "depth blur",      0x0008u,  0, 1 },
    { "depth blur near", 0x1000u, 14, 1 },
    { "motion blur",     0x0010u,  1, 1 },
    { "screen blur",     0x0020u,  2, 1 },
    { "full aa blur",    0x2000u, 10, 0 },
    { "emboss",          0x0040u,  3, 0 },
    { "motion smooth",   0x0080u,  4, 0 },
    { "zoom smooth",     0x0400u,  5, 1 },
    { "zoom smooth 2",   0x8000u,  6, 1 },
    { "remanence",       0x0800u,  7, 1 },
    { "hue",             0x0004u, 12, 1 },
    { "grayscale",       0x0001u, 11, 1 },
    { "fade",            0x40000u, 15, 0 },
    { "brightness",      0u,       8, 1 },
    { "contrast",        0u,       9, 1 }
};

#define OVL_EFFECTNUM ((int)(sizeof(ovl_effects) / sizeof(ovl_effects[0])))

// A row's state: the bit where it has one, and otherwise its parameter
// being away from the half that means "leave the picture alone", which
// is how the chain itself tests those two.
static int OVL_l_b_EffectOn(const tOvlEffect* e)
{
    if (e->bit != 0u)
        return (PC_AE_MASTER & (int)e->bit) != 0;
    if (e->id == 8)
        return brightnessParam != 0.5f;
    if (e->id == 9)
        return colorBalanceParam1 != 0.5f;
    return 0;
}

static int OVL_l_EffectRows(void)
{
    char value[32];
    int  y = 24;
    int  i;
    int  on;

    for (i = 0; i < OVL_EFFECTNUM; i++)
    {
        const tOvlEffect* e = &ovl_effects[i];

        on = OVL_l_b_EffectOn(e);
        OVL_l_PanelText(e->name, 10, y, on ? OVL_GREEN : OVL_DIM);
        OVL_l_PanelText(on ? "on" : "-", OVL_AE_STATEX, y,
                        on ? OVL_GREEN : OVL_DIM);
        // The value only while it is running: off, the parameter is
        // whatever it was left at and says nothing about the frame.
        if (on && e->hasValue)
        {
            sprintf(value, "%.3f", AEM_f_Param(e->id, 0));
            OVL_l_PanelText(value, OVL_AE_VALUEX, y, OVL_GREEN);
        }
        y += OVL_ROWHEIGHT;
    }


    return y;
}

// Down the left, so it does not fight the rasters panel on the right.
// Returns the screen Y just under the panel, so a second panel on the
// same side can be placed without measuring it again.
static float OVL_l_AfterEffects(void)
{
    int bottom;

    ovl_panelLeft = 1;
    ovl_panelTop = OVL_PANELY;
    bottom = OVL_l_EffectRows();
    OVL_l_PanelText("After-effects", 10, 6, OVL_GREEN);
    OVL_l_RoundRectFill(OVL_BACKDROP, OVL_l_PanelX(), ovl_panelTop,
                        OVL_PANELW_AE, (float)bottom + 2.0f, OVL_RADIUS);
    ovl_panelLeft = 0;
    return ovl_panelTop + (float)bottom + 2.0f;
}

// ------------------------------------------------------------ the pool

/* What the allocator says, sampled rather than read every frame: the
   snapshot is kept here and refreshed when OVL_MEM_PERIOD has gone by
   on the true clock, not on the frame delta, so a paused or stalled
   frame does not freeze the figures with it. */
static memPoolStat ovl_mem;
static int   ovl_memHave = 0;
static float ovl_memAt = 0.0f;

static void OVL_l_MemPoll(void)
{
    float now = TIM_f_Clock_TrueRead();

    if (ovl_memHave && now - ovl_memAt < OVL_MEM_PERIOD && now >= ovl_memAt)
        return;
    MEM_GetPoolStat(&ovl_mem);
    ovl_memAt = now;
    ovl_memHave = 1;
}

/* Bytes as something readable. The pool is megabytes and a band's
   holes can be a few hundred bytes, so one unit for both is useless. */
static void OVL_l_Bytes(char* out, size_t cap, unsigned int bytes)
{
    if (bytes >= 1024u * 1024u)
        snprintf(out, cap, "%.2f MB", (double)bytes / (1024.0 * 1024.0));
    else if (bytes >= 1024u)
        snprintf(out, cap, "%.1f KB", (double)bytes / 1024.0);
    else
        snprintf(out, cap, "%u B", bytes);
}

static int OVL_l_MemRow(int y, const char* label, unsigned int bytes,
                        unsigned int ofTotal, unsigned int color)
{
    char text[32];

    OVL_l_PanelText(label, 10, y, color);
    OVL_l_Bytes(text, sizeof(text), bytes);
    OVL_l_PanelText(text, OVL_MEM_NUMX, y, color);
    if (ofTotal)
    {
        snprintf(text, sizeof(text), "%u%%",
                 (unsigned int)((double)bytes * 100.0 / (double)ofTotal + 0.5));
        OVL_l_PanelText(text, OVL_MEM_SUBX, y, OVL_DIM);
    }
    return y + OVL_ROWHEIGHT;
}

/* What the loader has read, by kind. These only ever go up -- nothing
   subtracts when a world is torn down -- so the heading says loaded
   rather than held, and the figures are for the run and not for the
   moment.

   A kind that has read nothing gets no row, as with the bands above:
   twenty rows of zero say nothing, and which kind is eating the pool
   is the whole question. The total is of the rows, so it is the same
   question asked once. */
static int OVL_l_LoadedRows(int y)
{
    tLoaFileTypeStat stat[LOA_FILETYPE_COUNT];
    char             text[32];
    unsigned long    total = 0;
    int              num;
    int              i;
    int              shown = 0;

    num = LOA_i_FileTypeStat(stat, LOA_FILETYPE_COUNT);
    for (i = 0; i < num; i++)
        total += stat[i].bytes;
    if (!total)
        return y;

    y += 4;
    OVL_l_PanelText("loaded, by kind", 10, y, OVL_GREEN);
    y += OVL_ROWHEIGHT;
    for (i = 0; i < num; i++)
    {
        if (!stat[i].bytes)
            continue;
        OVL_l_PanelText(stat[i].label, 10, y, OVL_TEXT);
        OVL_l_Bytes(text, sizeof(text), (unsigned int)stat[i].bytes);
        OVL_l_PanelText(text, OVL_MEM_NUMX, y, OVL_TEXT);
        snprintf(text, sizeof(text), "%u%%",
                 (unsigned int)((double)stat[i].bytes * 100.0
                                / (double)total + 0.5));
        OVL_l_PanelText(text, OVL_MEM_SUBX, y, OVL_DIM);
        y += OVL_ROWHEIGHT;
        shown++;
    }
    if (shown > 1)
    {
        OVL_l_PanelText("read in all", 10, y, OVL_TEXT);
        OVL_l_Bytes(text, sizeof(text), (unsigned int)total);
        OVL_l_PanelText(text, OVL_MEM_NUMX, y, OVL_TEXT);
        y += OVL_ROWHEIGHT;
    }
    return y;
}

static int OVL_l_MemRows(void)
{
    char text[48];
    unsigned int i;
    int y = 24;
    int shown = 0;

    y = OVL_l_MemRow(y, "pool", ovl_mem.poolSize, 0, OVL_TEXT);
    y = OVL_l_MemRow(y, "handed out", ovl_mem.handedOut, ovl_mem.poolSize, OVL_TEXT);
    y = OVL_l_MemRow(y, "engine", ovl_mem.byEngine, ovl_mem.poolSize, OVL_TEXT);
    y = OVL_l_MemRow(y, "textures", ovl_mem.byTextures, ovl_mem.poolSize, OVL_TEXT);
    y = OVL_l_MemRow(y, "total used", ovl_mem.total, ovl_mem.poolSize, OVL_TEXT);

    OVL_l_PanelText("free holes", 10, y, OVL_TEXT);
    OVL_l_Bytes(text, sizeof(text), ovl_mem.holeBytes);
    OVL_l_PanelText(text, OVL_MEM_NUMX, y, OVL_TEXT);
    snprintf(text, sizeof(text), "x%u", ovl_mem.holes);
    OVL_l_PanelText(text, OVL_MEM_SUBX, y, OVL_DIM);
    y += OVL_ROWHEIGHT;

    /* One line per band of size classes, and only where something is
       free in it -- eighteen empty rows say nothing, and which band is
       holding the holes is the whole question. */
    y += 4;
    OVL_l_PanelText("by size class", 10, y, OVL_GREEN);
    y += OVL_ROWHEIGHT;
    for (i = 0; i < MEM_STAT_BANDS; i++)
    {
        const memPoolBandStat* b = &ovl_mem.bands[i];

        if (!b->holes)
            continue;
        snprintf(text, sizeof(text), "%u-%u", b->smallest, b->largest);
        OVL_l_PanelText(text, 10, y, OVL_TEXT);
        OVL_l_Bytes(text, sizeof(text), b->holeBytes);
        OVL_l_PanelText(text, OVL_MEM_NUMX, y, OVL_TEXT);
        snprintf(text, sizeof(text), "x%u", b->holes);
        OVL_l_PanelText(text, OVL_MEM_SUBX, y, OVL_DIM);
        y += OVL_ROWHEIGHT;
        shown++;
    }
    if (!shown)
    {
        OVL_l_PanelText("none free", 10, y, OVL_DIM);
        y += OVL_ROWHEIGHT;
    }

    y = OVL_l_LoadedRows(y);
    return y;
}

static void OVL_l_MemStat(float top)
{
    int bottom;

    OVL_l_MemPoll();
    ovl_panelLeft = 1;
    ovl_panelTop = top;
    bottom = OVL_l_MemRows();
    OVL_l_PanelText("Memory pool", 10, 6, OVL_GREEN);
    OVL_l_RoundRectFill(OVL_BACKDROP, OVL_l_PanelX(), ovl_panelTop,
                        OVL_PANELW_MEM, (float)bottom + 2.0f, OVL_RADIUS);
    ovl_panelLeft = 0;
    ovl_panelTop = OVL_PANELY;
}

// ------------------------------------------------------ the corner stamp

// What is running, in the corner the panels leave alone: the engine's
// version, the architecture it was built for, and which renderer is
// drawing. It comes up with the command field and goes away with it.
//
// The line is measured and then placed against the bottom right,
// rather than placed and hoped for, because none of the three parts
// has a fixed width. It takes the field's font and the field's margin
// too, so the two sit on the same edge and look like one overlay.
/* One line in that corner, backdrop and all. Split out because the
   passing notice goes in the same place and has to look the same: one
   placement, one backdrop, one font, so the two cannot drift apart
   into looking like two different overlays. */
static void OVL_l_CornerLine(const char* line, unsigned int color,
                             unsigned int backdrop)
{
    float x;
    float y;
    int   fontH;
    int   textW;
    int   drawW = 0;
    int   drawH = 0;

    gpst_DX_stDD->GetDrawingSize(&drawW, &drawH);
    fontH = FNT_i_Height(FNT_OVERLAY);
    textW = FNT_i_TextWidth(FNT_OVERLAY, line);

    x = (float)drawW - (float)textW - OVL_FIELDTOP - OVL_STAMPPAD;
    y = (float)drawH - (float)fontH - OVL_FIELDTOP - OVL_STAMPPAD;
    if (x < OVL_FIELDTOP + OVL_STAMPPAD)
        x = OVL_FIELDTOP + OVL_STAMPPAD;

    OVL_l_RoundRectFill(backdrop, x - OVL_STAMPPAD, y - OVL_STAMPPAD,
                        (float)textW + 2.0f * OVL_STAMPPAD,
                        (float)fontH + 2.0f * OVL_STAMPPAD, OVL_RADIUS);
    OVL_l_BigText(line, (int)x, (int)y, color);
}

static void OVL_l_CornerStamp(void)
{
    const char* renderer;
    char        line[OVL_TEXTLEN];

    renderer = gpst_DX_stDD->sz_Name ? gpst_DX_stDD->sz_Name()
                                     : "unknown renderer";
    sprintf(line, "IRISEng %s  %s  %.32s", IRISENG_VERSION_STRING,
            IRISENG_ARCH, renderer);

    OVL_l_CornerLine(line, OVL_DIM, OVL_BACKDROP);
}

// ------------------------------------------------- the passing notice

/* A line that comes up in the corner, says one thing and goes: a pad
   plugged in or pulled out, for now.
 *
 * It is drawn through the same call the version stamp is, so it keeps
 * that corner, that backdrop and that font without being told.
 *
 * The time it goes away at is kept, rather than a countdown, so it
 * does not matter how often this is drawn, and the clock is the real
 * one because a notice about a cable should run down while the game is
 * paused as well. A new notice replaces whatever is there and starts
 * the wait again, however far through the old one was. */
#define OVL_NOTICE_HOLD 2.0f
#define OVL_NOTICE_FADE 0.5f

static char  ovl_noticeText[OVL_TEXTLEN];
static float ovl_noticeUntil = 0.0f;

void OVL_Notice(const char* text)
{
    if (!text || !*text)
        return;
    strncpy(ovl_noticeText, text, OVL_TEXTLEN - 1);
    ovl_noticeText[OVL_TEXTLEN - 1] = 0;
    ovl_noticeUntil = TIM_f_Clock_TrueRead() + OVL_NOTICE_HOLD + OVL_NOTICE_FADE;
}

/* How long the notice has left, and zero once it has none. */
static float OVL_l_f_NoticeLeft(void)
{
    float left;

    if (ovl_noticeUntil <= 0.0f)
        return 0.0f;
    left = ovl_noticeUntil - TIM_f_Clock_TrueRead();
    if (left <= 0.0f)
    {
        ovl_noticeUntil = 0.0f;
        return 0.0f;
    }
    return left;
}

/* The same colour at a fraction of its opacity. Only the alpha moves,
   so a backdrop fading out is still the backdrop. */
static unsigned int OVL_l_ui_Faded(unsigned int color, float f)
{
    unsigned int a;

    a = (unsigned int)((float)((color >> 24) & 0xFFu) * f + 0.5f);
    return (a << 24) | (color & 0x00FFFFFFu);
}

static void OVL_l_Notice(float left)
{
    float f = 1.0f;

    if (left < OVL_NOTICE_FADE)
        f = left / OVL_NOTICE_FADE;
    OVL_l_CornerLine(ovl_noticeText, OVL_l_ui_Faded(OVL_DIM, f),
                     OVL_l_ui_Faded(OVL_BACKDROP, f));
}

void OVL_Draw(void)
{
    float height;
    int rastersOn;
    int bottom;
    float leftTop;
    float noticeLeft;
    int drawW = 0;
    int drawH = 0;

    if (!gpst_DX_stDD || !gpst_DX_stDD->b_Ready())
        return;
    rastersOn = PRO_rasterDetailPage || PRO_rasterWindowIsOn;
    /* The notice brings the overlay up on its own: it is the one thing
       here the player did not ask to see. */
    noticeLeft = OVL_l_f_NoticeLeft();
    if (!rastersOn && !ovl_cmdActive && !tweak_ae_view && !tweak_memstat
        && noticeLeft <= 0.0f)
        return;

    gpst_DX_stDD->GetDrawingSize(&drawW, &drawH);
    ovl_vertCount = 0;
    ovl_textCount = 0;

    gpst_DX_stDD->OverlayBegin();

    if (rastersOn)
    {
        // The rows are queued before the backdrop is emitted, so the
        // backdrop can be sized to what the walk actually produced.
        bottom = PRO_rasterDetailPage ? OVL_l_RastersDetail() : OVL_l_RastersSummary();
        OVL_l_PanelText("Rasters", 10, 6, OVL_GREEN);
        height = (float)bottom + 8.0f;
        if (OVL_PANELY + height > (float)drawH - 8.0f)
            height = (float)drawH - 8.0f - OVL_PANELY;
        OVL_l_RoundRectFill(OVL_BACKDROP, OVL_l_PanelX(), OVL_PANELY, OVL_PANELW,
                            height, OVL_RADIUS);
    }
    // Both of these sit on the left, so the second starts under the first.
    leftTop = OVL_PANELY;
    if (tweak_ae_view)
        leftTop = OVL_l_AfterEffects() + OVL_PANELMARGIN;
    if (tweak_memstat)
        OVL_l_MemStat(leftTop);
    if (ovl_cmdActive)
    {
        OVL_l_CommandField();
        /* The two share the corner, so only one of them has it. The
           notice wins while it is up: it is brief, and the version is
           there to be read whenever it is not. */
        if (noticeLeft <= 0.0f)
            OVL_l_CornerStamp();
    }
    if (noticeLeft > 0.0f)
        OVL_l_Notice(noticeLeft);

    // Shapes as one batch, then the strings on top of them.
    gpst_DX_stDD->OverlayDrawQuads(ovl_verts, ovl_vertCount / 3);
    ovl_vertCount = 0;
    OVL_l_FlushText();

    gpst_DX_stDD->OverlayEnd();
}
