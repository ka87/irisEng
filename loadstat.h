#pragma once

/* What the loader has read, by the kind of data it was.
 *
 * The loader keeps twenty running totals, one per kind of thing it
 * builds out of a file: geometry vertices, event tracks, AI variables,
 * collision, the world grid. They are declared in loading.h, which
 * pulls in half the engine, so this is the narrow way to them -- the
 * same shape as memory.h's pool snapshot, and for the same reason.
 *
 * They only ever go up. Nothing subtracts on unload, so a figure is
 * how many bytes of that kind have been read since the process
 * started and not how many are held now. A display has to say so.
 */

#define LOA_FILETYPE_COUNT 20

typedef struct sLoaFileTypeStat
{
    const char*   label;
    unsigned long bytes;
} tLoaFileTypeStat;

/* Fills `out` with up to `cap` of them and answers how many it wrote.
   The order is the loader's own and does not change between calls, so
   a display can keep a row per entry. */
int LOA_i_FileTypeStat(tLoaFileTypeStat* out, int cap);
