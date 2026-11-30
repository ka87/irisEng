#pragma once

/* The system calls platform/glrender.c refers to, stood in for.
 *
 * Both of the OpenGL renderer's harnesses need these and neither
 * calls the parts of the renderer that would use them: one mocks
 * OpenGL outright, the other gets its context from EGL. What they
 * have in common is that no window is ever made, so every one of
 * these answers "nothing" or "it worked" and nothing looks at the
 * result.
 *
 * It was a list of Windows calls -- a window class, a throwaway
 * window, a device context, a pixel format and the four WGL entry
 * points -- because that is what making a context on Windows takes.
 * The renderer asks SDL now, which is a shorter list. Each of the
 * eleven that went was taken out on its own and the two harnesses
 * relinked, so what is left is what is still referred to rather than
 * what looked unused.
 *
 * It is a header full of definitions rather than declarations, which
 * is deliberate but only works because each harness is one
 * translation unit -- platform/glrender.c is included rather than linked,
 * because its state is static to it. Including this twice in one
 * binary would be two definitions of each.
 *
 * It exists as one file because the two copies of it drifted. That is
 * the failure mode this repository has been bitten by more than once:
 * two copies of the same thing, edited in opposite directions, and
 * the one that was not edited is the one that gets built.
 *
 * GetModuleFileNameA is not here. Every harness wants its own answer
 * from it -- it is how datapath.c is pointed at the repository -- so
 * each defines that one itself.
 */

#include <SDL3/SDL_video.h>

/* For the same reason the SDL header is included: a PLT_ prototype
   that drifts from the real one is then a compile error here rather
   than a stub standing in for a different function. It is also where
   PLT_SHOW_WINDOWED comes from. */
#include "../platform.h"

/* The window and the context, which the renderer asks SDL for now
   rather than Windows. Neither harness makes one: one mocks OpenGL
   outright and the other gets its context from EGL, so these answer
   "nothing" or "it worked" exactly as the Windows pair above do, and
   the renderer's own entry points that would use them are not
   reached.

   The real headers are included by the renderer, so a prototype that
   drifts from SDL's is a compile error here rather than a stub that
   quietly stands in for a different function. */
SDL_Window* SDL_CreateWindow(const char* title, int w, int h,
                             SDL_WindowFlags flags)
{
    (void)title; (void)w; (void)h; (void)flags;
    return NULL;
}
void     SDL_DestroyWindow(SDL_Window* w) { (void)w; }
bool     SDL_GetWindowSizeInPixels(SDL_Window* w, int* x, int* y)
{
    (void)w; (void)x; (void)y; return false;
}
bool     SDL_GL_SetAttribute(SDL_GLAttr attr, int value)
{
    (void)attr; (void)value; return true;
}
SDL_GLContext SDL_GL_CreateContext(SDL_Window* w) { (void)w; return NULL; }
bool     SDL_GL_MakeCurrent(SDL_Window* w, SDL_GLContext c)
{
    (void)w; (void)c; return true;
}
bool     SDL_GL_DestroyContext(SDL_GLContext c) { (void)c; return true; }
bool     SDL_GL_SwapWindow(SDL_Window* w) { (void)w; return true; }
SDL_FunctionPointer SDL_GL_GetProcAddress(const char* name)
{
    (void)name; return NULL;
}
const char* SDL_GetError(void) { return "no error, this is a test"; }

/* Frame pacing. GL_l_PacingInit runs only from GL_Init, which neither
   harness reaches; GL_Flip calls GL_l_PaceFrame, so the clock has to
   answer. It answers zero every time, which is what keeps the pacer
   from ever waiting: the first frame has nothing to compare against
   and every frame after it is exactly as late as the one before. */
bool     SDL_GL_SetSwapInterval(int interval) { (void)interval; return true; }
SDL_DisplayID SDL_GetDisplayForWindow(SDL_Window* w) { (void)w; return 0; }
const SDL_DisplayMode* SDL_GetCurrentDisplayMode(SDL_DisplayID id)
{
    (void)id; return NULL;
}
Uint64   SDL_GetTicksNS(void) { return 0; }
void     SDL_DelayPrecise(Uint64 ns) { (void)ns; }

/* The window the renderer asks the platform layer for. Null, which is
   what makes GL_Init decline -- and neither harness calls it. */
void*    PLT_p_Window(void) { return NULL; }

/* And the rest of what GL_Init reaches for on its way to a window:
   the engine's windowed flag, whether a debugger is watching, the
   fullscreen mode and the refresh rate the player chose. Nothing here
   makes a window, so these answer as they do for a run that is
   staying in one. */
int      ENG_WindowedMode = 1;
int      PLT_b_DebuggerAttached(void) { return 0; }
int      PLT_i_HowToShow(void) { return PLT_SHOW_WINDOWED; }
int      PLT_b_Borderless(void) { return 0; }
int      PLT_b_Fullscreen(int w, int h, int hz)
{
    (void)w; (void)h; (void)hz; return 0;
}
/* The frame limiter, which the harnesses do not wait on: one of them
   draws a few frames through a software renderer and the other mocks
   OpenGL outright, and neither is pacing anything. */
void     PLT_FramePaceSet(float hz) { (void)hz; }
void     PLT_FramePaceWait(void) { }
int      SET_b_DisplayRefresh(int* out) { (void)out; return 0; }
int      SET_b_DisplayWidth(int* out) { (void)out; return 0; }
int      SET_b_DisplayHeight(int* out) { (void)out; return 0; }
/* Stopping the game, which a shader file that cannot be read asks
   for. The real one shows a box and exits; here it does neither,
   because neither harness has a shaders folder problem and a stub
   that exited would take the harness with it.
   tests/test_glshader.c has its own, and checks what it was asked. */
void     DBG_assert(int isError, char* sourceCodeInfo, int lineNo,
                    char* sourceCodeLine, const char* error,
                    const char* extra, int showMsgBox)
{
    (void)isError; (void)sourceCodeInfo; (void)lineNo; (void)sourceCodeLine;
    (void)error; (void)extra; (void)showMsgBox;
}
