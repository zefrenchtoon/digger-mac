/*
 * Digger for Macintosh 68k
 * GetKeys adapter with configurable scan-code bindings.
 */

#include "mac_input.h"

#include <Events.h>
#include <string.h>

enum {
    kKeyMapBytes = 16,
    kKeyCodeLimit = 128,
    kKeyRight = 0x7C,
    kKeyUp = 0x7E,
    kKeyLeft = 0x7B,
    kKeyDown = 0x7D,
    kKeySpace = 0x31,
    kKeyS = 0x01,
    kKeyW = 0x0D,
    kKeyA = 0x00,
    kKeyZ = 0x06,
    kKeyTab = 0x30
};

static unsigned char gKeyMap[kKeyMapBytes];
static MacInputBindings gBindings;

static void SetDefaultBindings(void)
{
    static const unsigned char defaults[kMacInputControlCount] = {
        kKeyRight, kKeyUp, kKeyLeft, kKeyDown, kKeySpace,
        kKeyS, kKeyW, kKeyA, kKeyZ, kKeyTab
    };

    memcpy(gBindings.keyCodes, defaults, sizeof(defaults));
}

void MacInput_Init(void)
{
    memset(gKeyMap, 0, sizeof(gKeyMap));
    SetDefaultBindings();
}

OSErr MacInput_Poll(MacInputState *state)
{
    short i;

    if (state == NULL) {
        return paramErr;
    }

    GetKeys(gKeyMap);
    for (i = 0; i < kMacInputControlCount; i++) {
        unsigned char keyCode = gBindings.keyCodes[i];

        state->controls[i] =
            (gKeyMap[keyCode >> 3] & (1U << (keyCode & 7))) != 0;
    }
    return noErr;
}

OSErr MacInput_SetBindings(const MacInputBindings *bindings)
{
    short i;

    if (bindings == NULL) {
        return paramErr;
    }
    for (i = 0; i < kMacInputControlCount; i++) {
        if (bindings->keyCodes[i] >= kKeyCodeLimit) {
            return paramErr;
        }
    }

    gBindings = *bindings;
    return noErr;
}

void MacInput_GetBindings(MacInputBindings *bindings)
{
    if (bindings != NULL) {
        *bindings = gBindings;
    }
}

Boolean MacInput_IsKeyDown(unsigned char keyCode)
{
    if (keyCode >= kKeyCodeLimit) {
        return false;
    }
    return (gKeyMap[keyCode >> 3] & (1U << (keyCode & 7))) != 0;
}
