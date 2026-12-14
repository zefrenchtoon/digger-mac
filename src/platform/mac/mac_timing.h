/*
 * Digger for Macintosh 68k
 * Fixed-rate frame scheduling using the Macintosh tick clock.
 */

#ifndef DIGGER_MAC_TIMING_H
#define DIGGER_MAC_TIMING_H

#include <Types.h>

#define MAC_TIMING_DEFAULT_FRAME_UNITS 80000UL

void MacTiming_Init(void);
OSErr MacTiming_SetFrameDuration(unsigned long legacyUnits);
Boolean MacTiming_FrameReady(void);
unsigned long MacTiming_TicksUntilFrame(void);

#endif
