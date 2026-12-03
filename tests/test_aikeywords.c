/* The shift keywords, against what the compiled game does.
 *
 * `<<` and `>>` have two paths each: one for two ints, and one taken
 * when either side is a float, which rounds both to int, shifts, and
 * pushes the result back as a float. Both paths shift the LEFT operand
 * by the right one, and the count is its low five bits -- the shift
 * instruction masks it, and a behaviour that shifts by a faded alpha
 * relies on that.
 *
 * The float path used to shift the right operand by the left. Nothing
 * saw it: a behaviour compiled into the engine never reaches the
 * keyword, so only an interpreted one -- a sideloaded .ofc -- runs this
 * code at all, and the wrong answer is a plausible-looking number.
 *
 * The case that found it is the footstep dust, which computes
 *
 *     col = des_f_alpha * 255 << 24;
 *
 * Its left operand is a float, so it takes the float path. Shifted the
 * right way that is the alpha byte; the other way round it is
 * 24 << int(alpha * 255), which changes every frame as the dust fades.
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../ai.h"

extern tAINode* AI_EvalKeyword_SLeft(tAINode* node);
extern tAINode* AI_EvalKeyword_SRight(tAINode* node);
extern tAINode* AI_EvalKeyword_SLeftAffect(tAINode* node);
extern tAINode* AI_EvalKeyword_SRightAffect(tAINode* node);

extern int AI_PutIntToStack(int value);
extern int AI_PutFloatToStack(float value);

static int failures;

/* ---- the interpreter's own stack ---------------------------------- */

static void reset(void)
{
    AI_gul_SizeGlobalVarStack = 0;
    AI_gul_SizeGlobalStack = 0;
}

static int topType(void)
{
    return AI_gast_GlobalVarStruct[AI_gul_SizeGlobalVarStack].type;
}

static int topRaw(void)
{
    return *(int32_t*)AI_gast_GlobalVarStruct[AI_gul_SizeGlobalVarStack].ptr;
}

static float topFloat(void)
{
    int raw = topRaw();
    float f;

    memcpy(&f, &raw, sizeof(f));
    return f;
}

#define TYPE_INT   1
#define TYPE_FLOAT 2

/* ---- the plain shifts --------------------------------------------- */

/* `want` is the integer the shift should produce. The path decides how
   it comes back: an int stays an int, and the float path hands back the
   same number as a float. */
static void shift(const char* what,
                  tAINode* (*kw)(tAINode*),
                  int leftIsFloat, double left,
                  int rightIsFloat, double right,
                  int want)
{
    tAINode node[2];
    int gotType;

    memset(node, 0, sizeof(node));
    reset();
    if (leftIsFloat) AI_PutFloatToStack((float)left);
    else             AI_PutIntToStack((int)left);
    if (rightIsFloat) AI_PutFloatToStack((float)right);
    else              AI_PutIntToStack((int)right);

    kw(node);

    gotType = topType();
    if (leftIsFloat || rightIsFloat)
    {
        float got = topFloat();

        if (gotType != TYPE_FLOAT)
        {
            printf("  FAIL %s: came back as type %d, not float\n",
                   what, gotType);
            failures++;
            return;
        }
        if (got != (float)want)
        {
            printf("  FAIL %s: %g, wanted %g\n", what, got, (float)want);
            failures++;
            return;
        }
        printf("  ok   %-42s %g\n", what, got);
    }
    else
    {
        int got = topRaw();

        if (gotType != TYPE_INT)
        {
            printf("  FAIL %s: came back as type %d, not int\n",
                   what, gotType);
            failures++;
            return;
        }
        if (got != want)
        {
            printf("  FAIL %s: %d (0x%08X), wanted %d (0x%08X)\n",
                   what, got, got, want, want);
            failures++;
            return;
        }
        printf("  ok   %-42s %d (0x%08X)\n", what, got, got);
    }
}

/* ---- the compound shifts ------------------------------------------ */

/* These pop the right-hand side first and the target second, and write
   the result back through the target's own slot rather than pushing it. */
static void shiftAffect(const char* what,
                        tAINode* (*kw)(tAINode*),
                        int targetIsFloat, double target,
                        int rightIsFloat, double right,
                        int want)
{
    tAINode node[2];
    char* slot;

    memset(node, 0, sizeof(node));
    reset();
    if (targetIsFloat) AI_PutFloatToStack((float)target);
    else               AI_PutIntToStack((int)target);
    slot = AI_gast_GlobalVarStruct[AI_gul_SizeGlobalVarStack].ptr;
    if (rightIsFloat) AI_PutFloatToStack((float)right);
    else              AI_PutIntToStack((int)right);

    kw(node);

    if (targetIsFloat)
    {
        float got;

        memcpy(&got, slot, sizeof(got));
        if (got != (float)want)
        {
            printf("  FAIL %s: %g, wanted %g\n", what, got, (float)want);
            failures++;
            return;
        }
        printf("  ok   %-42s %g\n", what, got);
    }
    else
    {
        int got = *(int32_t*)slot;

        if (got != want)
        {
            printf("  FAIL %s: %d (0x%08X), wanted %d (0x%08X)\n",
                   what, got, got, want, want);
            failures++;
            return;
        }
        printf("  ok   %-42s %d (0x%08X)\n", what, got, got);
    }
}

int main(void)
{
    /* The float path rounds through the magic double, which the engine
       sets up in its maths init. The harness runs no init, and -fcommon
       would otherwise leave it zero -- which rounds every float to 0 and
       makes the whole float path look broken. */
    MATH_gd_magicDoubleForRound = pow(2.0, 51.0) * 3.0;

    printf("the shift keywords\n\n");

    printf("<< , both ints\n");
    shift("5 << 2", AI_EvalKeyword_SLeft, 0, 5, 0, 2, 20);
    shift("-1 << 1", AI_EvalKeyword_SLeft, 0, -1, 0, 1, -2);

    printf("<< , the float path\n");
    /* The footstep dust's own expression at full alpha: the left operand
       is the float, and the answer is the alpha byte. Shifted the other
       way round this was 24 << 255. */
    shift("255.0 << 24  (the dust's alpha byte)", AI_EvalKeyword_SLeft,
          1, 255.0, 0, 24, (int)0xFF000000);
    shift("128.0 << 24  (half alpha)", AI_EvalKeyword_SLeft,
          1, 128.0, 0, 24, (int)0x80000000);
    shift("5 << 2.0  (float on the right)", AI_EvalKeyword_SLeft,
          0, 5, 1, 2.0, 20);
    shift("6.0 << 1.0  (both floats)", AI_EvalKeyword_SLeft,
          1, 6.0, 1, 1.0, 12);

    printf(">> , arithmetic on both paths\n");
    shift("-16 >> 2", AI_EvalKeyword_SRight, 0, -16, 0, 2, -4);
    shift("-16.0 >> 2", AI_EvalKeyword_SRight, 1, -16.0, 0, 2, -4);
    shift("256.0 >> 4.0", AI_EvalKeyword_SRight, 1, 256.0, 1, 4.0, 16);

    /* The count is masked to five bits, which is what the instruction
       does. A behaviour that shifts by a value it computed can and does
       hand over something past 31. */
    printf("the count's low five bits\n");
    shift("1 << 33  is 1 << 1", AI_EvalKeyword_SLeft, 0, 1, 0, 33, 2);
    shift("1.0 << 33  is 1.0 << 1", AI_EvalKeyword_SLeft, 1, 1.0, 0, 33, 2);
    shift("1 << 255  is 1 << 31", AI_EvalKeyword_SLeft,
          0, 1, 0, 255, (int)0x80000000);

    printf("<<= and >>=, which were already the right way round\n");
    shiftAffect("i <<= 4", AI_EvalKeyword_SLeftAffect, 0, 1, 0, 4, 16);
    shiftAffect("f <<= 4", AI_EvalKeyword_SLeftAffect, 1, 1.0, 0, 4, 16);
    shiftAffect("i >>= 2", AI_EvalKeyword_SRightAffect, 0, -16, 0, 2, -4);
    shiftAffect("f >>= 2", AI_EvalKeyword_SRightAffect, 1, -16.0, 0, 2, -4);

    printf("\n");
    if (failures)
    {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("every shift agrees with the compiled game\n");
    return 0;
}
