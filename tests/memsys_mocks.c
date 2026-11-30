/* memory.c's two wrappers over the system heap, for the harnesses
 * that want their behaviour and not their log line.
 *
 * `MEM_p_Malloc` and `MEM_p_Calloc` are the engine's way of asking
 * the system for memory: they return exactly what malloc and calloc
 * returned, and the one thing they add is that a failure is written
 * down. Linking the real ones would mean linking memory.c, which
 * brings the pool, the textures, the AI debug functions and the
 * platform layer with it -- far more than a harness for the font
 * atlas or the handle table has any business pulling in.
 *
 * So the calls are the plain ones here and the label is ignored.
 * These are not stand-ins in the sense the other mocks are: nothing
 * about the behaviour differs, because there is nothing to the real
 * ones but the call and a line in a log no harness reads.
 *
 * One file rather than a copy in each harness, which is the lesson
 * tests/winstubs.h was written down for: two copies of the same thing
 * drift, and the one that was not edited is the one that gets built.
 *
 * The prototypes are written out rather than taken from memory.h,
 * which is the one thing here that is not ideal: the engine's headers
 * declare their globals without extern and rely on -fcommon, and not
 * every harness that needs these passes it -- including one builds
 * with AddressSanitizer's ODR check and fails on the duplicate
 * definitions. Two functions is a small enough surface to write out;
 * a signature that drifts from memory.h shows up as a conflicting
 * declaration in the engine build, which is where the two meet.
 */

#include <stddef.h>
#include <stdlib.h>

void* MEM_p_Malloc(size_t size, const char* what);
void* MEM_p_Calloc(size_t count, size_t size, const char* what);

void* MEM_p_Malloc(size_t size, const char* what)
{
    (void)what;
    /* Nought answers nothing, as the real one does: a caller that
       worked out a size of nought gets the same NULL either way. */
    return size ? malloc(size) : NULL;
}

void* MEM_p_Calloc(size_t count, size_t size, const char* what)
{
    (void)what;
    return (count && size) ? calloc(count, size) : NULL;
}
