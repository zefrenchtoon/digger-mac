/*
 * Digger for Macintosh 68k
 * Loading and validation of the external level resource pack.
 */

#include "mac_levels.h"

#include <Memory.h>
#include <Resources.h>
#include <string.h>

enum {
    kLevelIndexResourceID = 128,
    kLevelIndexHeaderSize = 6,
    kLevelIndexSize = kLevelIndexHeaderSize + DIGGER_LEVEL_COUNT * 2
};

static unsigned short ReadBE16(const unsigned char *data)
{
    return (unsigned short)(((unsigned short)data[0] << 8) | data[1]);
}

static OSErr GetResourceFromFile(short refNum, OSType type, short resourceId,
                                 Handle *resource)
{
    short savedRefNum = CurResFile();
    OSErr error;

    *resource = NULL;
    UseResFile(refNum);
    *resource = Get1Resource(type, resourceId);
    error = (*resource == NULL) ? ResError() : noErr;
    UseResFile(savedRefNum);

    if (*resource == NULL) {
        return (error == noErr) ? resNotFound : error;
    }
    HLock(*resource);
    return noErr;
}

static void ReleaseResourceHandle(Handle *resource)
{
    if (*resource != NULL) {
        HUnlock(*resource);
        ReleaseResource(*resource);
        *resource = NULL;
    }
}

static Boolean IsValidCell(unsigned char cell)
{
    return cell == ' ' || cell == 'S' || cell == 'B' ||
           cell == 'H' || cell == 'V' || cell == 'C';
}

OSErr MacLevels_Load(short levelsRefNum, DiggerLevelPack *pack)
{
    DiggerLevelPack loaded;
    unsigned short resourceIds[DIGGER_LEVEL_COUNT];
    Handle indexResource = NULL;
    const unsigned char *indexData;
    OSErr error;
    int levelIndex;

    if (pack == NULL) {
        return paramErr;
    }
    if (levelsRefNum == -1) {
        return fnfErr;
    }

    error = GetResourceFromFile(levelsRefNum, 'DIDX', kLevelIndexResourceID,
                                &indexResource);
    if (error != noErr) {
        return error;
    }

    if (GetHandleSize(indexResource) != kLevelIndexSize) {
        error = badFormat;
    } else {
        indexData = (const unsigned char *)*indexResource;
        loaded.version = ReadBE16(indexData);
        loaded.levelCount = ReadBE16(indexData + 2);
        loaded.bonusScore = ReadBE16(indexData + 4);
        error = (loaded.version == DIGGER_LEVEL_PACK_VERSION &&
                 loaded.levelCount == DIGGER_LEVEL_COUNT) ?
                noErr : badFormat;
        for (levelIndex = 0;
             error == noErr && levelIndex < DIGGER_LEVEL_COUNT;
             levelIndex++) {
            unsigned short resourceId =
                ReadBE16(indexData + kLevelIndexHeaderSize +
                         levelIndex * 2);
            int previousIndex;

            if (resourceId == 0 || resourceId > 0x7FFF) {
                error = badFormat;
                break;
            }
            for (previousIndex = 0; previousIndex < levelIndex;
                 previousIndex++) {
                if (resourceIds[previousIndex] == resourceId) {
                    error = badFormat;
                    break;
                }
            }
            resourceIds[levelIndex] = resourceId;
        }
    }
    ReleaseResourceHandle(&indexResource);
    if (error != noErr) {
        return error;
    }

    for (levelIndex = 0; levelIndex < DIGGER_LEVEL_COUNT; levelIndex++) {
        Handle levelResource = NULL;
        const unsigned char *levelData;
        int cellIndex;

        error = GetResourceFromFile(levelsRefNum, 'DLEV',
                                    (short)resourceIds[levelIndex],
                                    &levelResource);
        if (error != noErr) {
            return error;
        }
        if (GetHandleSize(levelResource) != DIGGER_LEVEL_CELLS) {
            error = badFormat;
        } else {
            levelData = (const unsigned char *)*levelResource;
            for (cellIndex = 0; cellIndex < DIGGER_LEVEL_CELLS; cellIndex++) {
                if (!IsValidCell(levelData[cellIndex])) {
                    error = badFormat;
                    break;
                }
            }
            if (error == noErr) {
                memcpy(loaded.maps[levelIndex], levelData,
                       DIGGER_LEVEL_CELLS);
            }
        }
        ReleaseResourceHandle(&levelResource);
        if (error != noErr) {
            return error;
        }
    }

    *pack = loaded;
    return noErr;
}
