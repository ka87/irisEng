/* Everything ai_common.c reaches outside itself, for the behaviour
   loader test.

   The four LOA_Read* readers the loader uses are reimplemented here
   rather than stubbed, because the thing under test is whether the
   loader ever asks one of them to read outside the chunk it was given.
   Each is the reader from loading.c -- the same mode-2 skipping, the
   same stride -- with one addition: it measures the access against the
   chunk first, and on an access that falls outside it records the
   attempt and refuses rather than making it. A test that let the read
   happen would either corrupt itself or, for the 1.6 GB the reported
   crash asked for, die in memcpy with nothing to report.

   Every other entry point aborts. The test drives one function, and
   anything that reaches the interpreter, the world or the display is a
   case it should not be claiming to cover. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../memory.h"
#include "../loading.h"
#include "../bigfiles.h"
#include "../handle.h"
#include "../dbg.h"
#include "../gameobject.h"
#include "../ai.h"
#include "../ai/ai_compiledscripts.h"
#include "../sideload.h"
#include "../profiler.h"
#include "../time.h"
#include "../basic_array.h"
#include "aiload_mocks.h"

static void unreached(const char* name)
{
    fprintf(stderr, "mock reached that should not be: %s\n", name);
    abort();
}

/* ---- the chunk under the readers ---------------------------------- */

tAiLoadWatch AiLoadWatch;

void AiLoadWatch_Set(char* chunk, int size)
{
    memset(&AiLoadWatch, 0, sizeof(AiLoadWatch));
    AiLoadWatch.chunk = chunk;
    AiLoadWatch.size = size;
}

/* True when the whole of [at, at+len) lies inside the chunk. Records
   the first attempt that does not, with enough to name it in a
   failure: what was being read, where it started relative to the
   chunk, and how far it reached. */
static int inside(const char* at, size_t len, const char* what)
{
    const char* base = AiLoadWatch.chunk;

    if (base && at >= base && len <= (size_t)AiLoadWatch.size
        && (size_t)(at - base) <= (size_t)AiLoadWatch.size - len)
    {
        size_t past = (size_t)(at - base) + len;
        if (past > AiLoadWatch.furthest)
            AiLoadWatch.furthest = past;
        return 1;
    }

    if (!AiLoadWatch.outside++)
    {
        AiLoadWatch.firstWhat = what;
        AiLoadWatch.firstAt = base ? (long)(at - base) : 0;
        AiLoadWatch.firstLen = (unsigned long)len;
    }
    return 0;
}

/* ---- the readers -------------------------------------------------- */

/* loading.c's rule for a field written only for a reader that cannot
   skip it: in a binarized world read in speed mode the field is not
   there, and a mode-2 read takes no value and does not advance. */
static int skips(char readMode)
{
    return (readMode & 2) != 0 && LOA_gb_SpeedMode && BIG_gi_ReadMode == 2;
}

int LOA_ReadLong(char** offset, uint32_t* retVal, char readMode)
{
    int result = 0;

    if (!skips(readMode))
    {
        if (inside(*offset, 4, "long"))
            result = *(uint32_t*)*offset;
        *offset += 4;
    }
    if (retVal)
        *retVal = result;
    return result;
}

char** LOA_ReadCharArray(char** offset, char* retVal, unsigned int len,
                         char readMode)
{
    char** result = offset;

    if (retVal && inside(*offset, len, "char array"))
        memcpy(retVal, *offset, len);
    if (!skips(readMode))
        *offset += len;
    return result;
}

void LOA_ReadString(char** offset, char* retVal, int len, char readMode)
{
    if (retVal)
    {
        *retVal = 0;
        LOA_ReadCharArray(offset, retVal, (unsigned int)len, readMode);
        retVal[len - 1] = 0;
    }
    else if (!skips(readMode))
    {
        *offset += len;
    }
}

void LOA_ReadAINode(char** offset, tAINode* retVal, int readMode)
{
    if (retVal)
    {
        if (inside(*offset, AI_NODE_FILE_BYTES, "node"))
            memcpy(retVal, *offset, AI_NODE_FILE_BYTES);
        *offset += AI_NODE_FILE_BYTES;
    }
    else if (!skips((char)readMode))
    {
        inside(*offset, AI_NODE_FILE_BYTES, "node (skipped)");
        *offset += AI_NODE_FILE_BYTES;
    }
}

void LOA_ReadAILocal(char** offset, tAILocal* retVal, int readMode)
{
    if (retVal)
    {
        if (inside(*offset, sizeof(tAILocal), "local"))
            memcpy(retVal, *offset, sizeof(tAILocal));
        *offset += sizeof(tAILocal);
    }
    else if (!skips((char)readMode))
    {
        inside(*offset, sizeof(tAILocal), "local (skipped)");
        *offset += sizeof(tAILocal);
    }
}

/* ---- what hands the loader its chunk ------------------------------ */

char* BIG_pc_ReadFileTmp(int offset, int* size)
{
    (void)offset;
    if (size)
        *size = AiLoadWatch.size;
    return AiLoadWatch.chunk;
}

int LOA_ul_GetCurrentKey(void)
{
    return AiLoadWatch.key;
}

int LOA_ul_SearchAddress(int pos)
{
    (void)pos;
    /* Nothing is ever already loaded, so every call parses. */
    return LOA_ADDRESS_NOT_FOUND;
}

/* ---- the sideload folder, empty ----------------------------------- */

char* SIDE_pc_ReadByKey(uint32_t key, int* sizeRet)
{
    (void)key;
    if (!AiLoadWatch.side)
    {
        if (sizeRet)
            *sizeRet = 0;
        return NULL;
    }
    /* The engine replaces both the data and its length with the file's,
       so the bound the readers measure against moves with it. A file
       that disagrees with the world about anything is the normal case
       -- it is how a recovery is tried before it matches. */
    AiLoadWatch.chunk = AiLoadWatch.side;
    AiLoadWatch.size = AiLoadWatch.sideSize;
    AiLoadWatch.furthest = 0;
    if (sizeRet)
        *sizeRet = AiLoadWatch.sideSize;
    return AiLoadWatch.side;
}

BOOL SIDE_b_Overrides(uint32_t key)
{
    (void)key;
    /* A key the folder answers for runs from its nodes, so the compiled
       function is not looked up for it. */
    return AiLoadWatch.side ? TRUE : FALSE;
}

void SIDE_Free(char* buffer)
{
    (void)buffer;
}

/* ---- the compiled-behaviour table --------------------------------- */

/* One entry, whose key the test sets. A behaviour that is compiled in
   runs from its function and takes no nodes, which is a case of its
   own. */
static int compiled_in(void) { return 0; }

tStruct_funclist AI2C_gat_fctdefs[1] = { { 0, compiled_in } };

unsigned int AI2C_i_SizeofArray(void)
{
    return 1;
}

/* ---- allocator ---------------------------------------------------- */

/* A bump allocator that never frees. It refuses anything that does not
   fit, which the engine's own does not for a request above its largest
   size class -- so a loader that asks for a nonsense length fails the
   test here rather than wandering off the end of the arena. */

#define ARENA_BYTES (1 * 1024 * 1024)
static unsigned char arena[ARENA_BYTES];
static size_t arenaUsed;

static void* bump(size_t size, size_t align)
{
    size_t at = (arenaUsed + align - 1) & ~(align - 1);

    if (size > ARENA_BYTES || at > ARENA_BYTES - size)
    {
        AiLoadWatch.hugeAlloc++;
        AiLoadWatch.hugeAllocBytes = (unsigned long)size;
        return NULL;
    }
    arenaUsed = at + size;
    return &arena[at];
}

void* MEM_p_Alloc(unsigned int size)
{
    return bump(size, 8);
}

void* MEM_p_AllocAligned(int size, int alignment)
{
    return bump((size_t)size, (size_t)alignment);
}

void* MEM_p_AllocFromEnd(int size)
{
    return bump((size_t)size, 8);
}

void MEM_Free(void* ptr) { (void)ptr; }
void MEM_FreeAlign(void* ptr) { (void)ptr; }
void MEM_FreeFromEnd(void* ptr) { (void)ptr; }

/* ---- the log ------------------------------------------------------ */

void DBG_OutputDebugString(char* Format, ...)
{
    va_list args;
    char line[1024];

    va_start(args, Format);
    vsnprintf(line, sizeof(line), Format, args);
    va_end(args);

    /* The two reports are told apart by a marker each line carries:
       a figure against what was left, or a block the world omitted. */
    if (strstr(line, " left of "))
    {
        AiLoadWatch.truncatedLogged++;
        snprintf(AiLoadWatch.lastLog, sizeof(AiLoadWatch.lastLog), "%s", line);
    }
    else if (strstr(line, "no node block"))
    {
        AiLoadWatch.notCarriedLogged++;
        snprintf(AiLoadWatch.lastLog, sizeof(AiLoadWatch.lastLog), "%s", line);
    }
    else if (strstr(line, "no end node"))
    {
        AiLoadWatch.endNodeLogged++;
        snprintf(AiLoadWatch.lastLog, sizeof(AiLoadWatch.lastLog), "%s", line);
    }
    if (AiLoadWatch.verbose)
        fputs(line, stdout);
}

/* ---- handles ------------------------------------------------------ */

uint32_t HDL_ul_Handle(void* ptr) { return (uint32_t)(uintptr_t)ptr; }
void* HDL_p_Pointer(uint32_t handle) { return (void*)(uintptr_t)handle; }
void HDL_Release(void* ptr) { (void)ptr; }

/* ---- everything the test does not drive --------------------------- */

void LOA_DeleteAddress(int pos) { (void)pos; unreached("LOA_DeleteAddress"); }
void LOA_MakeFileRef(int key, void* retVal, void* (*func)(uint32_t),
                     char flags)
{
    (void)key; (void)retVal; (void)func; (void)flags;
    unreached("LOA_MakeFileRef");
}
void LOA_Resolve(void) { unreached("LOA_Resolve"); }
float LOA_ReadFloat(char** offset, float* out, char readMode)
{
    (void)offset; (void)out; (void)readMode;
    unreached("LOA_ReadFloat");
    return 0.0f;
}
uint16_t LOA_ReadShort(char** offset, uint16_t* retVal, char readMode)
{
    (void)offset; (void)retVal; (void)readMode;
    unreached("LOA_ReadShort");
    return 0;
}
void LOA_ReadVector(char** offset, Vec3* retVal, int readMode)
{
    (void)offset; (void)retVal; (void)readMode;
    unreached("LOA_ReadVector");
}
int BIG_ul_SearchKeyToPos(uint32_t key)
{
    (void)key;
    unreached("BIG_ul_SearchKeyToPos");
    return -1;
}
void OBJ_SetProcess(tGameObjectMain* gao, char callCount, char mask)
{
    (void)gao; (void)callCount; (void)mask;
    unreached("OBJ_SetProcess");
}
int OBJ_b_HasBeenProcess(tGameObjectMain* gao, char callCount, int mask)
{
    (void)gao; (void)callCount; (void)mask;
    unreached("OBJ_b_HasBeenProcess");
    return 0;
}
void AI_EvalFunc_GRPSectUpdateMe_C(tGameObjectMain* gao)
{
    (void)gao;
    unreached("AI_EvalFunc_GRPSectUpdateMe_C");
}
struct sGameObjectMain** AI_MainActor;
BOOL TAB_TableElemIsInvalid(void* elem)
{
    (void)elem;
    unreached("TAB_TableElemIsInvalid");
    return TRUE;
}
void MATH_NormalizeEqualVector(Vec3* v) { (void)v; unreached("MATH_NormalizeEqualVector"); }
void MATH_SubstractVec(Vec3* d, Vec3* a, Vec3* b) { (void)d; (void)a; (void)b; unreached("MATH_SubstractVec"); }
void MATH_VecAddVec(Vec3* d, Vec3* a, Vec3* b) { (void)d; (void)a; (void)b; unreached("MATH_VecAddVec"); }
float MATH_VecLen(Vec3* v) { (void)v; unreached("MATH_VecLen"); return 0.0f; }
void MATH_VecInvert(Vec3* d, Vec3* s) { (void)d; (void)s; unreached("MATH_VecInvert"); }
void PRO_RecordTimeDecRef(profilerRasterStructElem* raster) { (void)raster; }
void PRO_QPC_RecordTimeDecRef(int id) { (void)id; }
unsigned int TIM_GetTicksAsInt32(void) { return 0; }

int QueryPerformanceCounter(LARGE_INTEGER* out)
{
    if (out)
        out->QuadPart = 0;
    return 1;
}

/* The interpreter's tables. Nothing the test drives walks a node, so
   they exist to be linked against and are deliberately empty. */
tOfc_scriptengine_functions_types AI_gast_Types[23];
tOfc_scriptengine_functions AI_gast_Categs[16];
tOfc_scriptengine_functions AI_gast_Keywords[74];
tOfc_scriptengine_functions AI_gast_Functions[857];
tOfc_scriptengine_functions AI_gast_Fields[27];
