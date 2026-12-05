#include "settings.h"
#include "datapath.h"
#include "dbg.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* As many videos as any one build is likely to name. An entry past
   this is reported and dropped rather than growing the table. */
#define SET_MAXVIDEOS 32

/* A line longer than this is read in pieces and the remainder
   discarded, which keeps a stray binary file from being mistaken for
   a very long setting. */
#define SET_LINEMAX   512

/* Texture substitutions, over every platform together. Four keys per
   platform is what the shipped file uses; the room is for a few more
   and a few more platforms. */
#define SET_MAXTEXSUBS     64
#define SET_MAXTEXVARIANTS 16

enum { SET_SECTION_NONE, SET_SECTION_DATA, SET_SECTION_VIDEO,
       SET_SECTION_RENDER, SET_SECTION_DISPLAY, SET_SECTION_TEXTURE };

/* Which of the two files is being read. They take different sections
   and a section in the wrong one is worth saying so about rather than
   quietly obeying: a display setting left in engine.ini by an older
   install would otherwise fight the player's own file and win or lose
   by the order they happen to be read in. */
enum { SET_FILE_ENGINE, SET_FILE_USER };

/* The file the messages below name, so they name the one the reader
   is actually in. */
static const char* set_reading = SET_INIFILE;

/* A display setting, and whether the ini said anything about it. The
   two are kept apart because nought is a real answer to most of these
   -- adapter nought is the first adapter, and windowed nought is
   fullscreen -- so "not set" cannot be a value. */
typedef struct sDatSetting
{
    int said;
    int value;
} tDatSetting;

typedef struct sDatVideo
{
    unsigned id;
    char file[SET_NAMEMAX];
} tDatVideo;

static char      set_bigFile[SET_NAMEMAX];
static char      set_specialArray[SET_NAMEMAX] = "jade.spe";
static tDatSetting set_adapter;
static tDatSetting set_mode;
static tDatSetting set_zbuffer;
static tDatSetting set_mipmapping;
static tDatSetting set_windowed;
static tDatSetting set_width;
static tDatSetting set_height;
static tDatSetting set_refresh;
static tDatSetting set_borderless;
static tDatSetting set_relativemouse;
/* Two, because [render] is in both files and the player's answer wins
   over the install's preference. Kept apart rather than letting the
   later read overwrite the earlier, so the precedence is this
   module's rule and not an accident of which file is opened first. */
static char      set_backend[SET_NAMEMAX];
static char      set_userBackend[SET_NAMEMAX];
static char      set_videoDriver[SET_NAMEMAX];

typedef struct sDatTexSub
{
    int      platform;
    unsigned from;
    unsigned to;
} tDatTexSub;

typedef struct sDatTexVariant
{
    int platform;
    int add;
} tDatTexVariant;

static tDatTexSub     set_texSubs[SET_MAXTEXSUBS];
static int            set_texSubNum;
static tDatTexVariant set_texVariants[SET_MAXTEXVARIANTS];
static int            set_texVariantNum;
static int       set_binarized;
static tDatVideo set_videos[SET_MAXVIDEOS];
static int       set_videoNum;

static int SET_l_b_Space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

/* Trims both ends in place and returns the start of what is left. */
static char* SET_l_pc_Trim(char* s)
{
    char* end;

    while (*s && SET_l_b_Space(*s))
        s++;
    end = s + strlen(s);
    while (end > s && SET_l_b_Space(end[-1]))
        end--;
    *end = '\0';
    return s;
}

/* A value may be quoted, which is the only way to give a name with a
   trailing space and the clearest way to give one with spaces in the
   middle. */
static char* SET_l_pc_Unquote(char* s)
{
    size_t len = strlen(s);

    if (len >= 2 && s[0] == '"' && s[len - 1] == '"')
    {
        s[len - 1] = '\0';
        return s + 1;
    }
    return s;
}

static int SET_l_b_SameWord(const char* a, const char* b)
{
    while (*a && *b)
    {
        char ca = *a;
        char cb = *b;

        if (ca >= 'A' && ca <= 'Z')
            ca = (char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z')
            cb = (char)(cb - 'A' + 'a');
        if (ca != cb)
            return 0;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

/* 1, yes, true and on all mean on, and so does any other number that
   is not zero. Anything else is off. */
static int SET_l_b_Flag(const char* v)
{
    if (SET_l_b_SameWord(v, "yes") || SET_l_b_SameWord(v, "true")
        || SET_l_b_SameWord(v, "on"))
        return 1;
    return atoi(v) != 0;
}

static void SET_l_CopyName(char* dest, const char* src)
{
    size_t n = strlen(src);

    if (n >= SET_NAMEMAX)
        n = SET_NAMEMAX - 1;
    memcpy(dest, src, n);
    dest[n] = '\0';
}

/* The key under [video] is the id the script passes, and the whole
   32-bit range of it is in use -- what gets pushed is a resource key,
   not a small index, so 0x3001978F is the natural way to write one
   and a key with the top bit set does not fit a positive int. So this
   takes hex with a 0x prefix as well as decimal, reads it as unsigned
   32-bit, and insists the whole key is a number and nothing else: a
   mistyped key is worth saying so about rather than silently becoming
   id 0, which atoi alone would do. */
static int SET_l_b_Id(const char* s, unsigned* out)
{
    const char* p = s;
    char* end;
    unsigned long v;
    int base = 10;
    int negate = 0;

    if (*p == '-')
    {
        negate = 1;
        p++;
    }
    else if (*p == '+')
    {
        p++;
    }
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X'))
    {
        base = 16;
        p += 2;
        if (negate)
            return 0;      /* -0x... is not a spelling anyone means */
    }
    if (!*p)
        return 0;

    errno = 0;
    v = strtoul(p, &end, base);
    if (*end || errno == ERANGE)
        return 0;

    /* The range is the key's 32 bits, whichever base it was written
       in. strtoul is 64-bit wide here, so without this a hex id with
       nine digits would quietly keep only the low eight. */
    if (v > (negate ? 0x80000000ul : 0xFFFFFFFFul))
        return 0;

    *out = negate ? (unsigned)(0u - (unsigned)v) : (unsigned)v;
    return 1;
}

static void SET_l_AddVideo(unsigned id, const char* file)
{
    int i;

    for (i = 0; i < set_videoNum; i++)
    {
        if (set_videos[i].id == id)
        {
            /* a repeated id: the last one wins, which is what an ini
               reader is normally taken to do */
            SET_l_CopyName(set_videos[i].file, file);
            return;
        }
    }
    if (set_videoNum >= SET_MAXVIDEOS)
    {
        DBG_OutputDebugString("%s: more than %d videos, id 0x%08X dropped\n",
                              set_reading, SET_MAXVIDEOS, id);
        return;
    }
    set_videos[set_videoNum].id = id;
    SET_l_CopyName(set_videos[set_videoNum].file, file);
    set_videoNum++;
}

/* A substitution for one platform. A repeated key replaces the earlier
   one, as everywhere else in this reader. */
static void SET_l_AddTexSub(int platform, unsigned from, unsigned to)
{
    int i;

    for (i = 0; i < set_texSubNum; i++)
    {
        if (set_texSubs[i].platform == platform
            && set_texSubs[i].from == from)
        {
            set_texSubs[i].to = to;
            return;
        }
    }
    if (set_texSubNum >= SET_MAXTEXSUBS)
    {
        DBG_OutputDebugString("%s: more than %d texture substitutions,"
                              " 0x%08X for platform %d dropped\n",
                              set_reading, SET_MAXTEXSUBS, from, platform);
        return;
    }
    set_texSubs[set_texSubNum].platform = platform;
    set_texSubs[set_texSubNum].from = from;
    set_texSubs[set_texSubNum].to = to;
    set_texSubNum++;
}

static void SET_l_SetTexVariant(int platform, int add)
{
    int i;

    for (i = 0; i < set_texVariantNum; i++)
    {
        if (set_texVariants[i].platform == platform)
        {
            set_texVariants[i].add = add;
            return;
        }
    }
    if (set_texVariantNum >= SET_MAXTEXVARIANTS)
    {
        DBG_OutputDebugString("%s: more than %d platforms with a texture"
                              " variant, %d dropped\n",
                              set_reading, SET_MAXTEXVARIANTS, platform);
        return;
    }
    set_texVariants[set_texVariantNum].platform = platform;
    set_texVariants[set_texVariantNum].add = add;
    set_texVariantNum++;
}

unsigned SET_ul_TextureKey(int platform, unsigned key)
{
    int i;

    for (i = 0; i < set_texSubNum; i++)
    {
        if (set_texSubs[i].platform == platform && set_texSubs[i].from == key)
            return set_texSubs[i].to;
    }
    return key;
}

int SET_i_TextureVariant(int platform)
{
    int i;

    for (i = 0; i < set_texVariantNum; i++)
    {
        if (set_texVariants[i].platform == platform)
            return set_texVariants[i].add;
    }
    return 0;
}

static void SET_l_Setting(int which, int section, int platform,
                          char* key, char* value)
{
    unsigned id;

    if (section == SET_SECTION_DATA)
    {
        if (SET_l_b_SameWord(key, "bigfile"))
            SET_l_CopyName(set_bigFile, value);
        else if (SET_l_b_SameWord(key, "specialarray"))
            SET_l_CopyName(set_specialArray, value);
        else if (SET_l_b_SameWord(key, "binarized"))
            set_binarized = SET_l_b_Flag(value);
        else
            DBG_OutputDebugString("%s: [data] has no setting \"%s\"\n",
                                  set_reading, key);
        return;
    }
    if (section == SET_SECTION_RENDER)
    {
        if (SET_l_b_SameWord(key, "backend"))
            SET_l_CopyName(which == SET_FILE_USER ? set_userBackend
                                                  : set_backend, value);
        else
            DBG_OutputDebugString("%s: [render] has no setting \"%s\"\n",
                                  set_reading, key);
        return;
    }
    if (section == SET_SECTION_DISPLAY)
    {
        /* The one setting in this section that is a name rather than a
           number, so it is taken before the table of numbers. */
        if (SET_l_b_SameWord(key, "videodriver"))
        {
            SET_l_CopyName(set_videoDriver, value);
            return;
        }
        static const struct { const char* name; tDatSetting* where; } known[] = {
            { "adapter",    &set_adapter },
            { "mode",       &set_mode },
            { "zbuffer",    &set_zbuffer },
            { "mipmapping", &set_mipmapping },
            { "windowed",   &set_windowed },
            { "width",      &set_width },
            { "height",     &set_height },
            { "refresh",    &set_refresh },
            { "borderless", &set_borderless },
            { "relativemouse", &set_relativemouse }
        };
        int i;

        for (i = 0; i < (int)(sizeof(known) / sizeof(known[0])); ++i)
        {
            if (SET_l_b_SameWord(key, known[i].name))
            {
                char* end = 0;
                long  v = strtol(value, &end, 0);

                if (end == value || (end && *end))
                    DBG_OutputDebugString("%s: [display] %s is not a number: \"%s\"\n",
                                          set_reading, key, value);
                else
                {
                    known[i].where->value = (int)v;
                    known[i].where->said = 1;
                }
                return;
            }
        }
        DBG_OutputDebugString("%s: [display] has no setting \"%s\"\n",
                              set_reading, key);
        return;
    }
    if (section == SET_SECTION_VIDEO)
    {
        if (SET_l_b_Id(key, &id))
            SET_l_AddVideo(id, value);
        else
            DBG_OutputDebugString("%s: [video] key \"%s\" is not an id\n",
                                  set_reading, key);
        return;
    }
    if (section == SET_SECTION_TEXTURE)
    {
        unsigned to;

        /* The one named setting in the section, so it is taken before
           the keys are read as numbers. */
        if (SET_l_b_SameWord(key, "variant"))
        {
            char* end = 0;
            long  v = strtol(value, &end, 0);

            if (end == value || (end && *end))
                DBG_OutputDebugString("%s: [texture.%d] variant is not a"
                                      " number: \"%s\"\n",
                                      set_reading, platform, value);
            else
                SET_l_SetTexVariant(platform, (int)v);
            return;
        }
        if (!SET_l_b_Id(key, &id))
            DBG_OutputDebugString("%s: [texture.%d] key \"%s\" is not a"
                                  " texture key\n",
                                  set_reading, platform, key);
        else if (!SET_l_b_Id(value, &to))
            DBG_OutputDebugString("%s: [texture.%d] 0x%08X is given \"%s\","
                                  " which is not a texture key\n",
                                  set_reading, platform, id, value);
        else
            SET_l_AddTexSub(platform, id, to);
        return;
    }
    DBG_OutputDebugString("%s: \"%s\" is outside any section\n",
                          set_reading, key);
}

/* What a fresh pass over the files starts from. Out here rather than
   in the reader because the reader runs once per file and the second
   pass must not throw away the first's answers. */
static void SET_l_Reset(void)
{
    static tDatSetting* const display[] = {
        &set_adapter, &set_mode, &set_zbuffer, &set_mipmapping,
        &set_windowed, &set_width, &set_height, &set_refresh,
        &set_borderless, &set_relativemouse
    };
    int i;

    set_bigFile[0] = '\0';
    set_backend[0] = '\0';
    set_userBackend[0] = '\0';
    set_videoDriver[0] = '\0';
    set_binarized = 0;
    set_videoNum = 0;
    set_texSubNum = 0;
    set_texVariantNum = 0;
    /* The display settings as well, which nothing used to clear
       because nothing used to read twice. Leaving them would make a
       second pass keep what the first found in a file that has since
       been changed or taken away -- and "not set" is the answer the
       renderer's own message hangs on, so a stale one is worse than
       most. */
    for (i = 0; i < (int)(sizeof(display) / sizeof(display[0])); ++i)
    {
        display[i]->said = 0;
        display[i]->value = 0;
    }
}

/* [texture.<platform id>]. Answers 0 when the name is not a texture
   section at all, so the caller carries on down its chain; answers 1
   with the id, or 1 with SET_NO_PLATFORM when the name is a texture
   section whose id is missing or unreadable, which is reported here
   because the caller cannot tell the two apart afterwards. */
static int SET_l_b_i_TexturePlatform(const char* s, int* platform)
{
    const char* p;
    char* end;
    long v;

    if (strncmp(s, "texture", 7) != 0)
        return 0;
    p = s + 7;
    *platform = SET_NO_PLATFORM;
    if (*p != '.')
    {
        DBG_OutputDebugString("%s: [%s] names no platform, so nothing in it"
                              " would apply; write [texture.<id>]\n",
                              set_reading, s);
        return 1;
    }
    p++;
    if (!*p)
    {
        DBG_OutputDebugString("%s: [%s] has no platform id after the dot\n",
                              set_reading, s);
        return 1;
    }
    end = 0;
    v = strtol(p, &end, 0);
    if (end == p || (end && *end) || v < INT_MIN || v > INT_MAX)
    {
        DBG_OutputDebugString("%s: [%s] platform \"%s\" is not a number\n",
                              set_reading, s, p);
        return 1;
    }
    *platform = (int)v;
    return 1;
}

static void SET_l_Read(const char* path, const char* shown, int which)
{
    FILE* f;
    char line[SET_LINEMAX];
    int section = SET_SECTION_NONE;
    int sectionPlatform = SET_NO_PLATFORM;

    set_reading = shown;
    f = fopen(path, "r");
    if (!f)
        return;        /* no ini is not a problem; the game has its command line */

    while (fgets(line, sizeof(line), f))
    {
        char* s;
        char* eq;

        /* a line too long for the buffer: take what fits and drop the
           rest, so the remainder is not read as a setting of its own */
        if (!strchr(line, '\n') && !feof(f))
        {
            int c;

            while ((c = fgetc(f)) != EOF && c != '\n')
                ;
        }

        s = SET_l_pc_Trim(line);
        if (!*s || *s == ';' || *s == '#')
            continue;

        if (*s == '[')
        {
            char* close = strchr(s, ']');

            if (!close)
            {
                DBG_OutputDebugString("%s: unclosed section \"%s\"\n",
                                      set_reading, s);
                continue;
            }
            *close = '\0';
            s = SET_l_pc_Trim(s + 1);
            if (SET_l_b_SameWord(s, "display"))
            {
                /* The player's, and only there. An install that still
                   has one of these is told so by name, because the
                   symptom otherwise is a resolution that went back to
                   what it was and nothing saying why. */
                if (which == SET_FILE_USER)
                    section = SET_SECTION_DISPLAY;
                else
                {
                    section = SET_SECTION_NONE;
                    DBG_OutputDebugString(
                        "%s: [display] belongs in %s beside your saves now"
                        " and is ignored here\n", set_reading, SET_USERFILE);
                }
            }
            else if (SET_l_b_SameWord(s, "render"))
            {
                /* The one section both files may carry. Which
                   renderer to draw through is the player's choice to
                   make and change, and the install's to have an
                   opinion about; SET_pc_Backend settles which of the
                   two is in force, so neither file has to be read
                   before the other for the answer to come out right. */
                section = SET_SECTION_RENDER;
            }
            else if (which == SET_FILE_USER)
            {
                /* And the other way about: the install's sections are
                   the install's. Taking them from here would let a
                   file in the player's directory say where the game
                   reads its data from. */
                section = SET_SECTION_NONE;
                DBG_OutputDebugString("%s: [%s] belongs in %s and is ignored"
                                      " here\n", set_reading, s, SET_INIFILE);
            }
            else if (SET_l_b_SameWord(s, "data"))
                section = SET_SECTION_DATA;
            else if (SET_l_b_SameWord(s, "video"))
                section = SET_SECTION_VIDEO;
            else if (SET_l_b_i_TexturePlatform(s, &sectionPlatform))
            {
                /* A texture section. Whether its id was usable is the
                   helper's to say, and it has said so: without one
                   there is nothing for the entries to apply to. */
                section = sectionPlatform != SET_NO_PLATFORM
                        ? SET_SECTION_TEXTURE : SET_SECTION_NONE;
            }
            else
            {
                section = SET_SECTION_NONE;
                DBG_OutputDebugString("%s: unknown section [%s]\n",
                                      set_reading, s);
            }
            continue;
        }

        eq = strchr(s, '=');
        if (!eq)
        {
            DBG_OutputDebugString("%s: \"%s\" is not a setting\n",
                                  set_reading, s);
            continue;
        }
        *eq = '\0';
        SET_l_Setting(which, section, sectionPlatform, SET_l_pc_Trim(s),
                      SET_l_pc_Unquote(SET_l_pc_Trim(eq + 1)));
    }

    fclose(f);
}

void SET_InitModule(void)
{
    char path[512];

    SET_l_Reset();

    /* Beside the executable, not in the working directory: a game
       started from a shortcut has whatever working directory the
       shortcut says, and the install's settings are part of the
       install. */
    if (DPT_b_ExePath(SET_INIFILE, path, sizeof(path)))
        SET_l_Read(path, SET_INIFILE, SET_FILE_ENGINE);
    else
        SET_l_Read(SET_INIFILE, SET_INIFILE, SET_FILE_ENGINE);

    /* And the player's own, beside the saves. The directory is made on
       the way if it is not there yet, which is what makes this the
       file the settings application can write: the game has already
       had to be able to write there to save at all. */
    if (DPT_b_UserPath(SET_USERFILE, path, sizeof(path)))
        SET_l_Read(path, SET_USERFILE, SET_FILE_USER);
}

const char* SET_pc_SpecialArray(void)
{
    return set_specialArray;
}

/* One shape for all seven: say whether the ini mentioned it, and
   write the value only if it did. */
#define SET_DISPLAY_READER(fn, var)        \
    int fn(int* out)                       \
    {                                      \
        if (!var.said)                     \
            return 0;                      \
        if (out)                           \
            *out = var.value;              \
        return 1;                          \
    }

SET_DISPLAY_READER(SET_b_DisplayAdapter,    set_adapter)
SET_DISPLAY_READER(SET_b_DisplayMode,       set_mode)
SET_DISPLAY_READER(SET_b_DisplayZBuffer,    set_zbuffer)
SET_DISPLAY_READER(SET_b_DisplayMipMapping, set_mipmapping)
SET_DISPLAY_READER(SET_b_DisplayWindowed,   set_windowed)
SET_DISPLAY_READER(SET_b_DisplayWidth,      set_width)
SET_DISPLAY_READER(SET_b_DisplayHeight,     set_height)
SET_DISPLAY_READER(SET_b_DisplayRefresh,    set_refresh)
SET_DISPLAY_READER(SET_b_DisplayBorderless, set_borderless)
SET_DISPLAY_READER(SET_b_DisplayRelativeMouse, set_relativemouse)

const char* SET_pc_BigFile(void)
{
    return set_bigFile[0] ? set_bigFile : NULL;
}

/* Which of SDL's window-system backends to draw through, for a
   machine where the one it would choose does not serve. Nothing says
   nothing: SDL picks, which is what it should normally do. */
const char* SET_pc_VideoDriver(void)
{
    return set_videoDriver[0] ? set_videoDriver : NULL;
}

const char* SET_pc_Backend(void)
{
    /* The player's answer first. An install that would rather have
       one renderer still says so in engine.ini, and that is what a
       player who has never chosen gets -- but a player who has chosen
       is not overruled by the install they chose it on. */
    if (set_userBackend[0])
        return set_userBackend;
    return set_backend[0] ? set_backend : NULL;
}

int SET_b_Binarized(void)
{
    return set_binarized;
}

const char* SET_pc_Video(int id)
{
    int i;

    /* compared as the 32 bits that were pushed, so a key written in
       the file as hex and one written as a decimal match the same
       call whichever way round they are spelled */
    for (i = 0; i < set_videoNum; i++)
    {
        if (set_videos[i].id == (unsigned)id)
            return set_videos[i].file[0] ? set_videos[i].file : NULL;
    }
    return NULL;
}
