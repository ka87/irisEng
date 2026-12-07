#pragma once
#include "../common.h"

/* Gamepads, read through SDL.
 *
 * The game reads one pad as sixteen button bytes and two sticks, so
 * that is what this hands back. Pads come and go while the game runs:
 * the window's event pump calls PAD_Added and PAD_Removed, and a pad
 * plugged in mid-game is picked up without a restart. */

#define PAD_SLOTS   4
#define PAD_BUTTONS 16

void PAD_InitModule(void);
void PAD_CloseModule(void);

/* Hotplug, from the window's event pump. */
void PAD_Added(uint32_t joystickId);
void PAD_Removed(uint32_t joystickId);

/* This frame's state from the first pad still connected. Buttons come
   back as 0xFF or 0, the sticks as -1..1 with up positive. Returns 0
   and touches nothing when no pad is connected. */
int PAD_b_Read(uint8_t buttons[PAD_BUTTONS],
               float* leftX, float* leftY, float* rightX, float* rightY);

/* Whether the last PAD_b_Read saw anything pressed or pushed. This is
   what decides the pad is the device in use. */
int PAD_b_Activity(void);

/* How many pads are connected. */
int PAD_i_Count(void);

/* What one of the sixteen button slots is called on screen. */
const char* PAD_sz_ButtonName(int slot);

/* The button slot one of the eighteen named actions should show, or
   -1 when the action is a stick push rather than a button. */
int PAD_i_ActionButton(int action);

/* What one of the eighteen named actions is called on screen: its
   button's name, or the stick direction for the four that are a stick
   push rather than a button. */
const char* PAD_sz_ActionName(int action);

/* Shake the pad. Both motors are set together because that is how the
   pad is asked, so the caller passes the pair every time, each from 0
   to 255, with the time to keep going for. A pair of zeroes stops it.
   Returns 0 when there is no pad, or it cannot shake. */
int PAD_b_Rumble(int lowMotor, int highMotor, unsigned int durationMs);

/* Whether the pad being read can shake at all. */
int PAD_b_CanRumble(void);
