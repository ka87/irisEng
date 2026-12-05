/* Differential test for platform/d3drender.c, the Direct3D 9 renderer.
 *
 * The frozen pre-pass copy and the rewrite go into one binary with
 * every function they define prefixed BASE_/NEW_, and with the eleven
 * globals the file defines strongly prefixed too so each side has its
 * own.  Everything else the renderer keeps -- D3DRenderParams, the
 * render-state, sampler and texture-stage shadow copies and their
 * backups, the vertex-buffer ring, the water and sun tables -- is a
 * tentative definition in the headers and is deliberately shared, so
 * the two sides are driven over the same state and compared on it.
 *
 * Compared per case: the return value, the whole shared renderer
 * state, each side's own matrices and aspect globals, a hash of
 * everything written through a Lock() or a LockRect(), and the ordered
 * sequence of Direct3D and engine calls with their arguments.  Floats
 * go into the call log as bit patterns.
 *
 * The real math.c and profiler.c are linked rather than mocked, with
 * MATH_InitModule called before the first case so the trig and inverse
 * tables are the engine's own.
 */

/* One case has been retired rather than kept: the window messages.
 *
 * The three handlers it drove were the window's procedure, and the
 * window is SDL's now -- there is no procedure and no message to hand
 * them, so the frozen copy of them has nothing to be compared
 * against. What they did is done by the event translation in
 * platform.c, and tests/test_platform.c is where it is checked:
 * against the real SDL, with the events pushed onto its own queue.
 *
 * The frozen file keeps its copies, unreferenced. They are what the
 * renderer's file used to hold and are left where the rest of the
 * frozen decompilation is.
 */
#include "d3drender_mocks.h"
/* for the frozen copy's font pointer, which the engine no longer has */
#include <d3dx9math.h>

/* The widescreen setting and the authored aspect ratio are shared
   rather than per-side: they moved out of the renderer into gdi.c,
   because cameraengine.c reads them too and a second renderer's
   projection depends on them. Both sides point at the one copy, which
   is what the engine does, and the frozen copy reaches it through a
   -D mapping of its old name. */
#include "../math.h"
#include "../cameraengine.h"
#include "../soft.h"
#include "../rasterstate.h"
#include "../flatlayer.h"
#include "../cinebands.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Neither of these is in a header: one is the copy under test and
   the other lives in tests/d3drender_mocks.c. */
void NEW_D3D_SaveScreenshot(void);
void WGM_SetMatFunc(int idx);

/* ---------- the two sides ---------- */

/* The flat layer's box.
 *
 * Its four answers and the flag are a shared module now, so there is
 * one copy of them and not one per side. The frozen copy still has
 * its own, and comparing the two is worth keeping rather than
 * skipping: it is what says the arithmetic that came out of the
 * renderer is the arithmetic that was in it.
 *
 * So the rewrite's side of the table is the shared module, reached
 * under the names the table already asks for. */
int   NEW_D3D_FlatLayerWidth(int w, int h)    { return FLY_i_Width(w, h); }
int   NEW_D3D_FlatLayerOffsetX(int w, int h)  { return FLY_i_OffsetX(w, h); }
float NEW_D3D_FlatLayerToLayoutX(float f, int w, int h)
{
    return FLY_f_ToLayoutX(f, w, h);
}
float NEW_D3D_FlatLayerFromLayoutX(float f, int w, int h)
{
    return FLY_f_FromLayoutX(f, w, h);
}
/* The flag is a variable and cannot be aliased by a wrapper, so the
   table's name for it is made to be the module's. */
#define NEW_D3D_gi_FlatLayerBox FLY_gi_Box

/* And the cutscene band's height, which went to cinebands.c with the
   switch it goes with. Same arrangement: one copy, and the table's
   name for the rewrite's side is made to be the module's. */
#define NEW_D3D_gf_CutsceneBand CIN_gf_BandHeight

#define DECL(p) \
    void p##D3D_SetInitialRenderStates(void); \
    void p##D3D_SetInitialSamplerStates(void); \
    void p##D3D_SetInitialTextureStageStates(void); \
    void p##D3D_RenderStateRestore(tD3dRenderStateConfigStruct*); \
    void p##D3D_SamplerStateRestore(tD3dSamplerConfigStruct*); \
    void p##D3D_TextureStageStateRestore(tD3dTextureStageTypeStruct*); \
    void p##D3D_SetTexture(int, int); \
    void p##D3D_SetVertexShader(IDirect3DVertexShader9*); \
    void p##D3D_SaveEverythingToBackup(int); \
    void p##D3D_RestoreEverythingFromBackup(void); \
    void p##D3D_SetColorWriteEnable(char); \
    void p##D3D_SetCullingParams(void); \
    void p##D3D_SetTextureStageStates(int, int); \
    void p##D3D_SetAlphaTestParams(unsigned int, int16_t); \
    void p##D3D_SetAlphaBlendingOptions(unsigned int, char); \
    void p##D3D_SetFogParams(unsigned int); \
    void p##D3D_l_Texture_Init(int, int, char); \
    void p##D3D_Request_SetFogParams(tFogParams*); \
    int  p##D3D_CalculateStride(unsigned int); \
    int  p##D3D_SelectSupportedDeviceFormat(int); \
    void p##D3D_ApplyRenderingPreesetsForVariousGraphicsCards(void); \
    void p##D3D_SetViewPort(int, int, int, int); \
    void p##D3D_CalcAndSetProjection(float, float, float, float, float, float); \
    void p##D3D_SetProjectionMatrix(tDDCamStruct*); \
    float p##D3D_RealYoverX(void); \
    int  p##D3D_FlatLayerWidth(int, int); \
    int  p##D3D_FlatLayerOffsetX(int, int); \
    float p##D3D_FlatLayerToLayoutX(float, int, int); \
    float p##D3D_FlatLayerFromLayoutX(float, int, int); \
    void p##D3D_Clear(int, int); \
    void p##D3D_SetRenderTargetAndBackupPreviousSDW(int, int); \
    int  p##D3D_SetViewMatrix(Mtx4x4*); \
    void p##D3D_SetViewMatrix_SDW(Mtx4x4*, float*); \
    void p##D3D_SetTransformAndSaveMatrix(IDirect3DTexture9*, int); \
    int  p##D3D_setWaterRenderParamsIfWaterRenderingIsActive(void); \
    void p##D3D_RestoreRenderParamsAfterWaterRendering(void); \
    void p##D3D_PrepareWaterRendering(void); \
    tVertex_type_142_generic* p##D3D_LockCurrentVBO(int); \
    void p##D3D_FillCurrentVBO(int); \
    void p##D3D_Request_PrepareForDrawing(int); \
    void p##D3D_FillSelectedVBOWithSprite(tD3dSpriteData*); \
    void p##D3D_Request_SpriteDraw(void); \
    int  p##D3D_l_Request(int, void*); \
    void p##Rasters_Update(void); \
    void p##D3D_RastersSetAndDrawAQuad(int, float, float, float, float, int); \
    void p##D3D_DrawARaster(int, char*, float, float, float); \
    void p##D3D_WaterBuffersInit(void); \
    int  p##D3D_FillWaterStreamData(struct sWaterParamsGlobalStruct*); \
    void p##D3D_DrawWater_DrawVertexTable(struct sWaterParamsGlobalStruct*); \
    void p##MAT_UV_ComputeAndSetTransform(tGEOGRO*, tGeoTriangleChunks*, tMultiTextureElemStruct*); \
    void p##MAT_UV_Compute_Chrome(tGdi_DisplayData*, tGEOGRO*, tGeoTriangleChunks*, unsigned int); \
    void p##MAT_UV_Compute_PLANAR_GIZMO_NOSTORE(tGdi_DisplayData*, tGEOGRO*, tGeoTriangleChunks*, unsigned int); \
    int  p##D3D_DrawSprites(struct sGeoSprites*, void*, int); \
    int  p##D3D_l_DrawElementIndexedTriangles(struct sGeoTriangleChunks*, Vec3*, struct sGeoUVElem*, int); \
    void p##D3D_CreateIndexAndVertexBuffForElemsIfSuitable(tGameObjectMain*, tGEOGRO*); \
    void p##PC_FreeABackCache(struct sGEOGRO*); \
    void p##D3D_ReleaseMeshSpecificData(tGameObjectMain*); \
    void p##D3D_ReleaseMeshSpecificDataOfAWorld(tWorld*); \
    void p##D3D_ReleaseEveryCache(void); \
    void p##D3D_Flip(void); \
    void p##D3D_BeginSceneCall(void); \
    void p##D3D_SetRenderTargetAndDepthStencilSurface(void); \
    void p##D3D_PresentAndClear(void); \
    void p##D3D_CreateWaterTexture(void); \
    void p##D3D_CreateFullScreenTextureAndGetDepthStencilSurface(void); \
    IDirect3DTexture9* p##D3D_GetWaterTexture(void); \
    void p##D3D_CycleThroughVBOs(void); \
    void p##D3D_InitEverything(tGdi_DisplayData*); \
    void p##D3D_CreateIndexAndVertexBuffForGameObject(tGameObjectMain*); \
    int  p##D3D_l_Close(void); \
    void p##D3D_SunSurfacesClear(void); \
    void p##D3D_ReleaseWaterIndices(void); \
    void p##D3D_ReleaseSunSurfaces(void); \
    void p##D3D_CreateSunTexturesForSunSurfaces(void); \
    void p##D3D_CreateGameObjectsD3DStuffForMultiStream(struct sWorld*); \
    void p##D3D_ReleaseTextures(struct sGdi_DisplayData*); \
    void p##D3D_ReleaseShadowTextures(void); \
    void p##D3D_ReleaseVBOs(void); \
    void p##D3D_ReleaseEverything(void); \
    void p##D3D_CreateVBOs(void); \
    void p##D3D_CreateAndCopySourceTexturesToThem(void); \
    int  p##D3D_l_Texture_Store(struct sGdi_DisplayData*, int); \
    void p##D3D_Palette_Load(struct sGdi_DisplayData*, struct sEngTexListElemStruct*, struct sEngTexIntermediateStruct*, int); \
    void p##D3D_TextureStore(tTexUploadRequest*); \
    void p##D3D_GetSnapShot(tGdi_SnapshotRequest*); \
    void p##PC_SetUVMatrix(Mtx4x4*, Vec3*, Vec3*, Vec3*, Vec3*, Vec3*, int, int); \
    extern tWorld* p##worldPtrIfMultiStream; \
    extern D3DMATRIX p##d3dProjectionMtx; \
    extern D3DMATRIX p##d3dTransformMatrix; \
    extern D3DMATRIX p##d3dTransformMatrix2; \
    extern int p##D3D_gi_FlatLayerBox; \
    extern int p##D3D_gi_AspectTrace; \
    extern float p##D3D_gf_CutsceneBand;

DECL(BASE_)
DECL(NEW_)

/* The three the texture-coordinate projection reaches the device
   through. Declared apart from DECL because the frozen copy has no
   counterpart for them: it calls Direct3D inline, which is what the
   comparison is of. */
void NEW_D3D_SetTexCoordIndex(int stage, int source);
void NEW_D3D_SetTextureTransformFlags(int stage, int transform);
void NEW_D3D_SetTexCoordMatrix(int stage, const Mtx4x4* matrix);

typedef struct sSide
{
    const char* name;
    void (*SetInitialRenderStates)(void);
    void (*SetInitialSamplerStates)(void);
    void (*SetInitialTextureStageStates)(void);
    void (*RenderStateRestore)(tD3dRenderStateConfigStruct*);
    void (*SamplerStateRestore)(tD3dSamplerConfigStruct*);
    void (*TextureStageStateRestore)(tD3dTextureStageTypeStruct*);
    void (*SetTexture)(int, int);
    void (*SetVertexShader)(IDirect3DVertexShader9*);
    void (*SaveEverythingToBackup)(int);
    void (*RestoreEverythingFromBackup)(void);
    void (*SetColorWriteEnable)(char);
    void (*SetCullingParams)(void);
    void (*SetTextureStageStates)(int, int);
    void (*SetAlphaTestParams)(unsigned int, int16_t);
    void (*SetAlphaBlendingOptions)(unsigned int, char);
    void (*SetFogParams)(unsigned int);
    void (*TextureInit)(int, int, char);
    void (*RequestSetFogParams)(tFogParams*);
    int (*CalculateStride)(unsigned int);
    int (*SelectSupportedDeviceFormat)(int);
    void (*ApplyPresets)(void);
    void (*SetViewPort)(int, int, int, int);
    void (*CalcAndSetProjection)(float, float, float, float, float, float);
    void (*SetProjectionMatrix)(tDDCamStruct*);
    float (*RealYoverX)(void);
    int (*FlatLayerWidth)(int, int);
    int (*FlatLayerOffsetX)(int, int);
    float (*FlatLayerToLayoutX)(float, int, int);
    float (*FlatLayerFromLayoutX)(float, int, int);
    void (*Clear)(int, int);
    void (*SetRenderTargetSDW)(int, int);
    int (*SetViewMatrix)(Mtx4x4*);
    void (*SetViewMatrixSDW)(Mtx4x4*, float*);
    void (*SetTransformAndSaveMatrix)(IDirect3DTexture9*, int);
    int (*WaterParamsOn)(void);
    void (*WaterParamsOff)(void);
    void (*PrepareWaterRendering)(void);
    tVertex_type_142_generic* (*LockCurrentVBO)(int);
    void (*FillCurrentVBO)(int);
    void (*PrepareForDrawing)(int);
    void (*FillSelectedVBOWithSprite)(tD3dSpriteData*);
    void (*SpriteDraw)(void);
    int (*Request)(int, void*);
    void (*RastersUpdate)(void);
    void (*RastersQuad)(int, float, float, float, float, int);
    void (*DrawARaster)(int, char*, float, float, float);
    void (*WaterBuffersInit)(void);
    int (*FillWaterStreamData)(struct sWaterParamsGlobalStruct*);
    void (*DrawWater)(struct sWaterParamsGlobalStruct*);
    void (*ComputeUV)(tGEOGRO*, tGeoTriangleChunks*, tMultiTextureElemStruct*);
    void (*UvChrome)(tGdi_DisplayData*, tGEOGRO*, tGeoTriangleChunks*, unsigned int);
    void (*UvPlanar)(tGdi_DisplayData*, tGEOGRO*, tGeoTriangleChunks*, unsigned int);
    int (*DrawSprites)(struct sGeoSprites*, void*, int);
    int (*DrawElementIndexedTriangles)(struct sGeoTriangleChunks*, Vec3*, struct sGeoUVElem*, int);
    void (*CreateBuffers)(tGameObjectMain*, tGEOGRO*);
    void (*FreeBackCache)(struct sGEOGRO*);
    void (*ReleaseMeshData)(tGameObjectMain*);
    void (*ReleaseMeshDataOfWorld)(tWorld*);
    void (*ReleaseEveryCache)(void);
    void (*CreateGameObjectsD3DStuff)(struct sWorld*);
    void (*Flip)(void);
    void (*BeginSceneCall)(void);
    void (*SetRenderTargetAndDS)(void);
    void (*PresentAndClear)(void);
    void (*CreateWaterTexture)(void);
    void (*CreateFullScreenTexture)(void);
    IDirect3DTexture9* (*GetWaterTexture)(void);
    void (*CycleThroughVBOs)(void);
    void (*InitEverything)(tGdi_DisplayData*);
    void (*CreateBuffersForGao)(tGameObjectMain*);
    int (*Close)(void);
    void (*SunSurfacesClear)(void);
    void (*ReleaseWaterIndices)(void);
    void (*ReleaseSunSurfaces)(void);
    void (*CreateSunTextures)(void);
    void (*ReleaseTextures)(struct sGdi_DisplayData*);
    void (*ReleaseShadowTextures)(void);
    void (*ReleaseVBOs)(void);
    void (*ReleaseEverything)(void);
    void (*CreateVBOs)(void);
    void (*CreateAndCopySource)(void);
    int (*TextureStoreInit)(struct sGdi_DisplayData*, int);
    void (*PaletteLoad)(struct sGdi_DisplayData*, struct sEngTexListElemStruct*, struct sEngTexIntermediateStruct*, int);
    void (*TextureStore)(tTexUploadRequest*);
    void (*GetSnapShot)(tGdi_SnapshotRequest*);
    void (*SetUVMatrix)(Mtx4x4*, Vec3*, Vec3*, Vec3*, Vec3*, Vec3*, int, int);
    tWorld** multiStreamWorld;
    D3DMATRIX* projMtx;
    D3DMATRIX* xformMtx;
    D3DMATRIX* xformMtx2;
    int* wide;
    int* flatBox;
    int* aspectTrace;
    float* refYoverX;
    float* band;
} tSide;

#define SIDE(nm, p) { nm, \
    p##D3D_SetInitialRenderStates, p##D3D_SetInitialSamplerStates, \
    p##D3D_SetInitialTextureStageStates, p##D3D_RenderStateRestore, \
    p##D3D_SamplerStateRestore, p##D3D_TextureStageStateRestore, \
    p##D3D_SetTexture, p##D3D_SetVertexShader, p##D3D_SaveEverythingToBackup, \
    p##D3D_RestoreEverythingFromBackup, p##D3D_SetColorWriteEnable, \
    p##D3D_SetCullingParams, p##D3D_SetTextureStageStates, \
    p##D3D_SetAlphaTestParams, p##D3D_SetAlphaBlendingOptions, \
    p##D3D_SetFogParams, p##D3D_l_Texture_Init, p##D3D_Request_SetFogParams, \
    p##D3D_CalculateStride, p##D3D_SelectSupportedDeviceFormat, \
    p##D3D_ApplyRenderingPreesetsForVariousGraphicsCards, p##D3D_SetViewPort, \
    p##D3D_CalcAndSetProjection, p##D3D_SetProjectionMatrix, p##D3D_RealYoverX, \
    p##D3D_FlatLayerWidth, p##D3D_FlatLayerOffsetX, p##D3D_FlatLayerToLayoutX, \
    p##D3D_FlatLayerFromLayoutX, p##D3D_Clear, \
    p##D3D_SetRenderTargetAndBackupPreviousSDW, p##D3D_SetViewMatrix, \
    p##D3D_SetViewMatrix_SDW, p##D3D_SetTransformAndSaveMatrix, \
    p##D3D_setWaterRenderParamsIfWaterRenderingIsActive, \
    p##D3D_RestoreRenderParamsAfterWaterRendering, p##D3D_PrepareWaterRendering, \
    p##D3D_LockCurrentVBO, p##D3D_FillCurrentVBO, p##D3D_Request_PrepareForDrawing, \
    p##D3D_FillSelectedVBOWithSprite, p##D3D_Request_SpriteDraw, p##D3D_l_Request, \
    p##Rasters_Update, p##D3D_RastersSetAndDrawAQuad, p##D3D_DrawARaster, \
    p##D3D_WaterBuffersInit, p##D3D_FillWaterStreamData, \
    p##D3D_DrawWater_DrawVertexTable, p##MAT_UV_ComputeAndSetTransform, \
    p##MAT_UV_Compute_Chrome, p##MAT_UV_Compute_PLANAR_GIZMO_NOSTORE, \
    p##D3D_DrawSprites, p##D3D_l_DrawElementIndexedTriangles, \
    p##D3D_CreateIndexAndVertexBuffForElemsIfSuitable, p##PC_FreeABackCache, \
    p##D3D_ReleaseMeshSpecificData, p##D3D_ReleaseMeshSpecificDataOfAWorld, \
    p##D3D_ReleaseEveryCache, p##D3D_CreateGameObjectsD3DStuffForMultiStream, \
    p##D3D_Flip, p##D3D_BeginSceneCall, p##D3D_SetRenderTargetAndDepthStencilSurface, \
    p##D3D_PresentAndClear, p##D3D_CreateWaterTexture, \
    p##D3D_CreateFullScreenTextureAndGetDepthStencilSurface, p##D3D_GetWaterTexture, \
    p##D3D_CycleThroughVBOs, p##D3D_InitEverything, \
    p##D3D_CreateIndexAndVertexBuffForGameObject, p##D3D_l_Close, \
    p##D3D_SunSurfacesClear, p##D3D_ReleaseWaterIndices, p##D3D_ReleaseSunSurfaces, \
    p##D3D_CreateSunTexturesForSunSurfaces, \
    p##D3D_ReleaseTextures, p##D3D_ReleaseShadowTextures, p##D3D_ReleaseVBOs, \
    p##D3D_ReleaseEverything, p##D3D_CreateVBOs, p##D3D_CreateAndCopySourceTexturesToThem, \
    p##D3D_l_Texture_Store, p##D3D_Palette_Load, p##D3D_TextureStore, \
    p##D3D_GetSnapShot, p##PC_SetUVMatrix, \
    &p##worldPtrIfMultiStream, \
    &p##d3dProjectionMtx, &p##d3dTransformMatrix, &p##d3dTransformMatrix2, \
    &GDI_gi_Widescreen, &p##D3D_gi_FlatLayerBox, &p##D3D_gi_AspectTrace, \
    &GDI_gf_RefYoverX, &p##D3D_gf_CutsceneBand }

static tSide sides[2] = { SIDE("base", BASE_), SIDE("new", NEW_) };

/* shared tentative definitions the renderer carries between frames */
extern long long qword_990B48;
extern float TIM_SpentTimeWithHandlingWinMessages;

/* ---------- the fixture ---------- */

#define MAXV 64
#define MAXTRI 16
#define MAXCHUNK 3
#define MAXSTRIP 4
#define MAXSTRIPELEM 6
#define RASTERS 54
#define WTR_W 6
/* Eight rows, not five, and the number matters. The ripple's fall-off
   is the row's fraction of the grid stretched by a fifth and then
   clamped at one, so the clamp only ever fires once the grid is more
   than six rows deep -- at five it was dead code, and a build with the
   clamp taken out scored clean. */
#define WTR_H 8

typedef struct sWgFixture
{
    tGdi_DisplayData dd;
    tBigBufferStruct bb;
    profilerRasterStructElem rasters[RASTERS];
    tGEOGRO geogro;
    tGroIntf intf;
    tGeoTriangleChunks chunks[MAXCHUNK];
    tGeoTriangleChunkElem tris[MAXCHUNK][MAXTRI];
    tGeoWholeTriangleStripBlock blocks[MAXCHUNK];
    tGeoTriangleStrip strips[MAXCHUNK][MAXSTRIP];
    tGeoTriangleStripElem stripElems[MAXCHUNK][MAXSTRIP][MAXSTRIPELEM];
    Vec3 verts[MAXV];
    Vec3 normals[MAXV];
    tGeoUVElem uvs[MAXV];
    int colorsA[MAXV];
    int colorsB[MAXV];
    tGeoSprites sprites;
    tGeoSpriteElem spriteElems[8];
    Vec3 spritePos[16];
    tSpriteC0DEData c0de[16];
    tGameObjectMain gao;
    tGameObjectBasic basic;
    tGameObjectVisualObject visual;
    tGameObjectBV bv;
    Mtx4x4 gaoMtx;
    Mtx4x4 uvViewMtx;
    tMultiTextureElemStruct texElem;
    tFogParams fog;
    tWaterParamsGlobalStruct water;
    Vec3 waterVerts[WTR_W * WTR_H];
    Vec3 waterUvVecs[WTR_W * WTR_H];
    int waterColors[WTR_W * WTR_H];
    tD3dSpriteData spriteData;
    tGdi_SnapshotRequest snap;
    char snapData[4096];
    tTexUploadRequest upload;
    unsigned int uploadData[256];
    tEngTexListElemStruct texList[8];
    tEngTexIntermediateStruct inter;
    unsigned char imgData[64 * 64 * 4];
    GLOBAL_MainHandles handles;
    tWorld world;
    tableElemStructPF worldElems[4];
    tableElemStructPF boneElems[3];
    tGroup skeleton;
    tableDescStruct boneTable;
    tGameObjectMain gaos[4];
    tGameObjectBasic basics[4];
    tGameObjectActorObject actors[4];
    tGEOSTATICLOD lod;
    tGEOSTATICLOD otherLod;
    tGroIntf lodIntf;
    tGroIntf otherIntf;
    tGeoUVElem otherUvs[MAXV];
    tD3dStreamInfoElem streamInfo[2];
    tGfxSunD3DSpecificData sun[16];
    tD3dRenderStateConfigStruct rsIn;
    tD3dSamplerConfigStruct smIn[8];
    tD3dTextureStageTypeStruct tsIn[8];
    IDirect3DTexture9* texPtrs[8];
    IDirect3DTexture9* srcPtrs[8];
    IDirect3DVertexBuffer9* uvvbs[4];
    Mtx4x4 viewMtx;
    Vec3 uvRow[5];
    float unkVals[4];
} tWgFixture;

static tWgFixture W;

static unsigned int rnd(unsigned int* s)
{
    *s = *s * 1103515245u + 12345u;
    return (*s >> 8) & 0xFFFFFF;
}

static float rf(unsigned int* s, float lo, float hi)
{
    return lo + (hi - lo) * (float)(rnd(s) % 1000) * 0.001f;
}

/* Everything the two sides share, snapshotted after each run. */
typedef struct sShot
{
    tGdi_D3DRenderParams rp;
    tD3dRenderStateConfigStruct rs;
    tD3dSamplerConfigStruct sm[8];
    tD3dTextureStageTypeStruct ts[8];
    tD3dRenderStateConfigStruct rsBak;
    tD3dSamplerConfigStruct smBak[8];
    tD3dTextureStageTypeStruct tsBak[8];
    int saveType;
    Mtx4x4WithoutAdditionalData xform[8];
    D3DMATRIX xformBak, xform2Bak;
    D3DMATRIX proj, view, world;
    int streamOffset, streamSize, currentVBO, alphaCase3, clipSet, waterOffset;
    int reqCount, reqCount2, cullBak;
    int wtrA, wtrB, wtrPrim;
    Mtx4x4 uvGlobal;
    Mtx4x4 camMtx;
    double rasterTimes[RASTERS];
    profilerRasterStructElem rasters[RASTERS];
    tGdi_DisplayData dd;
    tBigBufferStruct bbHead;      /* only the head: the data arrays are huge */
    tGEOGRO geogro;
    tGeoWholeTriangleStripBlock blocks[MAXCHUNK];
    tGeoTriangleStrip strips[MAXCHUNK][MAXSTRIP];
    unsigned long long lockHash;
    unsigned long long snapHash;
    int isSingleStream, isDLBF, argb;
    int ret;
    float fret;
    int wide, flatBox, trace;
    float refYoverX, band;
} tShot;

static tShot shots[2];

static void Snapshot(const tSide* s, tShot* o, int ret, float fret)
{
    memset(o, 0, sizeof(*o));
    o->rp = D3DRenderParams;

    /* Two pieces of drawing state moved out of the Direct3D params
       into renderer-neutral globals, because the engine writes them
       as well as reading them. The rewrite keeps them there and the
       frozen copy still keeps them in the struct, so each side's
       snapshot carries the one it actually uses -- otherwise this
       would be comparing the move rather than the code. */
    if (s == &sides[1])
    {
        o->rp.textureUVMode = GDI_gi_TextureUVMode;
        o->rp.diffuse2x = GDI_gi_Diffuse2x;
    }
    o->rs = renderStateConfig;
    memcpy(o->sm, samplerConfig, sizeof(o->sm));
    memcpy(o->ts, textureStageTypeConfig, sizeof(o->ts));
    o->rsBak = renderstateBackup;
    /* The unit normal the chrome mapping needs is asked for by the
       new side only: the frozen copy has no idea the state exists, so
       comparing it would report the addition as a difference in every
       world that draws. Held at one value in both snapshots rather
       than suppressed in the renderer, which is what a tweak used to
       do -- the renderer now behaves in the comparison the way it
       behaves in the game, and the comparison is the thing that knows
       to look past this one state. chromeUnitNormalCase is what
       requires it to be set correctly, since nothing here can. */
    o->rs.d3d_normalizeNormals = 0;
    o->rsBak.d3d_normalizeNormals = 0;
    memcpy(o->smBak, samplerStateBackup, sizeof(o->smBak));
    memcpy(o->tsBak, texturestageBackup, sizeof(o->tsBak));
    o->saveType = d3dparamsSaveType;
    memcpy(o->xform, d3dTransformationMatrix, sizeof(o->xform));
    o->xformBak = d3dTransformMatrixBackup;
    o->xform2Bak = d3dTransformMatrix2Backup;
    o->proj = *s->projMtx;
    o->view = *s->xformMtx;
    o->world = *s->xformMtx2;
    o->streamOffset = d3dStreamCurrentOffset;
    o->streamSize = d3dStreamActDataSize;
    o->currentVBO = currentVBOSelected;
    o->alphaCase3 = d3d_alphablendIsCase3;
    o->clipSet = water_ClippingHasBeenSet;
    o->waterOffset = waterOffsetInBytes;
    o->reqCount = d3dRequestPrimitiveCount;
    o->reqCount2 = d3dRequestPrimitiveCount2;
    o->cullBak = d3dCullModeBackup;
    o->wtrA = wtr_NumA;
    o->wtrB = wtr_NumB;
    o->wtrPrim = wtr_primitiveCount;
    o->uvGlobal = GLOBAL_UVTransformMatrix;
    o->camMtx = d3dCameraMtx;
    memcpy(o->rasterTimes, PRO_rasterSmoothedTicks, sizeof(o->rasterTimes));
    memcpy(o->rasters, W.rasters, sizeof(o->rasters));
    o->dd = W.dd;
    o->dd.Request = NULL;   /* the one side-dependent pointer */
    memcpy(&o->bbHead, &W.bb, sizeof(int) * 4);
    o->geogro = W.geogro;
    memcpy(o->blocks, W.blocks, sizeof(o->blocks));
    memcpy(o->strips, W.strips, sizeof(o->strips));
    o->lockHash = WGM_HashState();
    {
        unsigned long long h = 1469598103934665603ULL;
        unsigned int i;
        for (i = 0; i < sizeof(W.snapData); i++)
        {
            h ^= (unsigned char)W.snapData[i];
            h *= 1099511628211ULL;
        }
        o->snapHash = h;
    }
    o->isSingleStream = ENG_IsSingleStream;
    o->isDLBF = ENG_IsDLBFEnabled;
    o->argb = D3DRenderParams.argbIsSupportedForTextures;
    o->ret = ret;
    o->fret = fret;
    o->wide = *s->wide;
    o->flatBox = *s->flatBox;
    o->trace = *s->aspectTrace;
    o->refYoverX = *s->refYoverX;
    o->band = *s->band;
}

/* ---------- guard-distribution bookkeeping ---------- */

/* Guard ids, and the one thing to know about them: **four of them are
   taken by a loop**, so a new guard numbered by hand inside that block
   overwrites one and vanishes from the report rather than clashing.
   Nothing says so -- the row is simply missing. It happened twice
   while the water's guards were being added, which is why the block is
   named here rather than left to be rediscovered.

   Add a new guard at GUARD_FREE upwards and raise GUARDS with it. */
#define GUARD_MESHKIND 26        /* 26..29, assigned in a loop */
#define GUARD_FREE     30
#define GUARDS         34
static int guardHit[GUARDS][2];
static const char* guardName[GUARDS];

static void Guard(int id, const char* name, int value)
{
    guardName[id] = name;
    guardHit[id][value ? 1 : 0]++;
}

/* ---------- the cases ---------- */

enum {
    C_INITSTATES, C_RESTORE, C_SETTEXTURE, C_SAVERESTORE, C_COLORWRITE,
    C_CULLING, C_STAGESTATES, C_ALPHATEST, C_ALPHABLEND, C_FOG,
    C_TEXTUREINIT, C_REQFOG, C_STRIDE, C_SELECTFORMAT, C_PRESETS,
    C_VIEWPORT, C_PROJECTION, C_ASPECT, C_CLEAR, C_SDW,
    C_VIEWMATRIX, C_XFORMSAVE, C_WATERPARAMS, C_WATERPREPARE, C_VBO, C_REQUEST,
    C_RASTERS, C_RASTERQUAD, C_WATERBUFFERS, C_WATERSTREAM, C_DRAWWATER,
    C_UVCOMPUTE, C_UVCHROME, C_UVPLANAR, C_SPRITES, C_DRAWTRIS,
    C_CREATEBUFFERS, C_RELEASE, C_RELEASEMESH, C_CREATE, C_PALETTE, C_SNAPSHOT,
    C_SETUVMATRIX, C_DEVICE, C_SCENE, C_MULTISTREAM,
    C_COUNT
};

static const char* caseName[C_COUNT] = {
    "initial states", "state restore", "set texture", "save/restore",
    "colour write", "culling", "stage states", "alpha test", "alpha blend",
    "fog", "texture init", "request fog", "stride", "select format",
    "card presets", "viewport", "projection", "aspect", "clear", "shadow target",
    "view matrix", "transform save", "water params", "water prepare",
    "vbo ring", "request",
    "rasters", "raster quad", "water buffers", "water stream", "draw water",
    "uv compute", "uv chrome", "uv planar", "sprites", "draw triangles",
    "create buffers", "release", "release mesh data", "create", "palette load", "snapshot",
    "uv matrix", "device lifecycle", "scene", "multi stream"
};

static void ResetShared(void)
{
    memset(&D3DRenderParams, 0, sizeof(D3DRenderParams));
    /* Two pieces of drawing state live outside the params now, so
       they have to be cleared here with everything else. Without
       this the rewrite starts each case holding what the previous
       one left, while the frozen copy starts from the zeroed
       struct -- and the difference looks like a defect in the
       rewrite. */
    GDI_gi_TextureUVMode = 0;
    GDI_gi_Diffuse2x = 0;
    memset(&renderStateConfig, 0, sizeof(renderStateConfig));
    memset(samplerConfig, 0, sizeof(samplerConfig));
    memset(textureStageTypeConfig, 0, sizeof(textureStageTypeConfig));
    memset(&renderstateBackup, 0, sizeof(renderstateBackup));
    memset(samplerStateBackup, 0, sizeof(samplerStateBackup));
    memset(texturestageBackup, 0, sizeof(texturestageBackup));
    memset(d3dTransformationMatrix, 0, sizeof(d3dTransformationMatrix));
    memset(&d3dTransformMatrixBackup, 0, sizeof(d3dTransformMatrixBackup));
    memset(&d3dTransformMatrix2Backup, 0, sizeof(d3dTransformMatrix2Backup));
    memset(VBOs, 0, sizeof(VBOs));
    memset(gD3dSunSurfaces, 0, sizeof(gD3dSunSurfaces));
    memset(PRO_rasterSmoothedTicks, 0, sizeof(double) * RASTERS);
    memset(&GLOBAL_UVTransformMatrix, 0, sizeof(GLOBAL_UVTransformMatrix));
    memset(&d3dCameraMtx, 0, sizeof(d3dCameraMtx));
    memset(PerfCounterStruct, 0, sizeof(LARGE_INTEGER) * 54);
    memset(PerfCountertimeSumArray, 0, sizeof(long long) * 54);
    qword_990B48 = 0;
    TIM_SpentTimeWithHandlingWinMessages = 0.0f;
    d3dparamsSaveType = 0;
    d3dStreamCurrentOffset = 0;
    d3dStreamActDataSize = 0;
    currentVBOSelected = 0;
    d3d_alphablendIsCase3 = 0;
    water_ClippingHasBeenSet = 0;
    waterOffsetInBytes = 0;
    d3dRequestPrimitiveCount = 0;
    d3dRequestPrimitiveCount2 = 0;
    d3dCullModeBackup = 0;
    d3d_requestDrawSelectedVBO = NULL;
    /* only the frozen copy has a D3DX font left; it is reset so the
       copy starts each case the way it started the first one */
    d3dxfontIF = NULL;
    rastersDrawPrimitiveUPDataStart = NULL;
    rastersDrawPrimitiveUPDataEnd = NULL;
    waterTexture = NULL;
    waterStreamData = NULL;
    waterIndexData = NULL;
    d3dWaterRTtoSet = NULL;
    d3dDSSurfaceToSet = NULL;
    d3dRTToGet = NULL;
    d3dWaterDSSurfaceToGet = NULL;
    wtr_NumA = wtr_NumB = wtr_primitiveCount = 0;
    ENG_IsSingleStream = 0;
    ENG_IsDLBFEnabled = 0;
    ENG_gb_ExitApplication = 0;
    ENG_gb_ForceEndEngine = 0;
    ENG_gb_EngineRunning = 1;
    ENG_gb_ForcePauseEngine = 0;
    ENG_WIN_AutoPlaySupressorRegistered = 0;
    pst_GlobalsWaterParams = NULL;
    WOR_gpst_CurrentWorld = NULL;
    gMaxSimultaneousTextures = 4;
    GDI_gb_WaveSprite = 0;
    TIM_gul_TicksCount = 1234;
    waterHeight = 2.5f;
    memset(&MAI_gst_MainHandles, 0, sizeof(MAI_gst_MainHandles));
}

static void Setup(const tSide* s, int kind, unsigned int seed)
{
    unsigned int r = seed * 2654435761u + 17u;
    int i, c, t, k;

    memset(&W, 0, sizeof(W));
    ResetShared();
    WGM_Reset();

    *s->wide = (int)(seed & 1);
    *s->flatBox = (int)((seed >> 1) & 1);
    *s->aspectTrace = 0;
    *s->refYoverX = 0.75f;
    *s->band = 0.10416666f;
    Guard(0, "widescreen", (int)(seed & 1));
    Guard(1, "flat layer box", (int)((seed >> 1) & 1));

    /* ---- the device ---- */
    D3DRenderParams.d3dDev = &WGM_dev;
    D3DRenderParams.d3d_if = &WGM_d3d;
    D3DRenderParams.d3dcaps.MaxTextureBlendStages = 2u + (seed % 7u);
    D3DRenderParams.d3dcaps.MaxSimultaneousTextures = 2u + (seed % 4u);
    D3DRenderParams.d3dcaps.TextureOpCaps = rnd(&r);
    D3DRenderParams.d3dcaps.RasterCaps = rnd(&r) & 0x1FF;
    D3DRenderParams.d3dcaps.Caps2 = rnd(&r);
    D3DRenderParams.presentParams.BackBufferWidth = 320u + (seed % 5u) * 160u;
    D3DRenderParams.presentParams.BackBufferHeight = 240u + (seed % 3u) * 120u;
    D3DRenderParams.presentParams.BackBufferFormat = rnd(&r) & 0xFF;
    D3DRenderParams.Rect.left = 0;
    D3DRenderParams.Rect.top = 0;
    D3DRenderParams.Rect.right = (int)(seed % 4u) * 200 + 200;
    D3DRenderParams.Rect.bottom = (int)(seed % 5u) * 100 + 150;
    D3DRenderParams.d3d_defaultZEnable = (int)((seed >> 2) & 1);
    D3DRenderParams.setsDefaultZEnableAtBeginScene = (int)((seed >> 3) & 1);
    /* Both spellings, because the rewrite reads the renderer-neutral
       global and the frozen copy still reads the struct member. Each
       side has to see the same value or the comparison is measuring
       the move rather than the code. */
    D3DRenderParams.textureUVMode = (int)(seed % 6u);
    GDI_gi_TextureUVMode = (int)(seed % 6u);
    D3DRenderParams.textureUVIsProjected = (int)((seed >> 4) & 1);
    D3DRenderParams.diffuse2x = (int)((seed >> 5) & 1);
    GDI_gi_Diffuse2x = (int)((seed >> 5) & 1);
    D3DRenderParams.tweak_ae_d2x = (int)((seed >> 6) & 1);
    D3DRenderParams.Mipmapping = (int)((seed >> 7) & 1);
    D3DRenderParams.argbIsSupportedForTextures = (int)(seed % 3u) - 1;
    D3DRenderParams.d3dFogModeProbably = (int)(seed % 6u);
    D3DRenderParams.d3dFogColor = (int)rnd(&r);
    D3DRenderParams.d3dFogColor2Case5and6 = (int)rnd(&r);
    D3DRenderParams.colorMaskAlpha = (int)(((seed >> 8) & 1) ? 0xFF000000 : 0);
    D3DRenderParams.d3dNeedToCallEndScene = (int)((seed >> 9) & 1);
    D3DRenderParams.renderTargetBackup = ((seed >> 10) & 1) ? &WGM_surf[7] : NULL;
    D3DRenderParams.blurTex = &WGM_tex[20];
    D3DRenderParams.newZStencil = &WGM_surf[9];
    D3DRenderParams.pDestTexture = &WGM_tex[21];
    D3DRenderParams.pSourceTexture = &WGM_tex[22];
    D3DRenderParams.stride = 4;
    D3DRenderParams.stride2 = 12;
    D3DRenderParams.d3dStride = 12;
    D3DRenderParams.d3dXYZVB = &WGM_vb[10];
    D3DRenderParams.d3dNormalsBuffer = &WGM_vb[11];
    D3DRenderParams.d3dColorsVB = &WGM_vb[12];
    D3DRenderParams.vertexDeclarationIFd3dUVVBIsNull = &WGM_decl[1];
    D3DRenderParams.vertexDeclarationIFd3dUVVBISnotNull = &WGM_decl[2];
    D3DRenderParams.d3dVertexDeclaration = &WGM_decl[3];
    for (i = 0; i < 8; i++)
    {
        D3DRenderParams.d3dShadowTextures[i] = &WGM_tex[24 + i];
        W.texPtrs[i] = ((seed >> i) & 1) ? &WGM_tex[i] : NULL;
        W.srcPtrs[i] = ((seed >> (i + 1)) & 1) ? &WGM_tex[8 + i] : NULL;
    }
    D3DRenderParams.d3dTextures = W.texPtrs;
    D3DRenderParams.d3dSourceTextures = W.srcPtrs;
    D3DRenderParams.d3dTextureNum = 4 + (int)(seed % 5u);
    VBOs[0] = &WGM_vb[0];
    VBOs[1] = &WGM_vb[1];
    VBOs[2] = &WGM_vb[2];
    currentVBOSelected = (int)(seed % 3u);
    waterTexture = &WGM_tex[30];
    waterStreamData = ((seed >> 11) & 1) ? &WGM_vb[20] : NULL;
    waterIndexData = ((seed >> 11) & 1) ? &WGM_ib[1] : NULL;
    d3dWaterRTtoSet = &WGM_surf[11];
    d3dDSSurfaceToSet = &WGM_surf[12];
    WGM_vendorId = (seed % 3u) == 0 ? 0x1002u : ((seed % 3u) == 1 ? 4318u : 0x8086u);
    WGM_deviceId = (unsigned int)(seed * 97u) & 0xFFFFu;
    WGM_formatMask = seed * 2654435761u;
    WGM_descWidth = 16u + (seed % 4u) * 16u;
    WGM_descHeight = 8u + (seed % 3u) * 8u;
    WGM_descFormat = rnd(&r) & 0x3F;
    WGM_SetMatFunc((int)(seed % 4u));

    /* ---- the shadow state the setters compare against ---- */
    renderStateConfig.d3d_zEnable = (int)(seed % 3u);
    renderStateConfig.d3d_zFunc = (int)(seed % 5u);
    renderStateConfig.d3d_zWriteEnable = (int)((seed >> 1) & 1);
    renderStateConfig.d3dFogEnable = (int)((seed >> 2) & 1);
    renderStateConfig.d3dFogColor = (int)(seed * 7u);
    renderStateConfig.d3dFogTableMode = (int)(seed % 4u);
    renderStateConfig.d3dFogVertexMode = (int)(seed % 4u);
    renderStateConfig.d3dFogDensity = (float)(seed % 3u);
    renderStateConfig.d3dFogStart = (float)(seed % 5u);
    renderStateConfig.d3dFogEnd = (float)(seed % 7u);
    renderStateConfig.d3dAlphaTest = (int)((seed >> 3) & 1);
    renderStateConfig.d3dAlphaFunc = (int)(seed % 9u);
    renderStateConfig.d3dAlphaRef = (int)(seed % 255u);
    renderStateConfig.d3dAlphaBlendEnable = (int)((seed >> 4) & 1);
    renderStateConfig.d3dSrcBlend = (int)(seed % 8u);
    renderStateConfig.d3dDestBlend = (int)(seed % 6u);
    renderStateConfig.d3d_BlendOp = (int)(seed % 3u);
    renderStateConfig.d3dFillMode = (int)(seed % 4u);
    renderStateConfig.d3d_Lighting = (int)((seed >> 5) & 1);
    renderStateConfig.d3dCullMode = 1 + (int)(seed % 3u);
    renderStateConfig.d3dColorWriteEnable = (int)(seed % 16u);
    renderStateConfig.d3d_normalizeNormals = (int)((seed >> 6) & 1);
    renderStateConfig.d3dTextureFactor = (int)rnd(&r);
    renderStateConfig.d3dClipPlaneEnable = (int)((seed >> 7) & 1);
    renderStateConfig.fvf = (int)(seed % 4u);
    renderStateConfig.vertexShader = ((seed >> 8) & 1) ? (IDirect3DVertexShader9*)&WGM_decl[4] : NULL;
    Guard(2, "shader set", (int)((seed >> 8) & 1));
    for (i = 0; i < 8; i++)
    {
        samplerConfig[i].d3d_addressu = (int)((seed + i) % 4u);
        samplerConfig[i].d3d_addressv = (int)((seed + i * 2u) % 4u);
        samplerConfig[i].d3d_minfilter = (int)((seed + i) % 3u);
        samplerConfig[i].d3d_magfilter = (int)((seed + i * 3u) % 3u);
        samplerConfig[i].d3d_mipfilter = (int)((seed + i) % 2u);
        samplerConfig[i].d3d_mipmaplodbias = (float)((seed + i) % 5u) * 0.25f;
        textureStageTypeConfig[i].d3dTextureID = (int)((seed + i) % 6u) - 2;
        textureStageTypeConfig[i].d3d_colorOp = (int)((seed + i) % 5u);
        textureStageTypeConfig[i].d3d_colorarg1 = (int)((seed + i) % 4u);
        textureStageTypeConfig[i].d3d_colorarg2 = (int)((seed + i * 2u) % 3u);
        textureStageTypeConfig[i].d3d_alphaOp = (int)((seed + i) % 4u);
        textureStageTypeConfig[i].d3d_alphaArg1 = (int)((seed + i) % 3u);
        textureStageTypeConfig[i].d3d_alphaArg2 = (int)((seed + i * 3u) % 3u);
        textureStageTypeConfig[i].d3d_bumpenvmat00 = (float)((seed + i) % 4u);
        textureStageTypeConfig[i].d3d_bumpenvmat01 = (float)((seed + i * 2u) % 4u);
        textureStageTypeConfig[i].d3d_bumpenvmat10 = (float)((seed + i * 3u) % 4u);
        textureStageTypeConfig[i].d3d_bumpenvmat11 = (float)((seed + i * 5u) % 4u);
        textureStageTypeConfig[i].d3dTexCoordIndex = (int)((seed + i) % 5u);
        textureStageTypeConfig[i].d3d_bumpEnvLScale = (float)((seed + i) % 3u);
        textureStageTypeConfig[i].d3d_bumpEnvLOffset = (float)((seed + i * 2u) % 3u);
        textureStageTypeConfig[i].d3dTextureTransformFlags = (int)((seed + i) % 4u);
        textureStageTypeConfig[i].d3d_colorArg0 = (int)((seed + i) % 3u);
        textureStageTypeConfig[i].d3d_alphaArg0 = (int)((seed + i * 2u) % 3u);
        textureStageTypeConfig[i].d3d_resultArg0 = (int)((seed + i) % 2u);
        textureStageTypeConfig[i].d3d_constant = (int)((seed + i) % 3u);
        /* the configuration the restore functions are handed */
        W.smIn[i].d3d_addressu = (int)((seed + i * 7u) % 4u);
        W.smIn[i].d3d_addressv = (int)((seed + i * 11u) % 4u);
        W.smIn[i].d3d_minfilter = (int)((seed + i * 13u) % 3u);
        W.smIn[i].d3d_magfilter = (int)((seed + i * 5u) % 3u);
        W.smIn[i].d3d_mipfilter = (int)((seed + i * 3u) % 2u);
        W.smIn[i].d3d_mipmaplodbias = (float)((seed + i * 3u) % 5u) * 0.25f;
        W.tsIn[i].d3dTextureID = (int)((seed + i * 3u) % 6u) - 2;
        W.tsIn[i].d3d_colorOp = (int)((seed + i * 7u) % 5u);
        W.tsIn[i].d3d_colorarg1 = (int)((seed + i * 11u) % 4u);
        W.tsIn[i].d3d_colorarg2 = (int)((seed + i * 13u) % 3u);
        W.tsIn[i].d3d_alphaOp = (int)((seed + i * 5u) % 4u);
        W.tsIn[i].d3d_alphaArg1 = (int)((seed + i * 3u) % 3u);
        W.tsIn[i].d3d_alphaArg2 = (int)((seed + i * 17u) % 3u);
        W.tsIn[i].d3d_bumpenvmat00 = (float)((seed + i * 3u) % 4u);
        W.tsIn[i].d3d_bumpenvmat01 = (float)((seed + i * 5u) % 4u);
        W.tsIn[i].d3d_bumpenvmat10 = (float)((seed + i * 7u) % 4u);
        W.tsIn[i].d3d_bumpenvmat11 = (float)((seed + i * 11u) % 4u);
        W.tsIn[i].d3dTexCoordIndex = (int)((seed + i * 3u) % 5u);
        W.tsIn[i].d3d_bumpEnvLScale = (float)((seed + i * 5u) % 3u);
        W.tsIn[i].d3d_bumpEnvLOffset = (float)((seed + i * 7u) % 3u);
        W.tsIn[i].d3dTextureTransformFlags = (int)((seed + i * 3u) % 4u);
        W.tsIn[i].d3d_colorArg0 = (int)((seed + i * 5u) % 3u);
        W.tsIn[i].d3d_alphaArg0 = (int)((seed + i * 7u) % 3u);
        W.tsIn[i].d3d_resultArg0 = (int)((seed + i * 3u) % 2u);
        W.tsIn[i].d3d_constant = (int)((seed + i * 5u) % 3u);
    }
    W.rsIn = renderStateConfig;
    W.rsIn.d3d_zEnable = (int)((seed * 3u) % 3u);
    W.rsIn.d3d_zFunc = (int)((seed * 5u) % 5u);
    W.rsIn.d3dFogColor = (int)(seed * 11u);
    W.rsIn.d3dFogDensity = (float)((seed * 3u) % 3u);
    W.rsIn.d3dCullMode = 1 + (int)((seed * 7u) % 3u);
    W.rsIn.fvf = (int)((seed * 3u) % 4u);
    W.rsIn.vertexShader = ((seed >> 9) & 1) ? (IDirect3DVertexShader9*)&WGM_decl[5] : NULL;
    Guard(3, "restore shader", (int)((seed >> 9) & 1));

    /* ---- geometry ---- */
    for (i = 0; i < MAXV; i++)
    {
        W.verts[i].x = rf(&r, -8.0f, 8.0f);
        W.verts[i].y = rf(&r, -8.0f, 8.0f);
        W.verts[i].z = rf(&r, -8.0f, 8.0f);
        W.normals[i].x = rf(&r, -1.0f, 1.0f);
        W.normals[i].y = rf(&r, -1.0f, 1.0f);
        W.normals[i].z = rf(&r, -1.0f, 1.0f);
        W.uvs[i].u = rf(&r, 0.0f, 1.0f);
        W.uvs[i].v = rf(&r, 0.0f, 1.0f);
        W.colorsA[i] = (int)rnd(&r);
        W.colorsB[i] = (int)rnd(&r);
    }
    for (c = 0; c < MAXCHUNK; c++)
    {
        W.chunks[c].triangleNum = (unsigned int)(1 + (seed + (unsigned)c) % MAXTRI);
        W.chunks[c].materialNum = c;
        W.chunks[c].triangleChunkElems = W.tris[c];
        for (t = 0; t < MAXTRI; t++)
        {
            W.tris[c][t].v1 = (uint16_t)((seed + c * 3u + t * 5u) % MAXV);
            W.tris[c][t].v2 = (uint16_t)((seed + c * 7u + t * 11u) % MAXV);
            W.tris[c][t].v3 = (uint16_t)((seed + c * 13u + t * 3u) % MAXV);
            W.tris[c][t].uv1 = (uint16_t)((seed + t) % MAXV);
            W.tris[c][t].uv2 = (uint16_t)((seed + t * 2u) % MAXV);
            W.tris[c][t].uv3 = (uint16_t)((seed + t * 4u) % MAXV);
        }
        W.blocks[c].triangleStripNum = (unsigned int)(1 + (seed + (unsigned)c) % MAXSTRIP);
        W.blocks[c].triangleStrips = W.strips[c];
        W.blocks[c].streamsNum = 0;
        for (k = 0; k < MAXSTRIP; k++)
        {
            W.strips[c][k].triangleStripElemNum = 1 + (int)((seed + (unsigned)k) % MAXSTRIPELEM);
            W.strips[c][k].triangleStripElems = W.stripElems[c][k];
            W.strips[c][k].vbIdx = 0;
            for (i = 0; i < MAXSTRIPELEM; i++)
            {
                W.stripElems[c][k][i].triangleIdx =
                    (uint16_t)((seed + (unsigned)(c * 5 + k * 3 + i)) % 16u);
                W.stripElems[c][k][i].uvIdx =
                    (uint16_t)((seed + (unsigned)(c * 7 + k * 5 + i * 3)) % MAXV);
            }
        }
        W.chunks[c].triangleStripBlock = ((seed >> (unsigned)c) & 1) ? &W.blocks[c] : NULL;
    }
    Guard(4, "strip block", (int)(seed & 1));
    W.intf.id = 1;
    W.geogro.intf = &W.intf;
    W.geogro.vertexNum = 16u + (seed % 8u);
    W.geogro.vertices = W.verts;
    W.geogro.normals = W.normals;
    W.geogro.uvNum = ((seed >> 13) & 1) ? 16u : 0u;
    W.geogro.UVs = W.uvs;
    for (i = 0; i < MAXV; i++)
    {
        W.otherUvs[i].u = rf(&r, 0.0f, 1.0f);
        W.otherUvs[i].v = rf(&r, 0.0f, 1.0f);
    }
    W.geogro.triangleChunkCount = (unsigned int)MAXCHUNK;
    W.geogro.triangleChunks = W.chunks;
    W.geogro.vertexBuffer = ((seed >> 14) & 1) ? &WGM_vb[30] : NULL;
    W.geogro.vertexBuffer2 = ((seed >> 15) & 1) ? &WGM_vb[31] : NULL;
    W.geogro.uvBuffers = ((seed >> 16) & 1) ? (void**)W.uvvbs : NULL;
    W.geogro.uvBufferNum = ((seed >> 16) & 1) ? 2 : 0;
    W.uvvbs[0] = &WGM_vb[32];
    W.uvvbs[1] = &WGM_vb[33];
    W.geogro.indexBuffer = ((seed >> 17) & 1) ? &WGM_ib[2] : NULL;
    Guard(5, "uv count", (int)((seed >> 13) & 1));
    Guard(6, "uv vertex buffers", (int)((seed >> 16) & 1));
    Guard(7, "index buffer", (int)((seed >> 17) & 1));

    /* ---- display data ---- */
    W.bb.flags = (int)(seed & 7u);
    W.bb.solidVertexColor = (int)rnd(&r);
    W.bb.colorMask = (int)rnd(&r);
    W.bb.vertexColorArray = ((seed >> 18) & 1) ? W.colorsA : NULL;
    W.bb.vertexColorArraySecond = ((seed >> 19) & 1) ? W.colorsB : NULL;
    W.bb.UVData = ((seed >> 20) & 1) ? W.bb.data7 : NULL;
    Guard(8, "vertex colours", (int)((seed >> 18) & 1));
    Guard(9, "second colours", (int)((seed >> 19) & 1));
    Guard(10, "uv data", (int)((seed >> 20) & 1));
    W.dd.bigBuffer = &W.bb;
    W.dd.rasters = W.rasters;
    W.dd.verticesCurrent = W.verts;
    W.dd.drawMaskAllowedStuffCurrent = (int)rnd(&r);
    W.dd.flags = (int)(seed & 0x7FFu);
    W.dd.GROGEO = ((seed >> 21) & 1) ? &W.geogro : NULL;
    W.dd.currTargetGao = &W.gao;
    W.dd.matrixStack.actMatrixElem = &W.gaoMtx;
    W.dd.rendererState = &D3DRenderParams;
    W.dd.Request = s->Request;
    /* The texture-coordinate projection reaches the device through the
       renderer now rather than straight. Only the rewrite goes this
       way -- the frozen copy still calls Direct3D inline, which is
       exactly what the comparison is of -- so these are the rewrite's
       own, on both runs, and the frozen side never reads them. */
    W.dd.SetTexCoordIndex = NEW_D3D_SetTexCoordIndex;
    W.dd.SetTextureTransformFlags = NEW_D3D_SetTextureTransformFlags;
    W.dd.SetTexCoordMatrix = NEW_D3D_SetTexCoordMatrix;
    W.dd.texManager.paletteUsedMemory = 0;
    Guard(11, "geogro attached", (int)((seed >> 21) & 1));
    for (i = 0; i < RASTERS; i++)
    {
        W.rasters[i].insideCounter = (int16_t)((seed + (unsigned)i) % 2u);
        W.rasters[i].startTick = (int)((seed + (unsigned)i) * 3u);
        W.rasters[i].sumTime = (int)((seed + (unsigned)i) * 5u);
        W.rasters[i].kind = (int)((seed + (unsigned)i) % 7u);
    }
    gpst_DX_stDD = &W.dd;

    /* ---- camera ---- */
    W.dd.ct.cam.flags = (int)(seed & 0x401u);
    W.dd.ct.cam.nearPlane = rf(&r, 0.1f, 2.0f);
    W.dd.ct.cam.farPlane = rf(&r, 50.0f, 500.0f);
    W.dd.ct.cam.focale = rf(&r, 0.4f, 1.4f);
    W.dd.ct.cam.YoverX = rf(&r, 0.5f, 1.0f);
    W.dd.ct.cam.factorX = rf(&r, 0.5f, 3.0f);
    W.dd.ct.cam.factorY = rf(&r, 0.5f, 3.0f);
    W.dd.ct.cam.centerX = rf(&r, 1.0f, 4.0f);
    W.dd.ct.cam.centerY = rf(&r, 1.0f, 4.0f);
    W.dd.ct.cam.width = 320.0f + (float)(seed % 4u) * 160.0f;
    W.dd.ct.cam.height = 240.0f + (float)(seed % 3u) * 120.0f;
    W.dd.ct.cam.viewPortSizeWidth = ((seed >> 22) & 1) ? 0.0f : rf(&r, 0.3f, 1.0f);
    W.dd.ct.cam.viewPortSizeHeight = rf(&r, 0.3f, 1.0f);
    W.dd.ct.cam.viewPortPosX = rf(&r, 0.0f, 0.4f);
    W.dd.ct.cam.viewPortPosY = rf(&r, 0.0f, 0.4f);
    W.dd.ct.cam.isoFactor = ((seed >> 23) & 1) ? 0.0f : rf(&r, 0.2f, 2.0f);
    W.dd.ct.cam.isoZoom = rf(&r, 0.5f, 2.0f);
    Guard(12, "viewport unset", (int)((seed >> 22) & 1));
    Guard(13, "iso factor zero", (int)((seed >> 23) & 1));
    Guard(14, "ortho camera", (int)((seed >> 10) & 1));
    W.dd.ct.cam.flags = (int)(((seed >> 10) & 1) ? 0x400 : ((seed & 1) ? 1 : 0));
    W.dd.ddcs2.flags2 = (int)(seed & 7u);
    W.dd.ddcs2.pixelYoverX = rf(&r, 0.8f, 1.2f);
    W.dd.ddcs2.manualScreenRatio = rf(&r, 0.5f, 1.0f);
    W.dd.ddcs2.selectedScreenRatio = (int)(seed % 6u) - 1;
    for (i = 0; i < (int)(sizeof(Mtx4x4) / sizeof(float)); i++)
    {
        ((float*)&W.gaoMtx)[i] = rf(&r, -2.0f, 2.0f);
        ((float*)&W.viewMtx)[i] = rf(&r, -2.0f, 2.0f);
        ((float*)&W.uvViewMtx)[i] = rf(&r, -2.0f, 2.0f);
        ((float*)&W.dd.ct.cam.objectMtx)[i] = rf(&r, -4.0f, 4.0f);
        ((float*)&W.dd.ct.cam.cameraMtx)[i] = rf(&r, -2.0f, 2.0f);
    }
    W.uvViewMtx.mtxflag = (int)(seed & 0xF);
    W.dd.ct.cam.viewMtxPtr_setInGRORender = &W.uvViewMtx;
    W.gao.matrices = &W.gaoMtx;
    W.gao.basic = &W.basic;
    W.gao.flags = (int)(seed & 0x5204002u);
    W.gao.boundingVolume = &W.bv;
    W.basic.actorObjectOrVisualObject = (struct sGameObjectVisualObject*)&W.visual;
    W.visual.GROGEOOrSomethingElse = (struct sGroGeneric*)&W.geogro;
    W.bv.BVMin.x = rf(&r, -5.0f, 0.0f);
    W.bv.BVMin.y = rf(&r, -5.0f, 0.0f);
    W.bv.BVMax.x = rf(&r, 0.0f, 9.0f);
    W.bv.BVMax.y = rf(&r, 0.0f, 9.0f);
    /* An inverted box on some seeds -- the maximum below the minimum.
       The renderer takes the absolute value of each span, which says
       the author expected it possible, and with a box that is always
       the right way round that absolute value is a no-op and dropping
       it scores clean. */
    /* Both spans on their own seeds. Each takes its own absolute
       value, so inverting one axis leaves the other's removable
       without a trace -- which it was, for the x one.
     *
     * The two conditions are **chosen by counting**, not by taste.
     * What has to happen together for either absolute value to matter
     * is: the volume is a box rather than a sphere, the axis is
     * inverted, and the case has set the flag that lets the size test
     * run at all -- and that last one is the seed's lowest bit. A
     * first attempt used `seed %% 7 == 0`, which combined with "is a
     * box" forces a multiple of fourteen: always even, so the flag was
     * never set and the intersection was **empty**. Counted over the
     * hundred and twelve seeds, these two leave thirteen and five
     * usable cases. */
    if ((seed % 4u) == 1)
    {
        float t = W.bv.BVMin.x;

        W.bv.BVMin.x = W.bv.BVMax.x;
        W.bv.BVMax.x = t;
    }
    if ((seed % 5u) == 0)
    {
        float t = W.bv.BVMin.y;

        W.bv.BVMin.y = W.bv.BVMax.y;
        W.bv.BVMax.y = t;
    }
    Guard(GUARD_FREE + 2, "inverted box, x", (int)((seed % 4u) == 1));
    Guard(GUARD_FREE + 3, "inverted box, y", (int)((seed % 5u) == 0));

    /* A sphere on about half the seeds. The engine says so with a
       sentinel bit pattern in BVMax.z, and the water's size test reads
       a different number for each kind -- so without this one of the
       two arms is dead.
     *
     * Divided rather than shifted, and that is not taste: the three
     * families of seeds below are small counts, a large base plus a
     * stride, and a high base plus a stride, so a high bit is the same
     * in nearly all of them. Bit 28 came out true for **one seed of a
     * hundred and twelve** and the guard reported two arms while one of
     * them was effectively dead. */
    if ((seed / 7u) % 2u)
        *((uint32_t*)&W.bv.BVMax.z) = 0xFFFFFFFFu;
    Guard(GUARD_FREE + 0, "bounding sphere", (int)((seed / 7u) % 2u));

    /* ---- material ---- */
    W.texElem.phongOrPlanarParam = (int)(seed % 9u);
    W.texElem.subTextureFlags = (unsigned int)((seed % 16u) << 20) | (seed & 0xFFFFu);
    W.texElem.transform1 = ((seed >> 24) & 1) ? 0x3F800000 : (int)rnd(&r);
    W.texElem.transform2 = ((seed >> 25) & 1) ? 0x3F800000 : (int)rnd(&r);
    Guard(15, "uv transform identity", (int)((seed >> 24) & 1));

    /* ---- sprites ---- */
    W.sprites.num = 1u + (seed % 6u);
    W.sprites.spriteElems = W.spriteElems;
    W.sprites.globalSize = rf(&r, 0.2f, 3.0f);
    W.sprites.globalRatio = rf(&r, 0.2f, 3.0f);
    for (i = 0; i < 8; i++)
    {
        /* idx and size are the two halves of one union: the index is
           encoded in the low word of the float */
        W.spriteElems[i].idx = (uint16_t)((seed + (unsigned)i) % 12u);
        W.spriteElems[i].dummy = (uint16_t)(0x3F00u + ((seed + (unsigned)i) % 0x80u));
        W.spritePos[i].x = rf(&r, -5.0f, 5.0f);
        W.spritePos[i].y = rf(&r, -5.0f, 5.0f);
        W.spritePos[i].z = rf(&r, -5.0f, 5.0f);
        W.c0de[i].f1 = rf(&r, 0.1f, 2.0f);
        W.c0de[i].v1.x = rf(&r, -5.0f, 5.0f);
        W.c0de[i].v1.y = rf(&r, -5.0f, 5.0f);
        W.c0de[i].v1.z = rf(&r, -5.0f, 5.0f);
    }
    for (i = 8; i < 16; i++)
    {
        W.spritePos[i].x = rf(&r, -5.0f, 5.0f);
        W.c0de[i].f1 = rf(&r, 0.1f, 2.0f);
    }
    if ((seed >> 26) & 1)
    {
        W.spriteElems[0].idx = 0xC0DE;
        W.spriteElems[1].idx = (uint16_t)(seed % 4u);
    }
    Guard(16, "c0de sprites", (int)((seed >> 26) & 1));
    GDI_gb_WaveSprite = (int)((seed >> 27) & 1);
    Guard(17, "wave sprite", (int)((seed >> 27) & 1));

    /* ---- water ---- */
    W.water.horizontalVertexNum = WTR_W;
    W.water.verticallVertexNum = WTR_H;
    W.water.vertices = W.waterVerts;
    W.water.vecsForUVs = W.waterUvVecs;
    W.water.colors = (unsigned int*)W.waterColors;
    W.water.waterEngine.bottomColor = (int)rnd(&r);
    for (i = 0; i < WTR_W * WTR_H; i++)
    {
        W.waterVerts[i].x = rf(&r, -9.0f, 9.0f);
        W.waterVerts[i].y = rf(&r, -9.0f, 9.0f);
        W.waterVerts[i].z = rf(&r, -9.0f, 9.0f);
        W.waterUvVecs[i].x = rf(&r, -1.0f, 1.0f);
        W.waterUvVecs[i].y = rf(&r, -1.0f, 1.0f);
        W.waterColors[i] = (int)rnd(&r);
    }
    /* Divided rather than shifted, and each by a different number.
     *
     * These four were bits 28, 29, 30 and 31, and each of those is set
     * in **one** of the hundred and twelve seeds this harness uses:
     * the first family is small counts, the second a base plus a
     * stride that never reaches the high bits, and the third a high
     * base plus a stride that wraps and loses them. So the water's
     * clip plane was never built, its blur never ran, and -- worst --
     * `pst_GlobalsWaterParams` was almost always null, which is the
     * engine saying there is no water at all. Four deliberate
     * breakages of the clip plane scored clean because of it.
     *
     * Different divisors so the four vary independently rather than
     * turning on together. */
    tweak_water_blur_normal = (int)((seed / 3u) % 2u);
    tweak_water_clip = (int)((seed / 5u) % 2u);
    tweak_water_smooth = (int)((seed / 11u) % 2u);
    tweak_water_off = rf(&r, -1.0f, 1.0f);
    tweak_mipmaplodbias = (float)(seed % 5u) * 0.25f;
    Guard(18, "water clip", (int)((seed / 5u) % 2u));
    pst_GlobalsWaterParams = ((seed / 13u) % 2u) ? &W.water : NULL;
    Guard(19, "water params", (int)((seed / 13u) % 2u));

    /* The size an object has to reach to be reflected. On a third of
       seeds it is exactly the object's own extent, because the test
       the renderer makes is "not less than" and a strictly-greater one
       differs from it at that single value and nowhere else -- with a
       random threshold the boundary is never reached and either
       spelling scores clean.
     *
     * The extent is worked out here rather than asked of the shared
       code, so that a case does not set up its boundary from the
       arithmetic it is checking. */
    {
        float extent;

        if ((*((uint32_t*)&W.bv.BVMax.z)) == 0xFFFFFFFFu)
            extent = W.bv.BVMax.x;
        else
            extent = (float)(fabs((double)W.bv.BVMax.y - W.bv.BVMin.y)
                             + fabs((double)W.bv.BVMax.x - W.bv.BVMin.x));
        if ((seed % 3u) == 0)
            tweak_water_min_bv = extent;
        else
            tweak_water_min_bv = rf(&r, 0.0f, 4.0f);
        Guard(GUARD_FREE + 1, "threshold at the boundary", (int)((seed % 3u) == 0));
    }

    /* ---- rasters ---- */
    tweak_perf = (int)(seed % 4u);
    tweak_perf_fps_min = rf(&r, 10.0f, 60.0f);
    tweak_perf_fps_target = rf(&r, 1000.0f, 90000.0f);
    for (i = 0; i < RASTERS; i++)
    {
        PerfCountertimeSumArray[i] = (long long)((seed + (unsigned)i * 37u) % 4096u);
        PerfCounterStruct[i].QuadPart = (long long)((seed + (unsigned)i) % 3u);
        PRO_rasterSmoothedTicks[i] = (double)((seed * 7u + (unsigned)i * 13u) % 997u);
    }
    Guard(20, "perf raster mode", tweak_perf != 0);
    Guard(21, "perf detail", tweak_perf == 1);

    /* ---- misc ---- */
    W.fog.flags = (char)(seed & 3u);
    W.fog.fogVertexMode = (char)(seed % 4u);
    W.fog.fogStart = rf(&r, 0.0f, 10.0f);
    W.fog.fogEnd = rf(&r, 10.0f, 100.0f);
    W.fog.fogColor = (int)rnd(&r);
    W.fog.density = rf(&r, 0.0f, 1.0f);
    W.spriteData.color = (int)rnd(&r);
    for (i = 0; i < 4; i++)
    {
        ((Vec3*)&W.spriteData)[i].x = rf(&r, -3.0f, 3.0f);
        ((Vec3*)&W.spriteData)[i].y = rf(&r, -3.0f, 3.0f);
        ((Vec3*)&W.spriteData)[i].z = rf(&r, -3.0f, 3.0f);
    }
    W.snap.flags = (int16_t)(seed & 0x303u);
    W.snap.width = 4 + (int)(seed % 5u);
    W.snap.height = 2 + (int)(seed % 3u);
    W.snap.cutSizeFromTopAndBottom = (int)(seed % 3u);
    W.snap.cutSizeFromSides = (int)(seed % 2u);
    W.snap.srcData = W.snapData;
    for (i = 0; i < (int)sizeof(W.snapData); i++)
        W.snapData[i] = (char)(0xA5u ^ (unsigned)i);
    Guard(22, "snapshot taken", (W.snap.flags & 0xFF) == 0 && ((W.snap.flags >> 8) & 0xFF) != 2);
    W.upload.idx = (uint16_t)(seed % 4u);
    W.upload.dataPtr = W.uploadData;
    TEX_gst_GlobalList.texElems = W.texList;
    W.texList[W.upload.idx].normalData.width = (int16_t)(4 + seed % 5u);
    W.texList[W.upload.idx].normalData.height = (int16_t)(2 + seed % 3u);
    W.inter.colorDepth2 = (seed % 3u) == 0 ? 32 : ((seed % 3u) == 1 ? 24 : 16);
    W.inter.imgDataPtr = (char*)W.imgData;
    W.inter.bmpUnkb1 = (int)(seed & 0x3Fu);
    W.inter.tp.flagsUnkAndProceduralUnkb1 = (int16_t)(seed & 0x241u);
    W.inter.tp.type = (int)(seed % 7u);
    Guard(23, "palette 32 bit", (seed % 3u) == 0);
    for (i = 0; i < (int)sizeof(W.imgData); i++)
        W.imgData[i] = (unsigned char)((seed + (unsigned)i * 31u) & 0xFF);
    /* a small world: four objects, one of them a skeleton owner */
    W.lodIntf.id = 8;
    W.lod.intf = &W.lodIntf;
    W.lod.lodNum = 2;
    W.lod.geo[0] = &W.geogro;
    W.lod.geo[1] = &W.geogro;
    W.otherIntf.id = 3;
    W.otherLod.intf = &W.otherIntf;
    for (i = 0; i < 4; i++)
    {
        W.gaos[i].basic = &W.basics[i];
        W.gaos[i].flags = (int)((seed >> i) & 1) * 0x4000
                        | (int)((seed >> (i + 1)) & 1) * 2;
        W.basics[i].actorObjectOrVisualObject =
            (struct sGameObjectVisualObject*)&W.actors[i];
        /* one of each kind the dispatcher knows, plus a kind it does
           not and a null one */
        switch (((int)(seed >> i) + i) % 4)
        {
        case 0:
            ((tGameObjectVisualObject*)&W.actors[i])->GROGEOOrSomethingElse =
                (struct sGroGeneric*)&W.geogro;
            break;
        case 1:
            ((tGameObjectVisualObject*)&W.actors[i])->GROGEOOrSomethingElse =
                (struct sGroGeneric*)&W.lod;
            break;
        case 2:
            ((tGameObjectVisualObject*)&W.actors[i])->GROGEOOrSomethingElse =
                (struct sGroGeneric*)&W.otherLod;
            break;
        default:
            ((tGameObjectVisualObject*)&W.actors[i])->GROGEOOrSomethingElse = NULL;
            break;
        }

        W.actors[i].skeletonGroup = ((seed >> i) & 1) ? &W.skeleton : NULL;
        W.worldElems[i].objectPtr = ((seed >> (i + 2)) & 1)
            ? (void*)&W.gaos[i] : NULL;
    }
    for (i = 0; i < 4; i++)
    {
        static const char* kindName[4] = { "mesh geogro", "mesh lod",
                                           "mesh other kind", "mesh none" };
        int k;
        for (k = 0; k < 4; k++)
            Guard(GUARD_MESHKIND + k, kindName[k], (((int)(seed >> i) + i) % 4) == k);
    }
    W.worldElems[3].objectPtr = (void*)((size_t)&W.gaos[3] | 1u);
    W.world.objectTablePF.actElemNum = (seed & 1) ? 4u : 0u;
    W.world.objectTablePF.firstElemPtr = W.worldElems;
    W.world.objectTablePF.nextElemPtr = &W.worldElems[4];
    W.skeleton.tablePF = &W.boneTable;
    W.boneTable.firstElemPtr = W.boneElems;
    W.boneTable.nextElemPtr = &W.boneElems[3];
    for (i = 0; i < 3; i++)
        W.boneElems[i].objectPtr = ((seed >> i) & 1) ? (void*)&W.gaos[i] : NULL;
    Guard(24, "world table populated", (int)(seed & 1));
    Guard(25, "lod geometry", (int)(seed & 1) == 0);

    W.handles.hwnd = (HWND)0x100;
    W.unkVals[0] = rf(&r, -1.0f, 1.0f);
    (void)kind;
}

static int RunSide(const tSide* s, int kind, unsigned int seed, float* fret)
{
    int ret = 0;
    int extra = 0;

    *fret = 0.0f;
    switch (kind)
    {
    case C_INITSTATES:
        s->SetInitialRenderStates();
        s->SetInitialSamplerStates();
        s->SetInitialTextureStageStates();
        break;
    case C_RESTORE:
        s->RenderStateRestore(&W.rsIn);
        s->SamplerStateRestore(W.smIn);
        s->TextureStageStateRestore(W.tsIn);
        break;
    case C_SETTEXTURE:
        /* only -1, -2 and 0x80000000|n are in range: any other
           negative id indexes d3dShadowTextures with the sign bit
           masked off, which is 0x7FFFFFxx entries past the array */
        s->SetTexture((int)(seed % 4u), (int)(seed % 9u) - 2);
        s->SetTexture((int)((seed >> 2) % 4u), -2);
        s->SetTexture(0, (int)(0x80000000u | (seed % 8u)));
        break;
    case C_SAVERESTORE:
        s->SaveEverythingToBackup((int)(seed % 4u));
        s->SetInitialRenderStates();
        s->RestoreEverythingFromBackup();
        break;
    case C_COLORWRITE:
        s->SetColorWriteEnable((char)(seed & 0xFF));
        break;
    case C_CULLING:
        s->SetCullingParams();
        break;
    case C_STAGESTATES:
        s->SetTextureStageStates((int)(seed % 4u), (int)(seed % 7u) - 3);
        break;
    case C_ALPHATEST:
        s->SetAlphaTestParams(seed * 2654435761u, (int16_t)(seed & 0xFFFu));
        break;
    case C_ALPHABLEND:
        s->SetAlphaBlendingOptions((unsigned int)((seed % 10u) << 16) | (seed & 0xFFFFu),
                                   (char)((seed & 1) ? 0x80 : 0x01));
        break;
    case C_FOG:
        s->SetFogParams((unsigned int)((seed % 9u) << 16) | (seed & 0xFFFFu));
        break;
    case C_TEXTUREINIT:
        s->TextureInit((int)(seed % 7u) - 2, (int)(seed * 37u), (char)(seed & 3u));
        break;
    case C_REQFOG:
        s->RequestSetFogParams(&W.fog);
        break;
    case C_STRIDE:
    {
        /* every arm of the position switch, every two-bit texture size
           and the no-sizes arm, which a random FVF reaches only once
           in 65,536 */
        static const unsigned int base[] = { 0, 2, 4, 6, 8, 0xA, 0xC, 0xE, 0x4000, 0x400E };
        static const unsigned int extra[] = { 0, 0x10, 0x20, 0x40, 0x80, 0xF0 };
        static const unsigned int sizes[] = { 0, 1, 2, 3, 0x1B, 0xE4, 0xFFFF };
        unsigned int b, e, z, n;
        ret = s->CalculateStride(seed * 2654435761u);
        for (b = 0; b < sizeof(base) / sizeof(base[0]); b++)
            for (e = 0; e < sizeof(extra) / sizeof(extra[0]); e++)
                for (z = 0; z < sizeof(sizes) / sizeof(sizes[0]); z++)
                    for (n = 0; n <= 4; n++)
                        ret = ret * 31 + s->CalculateStride(
                            base[b] | extra[e] | (n << 8) | (sizes[z] << 16));
        break;
    }
    case C_SELECTFORMAT:
        ret = s->SelectSupportedDeviceFormat((int)(seed % 5u));
        break;
    case C_PRESETS:
    {
        /* every boundary of the ATI device-id tree and of the nVidia
           switch, so each arm of the dispatcher is driven on purpose */
        static const unsigned int ids[] = {
            0x4143, 0x4144, 0x4145, 0x4146, 0x4147, 0x4163, 0x4164, 0x4165,
            0x4C56, 0x4C57, 0x4C58, 0x4C59, 0x4C5A, 0x4C5B,
            0x4E43, 0x4E44, 0x4E45, 0x4E46, 0x4E63, 0x4E64, 0x4E65, 0x4E66,
            0x5143, 0x5144, 0x5147, 0x5148, 0x5156, 0x5157, 0x5158, 0x5159,
            0x515A, 0x515B,
            0x10F, 0x110, 0x111, 0x112, 0x113, 0x114,
            0x16F, 0x170, 0x171, 0x172, 0x173, 0x174, 0x175, 0x176, 0x177,
            0x178, 0x179, 0x17A };
        static const unsigned int vendors[] = { 0x1002u, 4318u, 0x8086u };
        unsigned int v, d;
        for (v = 0; v < 3; v++)
            for (d = 0; d < sizeof(ids) / sizeof(ids[0]); d++)
            {
                ENG_IsSingleStream = 0;
                ENG_IsDLBFEnabled = 0;
                D3DRenderParams.argbIsSupportedForTextures = 0;
                WGM_vendorId = vendors[v];
                WGM_deviceId = ids[d];
                s->ApplyPresets();
                ret = ret * 3 + ENG_IsSingleStream * 4 + ENG_IsDLBFEnabled * 2
                    + D3DRenderParams.argbIsSupportedForTextures;
            }
        break;
    }
    case C_VIEWPORT:
        s->SetViewPort((int)(seed % 9u) - 4, (int)((seed >> 2) % 9u) - 4,
                       (int)(seed % 900u), (int)(seed % 700u));
        break;
    case C_PROJECTION:
    {
        /* With the letterbox off for this one call. The copy on the
           other side of the comparison predates the
           letterbox-as-zoom, so a surface wide enough to earn the zoom
           would differ from it by design: this differential is for
           proving the extracted projection matches the renderer it
           came out of, and that is a like-for-like question. The zoom
           is checked on its own below, and in the cutscene-bands test.

           Only this call needs it -- everything after turns the
           widescreen flag off, and the zoom applies only with it on. */
        int bandsWere = CIN_Bands;

        CIN_Bands = 0;
        s->SetProjectionMatrix(&W.dd.ct.cam);
        CIN_Bands = bandsWere;
    }
        /* a square window with a fit ratio of exactly one, so the two
           fit-to-window tests are driven at the boundary where the
           fitted size equals the window's -- a random ratio never
           lands there, and a >= for a > scores clean without it */
        *s->wide = 0;
        W.dd.ddcs2.selectedScreenRatio = -1;
        W.dd.ddcs2.manualScreenRatio = 1.0f;
        W.dd.ddcs2.pixelYoverX = 1.0f;
        W.dd.ct.cam.YoverX = 1.0f;
        W.dd.ddcs2.flags2 = (int)(seed & 7u);
        D3DRenderParams.Rect.left = 0;
        D3DRenderParams.Rect.top = 0;
        D3DRenderParams.Rect.right = 512;
        D3DRenderParams.Rect.bottom = 512;
        s->SetProjectionMatrix(&W.dd.ct.cam);
        /* and one pixel either side of it */
        D3DRenderParams.Rect.bottom = 511;
        s->SetProjectionMatrix(&W.dd.ct.cam);
        D3DRenderParams.Rect.bottom = 513;
        s->SetProjectionMatrix(&W.dd.ct.cam);
        /* a ratio that is not 1, so that the arm which refits recomputes
           the other axis to a different number: at a square window with
           ratio 1 the refit is the identity and the boundary test is
           invisible however exactly it is hit */
        W.dd.ddcs2.pixelYoverX = 0.977f;
        D3DRenderParams.Rect.bottom = 500;
        for (extra = 0; extra < 14; extra++)
        {
            D3DRenderParams.Rect.right = 505 + extra;
            W.dd.ddcs2.flags2 = 4 | 1;
            s->SetProjectionMatrix(&W.dd.ct.cam);
            W.dd.ddcs2.flags2 = 4 | 2;
            s->SetProjectionMatrix(&W.dd.ct.cam);
        }
        D3DRenderParams.Rect.right = 500;
        for (extra = 0; extra < 14; extra++)
        {
            D3DRenderParams.Rect.bottom = 481 + extra;
            W.dd.ddcs2.flags2 = 1;
            s->SetProjectionMatrix(&W.dd.ct.cam);
            W.dd.ddcs2.flags2 = 2;
            s->SetProjectionMatrix(&W.dd.ct.cam);
        }
        extra = 0;
        break;
    case C_ASPECT:
        *fret = s->RealYoverX();
        ret = s->FlatLayerWidth((int)(seed % 900u), (int)(seed % 700u));
        extra = s->FlatLayerOffsetX((int)(seed % 900u), (int)(seed % 700u));
        *fret += s->FlatLayerToLayoutX((float)(seed % 100u) * 0.01f,
                                       (int)(seed % 900u), (int)(seed % 700u));
        *fret += s->FlatLayerFromLayoutX((float)(seed % 100u) * 0.01f,
                                         (int)(seed % 900u), (int)(seed % 700u));
        ret = ret * 1000 + extra;
        break;
    case C_CLEAR:
        s->Clear((int)(seed % 4u), (int)(seed * 2654435761u));
        break;
    case C_SDW:
        s->SetRenderTargetSDW((int)(seed % 9u) - 1, (int)(seed & 1));
        s->SetRenderTargetSDW(-1, 0);
        break;
    case C_VIEWMATRIX:
        ret = s->SetViewMatrix(&W.viewMtx);
        s->SetViewMatrixSDW(&W.viewMtx, W.unkVals);
        break;
    case C_XFORMSAVE:
        s->SetTransformAndSaveMatrix(&WGM_tex[3], (int)(seed % 8u));
        break;
    case C_WATERPREPARE:
        /* Nothing drove this with a device until now: the only call to
           it was in the no-device case, so the clear, the camera it
           keeps and the clip plane it sets were all untested on both
           sides. Four deliberate breakages of the plane scored clean
           because of it. */
        s->PrepareWaterRendering();
        break;
    case C_WATERPARAMS:
        water_ClippingHasBeenSet = (int)(seed & 1);
        ret = s->WaterParamsOn();
        if (ret)
            s->WaterParamsOff();
        break;
    case C_VBO:
        s->PrepareForDrawing((int)(seed % 5u));
        s->FillSelectedVBOWithSprite(&W.spriteData);
        s->FillSelectedVBOWithSprite(&W.spriteData);
        s->SpriteDraw();
        break;
    case C_REQUEST:
    {
        static const int types[] = { 1, 12, 18, 19, 20, 24, 25, 33, 7, 99 };
        int type = types[seed % 10u];
        void* param;
        switch (type)
        {
        case 1:  param = &W.fog; break;
        case 12: param = &W.upload; break;
        case 19:
        case 33: param = &W.spriteData; break;
        case 24: param = &W.snap; break;
        default: param = (void*)(size_t)(seed % 5u); break;
        }
        if (type == 19 || type == 33)
            s->PrepareForDrawing(2);
        ret = s->Request(type, param);
        break;
    }
    case C_RASTERS:
        s->RastersUpdate();
        break;
    case C_RASTERQUAD:
        s->RastersQuad((int)(seed * 7u), (float)(seed % 50u), (float)(seed % 40u),
                       (float)(seed % 30u), (float)(seed % 20u), (int)(seed & 1));
        s->DrawARaster((int)(seed * 11u), "r", (float)(seed % 9u) * 0.5f,
                       (float)(seed % 30u), 100.0f + (float)(seed % 400u));
        break;
    case C_WATERBUFFERS:
        wtr_NumA = (int)(2u + seed % 7u);
        wtr_NumB = (int)(1u + seed % 5u);
        waterStreamData = NULL;
        s->WaterBuffersInit();
        break;
    case C_WATERSTREAM:
        waterStreamData = &WGM_vb[20];
        ret = s->FillWaterStreamData(&W.water);
        break;
    case C_DRAWWATER:
        waterStreamData = &WGM_vb[20];
        waterIndexData = &WGM_ib[1];
        s->DrawWater(&W.water);
        break;
    case C_UVCOMPUTE:
        s->ComputeUV(&W.geogro, &W.chunks[0], &W.texElem);
        break;
    case C_UVCHROME:
        s->UvChrome(&W.dd, &W.geogro, &W.chunks[0], seed);
        break;
    case C_UVPLANAR:
        s->UvPlanar(&W.dd, &W.geogro, &W.chunks[0], seed);
        break;
    case C_SPRITES:
        ret = s->DrawSprites(&W.sprites,
                             ((seed >> 26) & 1) ? (void*)W.c0de : (void*)W.spritePos,
                             (int)(seed % 3u));
        /* Two of the three arms were reached by about one seed in a
           hundred and the third by none at all: the sentinel layout
           and the wobble are driven by bits 26 and 27, and those are
           set together or not at all in every seed this harness
           uses -- so the wobble, which is in the arm the sentinel
           does not take, never ran. Seven deliberate breakages of the
           two scored clean because of it.

           So drive all four combinations on purpose, with the colour
           arrays in place both ways round, which is what makes the
           sentinel arm's offsetting of them visible. */
        for (extra = 0; extra < 16; extra++)
        {
            GDI_gb_WaveSprite = (extra & 1);
            W.bb.vertexColorArray = (extra & 2) ? W.colorsA : NULL;
            W.bb.vertexColorArraySecond = (extra & 4) ? W.colorsB : NULL;
            if (extra & 8)
            {
                /* the sentinel, with an offset that is never nought:
                   an offset of nought cannot see the offsetting
                   dropped */
                W.spriteElems[0].idx = 0xC0DE;
                W.spriteElems[1].idx = (uint16_t)(1u + (extra % 3u));
            }
            else
            {
                W.spriteElems[0].idx = (uint16_t)(seed % 5u);
                W.spriteElems[1].idx = (uint16_t)((seed + 1u) % 5u);
            }
            ret = ret * 3 + s->DrawSprites(
                &W.sprites,
                (extra & 8) ? (void*)W.c0de : (void*)W.spritePos,
                (int)(seed % 3u));
        }
        break;
    case C_DRAWTRIS:
        ret = s->DrawElementIndexedTriangles(&W.chunks[0], W.verts,
                                             ((seed >> 13) & 1) ? W.uvs : NULL,
                                             (int)W.geogro.vertexNum);
        /* the immediate-mode vertex loop has six arms, and the one that
           takes UVs, a colour array, a second colour array and the
           vertex-UV flag together needs four seed bits to agree before a
           random seed reaches it.  Drive all eight on purpose: without
           this the index-by-four site is never executed and moving it
           scores clean. */
        W.dd.GROGEO = NULL;
        D3DRenderParams.textureUVMode = 1;
        GDI_gi_TextureUVMode = 1;
        for (extra = 0; extra < 8; extra++)
        {
            W.bb.vertexColorArray = (extra & 1) ? W.colorsA : NULL;
            W.bb.vertexColorArraySecond = (extra & 1) ? W.colorsB : NULL;
            if (extra & 4)
                W.dd.flags |= 2;
            else
                W.dd.flags &= ~2;
            ret = ret * 3 + s->DrawElementIndexedTriangles(
                &W.chunks[0], W.verts, (extra & 2) ? W.uvs : NULL,
                (int)W.geogro.vertexNum);
        }
        /* and the same with only the second array, which the arms with
           no colour array skip */
        W.bb.vertexColorArray = W.colorsA;
        W.bb.vertexColorArraySecond = NULL;
        W.dd.flags |= 2;
        ret = ret * 3 + s->DrawElementIndexedTriangles(
            &W.chunks[0], W.verts, W.uvs, (int)W.geogro.vertexNum);
        /* both ways of raising the mismatch flag with an index buffer and
           a strip block in place, which is the only shape where the flag
           decides anything */
        W.dd.GROGEO = &W.geogro;
        W.geogro.indexBuffer = &WGM_ib[2];
        W.chunks[0].triangleStripBlock = &W.blocks[0];
        for (extra = 0; extra < 4; extra++)
        {
            D3DRenderParams.textureUVMode = (extra & 1) ? 2 : 1;
            GDI_gi_TextureUVMode = (extra & 1) ? 2 : 1;
            if (extra & 2)
                W.dd.flags |= 0x400;
            else
                W.dd.flags &= ~0x400;
            ret = ret * 11 + s->DrawElementIndexedTriangles(
                &W.chunks[0], W.geogro.vertices, W.otherUvs,
                (int)W.geogro.vertexNum);
            ret = ret * 11 + s->DrawElementIndexedTriangles(
                &W.chunks[0], W.geogro.vertices, W.uvs,
                (int)W.geogro.vertexNum);
        }
        extra = 0;
        /* the indexed path, with the three vertex-buffer ring cursors
           set either side of the wrap limits.  The sweep's geometry has
           twenty vertices and the cursors start at zero, so a random
           case never comes near them. */
        W.dd.GROGEO = &W.geogro;
        W.geogro.indexBuffer = &WGM_ib[2];
        W.chunks[0].triangleStripBlock = &W.blocks[0];
        W.blocks[0].streamsNum = 1 + (seed % 2u);
        W.blocks[0].d3dStreamInfoElems = W.streamInfo;
        W.streamInfo[0].startIndex = 0;
        W.streamInfo[0].primitiveCount = 6;
        W.streamInfo[0].vbIdx = 0;
        W.streamInfo[1].startIndex = 6;
        W.streamInfo[1].primitiveCount = 6;
        W.streamInfo[1].vbIdx = 1;
        W.dd.flags &= ~0x400;
        W.bb.vertexColorArray = ((seed >> 18) & 1) ? W.colorsA : NULL;
        for (extra = 0; extra < 4; extra++)
        {
            static const unsigned int near2[] = { 0xFFF0u, 0x10000u, 0xFFF0u, 0u };
            static const unsigned int near1[] = { 0x3FFE0u, 0x40000u, 0u, 0x3FFF0u };
            D3DRenderParams.prevVertexElemIdx2 = (int)near2[extra];
            D3DRenderParams.sumVertexNumInDrawElementIndexedTriangle = (int)near2[extra];
            D3DRenderParams.prevVertexElemIdx = (int)near1[extra];
            D3DRenderParams.currTargetGao = NULL;
            D3DRenderParams.currTargetGaoInDrawElementIndexedTriangle = NULL;
            D3DRenderParams.currTargetGaoInDrawElementIndexedTriangle2 = NULL;
            D3DRenderParams.textureUVMode = (extra & 1) ? 2 : 1;
            GDI_gi_TextureUVMode = (extra & 1) ? 2 : 1;
            ret = ret * 5 + s->DrawElementIndexedTriangles(
                &W.chunks[0], W.verts, W.uvs, (int)W.geogro.vertexNum);
            ret = ret * 5 + D3DRenderParams.startVertexElemIdx
                + D3DRenderParams.startVertexElemIdx2
                + D3DRenderParams.currVertexStartOffset;
        }
        extra = 0;
        break;
    case C_CREATEBUFFERS:
        *s->multiStreamWorld = (tWorld*)(size_t)1;
        s->CreateBuffers(&W.gao, &W.geogro);
        *s->multiStreamWorld = NULL;
        break;
    case C_RELEASEMESH:
        s->ReleaseMeshData(&W.gaos[(seed % 4u)]);
        WOR_gpst_CurrentWorld = &W.world;
        s->ReleaseMeshDataOfWorld(&W.world);
        s->ReleaseEveryCache();
        break;
    case C_RELEASE:
        s->FreeBackCache(&W.geogro);
        s->ReleaseTextures(&W.dd);
        s->ReleaseShadowTextures();
        s->ReleaseVBOs();
        s->ReleaseEverything();
        break;
    case C_CREATE:
        s->CreateVBOs();
        ret = s->TextureStoreInit(&W.dd, (int)(seed % 5u));
        s->CreateAndCopySource();
        break;
    case C_PALETTE:
        ret = s->TextureStoreInit(&W.dd, 6);
        s->PaletteLoad(&W.dd, &W.texList[W.upload.idx], &W.inter,
                       (int)(seed % 4u));
        s->TextureStore(&W.upload);
        break;
    case C_SNAPSHOT:
        s->GetSnapShot(&W.snap);
        break;
    case C_DEVICE:
        s->SunSurfacesClear();
        for (extra = 0; extra < 16; extra++)
            gD3dSunSurfaces[extra] = ((seed >> (extra & 7)) & 1) ? &W.sun[extra] : NULL;
        s->CreateSunTextures();
        s->CreateWaterTexture();
        s->CreateFullScreenTexture();
        s->PresentAndClear();
        s->ReleaseSunSurfaces();
        s->ReleaseWaterIndices();
        ret = s->Close();
        extra = 0;
        break;
    case C_SCENE:
    {
        /* With the letterbox off, for the reason given in the
           projection case: InitEverything sets the projection, and a
           surface wide enough would take the zoom the frozen copy
           knows nothing about. */
        int bandsWere = CIN_Bands;

        CIN_Bands = 0;
        s->BeginSceneCall();
        s->SetRenderTargetAndDS();
        s->CycleThroughVBOs();
        (void)s->GetWaterTexture();
        s->InitEverything(&W.dd);
        s->Flip();
        CIN_Bands = bandsWere;
    }
        break;
    case C_MULTISTREAM:
        *s->multiStreamWorld = NULL;
        ENG_IsSingleStream = (int)(seed & 1);
        s->CreateGameObjectsD3DStuff(&W.world);
        s->CreateBuffersForGao(&W.gaos[seed % 4u]);
        /* The window's open-and-close messages were driven from here
           as well. Retired with the rest of them -- see the note at
           the top of this file. */
        ret = 0;
        extra = 0;
        *s->multiStreamWorld = NULL;
        break;
    case C_SETUVMATRIX:
        s->SetUVMatrix(&W.viewMtx, &W.verts[0], &W.verts[1], &W.verts[2],
                       &W.verts[3], &W.verts[4], (int)seed, (int)(seed % 9u));
        break;
    default:
        break;
    }
    return ret;
}

/* ---------- comparison ---------- */

static int diffs;
static int casesRun;
static long long callsCompared;

static void Report(const char* what, int kind, unsigned int seed)
{
    if (diffs < 12)
        printf("  DIFF  %-18s case %-20s seed %u\n", what, caseName[kind], seed);
    diffs++;
}

/* Drops the calls that set the state the snapshot above leaves out,
   so that a log is compared on everything else. Both sides are
   filtered rather than only the new one: the state is outside the
   comparison, so a call to it is too, whichever side makes it. */
static int WithoutNormalizeNormals(tWgmCall* log, int n)
{
    int i, kept = 0;

    for (i = 0; i < n; i++)
    {
        if (strcmp(log[i].fn, "SetRenderState") == 0
            && log[i].nargs > 0
            && log[i].arg[0] == (long long)D3DRS_NORMALIZENORMALS)
            continue;
        if (kept != i)
            log[kept] = log[i];
        kept++;
    }
    return kept;
}

static void CompareLogs(int kind, unsigned int seed, tWgmCall* a, int na)
{
    int i, j;
    int nb;

    na = WithoutNormalizeNormals(a, na);
    nb = WithoutNormalizeNormals(WGM_log, WGM_logLen);

    if (na != nb)
    {
        Report("call count", kind, seed);
        if (diffs < 12)
            printf("        base %d, new %d\n", na, nb);
        return;
    }
    for (i = 0; i < na; i++)
    {
        if (strcmp(a[i].fn, WGM_log[i].fn) != 0 || a[i].nargs != WGM_log[i].nargs)
        {
            Report("call", kind, seed);
            if (diffs < 12)
                printf("        [%d] base %s, new %s\n", i, a[i].fn, WGM_log[i].fn);
            return;
        }
        for (j = 0; j < a[i].nargs && j < WGM_ARGS; j++)
            if (a[i].arg[j] != WGM_log[i].arg[j])
            {
                Report("call argument", kind, seed);
                if (diffs < 12)
                    printf("        [%d] %s arg %d: base %lld, new %lld\n",
                           i, a[i].fn, j, a[i].arg[j], WGM_log[i].arg[j]);
                return;
            }
    }
    callsCompared += na;
}

static tWgmCall savedLog[WGM_LOG_MAX];
static unsigned char savedLock[WGM_LOCK_BYTES];

static void RunCase(int kind, unsigned int seed)
{
    int na, ret0, ret1;
    float f0, f1;

    Setup(&sides[0], kind, seed);
    ret0 = RunSide(&sides[0], kind, seed, &f0);
    Snapshot(&sides[0], &shots[0], ret0, f0);
    na = WGM_logLen;
    memcpy(savedLog, WGM_log, sizeof(tWgmCall) * (size_t)na);
    memcpy(savedLock, WGM_lockMem, sizeof(savedLock));

    Setup(&sides[1], kind, seed);
    ret1 = RunSide(&sides[1], kind, seed, &f1);
    Snapshot(&sides[1], &shots[1], ret1, f1);

    casesRun++;
    if (memcmp(&shots[0], &shots[1], sizeof(tShot)) != 0)
    {
        unsigned char* a = (unsigned char*)&shots[0];
        unsigned char* b = (unsigned char*)&shots[1];
        size_t i;
        Report("state", kind, seed);
        for (i = 0; i < sizeof(tShot); i++)
            if (a[i] != b[i])
            {
                if (diffs < 12)
                    printf("        first differing byte at offset %zu\n", i);
                break;
            }
        if (shots[0].lockHash != shots[1].lockHash)
        {
            for (i = 0; i < sizeof(savedLock); i++)
                if (savedLock[i] != WGM_lockMem[i])
                {
                    if (diffs < 12)
                    {
                        size_t v = (i / 24) * 24;
                        size_t k;
                        printf("        lock byte %zu: base %02x new %02x"
                               "  (vertex %zu)\n", i, savedLock[i],
                               WGM_lockMem[i], i / 24);
                        printf("          base:");
                        for (k = v; k < v + 24; k++) printf(" %02x", savedLock[k]);
                        printf("\n          new :");
                        for (k = v; k < v + 24; k++) printf(" %02x", WGM_lockMem[k]);
                        printf("\n");
                    }
                    break;
                }
        }
    }
    CompareLogs(kind, seed, savedLog, na);
}

/* Asking the hardware for a unit normal while a chrome material is
   drawn exists only on the new side, so there is no frozen copy to
   compare it against -- and the comparison is told to look past it,
   which makes this the only thing that requires it at all. Two things
   are required, and each fails a different way of getting it wrong:
   the state goes on for the chrome mode (deleting the line) and it
   stays off for every other mode (dropping the mode test). */
static void chromeUnitNormalCase(void)
{
    const tSide* s = &sides[1];
    unsigned int seed, found = 0u;
    int chromeOn = 0, otherMode = 0;

    /* Not every world reaches the buffered draw -- the immediate-mode
       arms return before it -- so look for one that does rather than
       trusting a seed to. A check that never reaches the line it is
       about would pass for the wrong reason, so running out of seeds
       is itself a failure below. */
    for (seed = 0u; seed < 256u && !found; seed++)
    {
        Setup(s, C_DRAWTRIS, seed);
        /* the setup randomises the cached state, so each run starts
           from a known value and the check reads what the draw did,
           not what the seed left */
        renderStateConfig.d3d_normalizeNormals = 0;
        GDI_gi_TextureUVMode = 2;
        s->DrawElementIndexedTriangles(&W.chunks[0], W.verts, NULL,
                                       (int)W.geogro.vertexNum);
        if (renderStateConfig.d3d_normalizeNormals)
        {
            chromeOn = 1;
            found = seed + 1u;
        }
    }

    if (found)
    {
        seed = found - 1u;

        Setup(s, C_DRAWTRIS, seed);
        renderStateConfig.d3d_normalizeNormals = 1;
        GDI_gi_TextureUVMode = 1;
        s->DrawElementIndexedTriangles(&W.chunks[0], W.verts, NULL,
                                       (int)W.geogro.vertexNum);
        otherMode = renderStateConfig.d3d_normalizeNormals;
    }

    casesRun++;
    if (!chromeOn)
    {
        printf("  DIFF chrome normal    the chrome mode draws without asking"
               " for a unit normal, in any of 256 worlds\n");
        diffs++;
    }
    if (otherMode)
    {
        printf("  DIFF chrome normal    a mode that is not chrome leaves it"
               " asked for\n");
        diffs++;
    }
}

/* The overlay's screen-space pass exists only on the new side, so it
   has no frozen copy to be compared against. What matters about it is
   that it leaves the renderer exactly as it found it: a render state
   or a texture stage left behind would show up as corruption in the
   next frame's geometry, not in the overlay. This drives the pass over
   the device and requires the state hash to come back unchanged, and
   it requires the hash to move inside the pass, so the check cannot
   pass by the pass doing nothing. */
void NEW_D3D_OverlayBegin(void);
void NEW_D3D_OverlayDrawQuads(void* verts, int triangleCount);
void NEW_D3D_OverlayEnd(void);

/* the renderer's cached state, which the save/restore pair manages */
static unsigned long long hashRenderStateConfig(void)
{
    unsigned long long h = 1469598103934665603ULL;
    const unsigned char* p = (const unsigned char*)&renderStateConfig;
    unsigned int i;

    for (i = 0; i < sizeof(renderStateConfig); i++)
    {
        h ^= p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static void reportStateDelta(const tD3dRenderStateConfigStruct* want)
{
    const unsigned char* a = (const unsigned char*)want;
    const unsigned char* b = (const unsigned char*)&renderStateConfig;
    unsigned int i;

    for (i = 0; i < sizeof(renderStateConfig); i++)
        if (a[i] != b[i])
            printf("    byte %u of %u: want %02x got %02x\n",
                   i, (unsigned)sizeof(renderStateConfig), a[i], b[i]);
}

static void overlayPassCase(void)
{
    tD3dRenderStateConfigStruct snapshot;
    unsigned long long before;
    unsigned long long inside;
    unsigned long long after;
    tVertexAndColor verts[6];
    int i;

    memset(verts, 0, sizeof(verts));
    for (i = 0; i < 6; i++)
    {
        verts[i].v.x = (float)i;
        verts[i].color = -1;
    }

    snapshot = renderStateConfig;
    before = hashRenderStateConfig();
    NEW_D3D_OverlayBegin();
    inside = hashRenderStateConfig();
    NEW_D3D_OverlayDrawQuads(verts, 2);
    NEW_D3D_OverlayEnd();
    after = hashRenderStateConfig();

    casesRun++;
    if (inside == before)
    {
        printf("  DIFF overlay pass     the pass changed no renderer state, so"
               " this check has no teeth\n");
        diffs++;
    }
    if (after != before)
    {
        printf("  DIFF overlay pass     renderer state not restored\n");
        diffs++;
    }

    /* and again over state the first pass left, so a second one in the
       same frame cannot drift */
    NEW_D3D_OverlayBegin();
    NEW_D3D_OverlayDrawQuads(verts, 2);
    NEW_D3D_OverlayEnd();
    casesRun++;
    if (hashRenderStateConfig() != before)
    {
        printf("  DIFF overlay pass     renderer state drifted over two passes\n");
        reportStateDelta(&snapshot);
        diffs++;
    }
}

/* ---- the raster-state decode, against the renderer that acts on it ----
 *
 * rasterstate.c is the one reading of the material's flags word and of
 * the draw mask, written so that a second renderer does not have to
 * read the same bits a second time. This is what says the reading is
 * right: the live Direct3D renderer is driven over every meaningful
 * combination of those bits, and the state it ends up in is compared
 * against what the decode said it should be.
 *
 * The expected values below are what the renderer writes, and that is
 * a mixture: a D3D name at some sites and the plain number that name
 * has in the real SDK at others -- the destination factors 5, 6 and 7,
 * the addressing modes 1 and 3, the filters 1 and 2, the depth
 * comparisons 3 and 4. tests/stub/d3d9.h gives the names deliberately
 * arbitrary values, so a name is compared with the name and a number
 * with the number -- which also means the stub cannot catch a mix-up
 * at one of those five sites. Replacing them with their names is a
 * change worth making on its own, with the stub given the real values
 * at the same time, and not in passing here.
 */
static int rsDiffs;

static void rsWant(const char* what, unsigned int flags, int drawMask,
                   int got, int want)
{
    if (got == want)
        return;
    if (rsDiffs < 20)
        printf("  DIFF raster state    %-14s flags %08x mask %08x:"
               " want %d got %d\n", what, flags, (unsigned)drawMask, want, got);
    rsDiffs++;
}

/* the five draw-mask bits this path reads */
static const int rsDmBits[] = { 0x10, 0x800, 0x2000, 0x4000, 0x1000000 };

static int rsDrawMask(unsigned int sel)
{
    int drawMask = 0;
    int i;

    for (i = 0; i < 5; i++)
        if (sel & (1u << i))
            drawMask |= rsDmBits[i];
    return drawMask;
}

static int rsCombos;

static void rsOne(unsigned int flags, int drawMask)
{
    tRst_State st;
    int wantColorWrite;
    int wantBlendOn, wantSrc, wantDst;

    rsCombos++;

    RST_Decode(flags, drawMask, &st);

    /* Sentinels, so a state the renderer chose not to write
       is told apart from one it wrote to the wanted value.
       The fog colour keeps a third value for the same
       reason. */
    renderStateConfig.d3dFogEnable = 0x5A5A5A5A;
    renderStateConfig.d3dFogColor = 0x5A5A5A5A;
    D3DRenderParams.d3dFogModeProbably = 7;
    renderStateConfig.d3dAlphaRef = 0x5A5A5A5A;
    renderStateConfig.d3dAlphaBlendEnable = 0x5A5A5A5A;
    renderStateConfig.d3dSrcBlend = 0x5A5A5A5A;
    renderStateConfig.d3dDestBlend = 0x5A5A5A5A;

    gpst_DX_stDD->drawMaskAllowedStuffCurrent = drawMask;
    WGM_logLen = 0;
    WGM_overflow = 0;
    NEW_D3D_l_Texture_Init(0, (int)flags, 0);

    /* texture addressing and sampling */
    rsWant("address u", flags, drawMask,
           samplerConfig[0].d3d_addressu,
           st.addressU == RST_WRAP ? 1 : 3);
    rsWant("address v", flags, drawMask,
           samplerConfig[0].d3d_addressv,
           st.addressV == RST_WRAP ? 1 : 3);
    rsWant("min filter", flags, drawMask,
           samplerConfig[0].d3d_minfilter,
           st.filter == RST_LINEAR ? 2 : 1);
    rsWant("mag filter", flags, drawMask,
           samplerConfig[0].d3d_magfilter,
           st.filter == RST_LINEAR ? 2 : 1);
    rsWant("mip filter", flags, drawMask,
           samplerConfig[0].d3d_mipfilter,
           st.mipFilter == RST_LINEAR ? 2 : 1);

    /* depth */
    rsWant("depth cmp", flags, drawMask,
           renderStateConfig.d3d_zFunc,
           st.depthCompare == RST_DEPTH_EQUAL ? 3 : 4);
    rsWant("depth write", flags, drawMask,
           renderStateConfig.d3d_zWriteEnable, st.depthWrite);
    rsWant("depth test", flags, drawMask,
           renderStateConfig.d3d_zEnable,
           st.depthTest ? D3DRenderParams.d3d_defaultZEnable : 0);

    /* the pass as a whole */
    rsWant("fill", flags, drawMask, renderStateConfig.d3dFillMode,
           st.solidFill ? D3DFILL_SOLID : D3DFILL_WIREFRAME);
    rsWant("cull", flags, drawMask, renderStateConfig.d3dCullMode,
           st.cull == RST_CULL_NONE ? 1
               : (st.cull == RST_CULL_CW ? D3DCULL_CW : D3DCULL_CCW));

    /* colour write */
    wantColorWrite = 0;
    if (st.writeAlpha)
        wantColorWrite |= D3DCOLORWRITEENABLE_ALPHA;
    if (st.writeRGB)
        wantColorWrite |= D3DCOLORWRITEENABLE_RED
                        | D3DCOLORWRITEENABLE_GREEN
                        | D3DCOLORWRITEENABLE_BLUE;
    rsWant("colour write", flags, drawMask,
           renderStateConfig.d3dColorWriteEnable, wantColorWrite);

    /* the alpha test */
    rsWant("alpha test", flags, drawMask,
           renderStateConfig.d3dAlphaTest, st.alphaTest);
    if (st.alphaTest)
    {
        rsWant("alpha cmp", flags, drawMask,
               renderStateConfig.d3dAlphaFunc,
               st.alphaCompare == RST_ALPHA_LESS ? D3DCMP_LESS
                                                 : D3DCMP_GREATER);
        rsWant("alpha ref", flags, drawMask,
               renderStateConfig.d3dAlphaRef, st.alphaRef);
    }
    else
    {
        rsWant("alpha ref kept", flags, drawMask,
               renderStateConfig.d3dAlphaRef, 0x5A5A5A5A);
    }
    rsWant("mask alpha", flags, drawMask,
           (int)D3DRenderParams.colorMaskAlpha,
           (int)st.colorMaskAlpha);

    /* blending. KEEP means the renderer wrote nothing, so
       the three sentinels have to survive. */
    wantBlendOn = 1;
    wantSrc = 0x5A5A5A5A;
    wantDst = 0x5A5A5A5A;
    switch (st.blend)
    {
    case RST_BLEND_KEEP:
        wantBlendOn = 0x5A5A5A5A;
        break;
    case RST_BLEND_OFF:
        wantBlendOn = 0;
        wantSrc = D3DBLEND_ONE;
        wantDst = D3DBLEND_ZERO;
        break;
    case RST_BLEND_SRC_ALPHA:
        wantSrc = st.blendInverted ? D3DBLEND_INVSRCALPHA
                                   : D3DBLEND_SRCALPHA;
        wantDst = st.blendInverted ? 5 : 6;
        break;
    case RST_BLEND_PREMULTIPLIED:
        wantSrc = D3DBLEND_ONE;
        wantDst = st.blendInverted ? D3DBLEND_SRCALPHA
                                   : D3DBLEND_INVSRCALPHA;
        break;
    case RST_BLEND_DEST_ALPHA:
        wantSrc = st.blendInverted ? D3DBLEND_INVDESTALPHA
                                   : D3DBLEND_DESTALPHA;
        wantDst = st.blendInverted ? 7 : D3DBLEND_INVDESTALPHA;
        break;
    case RST_BLEND_DEST_ALPHA_ADD:
        wantSrc = st.blendInverted ? D3DBLEND_INVDESTALPHA
                                   : D3DBLEND_DESTALPHA;
        wantDst = D3DBLEND_ONE;
        break;
    case RST_BLEND_ADD:
        wantSrc = D3DBLEND_ONE;
        wantDst = D3DBLEND_ONE;
        break;
    case RST_BLEND_INV_SRC_COLOR:
        wantSrc = D3DBLEND_ZERO;
        wantDst = D3DBLEND_INVSRCCOLOR;
        break;
    }
    rsWant("blend on", flags, drawMask,
           renderStateConfig.d3dAlphaBlendEnable, wantBlendOn);
    rsWant("src blend", flags, drawMask,
           renderStateConfig.d3dSrcBlend, wantSrc);
    rsWant("dst blend", flags, drawMask,
           renderStateConfig.d3dDestBlend, wantDst);
    /* the renderer's own flag for one of the eight */
    rsWant("blend case 3", flags, drawMask, d3d_alphablendIsCase3,
           st.blend == RST_BLEND_DEST_ALPHA);

    /* fog */
    rsWant("fog allowed", flags, drawMask,
           renderStateConfig.d3dFogEnable, st.fogAllowed);
    rsWant("fog variant", flags, drawMask,
           D3DRenderParams.d3dFogModeProbably,
           st.fogVariant == RST_FOG_KEEP ? 7 : st.fogVariant);
    rsWant("fog colour", flags, drawMask,
           renderStateConfig.d3dFogColor,
           st.fogVariant == RST_FOG_KEEP ? 0x5A5A5A5A
               : (st.fogUsesSecondColor
                      ? D3DRenderParams.d3dFogColor2Case5and6
                      : D3DRenderParams.d3dFogColor));
}

static void rasterStateCase(void)
{
    unsigned int low;
    unsigned int mode;
    unsigned int dmSel;


    /* Two distinct fog colours, so which one the pass chose is visible,
       and a fog variant that is none of the three the modes select, so
       the renderer never takes its "already in that variant" early
       return and every mode is actually exercised. */
    D3DRenderParams.d3dFogColor = 0x11223344;
    D3DRenderParams.d3dFogColor2Case5and6 = 0x55667788;
    D3DRenderParams.d3d_defaultZEnable = 1;

    /* Every combination of the eleven low bits, the sixteen modes and
       the five draw-mask bits: a million and a bit, which costs about
       a second and leaves nothing to argue about. Exhaustive rather
       than sampled because the interactions are what is subtle here --
       one bit reverses both the alpha comparison and the blend
       equation the mode selected, two of the modes name a blend
       equation and no fog variant, and the draw mask can forbid what a
       flag asks for. The alpha reference rotates through all
       sixty-four of its values alongside, and bits 22 and 23 rotate
       with it -- those two sit inside the shift the reference is taken
       from and are then masked away, so a sweep that leaves them clear
       cannot see a reference that keeps eight bits instead of six.
       This one did not, and the mutation went through. */
    for (low = 0; low < 0x800u; low++)
        for (mode = 0; mode < 16u; mode++)
            for (dmSel = 0; dmSel < 32u; dmSel++)
                rsOne(low | (mode << 16)
                          | ((unsigned int)(rsCombos & 0x3F) << 24)
                          | ((unsigned int)(rsCombos & 0xC0) << 16),
                      rsDrawMask(dmSel));

    casesRun += rsCombos;
    if (rsDiffs)
    {
        printf("  %d raster-state difference(s) over %d combinations\n",
               rsDiffs, rsCombos);
        diffs++;
    }
    else
    {
        printf("  the raster-state decode agrees with the renderer over"
               " %d combinations\n", rsCombos);
    }
}

/* ------------------------------ the renderer with no device of its own
 *
 * The engine calls a handful of this renderer's functions directly
 * rather than through the interface in tGdi_DisplayData -- the scene
 * hook every frame, the water, the per-object buffers when a world
 * loads, the material's UV transform, the screenshot. Those calls
 * happen whichever renderer is in force, so when another renderer was
 * chosen they run here with no device at all.
 *
 * Every one of them has to do nothing rather than reach through a null
 * pointer. Three of them were on the unconditional per-frame path, so
 * the OpenGL renderer could not survive its first frame; this is what
 * says they are safe, and an unguarded one crashes the test rather
 * than the game.
 */
static void noDeviceCase(void)
{
    IDirect3DDevice9* saved = D3DRenderParams.d3dDev;
    int before;

    printf("-- the engine's direct calls, with no device\n");

    /* Each of these has to get past its own early exits before it
       would reach a device, or removing its guard changes nothing and
       this case has no teeth. Two of them did exactly that at first:
       the water preparation does nothing without water, and the
       per-object buffers do nothing on a single-stream world or a
       world with no objects. */
    pst_GlobalsWaterParams = &W.water;
    ENG_IsSingleStream = 0;
    /* A world with objects the walk will actually visit. Set here
       rather than left to whatever the last seed happened to leave:
       half the seeds give the table no elements at all, and on one of
       those this case cannot see the guard. */
    /* The buffers are only made on a multi-stream world, and the
       pointer that says so is what the innermost gate tests. */
    NEW_worldPtrIfMultiStream = &W.world;
    W.geogro.vertexBuffer = NULL;
    W.world.objectTablePF.actElemNum = 4u;
    W.world.objectTablePF.firstElemPtr = W.worldElems;
    W.world.objectTablePF.nextElemPtr = &W.worldElems[4];
    {
        int w;

        for (w = 0; w < 4; w++)
        {
            W.worldElems[w].objectPtr = &W.gaos[w];
            /* The walk only looks inside an object that says it has a
               visual, and only reaches a device through a geometry
               object with chunks in it. Both are seed-dependent in
               the fixture above, so they are pinned here. */
            /* 0x4000 says it has a visual; bit 2 with a skeleton
               sends the walk down the skinned path instead, which
               does not make buffers, so bit 2 stays clear here. */
            W.gaos[w].flags = 0x4000;
            W.basics[w].actorObjectOrVisualObject =
                (struct sGameObjectVisualObject*)&W.actors[w];
            ((tGameObjectVisualObject*)&W.actors[w])->GROGEOOrSomethingElse =
                (struct sGroGeneric*)&W.geogro;
            W.actors[w].skeletonGroup = NULL;
        }
    }

    /* As the renderer is when another one was chosen: the device
       pointer is the thing that says so. */
    D3DRenderParams.d3dDev = NULL;
    WGM_logLen = 0;
    WGM_overflow = 0;
    before = WGM_logLen;

    NEW_D3D_BeginSceneCall();
    NEW_D3D_SetRenderTargetAndDepthStencilSurface();
    NEW_D3D_PrepareWaterRendering();
    NEW_D3D_DrawWater_DrawVertexTable(&W.water);
    NEW_D3D_CreateGameObjectsD3DStuffForMultiStream(&W.world);
    NEW_MAT_UV_ComputeAndSetTransform(&W.geogro, &W.chunks[0], &W.texElem);
    NEW_D3D_SaveScreenshot();

    /* What may be recorded and what may not. The UV transform keeps
       doing its engine-side work -- the function table dispatch and
       the decompression -- because the matrix it computes is the
       engine's and something outside this renderer reads it. What
       none of these may do is reach a device, so anything recorded
       that is not on this list is a failure. */
    {
        static const char* allowed[] = {
            "MAT_FuncTable", "MAT_UVDecompress", NULL
        };
        int k;
        int bad = 0;

        for (k = before; k < WGM_logLen; k++)
        {
            int ok = 0;
            int a;

            for (a = 0; allowed[a]; a++)
                if (strcmp(WGM_log[k].fn, allowed[a]) == 0)
                    ok = 1;
            if (!ok)
            {
                if (bad < 8)
                    printf("  DIFF no device        %s reached a device"
                           " that was not there\n", WGM_log[k].fn);
                bad++;
            }
        }
        casesRun++;
        if (bad)
            diffs++;
    }

    /* The six cached setters are this file's one way of setting a
       piece of device state, and they are guarded too -- the UV
       transform above reaches two of them, which is why. They are
       static, so they cannot be called from here directly, and the
       entry points that would reach the other four are all interface
       entries: under another renderer the interface points at that
       renderer, so those are safe without a guard and are not part of
       the invariant this case states.

       Which is worth saying plainly, because the first draft of this
       case did call one of them -- D3D_l_Texture_Init -- and it
       crashed. That function writes some of its render state without
       going through the cached setters, so it is not safe without a
       device. It does not have to be: the engine only ever reaches it
       through the interface. Guarding it would be guarding something
       that cannot happen, and testing it was testing something
       stricter than the truth. */

    D3DRenderParams.d3dDev = saved;
}

int main(void)
{
    /* The overlay's shape batch moved from platform/d3drender.h's own vertex
       type to the interface's. The renderer passes sizeof(tGdi_Vertex)
       to DrawPrimitiveUP as the stride, so the two have to be the
       same shape or every overlay quad is read at the wrong offset --
       and the frozen copy still uses the old type, so a mismatch
       would be a difference rather than a crash. Asserted rather than
       assumed. */
    if (sizeof(tGdi_Vertex) != sizeof(tVertexAndColor))
    {
        printf("  FAIL tGdi_Vertex is %u bytes, tVertexAndColor is %u\n",
               (unsigned)sizeof(tGdi_Vertex), (unsigned)sizeof(tVertexAndColor));
        return 1;
    }
    if (offsetof(tGdi_Vertex, color) != offsetof(tVertexAndColor, color))
    {
        printf("  FAIL the colour sits at a different offset in each\n");
        return 1;
    }

    /* The geometry vertex and the interface's textured one are the
       same shape, and the renderer casts between them when it hands
       the builder its buffer. Asserted, because a field added to
       either would make that cast write the wrong bytes with nothing
       to say so. */
    if (sizeof(tGdi_TexturedVertex) != sizeof(tVertex_type_142_generic)
        || offsetof(tGdi_TexturedVertex, pos) != offsetof(tVertex_type_142_generic, v1)
        || offsetof(tGdi_TexturedVertex, color) != offsetof(tVertex_type_142_generic, color)
        || offsetof(tGdi_TexturedVertex, u) != offsetof(tVertex_type_142_generic, uvSet1))
    {
        printf("  FAIL the geometry vertex and the textured one differ in shape\n");
        return 1;
    }

    int kind;
    unsigned int seed;
    int i;

    MATH_InitModule();
    WGM_InstallDevice();

    for (kind = 0; kind < C_COUNT; kind++)
    {
        for (seed = 0; seed < 64; seed++)
            RunCase(kind, seed);
        for (seed = 0; seed < 32; seed++)
            RunCase(kind, 0x10000u + seed * 7919u);
        for (seed = 0; seed < 16; seed++)
            RunCase(kind, 0xFFFF0000u + seed * 65537u);
    }

    overlayPassCase();
    rasterStateCase();
    noDeviceCase();
    chromeUnitNormalCase();

    printf("  %d cases, %lld engine calls compared\n", casesRun, callsCompared);
    printf("  guard distribution:\n");
    for (i = 0; i < GUARDS; i++)
        if (guardName[i])
        {
            printf("    %-24s false %6d  true %6d%s\n", guardName[i],
                   guardHit[i][0], guardHit[i][1],
                   (guardHit[i][0] == 0 || guardHit[i][1] == 0) ? "   <-- DEAD" : "");
            if (guardHit[i][0] == 0 || guardHit[i][1] == 0)
                diffs++;
        }
    if (WGM_overflow)
    {
        printf("  call log overflowed\n");
        diffs++;
    }

    /* That the letterbox-as-zoom reaches the projection at all. The
       comparison above cannot say so -- it runs with the letterbox off
       on purpose, because the copy it compares against predates the
       zoom -- so this asks the new side alone, and asks it for the one
       number the zoom changes.

       A cotangent is the reciprocal of the half angle's tangent, so
       zooming in multiplies it: the horizontal term should come back
       larger by exactly the strip's reciprocal, and unchanged at a
       shape too narrow to earn it. */
    {
        tSide* s = &sides[1];
        float narrow;
        float wide;
        float banded;
        float strip = 1.0f - 2.0f * CIN_gf_BandHeight;
        int bandsWere = CIN_Bands;

        W.dd.ddcs2.selectedScreenRatio = -1;
        W.dd.ddcs2.manualScreenRatio = 1.0f;
        W.dd.ddcs2.pixelYoverX = 1.0f;
        W.dd.ddcs2.flags2 = 0;
        W.dd.ct.cam.YoverX = 1.0f;
        W.dd.ct.cam.flags |= 1;              /* a perspective camera */
        W.dd.ct.cam.focale = 1.0f;
        W.dd.ct.cam.nearPlane = 1.0f;
        W.dd.ct.cam.farPlane = 100.0f;
        W.dd.ct.cam.viewPortSizeWidth = 1.0f;
        W.dd.ct.cam.viewPortSizeHeight = 1.0f;
        *s->wide = 1;
        GDI_gf_RefYoverX = 0.75f;

        /* 16:9, which earns it */
        D3DRenderParams.Rect.left = 0;
        D3DRenderParams.Rect.top = 0;
        D3DRenderParams.Rect.right = 1920;
        D3DRenderParams.Rect.bottom = 1080;
        D3DRenderParams.presentParams.BackBufferWidth = 1920;
        D3DRenderParams.presentParams.BackBufferHeight = 1080;

        CIN_Bands = 0;
        s->SetProjectionMatrix(&W.dd.ct.cam);
        wide = s->projMtx->_11;

        CIN_Bands = 1;
        s->SetProjectionMatrix(&W.dd.ct.cam);
        banded = s->projMtx->_11;

        /* and 4:3, which does not */
        D3DRenderParams.Rect.right = 1024;
        D3DRenderParams.Rect.bottom = 768;
        D3DRenderParams.presentParams.BackBufferWidth = 1024;
        D3DRenderParams.presentParams.BackBufferHeight = 768;
        s->SetProjectionMatrix(&W.dd.ct.cam);
        narrow = s->projMtx->_11;

        CIN_Bands = 0;
        s->SetProjectionMatrix(&W.dd.ct.cam);
        CIN_Bands = bandsWere;

        if (wide == 0.0f || banded / wide < 1.0f / strip - 0.0005f
            || banded / wide > 1.0f / strip + 0.0005f)
        {
            printf("  the zoom did not reach the projection: %.6f, wanted %.6f\n",
                   wide != 0.0f ? banded / wide : 0.0f, 1.0f / strip);
            diffs++;
        }
        else
            printf("  a 16:9 surface in a cutscene zooms the projection by %.4f\n",
                   banded / wide);

        if (narrow != s->projMtx->_11)
        {
            printf("  a 4:3 surface was zoomed and should not have been\n");
            diffs++;
        }
        else
            printf("  and a 4:3 one is left alone\n");
    }

    /* And that it reaches the flat layer's own projection, which is
       the camera the strings set: perspective bit and the
       already-chosen-viewport bit together. The contents are zoomed
       by scaling the bounds in about the middle, so the term that
       scales across should grow by the strip's reciprocal, exactly as
       the perspective one above does. A pass that asks only for the
       viewport bit is drawing into a surface of its own and must be
       left alone. */
    {
        tSide* s = &sides[1];
        float wide;
        float banded;
        float plain;
        float before;
        float after;
        float strip = 1.0f - 2.0f * CIN_gf_BandHeight;
        int bandsWere = CIN_Bands;
        int flagsWere = W.dd.ct.cam.flags;

        D3DRenderParams.Rect.right = 1920;
        D3DRenderParams.Rect.bottom = 1080;
        D3DRenderParams.presentParams.BackBufferWidth = 1920;
        D3DRenderParams.presentParams.BackBufferHeight = 1080;

        W.dd.ct.cam.flags = 0x401;
        CIN_Bands = 0;
        s->SetProjectionMatrix(&W.dd.ct.cam);
        wide = s->projMtx->_11;

        CIN_Bands = 1;
        s->SetProjectionMatrix(&W.dd.ct.cam);
        banded = s->projMtx->_11;

        W.dd.ct.cam.flags = 0x400;
        s->SetProjectionMatrix(&W.dd.ct.cam);
        plain = s->projMtx->_11;

        CIN_Bands = bandsWere;
        W.dd.ct.cam.flags = flagsWere;
        s->SetProjectionMatrix(&W.dd.ct.cam);

        if (wide == 0.0f || banded / wide < 1.0f / strip - 0.0005f
            || banded / wide > 1.0f / strip + 0.0005f)
        {
            printf("  the zoom did not reach the flat layer: %.6f, wanted %.6f\n",
                   wide != 0.0f ? banded / wide : 0.0f, 1.0f / strip);
            diffs++;
        }
        else
            printf("  the flat layer takes the same zoom, %.4f\n", banded / wide);

        if (plain != wide)
        {
            printf("  a pass drawing into its own surface was zoomed\n");
            diffs++;
        }
        else
            printf("  and a pass with a surface of its own is left alone\n");

        /* And that the zoom is about the middle of the space the pass
           lays out in rather than the middle of the surface. A camera
           half the surface's width lays its contents out about its own
           middle, so that point has to come out where it was: the
           whole of a loading screen moving sideways is what happens
           when it does not. */
        W.dd.ct.cam.flags = 0x401;
        W.dd.ct.cam.width = 960.0f;
        W.dd.ct.cam.height = 540.0f;

        CIN_Bands = 0;
        s->SetProjectionMatrix(&W.dd.ct.cam);
        before = s->projMtx->_11 * 480.0f + s->projMtx->_41;

        CIN_Bands = 1;
        s->SetProjectionMatrix(&W.dd.ct.cam);
        after = s->projMtx->_11 * 480.0f + s->projMtx->_41;

        CIN_Bands = bandsWere;
        W.dd.ct.cam.flags = flagsWere;
        W.dd.ct.cam.width = 0.0f;
        W.dd.ct.cam.height = 0.0f;
        s->SetProjectionMatrix(&W.dd.ct.cam);

        if (after - before > 0.0005f || before - after > 0.0005f)
        {
            printf("  the zoom moved a camera narrower than its surface: "
                   "%.6f against %.6f\n", after, before);
            diffs++;
        }
        else
            printf("  and it zooms about the middle the pass lays out about\n");
    }
    if (diffs)
    {
        printf("  %d difference(s)\n", diffs);
        return 1;
    }
    printf("  no differences\n");
    return 0;
}
