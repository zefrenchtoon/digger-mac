/*
 * Digger for Macintosh 68k
 * Convert Digger's timer units into a drift-corrected 60 Hz schedule.
 */

#include "mac_timing.h"

#include <OSUtils.h>

enum {
    kMacTicksPerSecond = 60,
    kLegacyRefreshRate = 70,
    kLegacyUnitsPerRefresh = 17094
};

#define LEGACY_UNITS_PER_SECOND \
    ((unsigned long)kLegacyRefreshRate * kLegacyUnitsPerRefresh)
#define MAX_FRAME_UNITS \
    ((0xFFFFFFFFUL - LEGACY_UNITS_PER_SECOND) / kMacTicksPerSecond)

static unsigned long gFrameDuration = MAC_TIMING_DEFAULT_FRAME_UNITS;
static unsigned long gNextFrameTick;
static unsigned long gFractionalTicks;
static Boolean gInitialized;

static unsigned long NextFrameInterval(void)
{
    unsigned long scaledDuration =
        gFrameDuration * kMacTicksPerSecond + gFractionalTicks;
    unsigned long interval = scaledDuration / LEGACY_UNITS_PER_SECOND;

    gFractionalTicks = scaledDuration % LEGACY_UNITS_PER_SECOND;
    return interval == 0 ? 1 : interval;
}

static Boolean DeadlineReached(unsigned long now, unsigned long deadline)
{
    return (long)(now - deadline) >= 0;
}

void MacTiming_Init(void)
{
    gFractionalTicks = 0;
    gNextFrameTick = TickCount();
    gInitialized = true;
}

OSErr MacTiming_SetFrameDuration(unsigned long legacyUnits)
{
    if (legacyUnits == 0 || legacyUnits > MAX_FRAME_UNITS) {
        return paramErr;
    }

    gFrameDuration = legacyUnits;
    MacTiming_Init();
    return noErr;
}

Boolean MacTiming_FrameReady(void)
{
    unsigned long now;

    if (!gInitialized) {
        MacTiming_Init();
    }

    now = TickCount();
    if (!DeadlineReached(now, gNextFrameTick)) {
        return false;
    }

    gNextFrameTick += NextFrameInterval();
    return true;
}

unsigned long MacTiming_TicksUntilFrame(void)
{
    unsigned long now;

    if (!gInitialized) {
        MacTiming_Init();
    }

    now = TickCount();
    if (DeadlineReached(now, gNextFrameTick)) {
        return 0;
    }
    return gNextFrameTick - now;
}
