/*
 * Digger for Macintosh 68k
 * Keyboard polling and configurable game controls.
 */

#ifndef DIGGER_MAC_INPUT_H
#define DIGGER_MAC_INPUT_H

#include <Types.h>

typedef enum MacInputControl {
    kMacInputPlayer1Right,
    kMacInputPlayer1Up,
    kMacInputPlayer1Left,
    kMacInputPlayer1Down,
    kMacInputPlayer1Fire,
    kMacInputPlayer2Right,
    kMacInputPlayer2Up,
    kMacInputPlayer2Left,
    kMacInputPlayer2Down,
    kMacInputPlayer2Fire,
    kMacInputControlCount
} MacInputControl;

typedef struct MacInputBindings {
    unsigned char keyCodes[kMacInputControlCount];
} MacInputBindings;

typedef struct MacInputState {
    Boolean controls[kMacInputControlCount];
} MacInputState;

void MacInput_Init(void);
OSErr MacInput_Poll(MacInputState *state);
OSErr MacInput_SetBindings(const MacInputBindings *bindings);
void MacInput_GetBindings(MacInputBindings *bindings);
/* Reads the key map captured by the most recent MacInput_Poll call. */
Boolean MacInput_IsKeyDown(unsigned char keyCode);

#endif
