/*
 * Digger for Macintosh 68k
 * Fixed-rate keyboard movement over a rendered level.
 */

#include "mac_game.h"

#include <Quickdraw.h>

#include "mac_input.h"
#include "mac_level_renderer.h"
#include "mac_sprites.h"
#include "mac_timing.h"
#include "mac_video.h"

enum {
    kDiggerSpriteRight = 23,
    kDiggerSpriteUp = 35,
    kDiggerSpriteLeft = 29,
    kDiggerSpriteDown = 41,
    kPlayerWidth1x = 16,
    kPlayerHeight1x = 15,
    kPlayerWidth15x = 24,
    kPlayerHeight15x = 23,
    kPlayerWidth2x = 32,
    kPlayerHeight2x = 30,
    kMaximumPlayerWidth = 32,
    kMaximumPlayerHeight = 30,
    kPlayerStartX = 152,
    kPlayerStartY = 180,
    kPlayerMinimumX = 12,
    kPlayerMaximumX = 292,
    kPlayerMinimumY = 18,
    kPlayerMaximumY = 180,
    kHorizontalStep = 4,
    kVerticalStep = 3
};

typedef enum MacGameDirection {
    kMacGameRight,
    kMacGameUp,
    kMacGameLeft,
    kMacGameDown
} MacGameDirection;

static Boolean gActive;
static Boolean gUnderlayValid;
static short gPlayerX;
static short gPlayerY;
static short gPlayerWidth;
static short gPlayerHeight;
static short gPlayerSprite;
static Rect gPlayerBounds;
static unsigned char gPlayerUnderlay[
    kMaximumPlayerWidth * kMaximumPlayerHeight];

static void SetPlayerDimensions(void)
{
    switch (MacVideo_GetScale()) {
    case kMacVideoScale15x:
        gPlayerWidth = kPlayerWidth15x;
        gPlayerHeight = kPlayerHeight15x;
        break;
    case kMacVideoScale2x:
        gPlayerWidth = kPlayerWidth2x;
        gPlayerHeight = kPlayerHeight2x;
        break;
    default:
        gPlayerWidth = kPlayerWidth1x;
        gPlayerHeight = kPlayerHeight1x;
        break;
    }
}

static void SetPlayerBounds(void)
{
    short numerator = 1;
    short denominator = 1;
    short left;
    short top;

    if (MacVideo_GetScale() == kMacVideoScale15x) {
        numerator = 3;
        denominator = 2;
    } else if (MacVideo_GetScale() == kMacVideoScale2x) {
        numerator = 2;
    }
    left = (short)((long)gPlayerX * numerator / denominator);
    top = (short)((long)gPlayerY * numerator / denominator);
    SetRect(&gPlayerBounds, left, top,
            (short)(left + gPlayerWidth),
            (short)(top + gPlayerHeight));
}

static void CapturePlayerUnderlay(void)
{
    unsigned char *pixels = MacVideo_GetPixels();
    short rowBytes = MacVideo_GetRowBytes();
    short x;
    short y;

    for (y = 0; y < gPlayerHeight; y++) {
        unsigned char *row =
            pixels + (gPlayerBounds.top + y) * rowBytes;

        for (x = 0; x < gPlayerWidth; x++) {
            short screenX = (short)(gPlayerBounds.left + x);
            unsigned char pixel;

            if (MacVideo_IsColor()) {
                pixel = row[screenX];
            } else {
                pixel = (row[screenX >> 3] &
                         (0x80 >> (screenX & 7))) != 0;
            }
            gPlayerUnderlay[y * gPlayerWidth + x] = pixel;
        }
    }
    gUnderlayValid = true;
}

static void RestorePlayerUnderlay(void)
{
    unsigned char *pixels = MacVideo_GetPixels();
    short rowBytes = MacVideo_GetRowBytes();
    short x;
    short y;

    if (!gUnderlayValid) {
        return;
    }

    for (y = 0; y < gPlayerHeight; y++) {
        unsigned char *row =
            pixels + (gPlayerBounds.top + y) * rowBytes;

        for (x = 0; x < gPlayerWidth; x++) {
            short screenX = (short)(gPlayerBounds.left + x);
            unsigned char pixel =
                gPlayerUnderlay[y * gPlayerWidth + x];

            if (MacVideo_IsColor()) {
                row[screenX] = pixel;
            } else {
                unsigned char bit = (unsigned char)(0x80 >> (screenX & 7));
                unsigned char *byte = &row[screenX >> 3];

                if (pixel) {
                    *byte |= bit;
                } else {
                    *byte &= (unsigned char)~bit;
                }
            }
        }
    }
    MacVideo_InvalidateRect(&gPlayerBounds);
}

static short SpriteForDirection(MacGameDirection direction)
{
    switch (direction) {
    case kMacGameUp:
        return kDiggerSpriteUp;
    case kMacGameLeft:
        return kDiggerSpriteLeft;
    case kMacGameDown:
        return kDiggerSpriteDown;
    default:
        return kDiggerSpriteRight;
    }
}

static Boolean ReadDirection(const MacInputState *input,
                             MacGameDirection *direction)
{
    if (input->controls[kMacInputPlayer1Right]) {
        *direction = kMacGameRight;
    } else if (input->controls[kMacInputPlayer1Up]) {
        *direction = kMacGameUp;
    } else if (input->controls[kMacInputPlayer1Left]) {
        *direction = kMacGameLeft;
    } else if (input->controls[kMacInputPlayer1Down]) {
        *direction = kMacGameDown;
    } else {
        return false;
    }
    return true;
}

Boolean MacGame_IsActive(void)
{
    return gActive;
}

OSErr MacGame_Start(const DiggerLevelPack *pack, short levelIndex)
{
    OSErr error;

    MacGame_Stop();
    error = MacLevelRenderer_Draw(pack, levelIndex);
    if (error != noErr) {
        return error;
    }

    gPlayerX = kPlayerStartX;
    gPlayerY = kPlayerStartY;
    gPlayerSprite = kDiggerSpriteRight;
    SetPlayerDimensions();
    SetPlayerBounds();
    CapturePlayerUnderlay();
    error = MacSprites_Draw(gPlayerSprite, gPlayerX, gPlayerY);
    if (error != noErr) {
        gUnderlayValid = false;
        return error;
    }
    MacVideo_Present();
    MacTiming_Init();
    gActive = true;
    return noErr;
}

void MacGame_Stop(void)
{
    gActive = false;
    gUnderlayValid = false;
}

OSErr MacGame_Update(void)
{
    MacInputState input;
    MacGameDirection direction;
    short nextX = gPlayerX;
    short nextY = gPlayerY;
    OSErr error;

    if (!gActive) {
        return paramErr;
    }
    error = MacInput_Poll(&input);
    if (error != noErr) {
        return error;
    }
    if (!ReadDirection(&input, &direction)) {
        return noErr;
    }

    switch (direction) {
    case kMacGameRight:
        nextX = (short)(nextX + kHorizontalStep);
        break;
    case kMacGameUp:
        nextY = (short)(nextY - kVerticalStep);
        break;
    case kMacGameLeft:
        nextX = (short)(nextX - kHorizontalStep);
        break;
    case kMacGameDown:
        nextY = (short)(nextY + kVerticalStep);
        break;
    }

    if (nextX < kPlayerMinimumX || nextX > kPlayerMaximumX ||
        nextY < kPlayerMinimumY || nextY > kPlayerMaximumY) {
        nextX = gPlayerX;
        nextY = gPlayerY;
    }
    if (nextX == gPlayerX && nextY == gPlayerY &&
        SpriteForDirection(direction) == gPlayerSprite) {
        return noErr;
    }

    RestorePlayerUnderlay();
    gPlayerX = nextX;
    gPlayerY = nextY;
    gPlayerSprite = SpriteForDirection(direction);
    SetPlayerBounds();
    CapturePlayerUnderlay();
    error = MacSprites_Draw(gPlayerSprite, gPlayerX, gPlayerY);
    if (error != noErr) {
        gUnderlayValid = false;
        return error;
    }
    MacVideo_Present();
    return noErr;
}
