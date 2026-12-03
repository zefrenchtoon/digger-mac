/*
 * Digger for Macintosh 68k
 * Interactive sound-resource test window.
 */

#include "sound_test.h"

#include <Quickdraw.h>
#include <Sound.h>
#include <stdio.h>
#include <string.h>

#include "mac_resfiles.h"
#include "mac_sound.h"

enum {
    kSoundTestWidth = 400,
    kSoundTestHeight = 170,
    kSoundTestMargin = 12,
    kSoundTestLineHeight = 24,
    kSoundResourceBase = 128,
    kSoundEffectCount = 19,
    kMusicTrackCount = 4
};

static const char *gEffectNames[kSoundEffectCount] = {
    "Firing",
    "Explosion",
    "Emerald pickup",
    "Emerald pitch 1",
    "Emerald pitch 2",
    "Emerald pitch 3",
    "Emerald pitch 4",
    "Emerald pitch 5",
    "Emerald pitch 6",
    "Emerald pitch 7",
    "Emerald pitch 8",
    "Bag wobble",
    "Bag falling",
    "Bag breaking",
    "Gold",
    "Bonus",
    "Monster eaten",
    "Extra life",
    "Digger dying"
};

static const char *gMusicNames[kMusicTrackCount] = {
    "Bonus",
    "Background",
    "Death",
    "Level complete"
};

static WindowPtr gSoundTestWindow;
static short gEffectIndex;
static short gMusicIndex;

static void DrawCString(short x, short y, const char *text)
{
    Str255 pString;
    size_t length = strlen(text);

    if (length > 255) {
        length = 255;
    }
    pString[0] = (unsigned char)length;
    memcpy(pString + 1, text, length);
    MoveTo(x, y);
    DrawString(pString);
}

OSErr SoundTest_Open(short screenWidth, short screenHeight)
{
    Rect bounds;
    const ResFileInfo *sounds;
    short left;
    short top;
    OSErr error;

    if (gSoundTestWindow != NULL) {
        SelectWindow(gSoundTestWindow);
        return noErr;
    }

    sounds = ResFiles_Get(kResFileSounds);
    error = MacSound_Initialize(sounds->refNum);
    if (error != noErr) {
        return error;
    }

    left = (short)((screenWidth - kSoundTestWidth) / 2);
    top = (short)((screenHeight - kSoundTestHeight) / 2);
    SetRect(&bounds, left, top,
            left + kSoundTestWidth, top + kSoundTestHeight);
    gSoundTestWindow = NewWindow(
        NULL, &bounds, "\pDigger Sound Test", true, noGrowDocProc,
        (WindowPtr)-1, true, 0);
    if (gSoundTestWindow == NULL) {
        error = MacSound_Shutdown();
        if (error != noErr) {
            return error;
        }
        return memFullErr;
    }

    gEffectIndex = 0;
    gMusicIndex = 0;
    SetPort(gSoundTestWindow);
    SoundTest_Draw(gSoundTestWindow);
    return noErr;
}

Boolean SoundTest_HandleKey(const EventRecord *event, OSErr *error)
{
    unsigned char keyCode;
    unsigned char character;
    Boolean changed = true;

    if (gSoundTestWindow == NULL || FrontWindow() != gSoundTestWindow ||
        (event->modifiers & cmdKey) != 0) {
        return false;
    }

    *error = noErr;
    keyCode = (unsigned char)((event->message >> 8) & 0xFF);
    character = (unsigned char)(event->message & charCodeMask);
    switch (keyCode) {
    case 0x7B:
        gEffectIndex =
            (short)((gEffectIndex + kSoundEffectCount - 1) %
                    kSoundEffectCount);
        break;
    case 0x7C:
        gEffectIndex = (short)((gEffectIndex + 1) % kSoundEffectCount);
        break;
    case 0x7E:
        gMusicIndex =
            (short)((gMusicIndex + kMusicTrackCount - 1) % kMusicTrackCount);
        break;
    case 0x7D:
        gMusicIndex = (short)((gMusicIndex + 1) % kMusicTrackCount);
        break;
    default:
        changed = false;
        break;
    }

    if (!changed) {
        if (character == ' ') {
            *error = MacSound_PlayEffect(
                (short)(kSoundResourceBase + gEffectIndex));
        } else if (character == 'm' || character == 'M') {
            *error = MacSound_PlayMusic(
                (short)(kSoundResourceBase + gMusicIndex));
        } else if (character == 's' || character == 'S') {
            *error = MacSound_StopAll();
        } else {
            return false;
        }
    }

    SoundTest_Draw(gSoundTestWindow);
    return true;
}

WindowPtr SoundTest_GetWindow(void)
{
    return gSoundTestWindow;
}

void SoundTest_Draw(WindowPtr window)
{
    char text[128];

    if (window == NULL || window != gSoundTestWindow) {
        return;
    }
    SetPort(window);
    EraseRect(&window->portRect);
    DrawCString(kSoundTestMargin, 24, "Sound Test");

    sprintf(text, "Effect: %s", gEffectNames[gEffectIndex]);
    DrawCString(kSoundTestMargin,
                24 + kSoundTestLineHeight, text);
    sprintf(text, "Music: %s", gMusicNames[gMusicIndex]);
    DrawCString(kSoundTestMargin,
                24 + kSoundTestLineHeight * 2, text);
    DrawCString(kSoundTestMargin,
                24 + kSoundTestLineHeight * 3,
                "Left/Right: effect    Up/Down: music");
    DrawCString(kSoundTestMargin,
                24 + kSoundTestLineHeight * 4,
                "Space: play effect    M: play music    S: stop");
}

OSErr SoundTest_Close(WindowPtr window)
{
    OSErr error;

    if (window == NULL || window != gSoundTestWindow) {
        return noErr;
    }
    error = MacSound_StopAll();
    DisposeWindow(gSoundTestWindow);
    gSoundTestWindow = NULL;
    return error;
}
