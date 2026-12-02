#pragma once

/* What the behaviour loader's mocks saw, for the driver to assert on. */

#include <stddef.h>

typedef struct sAiLoadWatch
{
    char*  chunk;            /* what BIG_pc_ReadFileTmp hands over */
    int    size;             /* and the length it reports for it */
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
    int    endNodeLogged;    /* and ones naming a missing end node */
    char   lastLog[1024];
} tAiLoadWatch;

extern tAiLoadWatch AiLoadWatch;

void AiLoadWatch_Set(char* chunk, int size);
