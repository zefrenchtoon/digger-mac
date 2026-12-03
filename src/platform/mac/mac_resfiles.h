/*
 * Digger for Macintosh 68k
 * Opening of the external resource files stored next to the application.
 */

#ifndef MAC_RESFILES_H
#define MAC_RESFILES_H

#include <Types.h>

typedef enum ResFileId {
    kResFileSounds = 0,
    kResFileGraphicsBW,
    kResFileGraphicsColor,
    kResFileLevels,
    kResFileCount
} ResFileId;

typedef struct ResFileInfo {
    const unsigned char *name;   /* Pascal string, Finder file name */
    Boolean required;            /* false: may be absent on some machines */
    short   refNum;              /* -1 when not open */
    OSErr   openError;
    short   formatVersion;       /* value of 'DFMT' 128, 0 if missing */
    Str255  description;         /* 'STR ' 128, empty if missing */
} ResFileInfo;

/*
 * Opens every resource file from the application folder. The colour
 * graphics file is required only when wantColor is true. Returns true
 * when every required file is open with a compatible format version.
 */
Boolean ResFiles_OpenAll(Boolean wantColor);

void ResFiles_CloseAll(void);

const ResFileInfo *ResFiles_Get(ResFileId id);

#endif
