/* The behaviour loader against chunks that are not behaviours.
 *
 * AI_ul_CallbackLoadFunction reads four lengths out of the chunk it is
 * handed -- the local stack size, two node blocks, the string block --
 * and a fifth for the local table. Nothing downstream compares one of
 * them with how much of the chunk is left, so a chunk that is not the
 * behaviour it claims to be hands the parse its own figures: a key the
 * archive does not really hold reports twelve bytes, and the parse
 * reads a node block of 544 and then a string block of 1601398116,
 * which is the four bytes "des_" out of the next file read as a length.
 *
 * What this checks is that no read is attempted outside the chunk, for
 * each shape of nonsense, and that a behaviour that cannot be parsed
 * becomes an empty one with its key in the log rather than a fault. The
 * mocks measure every read against the chunk and refuse the ones that
 * fall outside, so a regression shows up as a report and not a crash.
 *
 * The last two cases are the other direction: a chunk that is
 * legitimately short, because a binarized world read in speed mode does
 * not carry the fields a mode-2 read can skip, has to still load.
 */

#include <stdio.h>
#include <string.h>

#include "../ai.h"
#include "../ai/ai_compiledscripts.h"
#include "../loading.h"
#include "../bigfiles.h"
#include "aiload_mocks.h"

extern tAIFunction* AI_ul_CallbackLoadFunction(uint32_t offset);
extern tStruct_funclist AI2C_gat_fctdefs[1];

static int failures;

static void fail(const char* what, const char* detail)
{
    printf("  FAIL %s: %s\n", what, detail);
    failures++;
}

/* ---- a chunk, written field by field ------------------------------ */

static char buf[4096];
static int  put;

static void begin(void)
{
    memset(buf, 0xA5, sizeof(buf));
    put = 0;
}

static void putLong(unsigned int v)
{
    memcpy(&buf[put], &v, 4);
    put += 4;
}

static void putNode(int category)
{
    tAINode n;

    memset(&n, 0, sizeof(n));
    n.category = (char)category;
    memcpy(&buf[put], &n, AI_NODE_FILE_BYTES);
    put += AI_NODE_FILE_BYTES;
}

static void putBytes(const char* s, int len)
{
    memcpy(&buf[put], s, len);
    put += len;
}

/* Runs the loader over what has been written, with `size` reported for
   it -- which is the whole point of several cases, where the length the
   archive gives disagrees with what is there. */
static tAIFunction* load(int key, int size)
{
    AiLoadWatch_Set(buf, size);
    AiLoadWatch.key = key;
    return AI_ul_CallbackLoadFunction(0x1000);
}

static void expectNoOutsideRead(const char* what)
{
    char detail[256];

    if (AiLoadWatch.outside)
    {
        snprintf(detail, sizeof(detail),
                 "%d read(s) outside the chunk; the first was a %s at %+ld"
                 " for %lu bytes",
                 AiLoadWatch.outside, AiLoadWatch.firstWhat,
                 AiLoadWatch.firstAt, AiLoadWatch.firstLen);
        fail(what, detail);
    }
    if (AiLoadWatch.hugeAlloc)
    {
        snprintf(detail, sizeof(detail),
                 "asked the allocator for %lu bytes",
                 AiLoadWatch.hugeAllocBytes);
        fail(what, detail);
    }
}

static void expectEmpty(const char* what, tAIFunction* f)
{
    if (!f)
    {
        fail(what, "no function at all");
        return;
    }
    if (f->funcPtr)
        return;             /* compiled in: it runs from its own C */
    if (!f->nodes)
        fail(what, "an empty function with no node block, which the"
                   " interpreter walks from NULL");
    else if (f->nodes[0].category != 31)
        fail(what, "a node block whose first node is not the terminator");
    if (f->localStringConstsData)
        fail(what, "a string block it could not have read");
}

static void expectLogged(const char* what)
{
    if (!AiLoadWatch.truncatedLogged)
        fail(what, "nothing in the log naming the key");
}

/* ---- the cases ---------------------------------------------------- */

/* A chunk that is what it says it is, so the parse runs to the end. */
static void case_good(void)
{
    tAIFunction* f;

    begin();
    putLong(12);                /* stackOffsetNum */
    putLong(2 * AI_NODE_FILE_BYTES);
    putNode(1);
    putNode(31);                /* the end node */
    putLong(0);                 /* no second node block */
    putLong(8);                 /* string block */
    putBytes("abcdefg", 8);
    f = load(0x3D002987, put);

    printf("good chunk: %d bytes, parse reached %lu\n",
           put, (unsigned long)AiLoadWatch.furthest);
    expectNoOutsideRead("good chunk");
    if (f->stackOffsetNum != 12)
        fail("good chunk", "the local stack size did not survive");
    if (!f->nodes || f->nodes[1].category != 31)
        fail("good chunk", "the node block did not survive");
    if (!f->localStringConstsData
        || strcmp(f->localStringConstsData, "abcdefg"))
        fail("good chunk", "the string block did not survive");
    if (AiLoadWatch.truncatedLogged)
        fail("good chunk", "reported as truncated");
    if ((int)AiLoadWatch.furthest != put)
        fail("good chunk", "the parse did not consume the whole chunk");
}

/* The reported crash: twelve bytes for a key the archive does not hold,
   a node block of 544 and then "des_" read as a string block length. */
static void case_reported(void)
{
    tAIFunction* f;

    begin();
    putLong(0);                 /* stackOffsetNum */
    putLong(544);               /* nodeSizeSum, 540 bytes past the end */
    putBytes("des_", 4);        /* 0x5F736564 = 1601398116 */
    putBytes("ao_visible_portes", 18);
    f = load(0x3D002999, 12);

    printf("reported crash: %s", AiLoadWatch.lastLog);
    expectNoOutsideRead("reported crash");
    expectLogged("reported crash");
    expectEmpty("reported crash", f);
}

/* The string block alone: everything before it fits, and the length is
   the one the backtrace carried. */
static void case_hugeStringBlock(void)
{
    tAIFunction* f;

    begin();
    putLong(0);
    putLong(2 * AI_NODE_FILE_BYTES);
    putNode(1);
    putNode(31);
    putLong(0);
    putLong(1601398116);        /* the string block, 1.6 GB of it */
    f = load(0x3D002999, put);

    printf("1.6 GB string block: %s", AiLoadWatch.lastLog);
    expectNoOutsideRead("huge string block");
    expectLogged("huge string block");
    expectEmpty("huge string block", f);
}

/* Anything below the two leading lengths cannot name a behaviour, and
   one byte is enough to get past the loader's only original guard. */
static void case_shortChunks(void)
{
    int size;

    for (size = 1; size < 8; size++)
    {
        char what[64];
        tAIFunction* f;

        begin();
        putLong(0);
        putLong(544);
        f = load(0x3D002999, size);

        snprintf(what, sizeof(what), "a chunk of %d byte(s)", size);
        expectNoOutsideRead(what);
        expectLogged(what);
        expectEmpty(what, f);
    }
    printf("short chunks 1..7: refused\n");
}

/* No data at all, with a length that still passes `if (size)`. That is
   what the archive reader answers in read mode 2 outside speed mode,
   where it reports nothing and leaves the caller's size untouched. */
static void case_noData(void)
{
    tAIFunction* f;

    AiLoadWatch_Set(NULL, 12);
    AiLoadWatch.key = 0x3D002999;
    f = AI_ul_CallbackLoadFunction(0x1000);

    printf("no data: %s", AiLoadWatch.lastLog);
    expectNoOutsideRead("no data");
    expectLogged("no data");
    expectEmpty("no data", f);
}

/* The last length in the parse, which the original reached only when
   the cursor was not exactly at the end -- and then read a table of
   whatever it found. */
static void case_badLocalTable(void)
{
    tAIFunction* f;

    begin();
    putLong(0);
    putLong(2 * AI_NODE_FILE_BYTES);
    putNode(1);
    putNode(31);
    putLong(0);
    putLong(0);                 /* no string block */
    putLong(40 * 1000);         /* a local table of a thousand */
    f = load(0x3D002999, put);

    printf("bad local table: %s", AiLoadWatch.lastLog);
    expectNoOutsideRead("bad local table");
    expectLogged("bad local table");
    expectEmpty("bad local table", f);
}

/* A behaviour that is compiled in runs from its own C, so a chunk it
   cannot parse must not cost it its function. */
static void case_compiledIn(void)
{
    tAIFunction* f;

    AI2C_gat_fctdefs[0].key = 0x3D002999;
    begin();
    putLong(0);
    putLong(544);
    putBytes("des_", 4);
    f = load(0x3D002999, 12);
    AI2C_gat_fctdefs[0].key = 0;

    expectNoOutsideRead("compiled in");
    expectLogged("compiled in");
    if (!f->funcPtr)
        fail("compiled in", "lost its compiled function");
    if (f->nodes)
        fail("compiled in", "was given a node block it does not need");
    printf("compiled in: kept its function\n");
}

/* A binarized world read in speed mode does not carry the fields a
   mode-2 read skips, so twelve bytes is the whole of a compiled-in
   behaviour's chunk there. It has to load, not be called truncated. */
static void case_speedMode(void)
{
    tAIFunction* f;

    AI2C_gat_fctdefs[0].key = 0x3D002987;
    LOA_gb_SpeedMode = 1;
    BIG_gi_ReadMode = 2;

    begin();
    putLong(4);                 /* stackOffsetNum */
    putLong(0);                 /* no node block in the stream */
    putLong(0);                 /* string block, read with mode 1 */
    f = load(0x3D002987, put);

    LOA_gb_SpeedMode = 0;
    BIG_gi_ReadMode = 0;
    AI2C_gat_fctdefs[0].key = 0;

    expectNoOutsideRead("speed mode");
    if (AiLoadWatch.truncatedLogged)
        fail("speed mode", "a legitimate binarized chunk reported as"
                           " truncated");
    if (!f->funcPtr)
        fail("speed mode", "lost its compiled function");
    if (f->stackOffsetNum != 4)
        fail("speed mode", "the local stack size did not survive");
    printf("speed mode, 12-byte chunk: loaded\n");
}

/* The repair that was already there: a node block with no terminator is
   logged and made empty. It is checked here because the node count it
   walks moved when the bounds checks went in. */
static void case_noEndNode(void)
{
    tAIFunction* f;

    begin();
    putLong(0);
    putLong(3 * AI_NODE_FILE_BYTES);
    putNode(1);
    putNode(2);
    putNode(3);                 /* and no 31 anywhere */
    putLong(0);
    putLong(0);
    f = load(0x3D002987, put);

    expectNoOutsideRead("no end node");
    if (!AiLoadWatch.endNodeLogged)
        fail("no end node", "nothing in the log naming it");
    if (!f->nodes || f->nodes[0].category != 31)
        fail("no end node", "was not made an empty function");
    printf("no end node: %s", AiLoadWatch.lastLog);
}

int main(int argc, char** argv)
{
    AiLoadWatch.verbose = (argc > 1 && !strcmp(argv[1], "-v"));

    printf("the behaviour loader against chunks that are not"
           " behaviours\n\n");

    case_good();
    case_reported();
    case_hugeStringBlock();
    case_shortChunks();
    case_noData();
    case_badLocalTable();
    case_compiledIn();
    case_speedMode();
    case_noEndNode();

    printf("\n");
    if (failures)
    {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("no reads outside any chunk\n");
    return 0;
}
