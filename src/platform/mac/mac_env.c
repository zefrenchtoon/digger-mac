/*
 * Digger for Macintosh 68k
 * Host machine detection.
 *
 * SysEnvirons is used instead of Gestalt because it is available on every
 * System from 4.1 onwards, which covers the Macintosh SE running 6.0.5.
 */

#include "mac_env.h"

#include <OSUtils.h>
#include <Quickdraw.h>
#include <Traps.h>

/* Minimum depth considered worth using the colour graphics file. */
#define MIN_COLOR_DEPTH 8

/* SysEnvirons processor code missing from the Multiversal headers. */
#define ENV_68010 2

static Boolean TrapAvailable(unsigned short trapNum, TrapType trapType)
{
    if (trapType == kToolboxTrapType) {
        trapNum &= 0x07FF;
        /* Old ROMs have a smaller toolbox trap table. */
        if (trapNum >= 0x0200 &&
            NGetTrapAddress(_InitGraf, kToolboxTrapType) ==
                NGetTrapAddress(0xAA6E, kToolboxTrapType)) {
            return false;
        }
    }
    return NGetTrapAddress(trapNum, trapType) !=
           NGetTrapAddress(_Unimplemented, kToolboxTrapType);
}

void MacEnv_Detect(MacEnv *env)
{
    SysEnvRec world;
    Rect bounds;

    env->machineType = 0;
    env->systemVersion = 0;
    env->processor = 0;
    env->hasColorQD = false;
    env->hasQDExtensions = false;

    if (SysEnvirons(1, &world) == noErr) {
        env->machineType = world.machineType;
        env->systemVersion = world.systemVersion;
        env->processor = world.processor;
        env->hasColorQD = world.hasColorQD;
    }

    env->hasWaitNextEvent = TrapAvailable(_WaitNextEvent, kToolboxTrapType);
    env->hasQDExtensions = TrapAvailable(_QDExtensions, kToolboxTrapType);
    env->hasGestalt = TrapAvailable(_Gestalt, kOSTrapType);

    bounds = qd.screenBits.bounds;
    env->screenWidth = bounds.right - bounds.left;
    env->screenHeight = bounds.bottom - bounds.top;
    env->screenDepth = 1;

    if (env->hasColorQD) {
        GDHandle mainDevice = GetMainDevice();
        if (mainDevice != NULL) {
            env->screenDepth = (**(**mainDevice).gdPMap).pixelSize;
        }
    }
}

const char *MacEnv_ProcessorName(const MacEnv *env)
{
    switch (env->processor) {
    case env68000: return "68000";
    case ENV_68010: return "68010";
    case env68020: return "68020";
    case env68030: return "68030";
    case env68040: return "68040";
    default:       return "unknown";
    }
}

Boolean MacEnv_WantsColor(const MacEnv *env)
{
    return env->hasColorQD && env->screenDepth >= MIN_COLOR_DEPTH;
}
