#pragma once
#include "common.h"
#include "math.h"
#include "modifiers/spritegenmodifier.h"
#include "ai.h"
#include "basic_array.h"
#include "handle.h"

/* What the address store answers for a position it has nothing
   against. It is also what several callers compare the resolved
   pointer against, so it has to sign-extend the way it always did. */
#define LOA_ADDRESS_NOT_FOUND (-1)

/* What the store holds, as a pointer. The store's slots are four bytes
   wide, so on a build with wider pointers they hold a handle and this
   is what turns one back into an address; where pointers already fit
   it is the cast the engine always wrote.

   Not-found is passed through as it is, because the callers test the
   result against (T*)-1 rather than asking the store first. */
static __inline void* LOA_p_FromStored(int stored)
{
    if (stored == LOA_ADDRESS_NOT_FOUND)
        return (void*)(intptr_t)stored;
    return HDL_p_Pointer((uint32_t)stored);
}


typedef struct loaStackElem
{
    int key;
    void** retValPtr;
    void* (* funcPtr)(uint32_t address);
    uint8_t flags;
    uint8_t _pad[3];
} loaStackElem;

unsigned int LOA_ul_BinKey;
int LOA_gb_SpeedMode;
int LOA_gi_LastRef;
int LOA_gi_CurRef;
loaStackElem* LOA_gpst_CurRef;
loaStackElem LOA_gast_Stack[5000];
loaStackElem* LOA_lastElem;
BASStruct LOA_gst_Array[256];
BASStruct LOA_gst_InvArray;
BASStruct LOA_gst_SpecialArray;
int dword_98F20C;
int dword_98F210;

int LOA_sb_ActivateSoundLoadAfterBin;

extern int LOA_gb_CompressBin;
extern int ENG_PlatformID;

/* Twenty running totals of what has been loaded, one per kind of
   data, and the number in each name is the slot it occupies. They
   only ever go up: nothing subtracts when a world is torn down, so a
   figure is how many bytes of that kind have been read since the
   process started rather than how many are held now.
   loadstat.h is how a display reads them. */
unsigned long LOA_ul_FileTypeSize_20; // geometry vertex positions
unsigned long LOA_ul_FileTypeSize_21; // geometry vertex normals
unsigned long LOA_ul_FileTypeSize_22; // geometry vertex colours
unsigned long LOA_ul_FileTypeSize_23; // geometry UVs
unsigned long LOA_ul_FileTypeSize_24; // geometry triangles, per chunk
unsigned long LOA_ul_FileTypeSize_25; // geometry MRM UV indices
unsigned long LOA_ul_FileTypeSize_26; // geometry skin, and its subs
unsigned long LOA_ul_FileTypeSize_27; // a game object's vertex colours
unsigned long LOA_ul_FileTypeSize_28; // a geometry's chunk list
unsigned long LOA_ul_FileTypeSize_29; // a game object's matrices
unsigned long LOA_ul_FileTypeSize_30; // event track elements
unsigned long LOA_ul_FileTypeSize_31; // event track data, as read
unsigned long LOA_ul_FileTypeSize_32; // a game object's event list
unsigned long LOA_ul_FileTypeSize_33; // that list's elements
unsigned long LOA_ul_FileTypeSize_34; // a game object's parts
unsigned long LOA_ul_FileTypeSize_35; // AI instance variables
unsigned long LOA_ul_FileTypeSize_36; // AI models and functions
unsigned long LOA_ul_FileTypeSize_37; // the game object itself, and
                                      // what hangs off it: matrices,
                                      // multipart, collision, the
                                      // message box, the actor, the
                                      // dynamics and the event data
unsigned long LOA_ul_FileTypeSize_38; // collision maps and instances,
                                      // and the sort-and-prune axes
unsigned long LOA_ul_FileTypeSize_39; // the world grid

void LOA_InitModule(void);
void LOA_CloseModule(void);
char LOA_ReadChar(char** offset, char* retVal, char readMode);
uint16_t LOA_ReadShort(char** offset, uint16_t* retVal, char readMode);
int LOA_ReadLong(char** offset, uint32_t* retVal, char readMode);
float LOA_ReadFloat(char** offset, float* out, char readMode);
char** LOA_ReadCharArray(char** offset, char* retVal, unsigned int len, char readMode);
void LOA_ReadString(char** offset, char* retVal, int len, char readMode);
void LOA_ReadVector(char** offset, Vec3* retVal, int readMode);
void LOA_ReadMatrix(char** offset, Mtx4x4* retVal, int readMode);
void LOA_ReadSpriteMapper(char** offset, tSpgSpriteMapperStruct* retVal, char readMode);
char* LOA_FetchBuffer(int size);
char* LOA_FetchFile(int* sizeRet);
int LOA_ReadLong(char** offset, uint32_t* retVal, char readMode);
void LOA_DeleteAddress(int pos);
/* retVal is where to put the loaded thing: a pointer to the caller's
   own pointer, of whatever type that is. It is void* and not void**
   because C converts any object pointer to void* and does not convert
   a T** to a void**, so every caller of this would otherwise be
   passing an incompatible type. */
void LOA_MakeFileRef(int key, void* retVal, void* (*func)(uint32_t), char flags);

/* A file key parked in a pointer field until the resolve pass fills it
   in.
 
   Most of the loader reads a key into a local and passes that to
   LOA_MakeFileRef, so the field only ever holds the resolved pointer.
   A few places cannot: the key is read in one pass and resolved in
   another, or in another function, and the field is the only storage
   that travels with the thing it belongs to. There the field holds a
   key for a while, and these two say which of the two it is holding
   rather than leaving it to a cast that also happens to narrow it. */
static __inline uintptr_t LOA_ref_FromKey(int key)
{
    /* Sign extended, which is what the casts that used to do this did
       and what the frozen copies in tests/ still do. It matters for one
       value: a key of -1 is "no reference", and several places test the
       field for it by comparing against a pointer of every bit set.
       Zero extending would stop those matching on a build with wider
       pointers while leaving a 32-bit build alone -- and the actions
       differential says so, 72 of its 864 cases. */
    return (uintptr_t)(intptr_t)key;
}

static __inline int LOA_i_KeyFromRef(const void* ref)
{
    return (int)(uintptr_t)ref;
}

/* A marker, which is not a key. Several loaders park a count or a magic
   number from the file in a pointer slot and leave it there until the
   allocator that reads it replaces it with the storage it sizes from
   it. Zero extended, and the difference from the key above is not a
   preference: a marker with its top bit set is tested against the
   literal it was written as, and a sign extended one does not compare
   equal to it on a build with wider pointers. The keys go the other way
   because -1 is tested against a pointer of every bit set. So a value
   that is compared against a literal is a marker, and a value that is
   compared against -1 is a key. */
static __inline uintptr_t LOA_ref_FromMarker(int marker)
{
    return (uintptr_t)(uint32_t)marker;
}

static __inline uint32_t LOA_ui_MarkerFromRef(const void* ref)
{
    return (uint32_t)(uintptr_t)ref;
}
int LOA_ul_SearchAddress(int pos);
void LOA_ReadAINode(char** offset, tAINode* retVal, int readMode);
BOOL LOA_IsSpecial(unsigned int key);
int LOA_ul_GetCurrentKey();
void LOA_Resolve();
void LOA_BeginSpeedMode(int key);
void LOA_EndSpeedMode();
BOOL isSpeedModeAndBinFile();
void LOA_AddPosAddress(unsigned int pos, unsigned int address);
void LOA_ReadAILocal(char** offset, tAILocal* retVal, int readMode);
void LOA_LoadSpecialArray();
void LOA_KillSpecialArray();
void LOA_ReadCompressedQuaternion(char** offset, CompressedQuat* retVal, char readMode);
void LOA_ReadUltraCompressedQuaternion(char** offset, UltraCompressedQuat* retVal, char readMode);
void LOA_ReadQuaternion(char** offset, Quat4* retVal, int readMode);

