#pragma once

/* What the behaviour loader's mocks saw, for the driver to assert on. */

#include <stddef.h>

typedef struct sAiLoadWatch
{
    char*  chunk;            /* the buffer the parse must stay inside */
    int    size;             /* and its length */
    char*  side;             /* a sideloaded file, if the test set one */
    int    sideSize;         /* which replaces both of the above */
    int    key;              /* what LOA_ul_GetCurrentKey answers */
    int    verbose;          /* echo the engine's log lines */

    size_t furthest;         /* bytes of the chunk the parse reached */
    int    outside;          /* reads attempted outside it */
    const char*   firstWhat; /* and the first of them */
    long          firstAt;
    unsigned long firstLen;

    int           hugeAlloc; /* allocations the arena refused */
    unsigned long hugeAllocBytes;

    int    truncatedLogged;  /* log lines naming a truncated chunk */
    int    notCarriedLogged; /* ones naming a block the world omitted */
    int    endNodeLogged;    /* and ones naming a missing end node */
    char   lastLog[1024];
} tAiLoadWatch;

extern tAiLoadWatch AiLoadWatch;

void AiLoadWatch_Set(char* chunk, int size);
