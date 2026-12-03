/*
 * Digger for Macintosh 68k
 * Opening of the external resource files.
 *
 * Files are looked up in the default directory, which the Finder sets to
 * the application folder at launch on both System 6 and System 7.
 * OpenRFPerm is used because it exists on every ROM from the Mac Plus on.
 */

#include "mac_resfiles.h"

#include "../../common/digger_resources.h"

#include <Files.h>
#include <Resources.h>
#include <TextUtils.h>
#include <string.h>

static ResFileInfo gResFiles[kResFileCount] = {
    { "\pDigger Sounds",         true,  -1, fnfErr, 0, "\p" },
    { "\pDigger B&W Graphics",   true,  -1, fnfErr, 0, "\p" },
    { "\pDigger Color Graphics", false, -1, fnfErr, 0, "\p" },
    { "\pDigger Levels",         true,  -1, fnfErr, 0, "\p" }
};

static void ReadIdentity(ResFileInfo *info)
{
    Handle h;

    info->formatVersion = 0;
    info->description[0] = 0;

    h = Get1Resource(DIGGER_RES_FORMAT_TYPE, DIGGER_RES_FORMAT_ID);
    if (h != NULL && GetHandleSize(h) >= 2) {
        info->formatVersion = *(short *)*h;
        ReleaseResource(h);
    }

    h = Get1Resource('STR ', DIGGER_RES_DESC_ID);
    if (h != NULL) {
        unsigned char len = (unsigned char)**h;
        BlockMoveData(*h, info->description, len + 1);
        ReleaseResource(h);
    }
}

static Boolean OpenOne(ResFileInfo *info, short vRefNum)
{
    short savedRes = CurResFile();

    info->refNum = OpenRFPerm(info->name, vRefNum, fsRdPerm);
    info->openError = (info->refNum == -1) ? ResError() : noErr;
    if (info->openError == noErr && info->refNum == -1) {
        info->openError = fnfErr;
    }

    if (info->refNum != -1) {
        UseResFile(info->refNum);
        ReadIdentity(info);
        UseResFile(savedRes);
        return info->formatVersion == DIGGER_RES_FORMAT_VERSION;
    }
    return false;
}

Boolean ResFiles_OpenAll(Boolean wantColor)
{
    short vRefNum = 0;
    Boolean allOk = true;
    int i;

    GetVol(NULL, &vRefNum);

    gResFiles[kResFileGraphicsColor].required = wantColor;

    for (i = 0; i < kResFileCount; i++) {
        Boolean ok = OpenOne(&gResFiles[i], vRefNum);
        if (!ok && gResFiles[i].required) {
            allOk = false;
        }
    }
    return allOk;
}

void ResFiles_CloseAll(void)
{
    int i;

    for (i = 0; i < kResFileCount; i++) {
        if (gResFiles[i].refNum != -1) {
            CloseResFile(gResFiles[i].refNum);
            gResFiles[i].refNum = -1;
        }
    }
}

const ResFileInfo *ResFiles_Get(ResFileId id)
{
    return &gResFiles[id];
}
