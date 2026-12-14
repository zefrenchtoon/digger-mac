/*
 * Digger for Macintosh 68k
 * Fixed-rate keyboard movement and terrain excavation.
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
    kVerticalStep = 3,
    kLevelCellWidth = 20,
    kLevelCellHeight = 18,
    kLevelCellOriginX = 12,
    kLevelCellOriginY = 18,
    kHorizontalFieldMask = 0x001F,
    kVerticalFieldMask = 0x0FC0,
    kFieldTerrainFlag = 0x2000
};

static const unsigned short kDigBitMasks[12] = {
    0xFFFE, 0xFFFD, 0xFFFB, 0xFFF7, 0xFFEF, 0xFFDF,
    0xFFBF, 0xFF7F, 0xFEFF, 0xFDFF, 0xFBFF, 0xF7FF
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
static const DiggerLevelPack *gLevelPack;
static short gLevelIndex;
static unsigned short gTerrainField[DIGGER_LEVEL_CELLS];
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

static Boolean ExcavateTerrain(MacGameDirection direction)
{
    short cellX = (short)((gPlayerX - kLevelCellOriginX) /
                          kLevelCellWidth);
    short cellY = (short)((gPlayerY - kLevelCellOriginY) /
                          kLevelCellHeight);
    short segmentX = (short)(((gPlayerX - kLevelCellOriginX) %
                              kLevelCellWidth) / kHorizontalStep);
    short segmentY = (short)(((gPlayerY - kLevelCellOriginY) %
                              kLevelCellHeight) / kVerticalStep);
    short bitIndex;
    unsigned short directionMask;
    unsigned short index;
    unsigned short previous;

    switch (direction) {
    case kMacGameRight:
        cellX++;
        bitIndex = segmentX;
        directionMask = kHorizontalFieldMask;
        break;
    case kMacGameUp:
        segmentY--;
        if (segmentY < 0) {
            segmentY += 6;
            cellY--;
        }
        bitIndex = (short)(6 + segmentY);
        directionMask = kVerticalFieldMask;
        break;
    case kMacGameLeft:
        segmentX--;
        if (segmentX < 0) {
            segmentX += 5;
            cellX--;
        }
        bitIndex = segmentX;
        directionMask = kHorizontalFieldMask;
        break;
    case kMacGameDown:
        cellY++;
        bitIndex = (short)(6 + segmentY);
        directionMask = kVerticalFieldMask;
        break;
    default:
        return false;
    }

    if (cellX < 0 || cellX >= DIGGER_LEVEL_WIDTH ||
        cellY < 0 || cellY >= DIGGER_LEVEL_HEIGHT) {
        return false;
    }

    index = (unsigned short)(cellY * DIGGER_LEVEL_WIDTH + cellX);
    previous = gTerrainField[index];
    gTerrainField[index] &= kDigBitMasks[bitIndex];
    if ((gTerrainField[index] & directionMask) == 0) {
        gTerrainField[index] &= (unsigned short)~kFieldTerrainFlag;
    }
    return gTerrainField[index] != previous;
}

Boolean MacGame_IsActive(void)
{
    return gActive;
}

OSErr MacGame_Start(const DiggerLevelPack *pack, short levelIndex)
{
    OSErr error;

    MacGame_Stop();
    if (pack == NULL || levelIndex < 0 ||
        levelIndex >= pack->levelCount ||
        pack->levelCount > DIGGER_LEVEL_COUNT) {
        return paramErr;
    }
    gLevelPack = pack;
    gLevelIndex = levelIndex;
    error = MacLevelRenderer_InitField(
        pack->maps[levelIndex], gTerrainField);
    if (error == noErr) {
        error = MacLevelRenderer_Draw(
            pack, levelIndex, gTerrainField);
    }
    if (error != noErr) {
        gLevelPack = NULL;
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
    gLevelPack = NULL;
}

OSErr MacGame_Update(void)
{
    MacInputState input;
    MacGameDirection direction;
    short nextX = gPlayerX;
    short nextY = gPlayerY;
    Boolean terrainChanged = false;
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

    if (nextX != gPlayerX || nextY != gPlayerY) {
        terrainChanged = ExcavateTerrain(direction);
    }
    gPlayerX = nextX;
    gPlayerY = nextY;
    gPlayerSprite = SpriteForDirection(direction);
    if (terrainChanged) {
        error = MacLevelRenderer_Draw(
            gLevelPack, gLevelIndex, gTerrainField);
        if (error != noErr) {
            gUnderlayValid = false;
            return error;
        }
    } else {
        RestorePlayerUnderlay();
    }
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
