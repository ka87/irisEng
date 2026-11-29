/* Everything geostr.c refers to that the reveal effect does not need.
   The test calls only the reveal, so these exist to let the file link.
   Each one aborts if it is ever reached, which is the point: if the
   reveal grows a dependency, the test says so rather than passing on a
   stand-in. */

#include <stdio.h>
#include <stdlib.h>

#include "../graphicsobjects/geostr.h"
#include "../graphicsobjects/geo.h"
#include "../graphicsobjects/gro_common.h"

static void MOCK_l_Unreachable(const char* who)
{
    printf("the reveal test reached %s, which it never should\n", who);
    abort();
}

#define UNREACHABLE(name) MOCK_l_Unreachable(name)

tGroIntf GRO_gast_Interface[12];

void GRO_Struct_Init(tGroGeneric* gro, int type) { UNREACHABLE("GRO_Struct_Init"); }
void LOA_DeleteAddress(int addr) { UNREACHABLE("LOA_DeleteAddress"); }
int LOA_ReadLong(char** at, unsigned int* out, char mode) { UNREACHABLE("LOA_ReadLong"); return 0; }
void* MEM_p_Alloc(unsigned int size) { UNREACHABLE("MEM_p_Alloc"); return 0; }
void MEM_Free(void* ptr) { UNREACHABLE("MEM_Free"); }

/* Neither name is reached here; both are defined because the frozen
   copy asks for one and the rewrite the other. */
int D3D_FlatLayerOffsetX(int w, int h) { UNREACHABLE("flat layer offsetX"); return 0; }
int D3D_FlatLayerWidth(int w, int h) { UNREACHABLE("flat layer width"); return 0; }
int FLY_i_OffsetX(int w, int h) { UNREACHABLE("flat layer offsetX"); return 0; }
int FLY_i_Width(int w, int h) { UNREACHABLE("flat layer width"); return 0; }
void GFX_NeedGeomEx(unsigned int a, unsigned int b, unsigned int c,
                    unsigned int d, int e) { UNREACHABLE("GFX_NeedGeomEx"); }
void GFX_NeedGeomExElem(unsigned int a, unsigned int b) { UNREACHABLE("GFX_NeedGeomExElem"); }
unsigned int LIGHT_ul_Interpol2Colors(int a, int b, float t) { UNREACHABLE("LIGHT_ul_Interpol2Colors"); return 0; }
float MATH_GetSin(float f) { UNREACHABLE("MATH_GetSin"); return 0.0f; }
float MATH_GetCos(float f) { UNREACHABLE("MATH_GetCos"); return 0.0f; }
float RND_RandFloatRange(float a, float b) { UNREACHABLE("RND_RandFloatRange"); return 0.0f; }

struct sGameObjectMain* OBJ_GameObject_Create(int key) { UNREACHABLE("OBJ_GameObject_Create"); return 0; }
void AI_ExecCallback(struct sGameObjectMain* gao, int which) { UNREACHABLE("AI_ExecCallback"); }
void STR_SetDisplay(void) { UNREACHABLE("STR_SetDisplay"); }
void STR_GetRectShort(tGEOSTRStruct* str, int idx, int a, int b, Vec3* min, Vec3* max) { UNREACHABLE("STR_GetRectShort"); }
int STR_l_GetValidIndex(tGEOSTRStruct* str, tGEOSTRStringData* sd, int idx) { UNREACHABLE("STR_l_GetValidIndex"); return 0; }
int STR_l_GetValidNumber(tGEOSTRStruct* str, tGEOSTRStringData* sd, int idx, int num) { UNREACHABLE("STR_l_GetValidNumber"); return 0; }
struct sGEOSTRStringData* STR_pst_GetString(tGEOSTRStruct* str, int idx) { UNREACHABLE("STR_pst_GetString"); return 0; }
struct sFontData* STR_pst_GetFontDesc(struct sGEOMAT* mat, int16_t id) { UNREACHABLE("STR_pst_GetFontDesc"); return 0; }

/* The console's placement switch and the log it writes to. The reveal
   effect is what this harness compares, and it reaches neither, but
   the file they live in is compiled whole. */
int tweak_textpos;
void DBG_OutputDebugString(char* format, ...) { (void)format; }

/* The flat layer's last projection, which the placement trace prints.
   Nothing in this harness builds one. */
float PRJ_gaf_LastFlatOrtho[4];
int   PRJ_gai_LastFlatView[4];

/* The last projection built, which the placement trace names. */
int   PRJ_gi_LastKind;
int   PRJ_gi_LastFlags;
int   PRJ_gi_LastSerial;
float PRJ_gaf_LastTerms[2];
int   PRJ_gi_FlatSerial;
