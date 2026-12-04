#include "memory.h"
#include "handle.h"
#include "bigfiles.h"
#include "loading.h"
#include "time.h"
#include "events.h"
#include "ai.h"
#include "sectors.h"
#include "profiler.h"
#include "textget.h"
#include "dbg.h"
#include "ai/ai_compiledscripts.h"
#include "sideload.h"

int AI_CompiledAIEnabled = 1;
int ENG_AIProfilerEnabled = 0; // game doesn't set this explicitly
int AIUnivIsRunning = 1;

int AI_GetIntFromStack()
{
    double rounded;

    AI_gul_SizeGlobalStack -= 32;
    if (AI_gast_GlobalVarStruct[AI_gul_SizeGlobalVarStack--].type != 2)
        return *(int32_t*)&AI_gac_GlobalStack[AI_gul_SizeGlobalStack];
    rounded = *(float*)&AI_gac_GlobalStack[AI_gul_SizeGlobalStack] + MATH_gd_magicDoubleForRound;
    return *(int32_t*)&rounded;
}

int AI_PutIntToStack(int value)
{
    tVarStackElem* elem;
    char* slot;

    slot = &AI_gac_GlobalStack[AI_gul_SizeGlobalStack];
    *(int32_t*)&AI_gac_GlobalStack[AI_gul_SizeGlobalStack] = value;
    AI_gul_SizeGlobalStack += 32;
    elem = &AI_gast_GlobalVarStruct[AI_gul_SizeGlobalVarStack + 1];
    elem->type = 1;
    elem->ptr = slot;
    return ++AI_gul_SizeGlobalVarStack;
}

int AI_PutFloatToStack(float value)
{
    tVarStackElem* elem;
    char* slot;

    slot = &AI_gac_GlobalStack[AI_gul_SizeGlobalStack];
    *(float*)&AI_gac_GlobalStack[AI_gul_SizeGlobalStack] = value;
    AI_gul_SizeGlobalStack += 32;
    elem = &AI_gast_GlobalVarStruct[AI_gul_SizeGlobalVarStack + 1];
    elem->type = 2;
    elem->ptr = slot;
    return ++AI_gul_SizeGlobalVarStack;
}

float AI_GetFloatFromStack()
{
    AI_gul_SizeGlobalStack -= 32;
    if (AI_gast_GlobalVarStruct[AI_gul_SizeGlobalVarStack--].type != 1)
        return *(float*)&AI_gac_GlobalStack[AI_gul_SizeGlobalStack];
    return (float)*(int*)&AI_gac_GlobalStack[AI_gul_SizeGlobalStack];
}

void AI_PutVecToStack(Vec3* v)
{
    tVarStackElem* elem;
    char* slot;

    slot = &AI_gac_GlobalStack[AI_gul_SizeGlobalStack];
    *(Vec3*)&AI_gac_GlobalStack[AI_gul_SizeGlobalStack] = *v;
    AI_gul_SizeGlobalStack += 32;
    elem = &AI_gast_GlobalVarStruct[AI_gul_SizeGlobalVarStack + 1];
    elem->type = 3;
    elem->ptr = slot;
    ++AI_gul_SizeGlobalVarStack;
}

Vec3* AI_GetVecFromStack(Vec3* v)
{
    Vec3* slot;

    AI_gul_SizeGlobalStack -= 32;
    --AI_gul_SizeGlobalVarStack;
    slot = (Vec3*)&AI_gac_GlobalStack[AI_gul_SizeGlobalStack];
    *v = *(Vec3*)&AI_gac_GlobalStack[AI_gul_SizeGlobalStack];
    return slot;
}

// Unwinds one element and hands back the slot it occupied, for a value
// the stack keeps inline rather than behind a pointer -- a vector, say.
// Spelled out by hand at 218 sites across ai/.
char* AI_PopStackSlot(void)
{
    AI_gul_SizeGlobalStack -= 32;
    --AI_gul_SizeGlobalVarStack;
    return &AI_gac_GlobalStack[AI_gul_SizeGlobalStack];
}

/* The object counterpart of AI_PutObjectToStack, and the one place a
   slot's four bytes become an address.
 *
 * Everything the value passed through on the way here -- the variable
 * block it was loaded into, the scratch a keyword copied it to, the
 * stack slot it was pushed onto -- is four bytes wide and fixed that
 * way by the file formats, so all of them hold a handle. A C variable
 * is the first thing wide enough to hold the address itself, and this
 * is where one is handed to it. */
/* What the last slot that could not hold a reference was, for the
   handle layer's reporter to add to its own line.
 *
 * The layer is handed four bytes and nothing else, so on a value that
 * was never issued it can say the value and no more. Up here the
 * variable table is still to hand, so the slot can be named -- which is
 * the difference between "0x64 is not a reference" and knowing which
 * variable of which object holds 100 and what read it. */
static char ai_badSlot[256];

const char* AI_pc_BadSlot(void)
{
    return ai_badSlot[0] ? ai_badSlot : 0;
}

/* Which of the running instance's variables a slot falls in. The
   variable block is one allocation and the table is offsets into it,
   so this is a containment test over the table rather than a lookup. */
static int AI_l_b_NameSlot(const uint32_t* slot, char* out, size_t cap)
{
    tAI* ai = AI_gpst_CurrentInstance;
    const uint8_t* at = (const uint8_t*)slot;
    unsigned int i;

    if (!ai || !ai->model || !ai->model->vars || !ai->instanceVarDataCurrent)
        return 0;
    for (i = 0; i < ai->model->vars->varNum; i++)
    {
        const AIVarElem* el = &ai->model->vars->variables[i];
        const uint8_t* base = ai->instanceVarDataCurrent + el->varOffset;
        unsigned int count = el->variableArrayCount & 0x3fffffff;
        unsigned int dims = el->variableArrayCount >> 30;
        const uint8_t* from = base + 4 * dims;

        if (at < from || at >= from + 4 * (size_t)count)
            continue;
        if (count > 1)
            snprintf(out, cap, "%s[%u]",
                     ai->model->vars->varNames
                         ? ai->model->vars->varNames[i].varName : "?",
                     (unsigned int)(((const uint8_t*)at - from) / 4));
        else
            snprintf(out, cap, "%s",
                     ai->model->vars->varNames
                         ? ai->model->vars->varNames[i].varName : "?");
        return 1;
    }
    return 0;
}

/* Which behaviour of the running model is on the stack, by its slot in
   the model's own list. The key is gone by now -- the loader replaced
   each one with the resolved pointer -- so the slot is what there is,
   and it is enough to find the behaviour in the model's function
   list. */
static int AI_l_i_RunningSlot(void)
{
    tAI* ai = AI_gpst_CurrentInstance;
    unsigned int i;

    if (!ai || !ai->model || !ai->model->funcs || !AI_gpst_CurrentFunction)
        return -1;
    for (i = 0; i < ai->model->funcNum; i++)
    {
        if (ai->model->funcs[i] == AI_gpst_CurrentFunction)
            return (int)i;
    }
    return -1;
}

/* A value with a zero slot index can never have been issued, because
   index 0 is never handed out. Anything else is either a reference the
   layer will judge for itself or one of the few values a slot may hold
   that is not an address, and neither is this function's business. */
static void AI_l_NoteSlot(const uint32_t* slot)
{
    uint32_t value = *slot;
    char name[64];
    int which;

    ai_badSlot[0] = '\0';
    if (value == HDL_NO_OBJECT || value == HDL_MAIN_ACTOR_FIRST
        || value == HDL_MAIN_ACTOR_LAST || value == HDL_NOT_FOUND)
        return;
    if ((value & HDL_TAG_MASK) != HDL_TAG_RESOLVED)
        return;
    if (((value >> HDL_IDX_SHIFT) & HDL_IDX_MASK) != 0)
        return;

    if (!AI_l_b_NameSlot(slot, name, sizeof(name)))
        snprintf(name, sizeof(name), "a slot outside the variable block");
    which = AI_l_i_RunningSlot();
    if (which >= 0)
        snprintf(ai_badSlot, sizeof(ai_badSlot),
                 "read as an object from %s by behaviour %d of %u",
                 name, which, AI_gpst_CurrentInstance->model->funcNum);
    else
        snprintf(ai_badSlot, sizeof(ai_badSlot),
                 "read as an object from %s, with no behaviour running",
                 name);
}

void* AI_GetObjectFromStack(void)
{
    const uint32_t* slot = (const uint32_t*)AI_PopStackSlot();

    AI_l_NoteSlot(slot);
    return HDL_p_Pointer(*slot);
}

void AI_GetVarFromStack(void* dest, tVarStackElem* vse)
{
    vse->type = AI_gast_GlobalVarStruct[AI_gul_SizeGlobalVarStack--].type;
    vse->ptr = AI_gast_GlobalVarStruct[AI_gul_SizeGlobalVarStack + 1].ptr;
    AI_gast_Types[vse->type].funcptr(vse->ptr, dest);
    AI_gul_SizeGlobalStack -= 32;
}

/* A value of this type onto the stack, from wherever it already is in
   the form a slot holds it: another slot, a scratch buffer, a node's
   own operand. A reference in any of those is a handle, so nothing is
   converted here.

   AI_PutRefToStack below is the entry point for the other case, where
   what the caller has is a C variable holding the object's address.
   The two cannot be one function: both arrive as a void*, and which
   one it is cannot be told from the pointer. */
void AI_PutObjectToStack(void* obj, int16_t type)
{
    tVarStackElem* elem;
    char* slot;

    slot = &AI_gac_GlobalStack[AI_gul_SizeGlobalStack];
    AI_gast_Types[type].funcptr(obj, &AI_gac_GlobalStack[AI_gul_SizeGlobalStack]);
    AI_gul_SizeGlobalStack += 32;
    elem = &AI_gast_GlobalVarStruct[AI_gul_SizeGlobalVarStack + 1];
    elem->type = type;
    elem->ptr = slot;
    ++AI_gul_SizeGlobalVarStack;
}

/* An object onto the stack from a C variable holding its address: the
   counterpart of AI_GetObjectFromStack, and the one place an address
   becomes the four bytes a slot holds.

   Only for the reference types, which is every caller it has -- a
   vector or a message is already in a slot's form wherever it sits,
   and goes through AI_PutObjectToStack. */
void AI_PutRefToStack(void* object, int16_t type)
{
    uint32_t handle = HDL_ul_Handle(object);

    AI_PutObjectToStack(&handle, type);
}

/* The two values that name a main actor rather than referring to an
   object, once what holds them is a C variable.

   An object reference is normalised where it is read out of a slot, so
   by the time one reaches a C variable it should already be the actor
   it named. This is the belt to that braces: it costs two comparisons
   and it does not rest on an argument about which paths a value can
   have taken to get here. */
void* AI_p_ActorOrObject(void* object)
{
    if (object == (void*)(uintptr_t)AI_MAIN_ACTOR_FIRST)
        return AI_MainActor[0];
    if (object == (void*)(uintptr_t)AI_MAIN_ACTOR_SECOND)
        return AI_MainActor[1];
    return object;
}

void AI_PopUserStack(void* dest, tVarStackElem* elemOut)
{
    memset(dest, 0, sizeof(uint32_t) * 3);

    elemOut->type = AI_gast_UserVarStack[--AI_gul_SizeUserVarStack].type;
    elemOut->ptr = AI_gast_UserVarStack[AI_gul_SizeUserVarStack].ptr;
    AI_gast_Types[elemOut->type].funcptr(elemOut->ptr, dest);
    AI_gul_SizeUserStack -= AI_gast_Types[elemOut->type].dataTypeSize;
}

char* AI_PushUserStack(void *src, int16_t type)
{
    char* result;
    tVarStackElem* elem;
    char* slot;

    slot = &AI_gac_UserStack[AI_gul_SizeUserStack];
    AI_gast_Types[type].funcptr(src, &AI_gac_UserStack[AI_gul_SizeUserStack]);
    AI_gul_SizeUserStack += AI_gast_Types[type].dataTypeSize;
    elem = &AI_gast_UserVarStack[AI_gul_SizeUserVarStack];
    elem->type = type;
    result = slot;
    elem->ptr = slot;
    ++AI_gul_SizeUserVarStack;
    return result;
}

int AI2C_PopInt()
{
    int asInt;
    int buf[13];
    tVarStackElem elem;

    AI_PopUserStack(buf, &elem);
    if (elem.type != 2)
        return buf[0];
    asInt = (int32_t)*(float*)buf;
    return asInt;
}

float AI2C_PopFloat()
{
    float buf[13];
    tVarStackElem elem;

    AI_PopUserStack(buf, &elem);
    if (elem.type != 1)
        return buf[0];
    return (float)*((int32_t*)(&buf[0]));
}

struct sGameObjectMain* AI2C_PopGameObject()
{
    tGameObjectMain* buf[13];
    tVarStackElem elem;

    AI_PopUserStack(buf, &elem);
    return buf[0];
}

Vec3* AI2C_PopVector(Vec3* v)
{
    char* slot;
    int buf[13];
    tVarStackElem vse;

    AI_PopUserStack(buf, &vse);
    slot = vse.ptr;
    *v = *(Vec3*)vse.ptr;
    return (Vec3*)slot;
}

void AI2C_PushInt(int i)
{
    AI_PushUserStack(&i, 1);
}

char* AI2C_PushFloat(float f)
{
    return AI_PushUserStack(&f, 2);
}

char* AI2C_PushVector(Vec3* v)
{
    return AI_PushUserStack(v, 3);
}

char* AI2C_PushGameObject(struct sGameObjectMain* gao)
{
    return AI_PushUserStack(&gao, AI_gaw_EnumLink[40]);// ai_evalType_GetGao
}

void AI2C_AddVector(Vec3* dest, Vec3* src1, Vec3* src2)
{
    MATH_VecAddVec(dest, src1, src2);
}

void AI2C_SubstractVector(Vec3* dest, Vec3* src1, Vec3* src2)
{
    MATH_SubstractVec(dest, src1, src2);
}

void AI2C_AssignVector(Vec3* dest, Vec3* src)
{
    *dest = *src;
}

void AI2C_NegateVector(Vec3* dest, Vec3* src)
{
    dest->x = -src->x;
    dest->y = -src->y;
    dest->z = -src->z;
}

void AI2C_MultiplyVectorWithScalar(Vec3* dest, Vec3* src, float scalar)
{
    dest->x = src->x * scalar;
    dest->y = src->y * scalar;
    dest->z = src->z * scalar;
}

float AI2C_DotProductVector(Vec3* vec1, Vec3* vec2)
{
    return vec2->z * vec1->z + vec2->y * vec1->y + vec1->x * vec2->x;
}

float AI2C_VectorLen(Vec3* v)
{
    return MATH_VecLen(v);
}

void AI2C_NormalizeEqVector(Vec3* v)
{
    MATH_NormalizeEqualVector(v);
}

struct sGameObjectMain* AI2C_GetMainActor(void* actorIDOrGao)
{
    if (!actorIDOrGao)
        return NULL;
    if ((uintptr_t)actorIDOrGao <= 2)
        actorIDOrGao = AI_MainActor[(uintptr_t)actorIDOrGao - 1];
    return actorIDOrGao;
}

char* AI_EvalVarArray_C(int type, char* data, int num)
{
    return &data[AI_gast_Types[type].dataTypeSize * num + 4];
}

char* AI_EvalVarArray2_C(int type, char* data, int i, int j)
{
    return &data[(i + *((int32_t*)data + 1) * j) * AI_gast_Types[type].dataTypeSize + 8];
}

char* AI_EvalVarArray_C2(char* data, int idx)
{
    return &data[AI_gast_Types[2].dataTypeSize * idx + 4];
}

char* AI_EvalVarArray3_C(int type, char* data, int i, int j, int k)
{
    return &data[(*((int32_t*)data + 2) * *((int32_t*)data + 1) * k + i + *((int32_t*)data + 2) * j)
        * AI_gast_Types[type].dataTypeSize + 12];
}

void AI_EvalVar(tVarStackElem* vse)
{
    tVarStackElem* vse2;

    AI_gast_Types[vse->type].funcptr(vse->ptr, &AI_gac_GlobalStack[AI_gul_SizeGlobalStack]);
    AI_gul_SizeGlobalStack += 32;
    vse2 = &AI_gast_GlobalVarStruct[AI_gul_SizeGlobalVarStack + 1];
    vse2->type = vse->type;
    vse2->ptr = vse->ptr;
    ++AI_gul_SizeGlobalVarStack;
}

void AI_EvalVarArray(tAINode* aiNode, char* data)
{
    int dest[13];
    tVarStackElem elem;

    AI_GetVarFromStack(dest, &elem);
    elem.type = aiNode->val2;
    elem.ptr = AI_EvalVarArray_C(elem.type, data, dest[0]);
    AI_EvalVar(&elem);
}

void AI_EvalVarArray2(tAINode* aiNode, char* data)
{
    int dest[13];
    tVarStackElem elemJ;
    int idxJ[13];
    tVarStackElem elem;

    AI_GetVarFromStack(dest, &elem);
    AI_GetVarFromStack(idxJ, &elemJ);
    elem.type = aiNode->val2;
    elem.ptr = AI_EvalVarArray2_C(elem.type, data, dest[0], idxJ[0]);
    AI_EvalVar(&elem);
}

void AI_EvalVarArray3(tAINode* aiNode, char* data)
{
    tVarStackElem elemK;
    int dest[13];
    tVarStackElem elemJ;
    int idxJ[13];
    int idxK[13];
    tVarStackElem elem;

    AI_GetVarFromStack(dest, &elem);
    AI_GetVarFromStack(idxJ, &elemJ);
    AI_GetVarFromStack(idxK, &elemK);
    elem.type = aiNode->val2;
    elem.ptr = AI_EvalVarArray3_C(elem.type, data, dest[0], idxJ[0], idxK[0]);
    AI_EvalVar(&elem);
}

void AI_InitVarArray(tAINode* aiNode, char* data)
{
    int dest[13];
    tVarStackElem elem;
    int i;
    int count;
    char* out;

    AI_GetVarFromStack(dest, &elem);
    count = dest[0];
    out = data;
    for (i = 0; i < count; ++i)
    {
        AI_GetVarFromStack(dest, &elem);
        *(int32_t*)&out[4 * i] = dest[0];
    }
}

char* AI_EvalVarArray_C3(char* data, int idx)
{
    return &data[AI_gast_Types[3].dataTypeSize * idx + 4];
}

char* AI_EvalVarArray_C7(char* data, int idx)
{
    return &data[AI_gast_Types[7].dataTypeSize * idx + 4];
}

void AI_Reset()
{
    AI_gul_SizeLocalStack = 0;
    AI_gul_SizeGlobalStack = 0;
    AI_gul_SizeGlobalVarStack = 0;
    AI_gul_SizeUserStack = 0;
    AI_gul_SizeUserVarStack = 0;
    AI_gpst_CurrentFunction = NULL;
    AI_gpst_CurrentInstance = NULL;
    AI_gpst_CurrentInstanceUltra = NULL;
    AI_gpst_CurrentGameObject = NULL;
    AI_gpst_CurrentUltra = NULL;
    AI_gi_RunFctLevel = 0;
    AI_gul_CurrentTrack = 0;
}

void AI_ReinitInstance(tAI* ai)
{
    unsigned int i;
    unsigned int arrayDimensionNum;
    unsigned int variableArrayCount;
    int varOffset;
    uint8_t* ivData;

    if (!ai || !ai->model) return;

    if (WOR_gst_Universe.univAIInstance != ai)
    {
        ai->trackLast = 0;
        ai->trackFirst = 5;
        for (i = 0; i < 5; i++)
        {
            if (ai->model->vars->callBacks[i] && i < ai->trackFirst)
                ai->trackFirst = i;
            if (ai->model->vars->callBacks[i] && i > ai->trackLast)
                ai->trackLast = i;
            if (ai->model->vars)
                ai->instanceCallBacks[i] = ai->model->vars->callBacks[i];
            else
                ai->instanceCallBacks[i] = NULL;
            if (ai->instanceCallBacks[i])
            {
                ai->instanceJumpNodes[i] = ai->instanceCallBacks[i]->nodes;
                if (!ai->instanceJumpNodes[i])
                {
                    if (ai->instanceCallBacks[i]->funcPtr)
                        ai->instanceJumpNodes[i] = (tAINode*)-1;
                }
            }
            else
            {
                ai->instanceJumpNodes[i] = NULL;
            }
            ai->instanceCallBackTimeRemaining[i] = 0.0f;
        }
        if (ai->instanceAICBList)
        {
            MEM_Free(ai->instanceAICBList);
            ai->instanceAICBList = NULL;
            ai->instanceAICBListNum = 0;
        }
    }
    if (ai->model->vars)
    {
        for (i = 0; i < ai->model->vars->varNum; i++)
        {
            if (WOR_gst_Universe.univAIInstance != ai || (ai->model->vars->variables[i].flags & 0x20) != 0)
            {
                varOffset = ai->model->vars->variables[i].varOffset;
                ivData = ai->instanceVarDataInitial;
                if (!ivData)
                    ivData = ai->model->vars->varData;
                if (ai->instanceVarDataCurrent)
                {
                    variableArrayCount = ai->model->vars->variables[i].variableArrayCount;
                    arrayDimensionNum = variableArrayCount >> 30;
                    if (arrayDimensionNum)
                        memcpy(&ai->instanceVarDataCurrent[varOffset], &ivData[varOffset], 4 * arrayDimensionNum);
                    memcpy(
                        &ai->instanceVarDataCurrent[4 * arrayDimensionNum + varOffset], &ivData[4 * arrayDimensionNum + varOffset],
                        AI_gast_Types[ai->model->vars->variables[i].variableType].dataTypeSize * (variableArrayCount & 0x3fffffff));
                }
            }
        }
    }
}

void AI_ReinitUniverse()
{
    AI_ReinitInstance(WOR_gst_Universe.univAIInstance);
}

BOOL AI_SpecialWParam(char w)
{
    return w == 24;
}

/* Give back the handles AI_ResolveAllFctRef took for a function's
   string constants.
 *
 * It took one per node that holds a string, and the layer answers with
 * the same handle for the same address, so this is one release per
 * address. Without it a world reloaded enough times would run the
 * index space down, since the block lands somewhere new each time.
 *
 * The walk has to use the remapped ids: the resolve rewrites every
 * node's category and val2 through AI_gaw_EnumLink as it goes, which
 * is why the read side compares against AI_gaw_EnumLink[38] rather
 * than 38. The terminator keeps its own category, because the resolve
 * stops when it sees it rather than rewriting it. */
static void AI_ReleaseStringConsts(tAIFunction* func)
{
    tAINode* node;

    if (!func->nodes || !func->localStringConstsData)
        return;
    /* bit 2 of the first node is what the resolve sets when it has run;
       a function that never resolved took no handles. */
    if ((func->nodes->flags & 0x4) == 0)
        return;
    for (node = func->nodes; node->category != 31; ++node)
        if (node->category == (char)AI_gaw_EnumLink[1]
            && node->val2 == AI_gaw_EnumLink[38])
            HDL_Release(HDL_p_Pointer((uint32_t)node->val));
}

unsigned int AI_ul_RealResolveOneRef(int type, unsigned int key)
{
    unsigned int pos;

    if (!key)
        return 0;

    if (type == 40 && key <= 2)
        return key;

    pos = BIG_ul_SearchKeyToPos(key);
    
    if (pos == -1)
        return key;
    else
        return LOA_ul_SearchAddress(pos);
}

BOOL AI_b_IsARef(int type)
{
    switch (type)
    {
    case 39:
    case 40:
    case 42:
    case 43:
        return TRUE;
        break;
    default:
        return FALSE;
        break;
    }
}

int AI_ul_ResolveOneRef(int type, int key)
{
    if (AI_b_IsARef(type))
        return AI_ul_RealResolveOneRef(type, key);
    else
        return key;
}

void AI_ResolveAllFctRef(tAIModel* aiModel)
{
    unsigned int i;
    tAINode* currNode;

    for (i = 0; i < aiModel->funcNum; ++i)
    {
        if (aiModel->funcs[i])
        {
            currNode = aiModel->funcs[i]->nodes;
            if (currNode)
            {
                if ((currNode->flags & 0x4) == 0)
                {
                    currNode->flags |= 0x4;
                    while (currNode->category != 31)
                    {
                        if (currNode->category == 1)
                        {
                            if (currNode->val2 == 38)
                                // val is an offset into the function's
                                // string constants and has four bytes
                                // to hold the result, which an address
                                // does not fit. A handle does, and the
                                // read side already resolves one:
                                // AI_GetStringFromStack takes this
                                // word through HDL_p_Pointer.
                                currNode->val = (int)HDL_ul_Handle(
                                    aiModel->funcs[i]->localStringConstsData
                                    + currNode->val);
                            else
                                currNode->val = AI_ul_ResolveOneRef(currNode->val2, currNode->val);
                        }
                        if (!AI_SpecialWParam(currNode->category))
                            currNode->val2 = AI_gaw_EnumLink[currNode->val2];
                        currNode->category = (char)AI_gaw_EnumLink[currNode->category]; // ?
                        ++currNode;
                    }
                }
            }
        }
    }
}

void AI_ResolveVarRef(void* unused, uint8_t* allVarData, AIVarNameElem* varNames, AIVarElem* varElems, unsigned int num, int remapTypes)
{
    unsigned int i;
    signed int j;
    int16_t varType;
    uint8_t* varData;
    uint8_t* actVarData;

    if (allVarData)
    {
        for (i = 0; i < num; i++)
        {
            varData = &allVarData[varElems[i].varOffset];
            varType = varElems[i].variableType;
            if (!remapTypes)
                varType = AI_gast_Types[varType].funcid;
            if (AI_b_IsARef(varType))
            {
                actVarData = &varData[4 * (varElems[i].variableArrayCount >> 30)];
                for (j = 0; j < (signed int)(varElems[i].variableArrayCount & 0x3fffffff); j++)
                    *(int32_t*)&actVarData[4 * j] = AI_ul_ResolveOneRef(varType, *(int32_t*)&actVarData[4 * j]);
            }
            if (remapTypes)
                varElems[i].variableType = AI_gaw_EnumLink[varElems[i].variableType];
        }
    }
}

void AI_ResolveModelRef(tAIModel* aiModel)
{
    if (aiModel && !aiModel->isResolved)
    {
        AI_ResolveAllFctRef(aiModel);
        if (aiModel->vars)
            AI_ResolveVarRef(aiModel, aiModel->vars->varData, aiModel->vars->varNames, aiModel->vars->variables, aiModel->vars->varNum, 1);
        aiModel->isResolved = TRUE;
    }
}

void AI_ResolveCarDecHiHiEditor(tAI* ai)
{
    unsigned int i, j;
    unsigned int arrayDimensionNum;
    unsigned int arrayDimensionNum2;
    unsigned int arrayElemNum;
    int processedVarNum;
    int variableType;
    unsigned int instVarOffset, modelVarOffset;

    if (ai->model)
    {
        memcpy(ai->instanceVarDataInitial, ai->model->vars->varData, ai->model->vars->varFullSizeToAlloc);
        processedVarNum = 0;
        AI_ResolveVarRef(ai, ai->varsInstance->varData, ai->varsInstance->varNames, ai->varsInstance->variables, ai->varsInstance->varNum, 1);

        for (i = 0; i < ai->model->vars->varNum; ++i)
        {

            for (j = 0; j < ai->varsInstance->varNum; j++) {
                if (!strcasecmp(ai->model->vars->varNames[i].varName, ai->varsInstance->varNames[j].varName)) break;
            }

            if (j != ai->varsInstance->varNum)
            {
                variableType = ai->model->vars->variables[i].variableType;
                if (!ai->model->isResolved)
                    variableType = AI_gaw_EnumLink[variableType];
                modelVarOffset = ai->model->vars->variables[i].varOffset;
                instVarOffset = ai->varsInstance->variables[j].varOffset;
                if (instVarOffset > ai->varsInstance->varFullSizeToAlloc)
                    instVarOffset = 0;

                arrayDimensionNum = ai->varsInstance->variables[j].variableArrayCount >> 30;
                if (ai->varsInstance->variables[j].variableArrayCount == ai->model->vars->variables[i].variableArrayCount)
                {
                    if (arrayDimensionNum)
                        memcpy(&ai->instanceVarDataInitial[modelVarOffset], &ai->model->vars->varData[modelVarOffset], 4 * arrayDimensionNum);
                    memcpy(&ai->instanceVarDataInitial[4 * arrayDimensionNum + modelVarOffset], &ai->varsInstance->varData[4 * arrayDimensionNum + instVarOffset], 
                        (ai->varsInstance->variables[j].variableArrayCount & 0x3fffffff) * AI_gast_Types[variableType].dataTypeSize);
                }
                else
                {
                    arrayElemNum = ai->varsInstance->variables[j].variableArrayCount & 0x3fffffff;
                    if ((int)(ai->varsInstance->variables[j].variableArrayCount & 0x3fffffff) > (signed int)(ai->model->vars->variables[i].variableArrayCount & 0x3fffffff))
                        arrayElemNum = ai->model->vars->variables[i].variableArrayCount & 0x3fffffff;
                    arrayDimensionNum2 = ai->model->vars->variables[i].variableArrayCount >> 30;
                    memcpy(&ai->instanceVarDataInitial[4 * arrayDimensionNum2 + modelVarOffset], &ai->varsInstance->varData[4 * arrayDimensionNum2 + instVarOffset], 
                        (arrayElemNum & 0x3fffffff) * AI_gast_Types[variableType].dataTypeSize);
                }
                ++processedVarNum;
            }
            if (processedVarNum == ai->varsInstance->varNum)
                break;
        }
    }
}

void AI_FreeVarDes(tAIVars* aiVars)
{
    if (aiVars)
    {
        LOA_DeleteAddress(HDL_ul_Handle(aiVars));
        if (aiVars->varData)
            MEM_Free(aiVars->varData);
        if (aiVars->variables)
            MEM_Free(aiVars->variables);
        if (aiVars->varNames)
            MEM_Free(aiVars->varNames);
        if (aiVars->instanceFuncs)
            MEM_Free(aiVars->instanceFuncs);
        MEM_Free(aiVars);
    }
}

void AI_InstanceAfterLoading(tAI* ai)
{
    if (!ai->instanceVarDataCurrent)
    {
        ++ai->model->instanceCnt;
        ai->instanceVarDataCurrent = NULL;
        ai->instanceVarDataInitial = NULL;
        if (ai->model->vars)
        {
            if (ai->model->vars->varFullSizeToAlloc)
                ai->instanceVarDataCurrent = (uint8_t*)MEM_p_Alloc(ai->model->vars->varFullSizeToAlloc);
            if (ai->model->vars->varFullSizeToAlloc)
                ai->instanceVarDataInitial = (uint8_t*)MEM_p_Alloc(ai->model->vars->varFullSizeToAlloc);
            if (ai->varsInstance)
            {
                AI_ResolveCarDecHiHiEditor(ai);
                AI_FreeVarDes(ai->varsInstance);
                ai->varsInstance = NULL;
            }
            else
            {
                memcpy(ai->instanceVarDataInitial, ai->model->vars->varData, ai->model->vars->varFullSizeToAlloc);
            }
        }
    }
}

void AI_ResolveInstanceRef(tAI* ai)
{
    if (ai)
    {
        AI_ResolveModelRef(ai->model);
        AI_InstanceAfterLoading(ai);
    }
}

tAINode* AI_dum(tAINode* aiNode)
{
    return aiNode + 1;
}

tAINode* AI_pst_RunFunction(tAIFunction* funcPtr, tAINode** jumpNode, int stackDecrease)
{
    tAINode* i;

    AI_gppst_CurrentJumpNode = jumpNode;
    AI_gpst_CurrentFunction = funcPtr;
    if (AI_CompiledAIEnabled && funcPtr->funcPtr)
        /* A compiled function answers with a small number in the node
           channel rather than a node -- the loop below separates the
           two with `>= 7`, and the keywords return 0, 1, 2, 4 and 6 the
           same way. So this widens a marker and does not carry an
           address, and saying so is what stops it reading as one. */
        return (tAINode*)(uintptr_t)funcPtr->funcPtr();
    AI_gul_SizeLocalStack += stackDecrease;
    for (i = *jumpNode; (uintptr_t)i >= 7 && i->category != 31; i = AI_gast_Categs[i->category].funcptr(i))
        AI_gppst_CurrentJumpNode = jumpNode;
    AI_gul_SizeLocalStack -= stackDecrease;
    return i;
}

void AI_RunNode(tAINode* aiNode)
{
    if (!aiNode->val && AI_gast_Categs[aiNode[1].category].funcid == 2 /*AI_EvalCateg_Keyword*/ && AI_gast_Keywords[aiNode[1].val2].funcid == 2054 /*AI_EvalKeyword_Ultra*/)
        aiNode += 2; // skip ultra set
    while ((uintptr_t)aiNode > 7 && aiNode->category != 31)
        aiNode = AI_gast_Categs[aiNode->category].funcptr(aiNode);
}

int AI_RunInstance(struct sAI* ai)
{
    int i;
    tAINode* ret;

    if (!ai)
        return 1;

    if (!ai->model)
        return 1;

    if (ai->model->isDisabled)
        return 1;

    AI_gpst_CurrentInstanceUltra = ai;
    AI_gpst_CurrentInstance = ai;
    AI_gi_RunFctLevel = 0;
    
    for (i = ai->trackFirst; i < ai->trackLast + 1; i++)
    {
        AI_gul_SizeGlobalStack = 0;
        AI_gul_SizeGlobalVarStack = 0;
        AI_gul_SizeUserStack = 0;
        AI_gul_SizeUserVarStack = 0;
        AI_gul_CurrentTrack = i;
        if (ai->instanceCallBackTimeRemaining[i] > 0.0f)
        {
            ai->instanceCallBackTimeRemaining[i] = ai->instanceCallBackTimeRemaining[i] - TIM_gf_dt;
            if (ai->instanceCallBackTimeRemaining[i] < 0.0f)
                ai->instanceCallBackTimeRemaining[i] = 0.0f;
        }
        if (ai->instanceCallBackTimeRemaining[i] <= 0.0f && ai->instanceCallBacks[i])
        {
            ret = AI_pst_RunFunction(ai->instanceCallBacks[i], &ai->instanceJumpNodes[i], 0);
            if (ret != (tAINode*)6 && ret && ai->instanceCallBacks[i])
            {
                if (ai->instanceCallBacks[i]->funcPtr)
                    *AI_gppst_CurrentJumpNode = (tAINode*)-1;
                else
                    *AI_gppst_CurrentJumpNode = ai->instanceCallBacks[i]->nodes;
            }
            if (ret == (tAINode*)6)
                return 1;
            if (ret == (tAINode*)1)
                return 1;
            if (ret == (tAINode*)3)
                return 0;
            if (ret == (tAINode*)5)
                --i;
        }
    }
    return 1;
}

void AI_MainCall(struct sWorld* world)
{
    BOOL reCheckCurrElem;
    tGameObjectMain* currGao;
    tableElemStructPF* currElem, *lastElem;

    EVE_gpst_CurrentTrack = NULL;

    currElem = world->eot.AICallbacksTablePF.firstElemPtr;
    lastElem = ((tableElemStructPF*)(world->eot.AICallbacksTablePF.nextElemPtr)) - 1;

    while (currElem <= lastElem)
    {
        currGao = (tGameObjectMain*)currElem->objectPtr;
        if (!TAB_TableElemIsInvalid(currElem->objectPtr) && !OBJ_b_HasBeenProcess(currGao, world->aiCallCount, 0x20) && 
            ((currGao->extended->extraFlag & 0x4) == 0 || currGao->distance))
        {
            reCheckCurrElem = FALSE;
            while (currGao->basic && currGao->basic->mtx && currGao->basic->mtx->refGao2 && !OBJ_b_HasBeenProcess(currGao->basic->mtx->refGao2, world->aiCallCount, 0x20))
            {
                currGao = currGao->basic->mtx->refGao2;
                reCheckCurrElem = TRUE;
            }
            if (reCheckCurrElem)
                --currElem;

            OBJ_SetProcess(currGao, world->aiCallCount, 0x20);

            if (currGao->extended && currGao->extended->AIInstance)
            {
                if ((currGao->flags2 & 0x200000) == 0 && ((currGao->flags & 0x4000) != 0 || (currGao->flags & 0x2) != 0) && (currGao->flags2 & 0x10000) == 0)
                {
                    AI_EvalFunc_GRPSectUpdateMe_C(currGao);
                }

                AI_gpst_CurrentUltra = currGao;
                AI_gpst_CurrentGameObject = currGao;

                if ((currGao->flags2 & 0x400000) == 0 && !AI_RunInstance(currGao->extended->AIInstance))
                    break;
            }
        }
        ++currElem;
    }
    ++world->aiCallCount;
}

void AI_ExecCallback(tGameObjectMain* gao, int id)
{
    int i;
    tGameObjectMain* gaoBackup;
    tAIFunction* aiFuncBackup;
    int globalStackSizeBackup;
    int localStackSizeBackup;
    tAINode** jumpNodeBackup;
    tAINode* jumpNode;
    tAI* aiBackup;
    int varStackSizeBackup;

    if (gao->extended)
    {
        if (gao->extended->AIInstance)
        {
            if ((gao->flags2 & 0x400000) == 0 && (gao->flags2 & 0x4000000) == 0)
            {
                if (gao->extended->AIInstance->model)
                {
                    if (gao->extended->AIInstance->model->vars->instanceFuncNum || gao->extended->AIInstance->instanceAICBListNum)
                    {
                        gaoBackup = AI_gpst_CurrentGameObject;
                        aiBackup = AI_gpst_CurrentInstance;
                        aiFuncBackup = AI_gpst_CurrentFunction;
                        jumpNodeBackup = AI_gppst_CurrentJumpNode;
                        localStackSizeBackup = AI_gul_SizeLocalStack;
                        globalStackSizeBackup = AI_gul_SizeGlobalStack;
                        varStackSizeBackup = AI_gul_SizeGlobalVarStack;
                        ENG_gb_AIRunning = TRUE;
                        if (ENG_AIProfilerEnabled)
                        {
                            if (!PRO_AI.insideCounter)
                                PRO_AI.startTick = TIM_GetTicksAsInt32();
                            ++PRO_AI.insideCounter;
                        }
                        QueryPerformanceCounter(&PerfCounterStruct[14]);
                        if (id < gao->extended->AIInstance->model->vars->instanceFuncNum && gao->extended->AIInstance->model->vars->instanceFuncs[id])
                        {
                            jumpNode = gao->extended->AIInstance->model->vars->instanceFuncs[id]->nodes;
                            AI_gul_SizeGlobalStack = 0;
                            AI_gul_SizeGlobalVarStack = 0;
                            AI_gul_SizeLocalStack = 0;
                            AI_gpst_CurrentUltra = gao;
                            AI_gpst_CurrentGameObject = gao;
                            AI_gpst_CurrentInstanceUltra = gao->extended->AIInstance;
                            AI_gpst_CurrentInstance = gao->extended->AIInstance;
                            AI_pst_RunFunction(gao->extended->AIInstance->model->vars->instanceFuncs[id], &jumpNode, 0);// itt meg van nézve ohgy a függvény bele van-e fordítva a binárisba, és ha igen csak átadja neki a futást; egyébként meg lefuttatja a kódot ha van
                        }
                        for (i = 0; i < gao->extended->AIInstance->instanceAICBListNum; i++)
                        {
                            if (gao->extended->AIInstance->instanceAICBList[i].functionData)
                            {
                                if (gao->extended->AIInstance->instanceAICBList[i].id == id)
                                {
                                    jumpNode = gao->extended->AIInstance->instanceAICBList[i].functionData->nodes;
                                    AI_gul_SizeGlobalStack = 0;
                                    AI_gul_SizeGlobalVarStack = 0;
                                    AI_gul_SizeLocalStack = 0;
                                    AI_gpst_CurrentUltra = gao->extended->AIInstance->instanceAICBList[i].gao;
                                    AI_gpst_CurrentGameObject = AI_gpst_CurrentUltra;
                                    AI_gpst_CurrentInstanceUltra = AI_gpst_CurrentUltra->extended->AIInstance;
                                    AI_gpst_CurrentInstance = AI_gpst_CurrentInstanceUltra;
                                    AI_pst_RunFunction(gao->extended->AIInstance->instanceAICBList[i].functionData, &jumpNode, 0);
                                }
                            }
                        }
                        ENG_gb_AIRunning = FALSE;
                        AI_gpst_CurrentUltra = gaoBackup;
                        AI_gpst_CurrentGameObject = gaoBackup;
                        AI_gpst_CurrentInstanceUltra = aiBackup;
                        AI_gpst_CurrentInstance = aiBackup;
                        AI_gpst_CurrentFunction = aiFuncBackup;
                        AI_gppst_CurrentJumpNode = jumpNodeBackup;
                        AI_gul_SizeLocalStack = localStackSizeBackup;
                        AI_gul_SizeGlobalStack = globalStackSizeBackup;
                        AI_gul_SizeGlobalVarStack = varStackSizeBackup;
                        PRO_QPC_RecordTimeDecRef(14);
                        if (ENG_AIProfilerEnabled)
                            PRO_RecordTimeDecRef(&PRO_AI);
                    }
                }
            }
        }
    }
}

void AI_ExecCallbackAll(struct sWorld* world, int callbackID)
{
    tableElemStructPF* currElem, *lastElem;

    if (ENG_gb_EngineRunning)
    {
        currElem = world->eot.AICallbacksTablePF.firstElemPtr;
        lastElem = ((tableElemStructPF*)(world->eot.AICallbacksTablePF.nextElemPtr)) - 1;

        while (currElem <= lastElem)
        {
            if (!TAB_TableElemIsInvalid(currElem->objectPtr))
                AI_ExecCallback((tGameObjectMain*)currElem->objectPtr, callbackID);
            ++currElem;
        }
    }
}

void AI_FreeModel(tAIModel* aiModel)
{
    unsigned int i;

    for (i = 0; i < aiModel->funcNum; i++)
        LOA_DeleteAddress(HDL_ul_Handle(aiModel->funcs[i]));

    LOA_DeleteAddress(HDL_ul_Handle(aiModel));
    AI_FreeVarDes(aiModel->vars);

    for (i = 0; i < aiModel->funcNum; i++)
    {
        if (aiModel->funcs[i])
        {
            if (!--aiModel->funcs[i]->usageCount)
            {
                // before the nodes go, because the handles are in them
                AI_ReleaseStringConsts(aiModel->funcs[i]);
                if (aiModel->funcs[i]->nodes)
                    MEM_FreeAlign(aiModel->funcs[i]->nodes);
                if (aiModel->funcs[i]->localStringConstsData)
                    MEM_Free(aiModel->funcs[i]->localStringConstsData);
                if (aiModel->funcs[i])
                    MEM_Free(aiModel->funcs[i]);
            }
        }
    }
    if (aiModel->funcs)
        MEM_Free(aiModel->funcs);
    MEM_Free(aiModel);
}

void AI_FreeInstance(tAI* ai)
{
    if (ai && ai->model)
    {
        if (!--ai->model->instanceCnt)
            AI_FreeModel(ai->model);
        LOA_DeleteAddress(HDL_ul_Handle(ai));
        if (ai->instanceAICBList)
            MEM_Free(ai->instanceAICBList);
        if (ai->varsInstance)
            AI_FreeVarDes(ai->varsInstance);
        if (ai->instanceVarDataInitial)
            MEM_Free(ai->instanceVarDataInitial);
        if (ai->instanceVarDataCurrent)
            MEM_Free(ai->instanceVarDataCurrent);
        MEM_Free(ai);
    }
}

void AI_DuplicateInstance(struct sGameObjectMain* srcGao, struct sGameObjectMain* destGao)
{
    tAI* srcAI, *newAI;
    tAIVars* newAIVars;

    if (srcGao->extended && srcGao->extended->AIInstance)
    {
        srcAI = srcGao->extended->AIInstance;
        newAI = (tAI*)MEM_p_Alloc(sizeof(tAI));
        memcpy(newAI, srcAI, sizeof(tAI));
        newAI->instanceAICBListNum = 0;
        newAI->instanceAICBList = NULL;
        destGao->extended->AIInstance = newAI;
        
        if (newAI->model->vars->varFullSizeToAlloc)
        {
            newAI->instanceVarDataCurrent = (uint8_t*)MEM_p_Alloc(newAI->model->vars->varFullSizeToAlloc);
            newAI->instanceVarDataInitial = (uint8_t*)MEM_p_Alloc(newAI->model->vars->varFullSizeToAlloc);
            if (srcAI->instanceVarDataInitial)
                memcpy(newAI->instanceVarDataInitial, srcAI->instanceVarDataInitial, newAI->model->vars->varFullSizeToAlloc);
        }

        if (srcAI->varsInstance)
        {
            newAIVars = (tAIVars*)MEM_p_Alloc(sizeof(tAIVars));
            memcpy(newAIVars, srcAI->varsInstance, sizeof(tAIVars));
            newAI->varsInstance = newAIVars;

            if (newAIVars->varFullSizeToAlloc)
            {
                newAIVars->varData = (uint8_t*)MEM_p_Alloc(newAIVars->varFullSizeToAlloc);
                memcpy(newAIVars->varData, srcAI->varsInstance->varData, newAIVars->varFullSizeToAlloc);
            }
            if (newAIVars->varNum)
            {
                newAIVars->variables = (AIVarElem*)MEM_p_Alloc(sizeof(AIVarElem) * newAIVars->varNum);
                memcpy(newAIVars->variables, srcAI->varsInstance->variables, sizeof(AIVarElem) * newAIVars->varNum);
                newAIVars->varNames = (AIVarNameElem*)MEM_p_Alloc(sizeof(AIVarNameElem) * newAIVars->varNum);
                memcpy(newAIVars->varNames, srcAI->varsInstance->varNames, sizeof(AIVarNameElem) * newAIVars->varNum);
            }
        }

        ++newAI->model->instanceCnt;
        AI_ReinitInstance(newAI);
    }
}

unsigned int AI_ul_RealResolveOneRefObject(unsigned int key)
{
    return AI_ul_RealResolveOneRef(40, key);
}

unsigned int AI_ul_RealResolveOneRefFunction(unsigned int key)
{
    return AI_ul_RealResolveOneRef(39, key);
}

/* Undo what a sideloaded parse borrowed, whichever way the loader
   leaves. `speedMode` is what LOA_gb_SpeedMode held before; nothing
   is touched unless a file was actually substituted. */
static void AI_SideloadDone(char* sideData, int speedMode)
{
    if (sideData)
    {
        SIDE_Free(sideData);
        LOA_gb_SpeedMode = speedMode;
    }
}

/* How much of the chunk is still ahead of the cursor. Zero for a
   cursor at or past the end, and for a chunk with no data at all. */
static unsigned int AI_ui_BytesLeft(const char* rawData, int size,
                                    const char* currOffset)
{
    size_t read;

    if (!rawData || size <= 0 || currOffset < rawData)
        return 0;
    read = (size_t)(currOffset - rawData);
    if (read >= (size_t)size)
        return 0;
    return (unsigned int)((size_t)size - read);
}

/* Whether a field a mode-2 read may skip is in the chunk at all. A
   binarized world read in speed mode does not carry one, so there are
   no bytes there to measure. */
static int AI_b_Mode2Present(void)
{
    return !(LOA_gb_SpeedMode && BIG_gi_ReadMode == 2);
}

/* A node block the world records the length of and does not carry,
   which is a world binarized with the key compiled in and not a damaged
   one. */
static tAIFunction* AI_pst_FunctionNotCarried(tAIFunction* func, int key,
                                              unsigned int nodeSizeSum,
                                              int size, char* sideData,
                                              int sideSpeedMode)
{
    DBG_OutputDebugString("AI: %08x: no node block, %u claimed (%u nodes)"
        " in %d%s\n", key, nodeSizeSum,
        nodeSizeSum / AI_NODE_FILE_BYTES, size,
        func->funcPtr ? ", has fn" : ", made empty");

    func->stackOffsetNum = 0;
    func->localStringConstsData = NULL;
    /* Compiled in: it runs from its own C and is never given a block. */
    if (!func->funcPtr)
    {
        if (!func->nodes)
            func->nodes = (tAINode*)MEM_p_AllocAligned(AI_NODE_FILE_BYTES, 64);
        func->nodes[0].val      = 0;
        func->nodes[0].val2     = 0;
        func->nodes[0].flags    = 0;
        func->nodes[0].category = 31;
    }

    AI_SideloadDone(sideData, sideSpeedMode);
    return func;
}

/* A length the chunk cannot honour: name it and leave the behaviour
   empty, the same repair as the missing end node below. A NULL node
   block is handed straight to the walk elsewhere, so one that is not
   compiled in gets a block holding only the terminator. Takes the
   sideload state so a caller cannot return through here without
   releasing it. */
static tAIFunction* AI_pst_FunctionTruncated(tAIFunction* func, int key,
                                             const char* field,
                                             unsigned int wanted,
                                             unsigned int left,
                                             int size,
                                             char* sideData,
                                             int sideSpeedMode)
{
    /* Where the chunk came from separates a bad file from a bad record,
       so the line names it. */
    DBG_OutputDebugString("AI: %08x: %s %u > %u left of %d, %s%s\n",
        key, field, wanted, left, size,
        sideData ? "side" : "world",
        AI_b_Mode2Present() ? "" : ", fast");

    func->stackOffsetNum = 0;
    func->localStringConstsData = NULL;
    if (!func->funcPtr)
    {
        if (!func->nodes)
            func->nodes = (tAINode*)MEM_p_AllocAligned(AI_NODE_FILE_BYTES, 64);
        func->nodes[0].val      = 0;
        func->nodes[0].val2     = 0;
        func->nodes[0].flags    = 0;
        func->nodes[0].category = 31;
    }

    AI_SideloadDone(sideData, sideSpeedMode);
    return func;
}

tAIFunction* AI_ul_CallbackLoadFunction(uint32_t offset)
{
    tAINode* currNode;
    int currKey, size;
    unsigned int i;
    tAIFunction *aiFunc, *newAiFunc;
    unsigned int nodeSizeSum;
    unsigned int extraAiNodeSizeSum;
    int binarizedLocalDataSize; 
    unsigned int localDataNodeNum;
    char* rawData, *currOffset;
    char* sideData = NULL;
    int sideSize = 0, sideSpeedMode = 0;

    aiFunc = (tAIFunction*)LOA_p_FromStored(LOA_ul_SearchAddress(offset));
    if (aiFunc == (tAIFunction*)-1)
    {
        newAiFunc = (tAIFunction*)MEM_p_Alloc(sizeof(tAIFunction));

        LOA_ul_FileTypeSize_36 += sizeof(tAIFunction);

        memset(newAiFunc, 0, sizeof(tAIFunction));
        newAiFunc->usageCount = 1;
        
        /* Read from the .bf even when a sideloaded copy is going to
           replace it. In a binarized world BIG_pc_ReadFileTmp is what
           advances the stream, by the length the archive recorded, so
           skipping it would desynchronise everything loaded after. */
        rawData = BIG_pc_ReadFileTmp(offset, &size);
        currKey = LOA_ul_GetCurrentKey();

        sideData = SIDE_pc_ReadByKey(currKey, &sideSize);
        if (sideData)
        {
            rawData = sideData;
            size = sideSize;
            /* What was dropped in the folder is a standalone .ofc, not
               a binarized member, so every field is present. Speed
               mode skips the ones read with mode 2, which would be
               read past the end here; turn it off for this parse. */
            sideSpeedMode = LOA_gb_SpeedMode;
            LOA_gb_SpeedMode = 0;
        }

        currOffset = rawData;
        
        if (size)
        {
            unsigned int left;
            unsigned int nodeNum;

            /* The behaviour's own C before a byte is read: it runs
               from that whatever the chunk holds, and the checks below
               want to know whether there is one. */
            DBG_OutputDebugString("Trying to load function with key: 0x%x\n", currKey);
            /* A key the sideload folder names runs from its nodes,
               whatever the transcription has for it. That is how a
               behaviour already written back to .ofc gets tested
               without editing AI2C_gat_fctdefs. */
            if (!SIDE_b_Overrides(currKey))
            {
                for (i = 0; i < AI2C_i_SizeofArray(); i++)
                {
                    if (currKey == AI2C_gat_fctdefs[i].key)
                    {
                        newAiFunc->funcPtr = AI2C_gat_fctdefs[i].func;
                        break;
                    }
                }
            }
            if (!newAiFunc->funcPtr) {
                DBG_OutputDebugString("...not compiled in\n", currKey);
            }
            else {
                DBG_OutputDebugString("...ok\n", currKey);
            }

            /* Every length below is read out of the chunk, and the
               original compared none of them with what was left of it,
               so a chunk that is not this behaviour hands the parse its
               own figures. Measure each against the bytes that
               remain. */
            left = AI_ui_BytesLeft(rawData, size, currOffset);
            if (left < 2 * sizeof(uint32_t))
                return AI_pst_FunctionTruncated(newAiFunc, currKey,
                    "header",
                    (unsigned int)(2 * sizeof(uint32_t)), left, size,
                    sideData, sideSpeedMode);

            newAiFunc->stackOffsetNum = LOA_ReadLong(&currOffset, 0, 1);
            nodeSizeSum = LOA_ReadLong(&currOffset, 0, 1);
            newAiFunc->nodes = NULL;
            if (nodeSizeSum)
            {
                if (!newAiFunc->funcPtr || (!LOA_gb_SpeedMode || BIG_gi_ReadMode != 2))
                {
                    nodeNum = nodeSizeSum / AI_NODE_FILE_BYTES;

                    left = AI_ui_BytesLeft(rawData, size, currOffset);
                    if (nodeSizeSum > left)
                        return AI_pst_FunctionNotCarried(newAiFunc, currKey,
                            nodeSizeSum, size, sideData, sideSpeedMode);

                    if (!newAiFunc->funcPtr)
                        /* Room for a node even when the length is less
                           than one, so the terminator below has
                           somewhere to go. */
                        newAiFunc->nodes = (tAINode*)MEM_p_AllocAligned(
                            (nodeNum ? nodeNum : 1) * AI_NODE_FILE_BYTES, 64);

                    currNode = newAiFunc->nodes;
                    for (i = 0; i < nodeNum; i++)
                    {
                        if (newAiFunc->funcPtr)
                            LOA_ReadAINode(&currOffset, 0, 2);
                        else
                            LOA_ReadAINode(&currOffset, currNode++, 1);
                    }

                    /* The node walk that resolves references ends at a node
                       whose category is 31 and has nothing else to stop it, so
                       a block without one is walked until something further up
                       memory happens to hold 31 -- rewriting a category and a
                       val2 every eight bytes on the way. A block only reaches
                       here when the behaviour has no compiled function, and
                       then its node data may be absent, so check for the end
                       node and make the function an empty one if it is missing.
                       An empty function is what a behaviour with no code is. */
                    if (newAiFunc->nodes)
                    {
                        unsigned int n;

                        for (n = 0; n < nodeNum; n++)
                            if (newAiFunc->nodes[n].category == 31)
                                break;

                        if (n == nodeNum)
                        {
                            DBG_OutputDebugString("AI: %08x has no compiled"
                                " function and its %u nodes carry no end node;"
                                " running it as an empty function\n",
                                currKey, nodeNum);

                            newAiFunc->nodes[0].val      = 0;
                            newAiFunc->nodes[0].val2     = 0;
                            newAiFunc->nodes[0].flags    = 0;
                            newAiFunc->nodes[0].category = 31;
                        }
                    }
                }
            }
            /* Only when the field is in the record; where it is not,
               the read below answers nought and advances nothing, so
               the length check cannot misfire either. */
            if (AI_b_Mode2Present())
            {
                left = AI_ui_BytesLeft(rawData, size, currOffset);
                if (left < sizeof(uint32_t))
                    return AI_pst_FunctionTruncated(newAiFunc, currKey,
                        "extra len",
                        (unsigned int)sizeof(uint32_t), left, size,
                        sideData, sideSpeedMode);
            }
            extraAiNodeSizeSum = LOA_ReadLong(&currOffset, 0, 2);
            if (extraAiNodeSizeSum)
            {
                left = AI_ui_BytesLeft(rawData, size, currOffset);
                if (extraAiNodeSizeSum > left)
                    return AI_pst_FunctionTruncated(newAiFunc, currKey,
                        "extra block", extraAiNodeSizeSum, left, size,
                        sideData, sideSpeedMode);

                for (i = 0; i < (extraAiNodeSizeSum / AI_NODE_FILE_BYTES); i++)
                {
                    LOA_ReadAINode(&currOffset, 0, 2);
                }
            }
            left = AI_ui_BytesLeft(rawData, size, currOffset);
            if (left < sizeof(uint32_t))
                return AI_pst_FunctionTruncated(newAiFunc, currKey,
                    "str len", (unsigned int)sizeof(uint32_t),
                    left, size, sideData, sideSpeedMode);

            binarizedLocalDataSize = LOA_ReadLong(&currOffset, 0, 1);
            newAiFunc->localStringConstsData = NULL;
            if (binarizedLocalDataSize)
            {
                left = AI_ui_BytesLeft(rawData, size, currOffset);
                if (binarizedLocalDataSize < 0
                    || (unsigned int)binarizedLocalDataSize > left)
                    return AI_pst_FunctionTruncated(newAiFunc, currKey,
                        "str block", (unsigned int)binarizedLocalDataSize,
                        left, size, sideData, sideSpeedMode);

                newAiFunc->localStringConstsData = (char*)MEM_p_Alloc(binarizedLocalDataSize);
                LOA_ReadString(&currOffset, (char*)newAiFunc->localStringConstsData, binarizedLocalDataSize, 1);
            }
            /* The original tested the cursor against the end for
               inequality, which also passes past it; the question is
               whether anything is left. Speed mode being off is what
               lets this block run, and that is the stronger of the two
               conditions a mode-2 read skips on, so every read in here
               advances. */
            left = AI_ui_BytesLeft(rawData, size, currOffset);
            if (!LOA_gb_SpeedMode && left)
            {
                if (left < sizeof(uint32_t))
                    return AI_pst_FunctionTruncated(newAiFunc, currKey,
                        "local len", (unsigned int)sizeof(uint32_t),
                        left, size, sideData, sideSpeedMode);

                localDataNodeNum = LOA_ReadLong(&currOffset, 0, 2);
                if (localDataNodeNum)
                {
                    left = AI_ui_BytesLeft(rawData, size, currOffset);
                    if (localDataNodeNum > left)
                        return AI_pst_FunctionTruncated(newAiFunc, currKey,
                            "locals", localDataNodeNum, left, size,
                            sideData, sideSpeedMode);

                    for (i = 0; i < localDataNodeNum / sizeof(tAILocal); i++)
                        LOA_ReadAILocal(&currOffset, 0, 2);
                }
            }
            AI_SideloadDone(sideData, sideSpeedMode);
            return newAiFunc;
        }
        else
        {
            AI_SideloadDone(sideData, sideSpeedMode);
            return newAiFunc;
        }
    }
    else
    {
        ++aiFunc->usageCount;
        return aiFunc;
    }
}

tAIVars* AI_ul_CallbackLoadVars(uint32_t offset)
{
    unsigned int i, j;
    unsigned int len, size, arrayDimensionNum, arrayElemNum;
    int funcKey;
    char* currVarDataPtr, *currReadPtr, *varDataPtr;
    tAIVarUnk* varUnkData;
    unsigned int instanceFuncNum, variableDataSizeSum, varNamesSizeSum, varUnkSizeSum, variableDefaultValueSizeSum;
    tAIVars* aiVars;
    tMessage* msg;
    tTextGet* tg;
    char* sideData = NULL;
    int sideSize = 0, sideSpeedMode = 0;

    aiVars = (tAIVars*)MEM_p_Alloc(sizeof(tAIVars));

    LOA_ul_FileTypeSize_35 += sizeof(tAIVars);

    memset(aiVars, 0, sizeof(tAIVars));
    varDataPtr = BIG_pc_ReadFileTmp(offset, &size);

    sideData = SIDE_pc_ReadByKey(LOA_ul_GetCurrentKey(), &sideSize);
    if (sideData)
    {
        varDataPtr = sideData;
        size = sideSize;
        sideSpeedMode = LOA_gb_SpeedMode;
        LOA_gb_SpeedMode = 0;
    }

    if (!size)
    {
        AI_SideloadDone(sideData, sideSpeedMode);
        return aiVars;
    }

    currReadPtr = varDataPtr;

    variableDataSizeSum = LOA_ReadLong(&currReadPtr, 0, 1);
    aiVars->varNum = variableDataSizeSum / sizeof(AIVarElem);
    aiVars->variables = NULL;

    if (variableDataSizeSum)
    {
        aiVars->variables = (AIVarElem*)MEM_p_Alloc(variableDataSizeSum);;
        LOA_ul_FileTypeSize_35 += variableDataSizeSum;

        for (i = 0; i < aiVars->varNum; i++)
        {
            aiVars->variables[i].varOffset = LOA_ReadLong(&currReadPtr, 0, 1);
            aiVars->variables[i].variableArrayCount = LOA_ReadLong(&currReadPtr, 0, 1);
            aiVars->variables[i].variableType = LOA_ReadShort(&currReadPtr, 0, 1);
            aiVars->variables[i].flags = LOA_ReadShort(&currReadPtr, 0, 1);
        }
    }

    varNamesSizeSum = LOA_ReadLong(&currReadPtr, 0, 1);
    aiVars->varNames = NULL;

    if (varNamesSizeSum)
    {
        aiVars->varNames = (AIVarNameElem*)MEM_p_Alloc(varNamesSizeSum);
        LOA_ul_FileTypeSize_35 += varNamesSizeSum;

        for (i = 0; i < aiVars->varNum; i++)
        {
            LOA_ReadString(&currReadPtr, aiVars->varNames[i].varName, struct_member_size(AIVarNameElem, varName), 1);
        }
    }

    varUnkSizeSum = LOA_ReadLong(&currReadPtr, 0, 2);
    LOA_ReadLong(&currReadPtr, 0, 2);
    varUnkData = NULL;

    if (varUnkSizeSum)
    {
        if (!LOA_gb_SpeedMode || BIG_gi_ReadMode != 2)
        {
            varUnkData = (tAIVarUnk*)MEM_p_AllocFromEnd(varUnkSizeSum);

            for (i = 0; i < (varUnkSizeSum / sizeof(tAIVarUnk)); i++)
            {
                LOA_ReadLong(&currReadPtr, 0, 2);
                varUnkData[i].i1 = LOA_ReadLong(&currReadPtr, 0, 2);
                varUnkData[i].i2 = LOA_ReadLong(&currReadPtr, 0, 2);
                LOA_ReadShort(&currReadPtr, 0, 2);
                LOA_ReadShort(&currReadPtr, 0, 2);
                LOA_ReadLong(&currReadPtr, 0, 2);
            }

            for (i = 0; i < (varUnkSizeSum / sizeof(tAIVarUnk)); i++)
            {
                if (varUnkData[i].i1)
                {
                    len = (unsigned int)(strlen(currReadPtr) + 1);
                    LOA_ReadString(&currReadPtr, 0, len, 2);
                }
                if (varUnkData[i].i2)
                {
                    len = (unsigned int)(strlen(currReadPtr) + 1);
                    LOA_ReadString(&currReadPtr, 0, len, 2);
                }
            }
        }
    }
    if (varUnkData)
        MEM_FreeFromEnd(varUnkData);

    variableDefaultValueSizeSum = LOA_ReadLong(&currReadPtr, 0, 1);
    aiVars->varFullSizeToAlloc = variableDefaultValueSizeSum;
    aiVars->varData = NULL;
    
    if (variableDefaultValueSizeSum)
    {
        currVarDataPtr = (char*)MEM_p_Alloc(variableDefaultValueSizeSum);
        aiVars->varData = (uint8_t*)currVarDataPtr;
        
        LOA_ul_FileTypeSize_35 += variableDefaultValueSizeSum;

        for (i = 0; i < aiVars->varNum; ++i)
        {
            if (aiVars->variables[i].variableArrayCount != 1)
            {
                arrayDimensionNum = (aiVars->variables[i].variableArrayCount >> 30) & 0xff;
                for (j = 0; j < arrayDimensionNum; j++)
                {
                    *(int32_t*)currVarDataPtr = LOA_ReadLong(&currReadPtr, 0, 1);
                    currVarDataPtr += 4;
                }
            }

            arrayElemNum = aiVars->variables[i].variableArrayCount & 0x3fffffff;
            
            if (AI_gast_Types[AI_gaw_EnumLink[aiVars->variables[i].variableType]].dataTypeSize == 4)
            {
                for (j = 0; j < arrayElemNum; j++)
                {
                    LOA_ReadLong(&currReadPtr, (uint32_t*)currVarDataPtr, 1);
                    currVarDataPtr += 4;
                }
            }
            else
            {
                switch ((int)aiVars->variables[i].variableType)
                {
                case 37:
                    for (j = 0; j < arrayElemNum; j++)
                    {
                        LOA_ReadVector(&currReadPtr, (Vec3*)currVarDataPtr, 1);
                        currVarDataPtr += sizeof(Vec3);
                    }
                    break;
                case 41:
                    for (j = 0; j < arrayElemNum; j++)
                    {
                        msg = (tMessage*)currVarDataPtr;
                        LOA_ReadLong(&currReadPtr, &msg->gao, 1);
                        LOA_ReadLong(&currReadPtr, &msg->gao2, 1);
                        LOA_ReadVector(&currReadPtr, &msg->v1, 1);
                        LOA_ReadVector(&currReadPtr, &msg->v2, 1);
                        msg->f2 = LOA_ReadFloat(&currReadPtr, 0, 1);
                        msg->f1 = LOA_ReadFloat(&currReadPtr, 0, 1);
                        msg->Int1 = LOA_ReadLong(&currReadPtr, 0, 1);
                        msg->Int2 = LOA_ReadLong(&currReadPtr, 0, 1);
                        msg->msgID = LOA_ReadLong(&currReadPtr, 0, 1);
                        currVarDataPtr += MSG_FILE_BYTES;
                    }
                    break;
                case 44:
                    for (j = 0; j < arrayElemNum; j++)
                    {
                        tg = (tTextGet*)currVarDataPtr;
                        tg->key = LOA_ReadLong(&currReadPtr, 0, 1);
                        tg->idx = LOA_ReadLong(&currReadPtr, 0, 1);
                        currVarDataPtr += sizeof(tTextGet);
                    }
                    break;
                }
            }
        }
    }

    for (i = 0; i < 5; i++)
    {
        funcKey = LOA_ReadLong(&currReadPtr, 0, 1);
        if (funcKey)
            LOA_MakeFileRef(funcKey, &aiVars->callBacks[i], (void* (*)(uint32_t))AI_ul_CallbackLoadFunction, 1);
    }

    aiVars->instanceFuncNum = 0;
    aiVars->instanceFuncs = NULL;

    if (currReadPtr != &varDataPtr[size])
    {
        instanceFuncNum = LOA_ReadLong(&currReadPtr, 0, 1);
        if (instanceFuncNum)
        {
            aiVars->instanceFuncNum = instanceFuncNum;
            aiVars->instanceFuncs = (tAIFunction**)MEM_p_Alloc(sizeof(tAIFunction**) * instanceFuncNum);

            LOA_ul_FileTypeSize_35 += sizeof(tAIFunction**) * instanceFuncNum;

            for (i = 0; i < instanceFuncNum; i++)
            {
                funcKey = LOA_ReadLong(&currReadPtr, 0, 1);
                if (funcKey)
                    LOA_MakeFileRef(funcKey, &aiVars->instanceFuncs[i], (void* (*)(uint32_t))AI_ul_CallbackLoadFunction, 1);
                else
                    aiVars->instanceFuncs[i] = NULL;
            }
        }
    }
    AI_SideloadDone(sideData, sideSpeedMode);
    return aiVars;
}

tAIModel* AI_ul_CallbackLoadModel(uint32_t offset)
{
    char typeIdentifier[68];
    int idx;
    int funcNum;
    char* readPtr; 
    tAIModel* aiModel; 
    int size;
    unsigned int i;
    int key;
    char* currReadPtr;
    char* sideData = NULL;
    int sideSize = 0, sideSpeedMode = 0;

    aiModel = (tAIModel*)MEM_p_Alloc(sizeof(tAIModel));
    LOA_ul_FileTypeSize_36 += sizeof(tAIModel);
    
    memset(aiModel, 0, sizeof(tAIModel));
    readPtr = BIG_pc_ReadFileTmp(offset, &size);

    sideData = SIDE_pc_ReadByKey(LOA_ul_GetCurrentKey(), &sideSize);
    if (sideData)
    {
        readPtr = sideData;
        size = sideSize;
        sideSpeedMode = LOA_gb_SpeedMode;
        LOA_gb_SpeedMode = 0;
    }
    
    currReadPtr = readPtr;
    funcNum = 0;

    for (i = 0; i < (unsigned int)size >> 3; ++i)
    {
        LOA_ReadLong(&currReadPtr, 0, 4);
        LOA_ReadCharArray(&currReadPtr, typeIdentifier, 4, 4);
        typeIdentifier[4] = '\0'; // to be able to use stricmp
        if (!strcasecmp(typeIdentifier, ".ofc"))        
            ++funcNum;
    }
    
    currReadPtr = readPtr;
    
    if (funcNum)
    {
        aiModel->funcs = (tAIFunction**)MEM_p_Alloc(
                    sizeof(*aiModel->funcs) * funcNum);
        /* Host pointers, so the total follows the allocation. Nothing
           of this array is read: the file holds eight-byte key and
           type records, the .ofc ones get a slot, and LOA_MakeFileRef
           writes a resolved pointer into each. The 4 is what a pointer
           measured when the figure was written. */
        LOA_ul_FileTypeSize_36 += IRIS_SIZEOF(tAIFunction*, 4) * funcNum;
    }
    
    aiModel->funcNum = funcNum;
    idx = 0;

    for (i = 0; i < (unsigned int)size / 8; i++) // ([key][typeid]) = 8 bytes
    {
        key = LOA_ReadLong(&currReadPtr, 0, 1);
        LOA_ReadCharArray(&currReadPtr, typeIdentifier, 4, 1);

        if (key)
        {
            typeIdentifier[4] = '\0';
            if (!strcasecmp(typeIdentifier, ".ova"))
            {
                LOA_MakeFileRef(key, &(aiModel->vars), (void* (*)(uint32_t))AI_ul_CallbackLoadVars, 1);
            }
            else if (!strcasecmp(typeIdentifier, ".ofc"))
            {
                /* 1 | 8: every reference is counted, including the ones the
                   loader already has in its cache, because AI_FreeModel
                   releases every entry of this list. Without the 8 a
                   function shared by two models, or named twice in one,
                   was freed while still referenced. */
                LOA_MakeFileRef(key, &(aiModel->funcs[idx++]), (void* (*)(uint32_t))AI_ul_CallbackLoadFunction, 1 | 8);
            }
        }
    }
    AI_SideloadDone(sideData, sideSpeedMode);
    return aiModel;
}

struct sAI* AI_ul_CallbackLoadInstance(uint32_t offset)
{
    char* readPtr; 
    tAI* aiPtr;
    int size; 
    int key; 
    char* sideData = NULL;
    int sideSize = 0, sideSpeedMode = 0;

    aiPtr = (tAI*)MEM_p_Alloc(sizeof(tAI));
    LOA_ul_FileTypeSize_36 += sizeof(tAI);

    memset(aiPtr, 0, sizeof(tAI));

    readPtr = BIG_pc_ReadFileTmp(offset, &size);

    sideData = SIDE_pc_ReadByKey(LOA_ul_GetCurrentKey(), &sideSize);
    if (sideData)
    {
        readPtr = sideData;
        size = sideSize;
        sideSpeedMode = LOA_gb_SpeedMode;
        LOA_gb_SpeedMode = 0;
    }

    key = LOA_ReadLong(&readPtr, 0, 1);
    if (key && key != -1)
        LOA_MakeFileRef(key, &(aiPtr->model), (void* (*)(uint32_t))AI_ul_CallbackLoadModel, 1);
    key = LOA_ReadLong(&readPtr, 0, 1);
    if (key && key != -1)
        LOA_MakeFileRef(key, &(aiPtr->varsInstance), (void* (*)(uint32_t))AI_ul_CallbackLoadVars, 9);

    AI_SideloadDone(sideData, sideSpeedMode);
    return aiPtr;
}

void AI_AllocateSaveBuffer(tAI* aiPtr)
{
    unsigned int i, sizeToAlloc;

    if (aiPtr->model && aiPtr->model->vars)
    {
        sizeToAlloc = 0;
        for (i = 0; i < aiPtr->model->vars->varNum; i++)
        {
            if ((aiPtr->model->vars->variables[i].flags & 0x10) != 0)
            {
                sizeToAlloc += AI_gast_Types[aiPtr->model->vars->variables[i].variableType].dataTypeSize * 
                    (aiPtr->model->vars->variables[i].variableArrayCount & 0x3fffffff) +
                    4 * (aiPtr->model->vars->variables[i].variableArrayCount >> 30);
            }
        }
        if (AI_gpc_SaveBuffer)
        {
            MEM_Free(AI_gpc_SaveBuffer);
            AI_gpc_SaveBuffer = NULL;
            AI_gi_SaveBufferSize = 0;
        }
        if (sizeToAlloc)
        {
            AI_gpc_SaveBuffer = (uint8_t*)MEM_p_Alloc(sizeToAlloc);
            AI_gi_SaveBufferSize = sizeToAlloc;
        }
    }
}

struct sAI* AI_pst_LoadInstance(int key)
{
    tAI* aiPtr;

    aiPtr = NULL;
    MEM_gb_EnableTmp = TRUE;
    LOA_MakeFileRef(key, &aiPtr, (void* (*)(uint32_t))AI_ul_CallbackLoadInstance, 1);
    LOA_Resolve();
    MEM_gb_EnableTmp = FALSE;
    if (!aiPtr)
        return NULL;
    AI_ResolveInstanceRef(aiPtr);
    AI_ReinitInstance(aiPtr);
    if (key == BIG_gst.hdr.startKey)
        AI_AllocateSaveBuffer(aiPtr);
    return aiPtr;
}

void AI_ResolveEnums()
{
    int i;      

    for (i = 0; i < (sizeof(AI_gast_Categs) / sizeof(AI_gast_Categs[0])); ++i)
        AI_gaw_EnumLink[AI_gast_Categs[i].funcid] = i;
    for (i = 0; i < (sizeof(AI_gast_Types) / sizeof(AI_gast_Types[0])); ++i)
        AI_gaw_EnumLink[AI_gast_Types[i].funcid] = i;
    for (i = 0; i < (sizeof(AI_gast_Keywords) / sizeof(AI_gast_Keywords[0])); ++i)
        AI_gaw_EnumLink[AI_gast_Keywords[i].funcid] = i;
    for (i = 0; i < (sizeof(AI_gast_Functions) / sizeof(AI_gast_Functions[0])); ++i)
        AI_gaw_EnumLink[AI_gast_Functions[i].funcid] = i;
    for (i = 0; i < (sizeof(AI_gast_Fields) / sizeof(AI_gast_Fields[0])); ++i)
        AI_gaw_EnumLink[AI_gast_Fields[i].funcid] = i;
}

void AI_InitModule()
{
    AI_ResolveEnums();
    memset(AI_MainActor, 0, sizeof(tGameObjectMain*));
}

void AI2C_ResolveBuffer(uint32_t* varPtr, void* gaoOrGaoIdxOrAIPtr, int varOffset)
{
    tAI* aiPtr;
    tGameObjectMain* gao;

    if (gaoOrGaoIdxOrAIPtr == WOR_gst_Universe.univAIInstance)
    {
        aiPtr = WOR_gst_Universe.univAIInstance;
    }
    else
    {
        gao = (tGameObjectMain*)gaoOrGaoIdxOrAIPtr;
        if (gaoOrGaoIdxOrAIPtr)
        {
            if ((uintptr_t)gaoOrGaoIdxOrAIPtr <= 2)
                gao = AI_MainActor[(uintptr_t)gaoOrGaoIdxOrAIPtr - 1];
        }
        else
        {
            gao = NULL;
        }
        aiPtr = gao->extended->AIInstance;
    }
    /* The out-param is four bytes and the generated callers declare it,
       so what goes in it is a handle rather than an address: the same
       value where pointers already fit, and resolvable instead of
       truncated where they do not. */
    *varPtr = HDL_ul_Handle(&aiPtr->instanceVarDataCurrent[varOffset]);
}

void* AI2C_ResolveBufferPtr(void* gaoOrGaoIdxOrAIPtr)
{
    tAI* aiPtr;
    tGameObjectMain* gao;

    if (gaoOrGaoIdxOrAIPtr == WOR_gst_Universe.univAIInstance)
    {
        aiPtr = WOR_gst_Universe.univAIInstance;
    }
    else
    {
        gao = (tGameObjectMain*)gaoOrGaoIdxOrAIPtr;
        if (gaoOrGaoIdxOrAIPtr)
        {
            if ((uintptr_t)gaoOrGaoIdxOrAIPtr <= 2)
                gao = AI_MainActor[(uintptr_t)gaoOrGaoIdxOrAIPtr - 1];
        }
        else
        {
            gao = NULL;
        }
        aiPtr = gao->extended->AIInstance;
    }
    
    return aiPtr->instanceVarDataCurrent;
}

void* AI2C_VarGetFromAI(struct sAI* aiPtr, char* name) {
    unsigned int i;
    if (!aiPtr->model || !aiPtr->model->vars || !aiPtr->model->vars->varNames || !aiPtr->model->vars->variables)
        return NULL;

    for (i = 0; i < aiPtr->model->vars->varNum; i++) {
        if (!strcasecmp(aiPtr->model->vars->varNames[i].varName, name)) {
            return (void*)&aiPtr->instanceVarDataCurrent[aiPtr->model->vars->variables[i].varOffset];
        }
    }

    DBG_OutputDebugString("AI: Warning: Global variable used in script function (\"%s\") is not found.\n", name);
    return NULL;
}

void* AI2C_VarArrayGetFromAI(struct sAI* aiPtr, char* name, int idx) {
    unsigned int i;
    if (!aiPtr->model || !aiPtr->model->vars || !aiPtr->model->vars->varNames || !aiPtr->model->vars->variables)
        return NULL;

    for (i = 0; i < aiPtr->model->vars->varNum; i++) {
        if (!strcasecmp(aiPtr->model->vars->varNames[i].varName, name)) {
            return (void*)AI_EvalVarArray_C(aiPtr->model->vars->variables[i].variableType, &aiPtr->instanceVarDataCurrent[aiPtr->model->vars->variables[i].varOffset], idx);
        }
    }

    DBG_OutputDebugString("AI: Warning: Global variable used in script function (\"%s\") is not found.\n", name);
    return NULL;
}

void* AI2C_VarArrayC3GetFromAI(struct sAI* aiPtr, char* name, int idx) {
    unsigned int i;
    if (!aiPtr->model || !aiPtr->model->vars || !aiPtr->model->vars->varNames || !aiPtr->model->vars->variables)
        return NULL;

    for (i = 0; i < aiPtr->model->vars->varNum; i++) {
        if (!strcasecmp(aiPtr->model->vars->varNames[i].varName, name)) {
            return (void*)AI_EvalVarArray_C3(&aiPtr->instanceVarDataCurrent[aiPtr->model->vars->variables[i].varOffset], idx);
        }
    }

    DBG_OutputDebugString("AI: Warning: Global variable used in script function (\"%s\") is not found.\n", name);
    return NULL;
}

/* The compiled-script path's spelling of the same rule, kept so that
   there is one copy of it rather than two. */
struct sGameObjectMain* AI2C_CheckActorGao(struct sGameObjectMain* gao) {
    return (struct sGameObjectMain*)AI_p_ActorOrObject(gao);
}

struct sGameObjectMain* AI2C_GaoGetFromAI(struct sAI* aiPtr, char* name) {
    /* An object variable is a four-byte reference slot, so the slot is
       one word and not a pointer: the two values that name a main
       actor are answered as that actor, and anything else is resolved.
       Reading the slot as a pointer took the next four bytes of the
       variable block with it. */
    uint32_t stored = *(uint32_t*)AI2C_VarGetFromAI(aiPtr, name);

    if (stored && stored <= 2)
        return AI_MainActor[stored - 1];
    return (tGameObjectMain*)HDL_p_Pointer(stored);
}

void AI2C_IntSetFromAI(struct sAI* aiPtr, char* name, int val) {
    *(int*)AI2C_VarGetFromAI(aiPtr, name) = val;
}

void AI2C_FloatSetFromAI(struct sAI* aiPtr, char* name, float val) {    
    *(float*)AI2C_VarGetFromAI(aiPtr, name) = val;    
}

void AI2C_VecSetFromAI(struct sAI* aiPtr, char* name, Vec3* val) {
    *(Vec3*)AI2C_VarGetFromAI(aiPtr, name) = *val;
}

void AI2C_GaoSetFromAI(struct sAI* aiPtr, char* name, struct sGameObjectMain* val) {
    /* Four bytes, so a handle and not the address. */
    *(uint32_t*)AI2C_VarGetFromAI(aiPtr, name) = HDL_ul_Handle(val);
}

void AI2C_TextGetSetFromAI(struct sAI* aiPtr, char* name, struct sTextGet* val) {
    /* A text variable's slot holds a tTextGet, not a pointer to one:
       the type declares eight bytes and the struct is two four-byte
       fields. So the value is copied in, as AI2C_VecSetFromAI copies a
       vector -- storing the argument's address here was wrong at every
       width, and wrote four bytes past the slot where pointers are
       eight. */
    *(tTextGet*)AI2C_VarGetFromAI(aiPtr, name) = *val;
}

void AI2C_IntArraySetFromAI(struct sAI* aiPtr, char* name, int idx, int val) {
    *(int*)AI2C_VarArrayGetFromAI(aiPtr, name, idx) = val;
}

void AI2C_FloatArraySetFromAI(struct sAI* aiPtr, char* name, int idx, float val) {
    *(float*)AI2C_VarArrayGetFromAI(aiPtr, name, idx) = val;
}

struct sAI* AI2C_GetAIModelFromGao(void* gaoOrGaoIdxOrAIPtr) {
    tGameObjectMain* gao;

    if (gaoOrGaoIdxOrAIPtr == WOR_gst_Universe.univAIInstance)
    {
        return  WOR_gst_Universe.univAIInstance;
    }
    else
    {
        gao = (tGameObjectMain*)gaoOrGaoIdxOrAIPtr;
        if (gaoOrGaoIdxOrAIPtr)
        {
            if ((uintptr_t)gaoOrGaoIdxOrAIPtr <= 2)
                gao = AI_MainActor[(uintptr_t)gaoOrGaoIdxOrAIPtr - 1];
        }
        else
        {
            gao = NULL;
        }
        return gao->extended->AIInstance;
    }
}

// not in retail nor demo version
void AI2C_ResolveBufferByName(uint32_t* varPtr, void* gaoOrGaoIdxOrAIPtr, char* name) // osszevonni ezzel: AI2C_GetAIModelFromGao
{
    tAI* aiPtr;
    tGameObjectMain* gao;
    unsigned int i;

    if (gaoOrGaoIdxOrAIPtr == WOR_gst_Universe.univAIInstance)
    {
        aiPtr = WOR_gst_Universe.univAIInstance;
    }
    else
    {
        gao = (tGameObjectMain*)gaoOrGaoIdxOrAIPtr;
        if (gaoOrGaoIdxOrAIPtr)
        {
            if ((uintptr_t)gaoOrGaoIdxOrAIPtr <= 2)
                gao = AI_MainActor[(uintptr_t)gaoOrGaoIdxOrAIPtr - 1];
        }
        else
        {
            gao = NULL;
        }
        aiPtr = gao->extended->AIInstance;
    }

    if (!aiPtr->model || !aiPtr->model->vars || !aiPtr->model->vars->varNames || !aiPtr->model->vars->variables)
        return;

    for (i = 0; i < aiPtr->model->vars->varNum; i++) {
        if (!strcasecmp(aiPtr->model->vars->varNames[i].varName, name)) {
            /* A handle, as in AI2C_ResolveBuffer above. */
            *varPtr = HDL_ul_Handle(
                &aiPtr->instanceVarDataCurrent[
                    aiPtr->model->vars->variables[i].varOffset]);
            return;
        }
    }

    DBG_OutputDebugString("AI: Warning: Global variable used in script function (\"%s\") is not found.\n", name);
}

BOOL AI2C_VecEqNull(Vec3* v)
{
    if (fabs(v->x) != 0.0f)
        return FALSE;
    if (fabs(v->y) != 0.0f)
        return FALSE;
    return fabs(v->z) == 0.0f;
}

BOOL AI2C_DistOfTwoPointsIsZero(Vec3* p1, Vec3* p2)
{
    Vec3 dest;

    MATH_SubstractVec(&dest, p1, p2);

    if (fabs(dest.x) != 0.0f)
        return FALSE;
    if (fabs(dest.y) != 0.0f)
        return FALSE;
    return fabs(dest.z) == 0.0f;
}
