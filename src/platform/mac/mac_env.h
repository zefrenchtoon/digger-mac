/*
 * Digger for Macintosh 68k
 * Host machine detection (CPU, System version, QuickDraw flavour, screen).
 */

#ifndef MAC_ENV_H
#define MAC_ENV_H

#include <Types.h>

typedef struct MacEnv {
    short   machineType;     /* SysEnvirons machine type (env*) */
    short   systemVersion;   /* BCD, e.g. 0x0605 for System 6.0.5 */
    short   processor;       /* SysEnvirons processor code (env68000...) */
    Boolean hasColorQD;      /* Color QuickDraw present */
    Boolean hasQDExtensions; /* NewGWorld and related QuickDraw calls */
    Boolean hasWaitNextEvent;
    Boolean hasGestalt;
    short   screenWidth;     /* main screen size in pixels */
    short   screenHeight;
    short   screenDepth;     /* bits per pixel of the main screen */
} MacEnv;

/* Fills env with the characteristics of the running machine. */
void MacEnv_Detect(MacEnv *env);

/* Returns a static C string such as "68000" or "68030". */
const char *MacEnv_ProcessorName(const MacEnv *env);

/* True when the colour graphics file should be preferred. */
Boolean MacEnv_WantsColor(const MacEnv *env);

#endif
