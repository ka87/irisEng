#pragma once
/* As much of the EAX 3.0 header as the frozen copy of the sound backend
 * needs, and no more.
 *
 * Creative's own header used to sit in platform/eax/ with the
 * eaxguid.lib beside it. Nothing in the game included either: the
 * engine stopped talking to EAX when it stopped talking to DirectSound,
 * and the only caller left is tests/baseline_sndbackend.c, which still
 * sets the listener properties and the per-buffer room level through
 * the property set. So the header is here with the rest of the
 * stand-ins -- dsound.h, d3d9.h, dinput.h -- and the game's tree has
 * one less third-party file and one less binary in it.
 *
 * The struct is the real one field for field, because the frozen copy
 * assigns to those names and passes sizeof to Set, and the comparison
 * is against what that copy did.
 *
 * The two property-set GUIDs are only ever passed by address, and
 * tests/sndbackend_mocks.c defines them with values of its own, so what
 * the real ones were does not reach anything. The buffer properties are
 * written out in order up to the one the frozen copy uses, so its value
 * is right by position rather than by a number copied here.
 */

typedef struct _EAXVECTOR
{
    float x;
    float y;
    float z;
} EAXVECTOR;

/* Levels in hundredths of a decibel, times and delays in seconds. */
typedef struct _EAXLISTENERPROPERTIES
{
    unsigned long ulEnvironment;
    float         flEnvironmentSize;
    float         flEnvironmentDiffusion;
    long          lRoom;
    long          lRoomHF;
    long          lRoomLF;
    float         flDecayTime;
    float         flDecayHFRatio;
    float         flDecayLFRatio;
    long          lReflections;
    float         flReflectionsDelay;
    EAXVECTOR     vReflectionsPan;
    long          lReverb;
    float         flReverbDelay;
    EAXVECTOR     vReverbPan;
    float         flEchoTime;
    float         flEchoDepth;
    float         flModulationTime;
    float         flModulationDepth;
    float         flAirAbsorptionHF;
    float         flHFReference;
    float         flLFReference;
    float         flRoomRolloffFactor;
    unsigned long ulFlags;
} EAXLISTENERPROPERTIES, *LPEAXLISTENERPROPERTIES;

extern const GUID DSPROPSETID_EAX30_ListenerProperties;
extern const GUID DSPROPSETID_EAX30_BufferProperties;

typedef enum
{
    DSPROPERTY_EAXBUFFER_NONE,
    DSPROPERTY_EAXBUFFER_ALLPARAMETERS,
    DSPROPERTY_EAXBUFFER_OBSTRUCTIONPARAMETERS,
    DSPROPERTY_EAXBUFFER_OCCLUSIONPARAMETERS,
    DSPROPERTY_EAXBUFFER_EXCLUSIONPARAMETERS,
    DSPROPERTY_EAXBUFFER_DIRECT,
    DSPROPERTY_EAXBUFFER_DIRECTHF,
    DSPROPERTY_EAXBUFFER_ROOM
} DSPROPERTY_EAX_BUFFERPROPERTY;
