#include "common.h"
#include "memory.h"
#include "bigfiles.h"
#include "basic_array.h"
#include "sound.h"
#include "dbg.h"
#include "graphicsobjects/gro_common.h"
#include "textget.h"
#include "loading.h"
#include "fileio.h"
#include "settings.h"
#include "datapath.h"
#include "loadstat.h"

int LOA_gb_CompressBin = 1;

char LOA_ReadChar(char** offset, char* retVal, char readMode)
{
    char result;
    int size;

    result = 0;
    if ((readMode & 2) != 0 && LOA_gb_SpeedMode && BIG_gi_ReadMode == 2)
    {
        size = 0;
    }
    else
    {
        result = **offset;
        size = 1;
    }
    *offset += size;
    if (retVal)
        *retVal = result;
    return result;
}

void LOA_ReadSpriteMapper(char** offset, tSpgSpriteMapperStruct* retVal, char readMode)
{
    if (retVal)
    {
        LOA_ReadChar(offset, &retVal->b1, readMode);
        LOA_ReadChar(offset, &retVal->b2, readMode);
        LOA_ReadChar(offset, &retVal->b3, readMode);
        LOA_ReadChar(offset, &retVal->b4, readMode);
        LOA_ReadChar(offset, &retVal->b5, readMode);
        LOA_ReadChar(offset, &retVal->b6, readMode);
        LOA_ReadChar(offset, &retVal->b7, readMode);
        LOA_ReadChar(offset, &retVal->b8, readMode);
    }
    else if ((readMode & 2) == 0 || !LOA_gb_SpeedMode || BIG_gi_ReadMode != 2)
    {
        *offset += 8;
    }
}

int LOA_ReadLong(char** offset, uint32_t* retVal, char readMode)
{
    int result;
    int size;

    result = 0;
    if ((readMode & 2) != 0 && LOA_gb_SpeedMode && BIG_gi_ReadMode == 2)
    {
        size = 0;
    }
    else
    {
        result = *(uint32_t*)*offset;
        size = 4;
    }
    *offset += size;
    if (retVal)
        *retVal = result;
    return result;
}

uint16_t LOA_ReadShort(char** offset, uint16_t* retVal, char readMode)
{
    int size;
    int16_t result;

    size = 2;
    result = 0;
    if ((readMode & 2) != 0 && LOA_gb_SpeedMode && BIG_gi_ReadMode == 2)
        size = 0;
    else
        result = *(uint16_t*)*offset;
    *offset += size;
    if (retVal)
        *retVal = result;
    return result;
}

float LOA_ReadFloat(char** offset, float* out, char readMode)
{
    float result;
    int size;

    result = 0.0;
    if ((readMode & 2) != 0 && LOA_gb_SpeedMode && BIG_gi_ReadMode == 2)
    {
        size = 0;
    }
    else
    {
        result = *(float*)*offset;
        size = 4;
    }
    *offset += size;
    if (out)
        *out = result;
    return result;
}

char** LOA_ReadCharArray(char** offset, char* retVal, unsigned int len, char readMode)
{
    char** result;

    result = offset;
    if (retVal)
        memcpy(retVal, *offset, len);
    if ((readMode & 2) != 0 && LOA_gb_SpeedMode && BIG_gi_ReadMode == 2)
        *offset = *offset;
    else
        *offset += len;
    return result;
}

void LOA_ReadString(char** offset, char* retVal, int len, char readMode)
{
    if (retVal)
    {
        *retVal = 0;
        LOA_ReadCharArray(offset, retVal, len, readMode);
        retVal[len - 1] = 0;
    }
    else if ((readMode & 2) == 0 || !LOA_gb_SpeedMode || BIG_gi_ReadMode != 2)
    {
        *offset += len;
    }
}

int LOA_ReadBinFileHeader(char** offset, uint32_t* retVal, char readMode)
{
    return LOA_ReadLong(offset, retVal, readMode);
}

void LOA_ReadVector(char** offset, Vec3* retVal, int readMode)
{
    if (retVal)
    {
        LOA_ReadFloat(offset, &retVal->x, readMode);
        LOA_ReadFloat(offset, &retVal->y, readMode);
        LOA_ReadFloat(offset, &retVal->z, readMode);
    }
    else if ((readMode & 2) == 0 || !LOA_gb_SpeedMode || BIG_gi_ReadMode != 2)
    {
        *offset += sizeof(Vec3);
    }
}

void LOA_ReadMatrix(char** offset, Mtx4x4* retVal, int readMode)
{
    if (retVal)
    {
        LOA_ReadFloat(offset, &retVal->v1.x, readMode);
        LOA_ReadFloat(offset, &retVal->v1.y, readMode);
        LOA_ReadFloat(offset, &retVal->v1.z, readMode);
        LOA_ReadFloat(offset, &retVal->_m14, readMode);
        LOA_ReadFloat(offset, &retVal->v2.x, readMode);
        LOA_ReadFloat(offset, &retVal->v2.y, readMode);
        LOA_ReadFloat(offset, &retVal->v2.z, readMode);
        LOA_ReadFloat(offset, &retVal->_m24, readMode);
        LOA_ReadFloat(offset, &retVal->v3.x, readMode);
        LOA_ReadFloat(offset, &retVal->v3.y, readMode);
        LOA_ReadFloat(offset, &retVal->v3.z, readMode);
        LOA_ReadFloat(offset, &retVal->_m34, readMode);
        LOA_ReadVector(offset, &retVal->Pos, readMode);
        LOA_ReadFloat(offset, &retVal->w, readMode);
        LOA_ReadLong(offset, &retVal->mtxflag, readMode);
    }
    else if ((readMode & 2) == 0 || !LOA_gb_SpeedMode || BIG_gi_ReadMode != 2)
    {
        *offset += sizeof(Mtx4x4);
    }
}

void LOA_ReadQuaternion(char** offset, Quat4* retVal, int readMode)
{
    if (retVal)
    {
        LOA_ReadFloat(offset, &retVal->q1, readMode);
        LOA_ReadFloat(offset, &retVal->q2, readMode);
        LOA_ReadFloat(offset, &retVal->q3, readMode);
        LOA_ReadFloat(offset, &retVal->q4, readMode);
    }
    else if ((readMode & 2) == 0 || !LOA_gb_SpeedMode || BIG_gi_ReadMode != 2)
    {
        *offset += sizeof(Quat4);
    }
}

void LOA_ReadCompressedQuaternion(char** offset, CompressedQuat* retVal, char readMode)
{
    if (retVal)
    {
        LOA_ReadShort(offset, &retVal->s1, readMode);
        LOA_ReadShort(offset, &retVal->s2, readMode);
        LOA_ReadShort(offset, &retVal->s3, readMode);
    }
    else if ((readMode & 2) == 0 || !LOA_gb_SpeedMode || BIG_gi_ReadMode != 2)
    {
        *offset += sizeof(CompressedQuat);
    }
}

void LOA_ReadUltraCompressedQuaternion(char** offset, UltraCompressedQuat* retVal, char readMode)
{
    if (retVal)
    {
        LOA_ReadShort(offset, &retVal->s1, readMode);
        LOA_ReadChar(offset, &retVal->b2, readMode);
        LOA_ReadChar(offset, &retVal->b3, readMode);
    }
    else if ((readMode & 2) == 0 || !LOA_gb_SpeedMode || BIG_gi_ReadMode != 2)
    {
        *offset += sizeof(UltraCompressedQuat);
    }
}

void LOA_ReadAINode(char** offset, tAINode* retVal, int readMode)
{
    if (retVal)
    {
        LOA_ReadLong(offset, &retVal->val, readMode);
        LOA_ReadShort(offset, &retVal->val2, readMode);
        LOA_ReadChar(offset, &retVal->flags, readMode);
        LOA_ReadChar(offset, &retVal->category, readMode);
    }
    else if ((readMode & 2) == 0 || !LOA_gb_SpeedMode || BIG_gi_ReadMode != 2)
    {
        *offset += AI_NODE_FILE_BYTES;
    }
}

void LOA_ReadAILocal(char** offset, tAILocal* retVal, int readMode)
{
    if (retVal)
    {
        LOA_ReadLong(offset, &retVal->offset, readMode);
        LOA_ReadLong(offset, &retVal->type, readMode);
        LOA_ReadString(offset, retVal->name, 30, readMode);
        LOA_ReadShort(offset, 0, 2);
    }
    else if ((readMode & 2) == 0 || !LOA_gb_SpeedMode || BIG_gi_ReadMode != 2)
    {
        *offset += sizeof(tAILocal);
    }
}

void LOA_MakeFileRef(int key, void* retVal, void* (*func)(uint32_t), char flags)
{
    int lastRef;
    loaStackElem* stackElem;

    if (!key || key == -1)
    {
        if (retVal)
            *(void**)retVal = 0;
    }
    else
    {
        lastRef = LOA_gi_LastRef;
        stackElem = &LOA_gast_Stack[LOA_gi_LastRef];
        stackElem->key = key;
        stackElem->retValPtr = retVal;
        stackElem->funcPtr = func;
        LOA_lastElem = stackElem;
        stackElem->flags = flags;
        LOA_gi_LastRef = (lastRef + 1) % 5000;
    }
}

uint8_t LOA_HashPos(uint32_t pos)
{
    return (pos >> 8) + pos;
}

int LOA_ul_SearchAddress(int pos)
{
    uint8_t hash = LOA_HashPos(pos);
    return BAS_bsearch(pos, &LOA_gst_Array[hash]);
}

/* The parameter is what the store holds against the thing, which is a
   handle on a build with wide pointers and the address itself where
   they already fit -- so what a caller passes is HDL_ul_Handle of the
   thing, not the thing. The name says position and never meant one:
   the lookup below is the by-value array.

   The handle goes with the entry. A caller asking for an address the
   store never had made one by asking for its handle, so giving it up
   here is what keeps that from accumulating. */
void LOA_DeleteAddress(int pos)
{
    uint8_t hash;
    uint32_t val = 0;

    BAS_bdeletegetval(pos, &LOA_gst_InvArray, &val);
    if (val)
    {
        hash = LOA_HashPos(val);
        BAS_bdeletegetval(val, &LOA_gst_Array[hash], &val);
    }
    HDL_Release(HDL_p_Pointer((uint32_t)pos));
}

void LOA_AddPosAddress(unsigned int pos, unsigned int address)
{
    uint8_t hash;

    hash = LOA_HashPos(pos);
    BAS_binsert(pos, address, &LOA_gst_Array[hash]);
    BAS_binsert(address, pos, &LOA_gst_InvArray);
}

int LOA_ul_GetCurrentKey()
{
    return LOA_gast_Stack[LOA_gi_CurRef].key;
}

BOOL LOA_IsSpecial(unsigned int key)
{
    if (BIG_gi_ReadMode)
        return BAS_bsearch(key, &LOA_gst_SpecialArray) != -1;
    else
        return FALSE;
}

void LOA_AddKeyToSpecialArray(int key)
{
    BAS_binsert(key, 1, &LOA_gst_SpecialArray);
}

void LOA_KillSpecialArray()
{
    BAS_bfree(&LOA_gst_SpecialArray);
}

void LOA_Resolve()
{
    loaStackElem* currElem;
    int position;
    int stored;
    void* addr;
    void** retValPtr;
    char tmpStr[100];

    BIG_gb_CanCache = 1;
    for (; LOA_gi_CurRef % 5000 != LOA_gi_LastRef; LOA_gi_CurRef = (LOA_gi_CurRef + 1) % 5000)
    {
        currElem = &LOA_gast_Stack[LOA_gi_CurRef];
        LOA_gpst_CurRef = currElem;
        position = BIG_ul_SearchKeyToPos(currElem->key);
        if (position == -1)
        {
            if ((currElem->flags & 1) != 0)
            {
                sprintf(tmpStr, "Key does not exist (%x)", currElem->key);
                DBG_assert(0, __FILE__, __LINE__, "", tmpStr, NULL, 1);
            }
        }
        else
        {
            stored = LOA_ul_SearchAddress(position);
            if (stored == LOA_ADDRESS_NOT_FOUND)
            {
                addr = (void*)(currElem->funcPtr)(position);
                if ((currElem->flags & 4) == 0)
                {
                    if (position)
                        LOA_AddPosAddress(position, HDL_ul_Handle(addr));
                }
            }
            else
            {
                addr = LOA_p_FromStored(stored);
                /* Flag 8: the callback counts its own references, so it
                   is called for a file that is already loaded too. It
                   finds the address itself and reads nothing. */
                if ((currElem->flags & 8) != 0)
                    addr = (void*)(currElem->funcPtr)(position);
            }
            /* A graphics object reached through a reference always
               has an interface, so one without is not the object the
               reference asked for. Naming the key here is half of it;
               the other half is whether the address came out of the
               store or off a fresh load, which is the difference
               between a stale entry and a broken loader. */
            if (currElem->funcPtr
                    == (void* (*)(uint32_t))GEO_ul_Load_ObjectCallback
                && addr && !((tGroGeneric*)addr)->intf)
            {
                char where[160];

                MEM_DescribeBlock(addr, where, sizeof(where));
                DBG_OutputDebugString(
                    "gro ref: key %#x at position %#x resolved to %p with no "
                    "interface -- %s (stored %#x), %s\n",
                    currElem->key, position, addr,
                    stored == LOA_ADDRESS_NOT_FOUND
                        ? "freshly loaded"
                        : "handed back by the store",
                    (unsigned int)stored, where);
            }
            retValPtr = currElem->retValPtr;
            if (retValPtr)
                *retValPtr = addr;
        }
    }
    BIG_FreeGlobalBuffer();
    BIG_gb_CanCache = 0;
}

/* Where in the file we are, as a number. fgetpos answers with an
   opaque token instead, which cannot be turned into one. */
long long call_fgetpos(FILE* Stream)
{
    return FIO_i64_Tell(Stream);
}

void LOA_LoadSpecialArray()
{
    FILE* fp;
    unsigned int len;
    unsigned int num;
    int key;
    char spePath[512];

    BAS_binit(&LOA_gst_SpecialArray, 4000);
    /* jade.spe unless engine.ini names another, and beside the
       executable rather than in the working directory -- it is part
       of the install like the big file. */
    if (!DPT_b_ExePath(SET_pc_SpecialArray(), spePath, sizeof(spePath)))
        return;
    fp = fopen(spePath, "rb");
    if (fp)
    {
        BIG_fseek(fp, 0, 2);
        len = (unsigned int)call_fgetpos(fp);
        BIG_fseek(fp, 0, 0);
        if (len > 0)
        {
            num = ((len - 1) >> 2) + 1;
            do
            {
                size_t got = fread(&key, 4u, 1u, fp);

                (void)got;
                LOA_AddKeyToSpecialArray(key);
                --num;
            } while (num);
        }
        fclose(fp);
    }
}

void LOA_BeforeLoading()
{
    BASStruct* currArrElem;

    currArrElem = LOA_gst_Array;
    do
        BAS_binit(currArrElem++, 80);
    while (currArrElem <= &LOA_gst_Array[255]);

    BAS_binit(&LOA_gst_InvArray, 10000);

    LOA_gi_LastRef = 0;
    LOA_gi_CurRef = 0;
}

void LOA_InitModule(void)
{
    LOA_BeforeLoading();
}

void LOA_AfterLoading()
{
    BASStruct* currArrElem;

    currArrElem = LOA_gst_Array;
    do
        BAS_bfree(currArrElem++);
    while (currArrElem <= &LOA_gst_Array[255]);
    
    BAS_bfree(&LOA_gst_InvArray);

    LOA_gi_LastRef = 0;
    LOA_gi_CurRef = 0;
}

void LOA_BeginSpeedMode(int key)
{
    int binKey;
    unsigned int pos;

    if (ENG_PlatformID == 2)
    {
        BIGcomp_M_BlockSize = 0x3E800;
        BIGcomp_M_CompressedSize = 0x80000;
    }
    binKey = key;
    gi_TestBin = -1;
    if (key == 0xFF800000 || key == 0xFF400000 || (key & 0xFF000000) == 0xFD000000 || (key & 0xFF000000) == 0xFE000000)
    {
        LOA_sb_ActivateSoundLoadAfterBin = 0;
    }
    else
    {
        LOA_sb_ActivateSoundLoadAfterBin = 1;
        SND_gst_Params.sndMatrixRef = 0;
        dword_98F20C = 1;
    }
    if (!LOA_gb_SpeedMode)
    {
        SND_StreamStopAll();
        if (key != 0xFF400000 && key != 0xFF800000 && (key & 0xFF000000) != 0xFE000000 && (key & 0xFF000000) != 0xFD000000)
            SND_NotifyNewLoading();
        return;
    }
    if (!LOA_ul_BinKey && (key == 0xFF800000 || key == 0xFF400000 || (key & 0xFF000000) == 0xFE000000))
        return;
    LOA_sb_ActivateSoundLoadAfterBin = 0;
    if (key == 0xFF400000)
    {
        gi_TestBin = 4;
        binKey = LOA_ul_BinKey & 0xFFFFF | 0xFF400000;
        LOA_gb_CompressBin = 0;
    }
    else if (key == 0xFF800000)
    {
        binKey = LOA_ul_BinKey & 0xFFFFF | 0xFF800000;
        gi_TestBin = 1;
        LOA_gb_CompressBin = 1;
        ++dword_98F210;
    }
    else if ((key & 0xFF000000) == 0xFE000000)
    {
        gi_TestBin = 3;
        LOA_gb_CompressBin = 1;
    }
    else
    {
        if ((key & 0xFF000000) != 0xFD000000)     // ez a world bin
        {
            SND_NotifyNewLoading();
            if (!SND_gc_NoSound)
                SND_StreamStopAll();

            gi_TestBin = 0;
            binKey = key & 0xFFFFF | 0xFF000000;
            LOA_gb_CompressBin = 1;
            LOA_sb_ActivateSoundLoadAfterBin = 1;
        }
        else
        {
            gi_TestBin = 2;
            binKey = (key ^ LOA_ul_BinKey) & 0xFFFFF ^ key;
            LOA_gb_CompressBin = 1;
        }
    }
    LOA_ul_BinKey = binKey;
    BIG_gi_ReadSeek = 0;
    BIG_gp_ReadBuffer = 0;
    BIG_gp_CompressedBuffer = 0;
    BIG_gi_ReadSize = 0;
    BIG_gi_ReadMode = 0;
    pos = BIG_ul_SearchKeyToPos(binKey);           // speedmodeban (ami itt mindig lesz) a key-el tér vissza
                                                  // 
    if (pos != -1)                               // szóval ez itt mindig teljesül
    {
        BIG_gul_ReadPos = pos;
        BIG_gi_ReadMode = 2;
        BIG_gi_ReadSize = 0x200000;
        BIG_gi_ReadSeek = 0;
        BIG_gi_RealSeek = 0;
    }
}

char* LOA_FetchBuffer(int size)
{
    char* currOffset;

    currOffset = NULL;
    if (!LOA_gb_SpeedMode || BIG_gi_ReadMode != 2)
        return 0;
    currOffset = 0;
    BIG_SpeedMode_fread(&currOffset, size, BIG_gst.CLibFileHandle);
    return currOffset;
}

char* LOA_FetchFile(int* sizeRet)
{
    char* currOffset;
    int size;

    if (!LOA_gb_SpeedMode || BIG_gi_ReadMode != 2)
        return 0;
    currOffset = 0;
    BIG_SpeedMode_fread(&currOffset, 4, BIG_gst.CLibFileHandle);
    LOA_ReadBinFileHeader(&currOffset, &size, 8);
    *sizeRet = size;
    return LOA_FetchBuffer(size);
}

void LOA_CloseModule(void)
{
    LOA_AfterLoading();
}

void LOA_EndSpeedMode()
{
    int langKey;

    if (LOA_gb_SpeedMode)
    {
        if (BIG_gp_ReadBuffer && BIG_gi_ReadMode == 2)
        {
            MEM_FreeFromEnd(BIG_gp_ReadBuffer);
            if (BIG_gp_CompressedBufferPtrBackup)
                MEM_Free(BIG_gp_CompressedBufferPtrBackup);
            BIG_gp_ReadBuffer = 0;
            BIG_gp_CompressedBuffer = 0;
        }
        BIG_gi_ReadMode = 0;
    }
    else
    {
        SND_gb_AllSoundsLoaded = 0;
    }
    if (LOA_sb_ActivateSoundLoadAfterBin)
    {
        SND_gb_AllSoundsLoaded = 0;                 // SND_ActivateAfterBin inline
        if (SND_gb_UnloadedFile && SND_gst_Params.soundEnabled)
        {
            SND_gst_Params.flags &= ~0x3000u;
            SND_gb_UnloadedFile = 0;
            SND_LoadAllSounds();
            if (LOA_gb_SpeedMode)
            {
                langKey = LOA_ul_BinKey & 0xFFFFF | ((((TEXT_gst_Global.language & 0xff) + 1) | 0xFFFFFFE0) << 20);
                LOA_BeginSpeedMode(langKey);
                SND_HeaderLoadArray(&SND_gst_HeaderArray, langKey);
                LOA_EndSpeedMode();
            }
            else
            {
                SND_HeaderMakeArray(&SND_gst_HeaderArray);
            }
            SND_ResolveStaticPrefetchForSpecialMdF();
            SND_StreamResolveSyncPrefetch();
        }
    }
}

BOOL isSpeedModeAndBinFile()
{
    return LOA_gb_SpeedMode && BIG_gi_ReadMode == 2;
}

/* The twenty tallies for a display, in the order the loader numbers
   them. Each label says what the counter is fed by, and the list is
   here rather than in the overlay because what a counter counts is
   the loader's business.
 */
int LOA_i_FileTypeStat(tLoaFileTypeStat* out, int cap)
{
    static const struct
    {
        const unsigned long* counter;
        const char*          label;
    } rows[LOA_FILETYPE_COUNT] = {
        { &LOA_ul_FileTypeSize_20, "geo vertices" },
        { &LOA_ul_FileTypeSize_21, "geo normals" },
        { &LOA_ul_FileTypeSize_22, "geo colours" },
        { &LOA_ul_FileTypeSize_23, "geo UVs" },
        { &LOA_ul_FileTypeSize_24, "geo triangles" },
        { &LOA_ul_FileTypeSize_25, "geo MRM UVs" },
        { &LOA_ul_FileTypeSize_26, "geo skin" },
        { &LOA_ul_FileTypeSize_27, "GAO colours" },
        { &LOA_ul_FileTypeSize_28, "geo chunk list" },
        { &LOA_ul_FileTypeSize_29, "GAO matrices" },
        { &LOA_ul_FileTypeSize_30, "event elements" },
        { &LOA_ul_FileTypeSize_31, "event track data" },
        { &LOA_ul_FileTypeSize_32, "event lists" },
        { &LOA_ul_FileTypeSize_33, "event list elems" },
        { &LOA_ul_FileTypeSize_34, "GAO parts" },
        { &LOA_ul_FileTypeSize_35, "AI variables" },
        { &LOA_ul_FileTypeSize_36, "AI models" },
        { &LOA_ul_FileTypeSize_37, "GAO objects" },
        { &LOA_ul_FileTypeSize_38, "collision, SnP" },
        { &LOA_ul_FileTypeSize_39, "world grid" },
    };
    int i;
    int num = 0;

    for (i = 0; i < LOA_FILETYPE_COUNT && num < cap; i++)
    {
        out[num].label = rows[i].label;
        out[num].bytes = *rows[i].counter;
        num++;
    }
    return num;
}
