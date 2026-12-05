#pragma once
#include "common.h"

/* One raster: a named counter or timer that the performance displays
 * show as a row, under a group, a subgroup and a module.
 *
 * `kind` says how a display is to read the value slot, and a raster of
 * kind nought carries no value of its own
 * -- it is timed instead, by the enter and leave pair that moves
 * `insideCounter`, `startTick` and `sumTime`.
 *
 * The numbered spellings -- unk1, unk2, unk7, unk10 -- are the ones
 * the frozen copies under tests/ were recovered with. Each names the
 * same storage as the field it sits with, and they are here so those
 * copies go on compiling unchanged; tests/rastercheck.sh keeps them
 * out of the engine's own code. */
typedef struct profilerRasterStructElem
{
    union
    {
        int kind;             /* 1 a count, 2 text, 3 nothing shown,
                                 4 a float, 0 timed rather than valued */
        int unk1;
    };
    /* The value slot: one word, and `kind` picks the reading. Every
       writer in the engine stores through `valueFloat`, counters
       included, because that is the member the slot was declared as. */
    union
    {
        float valueFloat;
        int   valueInt;
        char  valueText[4];
        float unk2;
    };
    int16_t insideCounter;    /* nesting depth; the timer runs at nought */
    int16_t spareShort;       /* nothing reads or writes it */
    char* group;
    char* subgroup;
    char* module;
    union
    {
        int pending;          /* set: this raster has not been shown on
                                 the page being built yet */
        int unk7;
    };
    int startTick;
    int sumTime;
    union
    {
        int lastSumTime;      /* the last sum that was not nought, so a
                                 row with nothing new holds its reading */
        int unk10;
    };
    struct profilerRasterStructElem* prev;
    struct profilerRasterStructElem* next;
} profilerRasterStructElem;

/* The run of rasters a game can register for itself. The loop that
   registers them walks from the first to PRO_UserProfilerRastersEND
   inclusive, so everything in between is registered as a user raster
   whatever it is called here, and the loop that clears them stops at
   PRO_AfterUserRasters. */
typedef struct stRastersGroupStruct
{
    profilerRasterStructElem PRO_UserProfilerRasters[6];
    profilerRasterStructElem PRO_COBFromVisual;
    profilerRasterStructElem userRastersSpare[2];  /* registered by that
                                 walk; nothing else refers to them */
    profilerRasterStructElem PRO_UserProfilerRastersEND;
    /* Past the user run, which is where the clearing loop stops. The
       trame loop brackets it as a timer as well. One storage, two
       spellings, as in the struct above. */
    union
    {
        profilerRasterStructElem PRO_AfterUserRasters;
        profilerRasterStructElem unkRaster1;
    };
} tRastersGroupStruct;


profilerRasterStructElem* DBG_profiler_first_raster;

profilerRasterStructElem PRO_EngineDt;
profilerRasterStructElem PRO_EngineRealDT;
profilerRasterStructElem PRO_EngineFrames;
profilerRasterStructElem PRO_Synchro;
profilerRasterStructElem PRO_WinMsg;
profilerRasterStructElem PRO_Input;
profilerRasterStructElem PRO_Display;
profilerRasterStructElem PRO_Activation;
profilerRasterStructElem PRO_Visibility;
profilerRasterStructElem PRO_TablesManager;
profilerRasterStructElem PRO_EOTCreation;
profilerRasterStructElem PRO_AI;
profilerRasterStructElem PRO_SnP;
profilerRasterStructElem PRO_Events;
profilerRasterStructElem PRO_Animation;
profilerRasterStructElem PRO_Dynamics;
profilerRasterStructElem PRO_Collision;
profilerRasterStructElem PRO_Records;
profilerRasterStructElem PRO_GameEngine;
profilerRasterStructElem PRO_FullLoop;
profilerRasterStructElem PRO_ShortWay;
profilerRasterStructElem PRO_RayObjectDist;
profilerRasterStructElem PRO_RayObjectVector;

//profilerRasterStructElem PRO_UserProfilerRasters[6];
//profilerRasterStructElem PRO_COBFromVisual;
tRastersGroupStruct PRO_RasterGroup;

// windows
LARGE_INTEGER PerfCounterStruct[54];
int64_t PerfCountertimeSumArray[54];

/* What each of those 54 rasters is called on a performance display,
 * and its category -- nought for a raster that is not shown at all.
 *
 * The table was in the Direct3D renderer's own file, which was its
 * home only because that renderer's display was the only reader. It
 * names the profiler's rasters, so it lives here and both displays
 * read it. The definition is still beside that renderer's display. */
typedef struct sRasterNames
{
    char name[32];
    union
    {
        int category;   /* only nought or not is read: nought is a
                           raster the displays leave out */
        int unk1;
    };
} tRasterNames;

extern tRasterNames rasterNames[];

// profiler window
extern int PRO_rasterWindowIsOn;
extern int PRO_rasterDetailPage;
/* What the detail page is showing, narrowing by one more level each
   time: the group, then the subgroup within it, then the one module. */
extern profilerRasterStructElem* PRO_FirstRasterPtr;
extern profilerRasterStructElem* PRO_CurrSubgroup;
/* The frozen copies' spelling for it, as with the fields above. */
#define pointsToUnkRaster_dword_98F944 PRO_CurrSubgroup
extern profilerRasterStructElem* PRO_CurrRaster;
extern float gfDBGRasterSetTo60;

void PRO_RasterAdd(profilerRasterStructElem* raster, char* group, char* subgroup, char* module, int kind, float value);
void PRO_RecordTimeDecRef(profilerRasterStructElem* raster);
void PRO_PerfCounterStartBlock(profilerRasterStructElem* raster);
void PRO_PerfCounterEndBlock(profilerRasterStructElem* raster);
void PRO_QPC_RecordTimeDecRef(int id);
/* The other half of the one above: the clock read into a raster's
   start, so a block's cost can be taken without the caller touching
   the platform's counter. */
void PRO_QPC_StartTime(int id);
/* The per-frame sums, cleared. The performance display does this once
   it has shown them, which is what makes them a frame's worth rather
   than a run's. */
void PRO_QPC_ResetSums(void);
/* The platform's counter and its frequency, so a display can measure
   a frame without a platform call of its own. */
int64_t PRO_i64_QPC(void);
int64_t PRO_i64_QPCFrequency(void);
void PRO_ClearAllRasters(profilerRasterStructElem* rasters);
void PRO_InitRasters(profilerRasterStructElem* rasters, char* subgroup);
void ENG_ForceStartRasters();
void profiler_dbg_init();
void PRO_InitModule();
