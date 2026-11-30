#include "glshader.h"
#include "../datapath.h"
#include "../dbg.h"
#include "../platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Whether the player has already been told that a shader file cannot
   be read.
 *
 * A game whose shaders folder is missing or incomplete fails every
 * program it tries to load -- there are more than a dozen -- and a
 * dozen message boxes one after another is not a better message than
 * one. The log still carries every file by name; the box names the
 * first, which is the one worth acting on.
 */
static int gl_saidAboutAShaderFile;

/* A shader file that cannot be used, said in the log always and to
   the player once.
 *
 * It is worth a box rather than a log line because of what the
 * symptom is otherwise: the loader declines, the renderer carries on
 * with no program bound, and the game draws a black screen with
 * nothing on screen to say why. An install missing its shaders is not
 * something a player can be expected to work out from that.
 */
static void GL_l_SayFileTrouble(const char* name, const char* path,
                                const char* why)
{
    char text[768];

    DBG_OutputDebugString("GL: %s: %s\n", path ? path : name, why);
    if (gl_saidAboutAShaderFile)
        return;
    gl_saidAboutAShaderFile = 1;

    snprintf(text, sizeof(text),
             "The OpenGL renderer cannot read one of its shader files, so it "
             "has nothing to draw with.\n\n"
             "%s\n%s\n\n"
             "The shaders belong in a shaders folder beside the game's data. "
             "Putting that folder back, or choosing another renderer in the "
             "settings application, is the way on.",
             path ? path : name, why);
    PLT_Message("IRISEngine", text, 1);
}

/* Reads a whole shader file into buf. Returns its length, or -1. */
static int GL_l_i_ReadFile(const char* name, char* buf, int max)
{
    char  path[512];
    FILE* f;
    int   n;

    if (!DPT_b_DataPath("shaders", name, path, sizeof(path)))
    {
        GL_l_SayFileTrouble(name, NULL, "there is no working out where this "
                                        "should be");
        return -1;
    }
    f = fopen(path, "rb");
    if (!f)
    {
        GL_l_SayFileTrouble(name, path, "there is no such file");
        return -1;
    }
    n = (int)fread(buf, 1, (size_t)max - 1, f);
    if (n < 0)
        n = 0;
    buf[n] = 0;

    /* A file that filled the buffer has more to it, and a shader
       truncated mid-statement produces a compile error about the
       wrong thing. */
    if (n == max - 1)
    {
        char why[64];

        snprintf(why, sizeof(why), "it is longer than %d bytes", max - 1);
        fclose(f);
        GL_l_SayFileTrouble(name, path, why);
        return -1;
    }
    fclose(f);
    if (n == 0)
    {
        GL_l_SayFileTrouble(name, path, "it is empty");
        return -1;
    }
    return n;
}

/* Prints whatever the driver has to say about a shader or a program.
   This is the only thing that names a line number, so it is worth the
   buffer. */
static void GL_l_SayLog(const char* what, const char* name, GLuint object,
                        int isProgram)
{
    char    log[1024];
    GLsizei len = 0;

    log[0] = 0;
    if (isProgram)
        GLFN_glGetProgramInfoLog(object, (GLsizei)sizeof(log), &len, log);
    else
        GLFN_glGetShaderInfoLog(object, (GLsizei)sizeof(log), &len, log);
    if (len > (GLsizei)sizeof(log) - 1)
        len = (GLsizei)sizeof(log) - 1;
    if (len < 0)
        len = 0;
    log[len] = 0;
    DBG_OutputDebugString("GL: %s %s:\n%s\n", what, name, log);
}

static GLuint GL_l_ui_CompileStage(GLenum type, const char* name)
{
    char*              source;
    const GLchar*      strings[1];
    GLuint             shader;
    GLint              ok = GL_FALSE;
    int                len;

    source = (char*)malloc(GL_SHADERMAX);
    if (!source)
        return 0;
    len = GL_l_i_ReadFile(name, source, GL_SHADERMAX);
    if (len < 0)
    {
        free(source);
        return 0;
    }

    shader = GLFN_glCreateShader(type);
    if (!shader)
    {
        free(source);
        DBG_OutputDebugString("GL: no shader object for %s\n", name);
        return 0;
    }
    strings[0] = source;
    GLFN_glShaderSource(shader, 1, strings, NULL);
    GLFN_glCompileShader(shader);
    free(source);

    GLFN_glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE)
    {
        GL_l_SayLog("will not compile", name, shader, 0);
        GLFN_glDeleteShader(shader);
        return 0;
    }
    return shader;
}

int GL_b_ProgramLoad(tGlProgram* out, const char* vertName, const char* fragName)
{
    GLint ok = GL_FALSE;

    if (!out)
        return 0;
    memset(out, 0, sizeof(*out));
    if (!vertName || !fragName)
        return 0;

    out->vertex = GL_l_ui_CompileStage(GL_VERTEX_SHADER, vertName);
    if (!out->vertex)
        return 0;
    out->fragment = GL_l_ui_CompileStage(GL_FRAGMENT_SHADER, fragName);
    if (!out->fragment)
    {
        GL_ProgramFree(out);
        return 0;
    }

    out->program = GLFN_glCreateProgram();
    if (!out->program)
    {
        DBG_OutputDebugString("GL: no program object for %s\n", vertName);
        GL_ProgramFree(out);
        return 0;
    }
    GLFN_glAttachShader(out->program, out->vertex);
    GLFN_glAttachShader(out->program, out->fragment);
    GLFN_glLinkProgram(out->program);
    GLFN_glGetProgramiv(out->program, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE)
    {
        GL_l_SayLog("will not link with", fragName, out->program, 1);
        GL_ProgramFree(out);
        return 0;
    }

    /* The stages are detached once linked: the program holds what it
       needs, and leaving them attached keeps two objects alive for
       nothing. They are deleted here too, which marks them for
       deletion rather than deleting them under the program. */
    GLFN_glDetachShader(out->program, out->vertex);
    GLFN_glDetachShader(out->program, out->fragment);
    GLFN_glDeleteShader(out->vertex);
    GLFN_glDeleteShader(out->fragment);
    out->vertex = 0;
    out->fragment = 0;
    return 1;
}

void GL_ProgramFree(tGlProgram* p)
{
    if (!p)
        return;
    if (p->program)
        GLFN_glDeleteProgram(p->program);
    if (p->vertex)
        GLFN_glDeleteShader(p->vertex);
    if (p->fragment)
        GLFN_glDeleteShader(p->fragment);
    memset(p, 0, sizeof(*p));
}

GLint GL_i_ProgramUniform(const tGlProgram* p, const char* name)
{
    GLint loc;

    if (!p || !p->program || !name)
        return -1;
    loc = GLFN_glGetUniformLocation(p->program, name);
    if (loc < 0)
        DBG_OutputDebugString("GL: no uniform %s\n", name);
    return loc;
}
