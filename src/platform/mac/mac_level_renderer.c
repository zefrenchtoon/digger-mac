/*
 * Digger for Macintosh 68k
 * Draw a level's repeating background and terrain masks.
 */

#include "mac_level_renderer.h"

#include <Quickdraw.h>

#include "../../common/level_pack.h"
#include "mac_sprites.h"
#include "mac_video.h"

enum {
    kFirstBackgroundSprite = 87,
    kFirstRightBlobSprite = 80,
    kLeftBlobSprite = 81,
    kTopBlobSprite = 82,
    kBottomBlobSprite = 83,
    kEmeraldSprite = 0,
    kBagSprite = 1,
    kStartingDiggerSprite = 23,
    kLogicalWidth = 320,
    kLogicalHeight = 200,
    kBackgroundTop = 14,
    kBackgroundTileWidth = 20,
    kBackgroundTileHeight = 4,
    kCellWidth = 20,
    kCellHeight = 18,
    kStartingDiggerCellX = 7,
    kStartingDiggerCellY = 9
};

static unsigned short FieldValue(unsigned char cell)
{
    unsigned short value = 0xFFFF;

    if (cell == 'S' || cell == 'V') {
        value &= 0xD03F;
    }
    if (cell == 'S' || cell == 'H') {
        value &= 0xDFE0;
    }
    return value;
}

static OSErr DrawRightBlob(short x, short y)
{
    return MacSprites_Draw(kFirstRightBlobSprite, x + 16, y - 1);
}

static OSErr DrawLeftBlob(short x, short y)
{
    return MacSprites_Draw(kLeftBlobSprite, x - 8, y - 1);
}

static OSErr DrawTopBlob(short x, short y)
{
    return MacSprites_Draw(kTopBlobSprite, x - 4, y - 6);
}

static OSErr DrawBottomBlob(short x, short y)
{
    return MacSprites_Draw(kBottomBlobSprite, x - 4, y + 15);
}

static OSErr DrawField(const unsigned char *map)
{
    unsigned short field[DIGGER_LEVEL_CELLS];
    short x;
    short y;

    for (x = 0; x < DIGGER_LEVEL_WIDTH; x++) {
        for (y = 0; y < DIGGER_LEVEL_HEIGHT; y++) {
            unsigned short index =
                (unsigned short)(y * DIGGER_LEVEL_WIDTH + x);

            field[index] = FieldValue(map[index]);
        }
    }

    for (x = 0; x < DIGGER_LEVEL_WIDTH; x++) {
        for (y = 0; y < DIGGER_LEVEL_HEIGHT; y++) {
            unsigned short index =
                (unsigned short)(y * DIGGER_LEVEL_WIDTH + x);
            unsigned short value = field[index];
            short pixelX;
            short pixelY;
            short i;
            OSErr error;

            if (value & 0x2000) {
                continue;
            }

            pixelX = (short)(x * kCellWidth + 12);
            pixelY = (short)(y * kCellHeight + 18);
            if ((value & 0x0FC0) != 0x0FC0) {
                value &= 0xD03F;
                for (i = 15; i >= 3; i -= 3) {
                    error = DrawBottomBlob(pixelX, (short)(pixelY - i));
                    if (error != noErr) {
                        return error;
                    }
                }
                error = DrawTopBlob(pixelX, (short)(pixelY + 3));
                if (error != noErr) {
                    return error;
                }
            }
            if ((value & 0x001F) != 0x001F) {
                value &= 0xDFE0;
                for (i = 16; i >= 4; i -= 4) {
                    error = DrawRightBlob((short)(pixelX - i), pixelY);
                    if (error != noErr) {
                        return error;
                    }
                }
                error = DrawLeftBlob((short)(pixelX + 4), pixelY);
                if (error != noErr) {
                    return error;
                }
            }
            if (x < DIGGER_LEVEL_WIDTH - 1 &&
                (field[index + 1] & 0x0FDF) != 0x0FDF) {
                error = DrawRightBlob(pixelX, pixelY);
                if (error != noErr) {
                    return error;
                }
            }
            if (y < DIGGER_LEVEL_HEIGHT - 1 &&
                (field[index + DIGGER_LEVEL_WIDTH] & 0x0FDF) != 0x0FDF) {
                error = DrawBottomBlob(pixelX, pixelY);
                if (error != noErr) {
                    return error;
                }
            }
            field[index] = value;
        }
    }
    return noErr;
}

static OSErr DrawMapObjects(const unsigned char *map)
{
    short x;
    short y;

    for (x = 0; x < DIGGER_LEVEL_WIDTH; x++) {
        for (y = 0; y < DIGGER_LEVEL_HEIGHT; y++) {
            unsigned short index =
                (unsigned short)(y * DIGGER_LEVEL_WIDTH + x);
            short pixelX = (short)(x * kCellWidth + 12);
            short pixelY = (short)(y * kCellHeight + 18);
            OSErr error;

            if (map[index] == 'B') {
                error = MacSprites_Draw(kBagSprite, pixelX, pixelY);
                if (error != noErr) {
                    return error;
                }
            } else if (map[index] == 'C') {
                error = MacSprites_Draw(kEmeraldSprite, pixelX,
                                        (short)(pixelY + 3));
                if (error != noErr) {
                    return error;
                }
            }
        }
    }

    return MacSprites_Draw(
        kStartingDiggerSprite,
        (short)(kStartingDiggerCellX * kCellWidth + 12),
        (short)(kStartingDiggerCellY * kCellHeight + 18));
}

OSErr MacLevelRenderer_Draw(const DiggerLevelPack *pack, short levelIndex)
{
    Rect bounds;
    short x;
    short y;
    OSErr error;

    if (pack == NULL || levelIndex < 0 ||
        levelIndex >= pack->levelCount ||
        pack->levelCount > DIGGER_LEVEL_COUNT ||
        MacVideo_GetPixels() == NULL) {
        return paramErr;
    }

    SetRect(&bounds, 0, 0, MacVideo_GetWidth(), MacVideo_GetHeight());
    MacVideo_FillRect(&bounds, MacVideo_IsColor() ? 0 : 1);

    for (y = kBackgroundTop; y < kLogicalHeight;
         y += kBackgroundTileHeight) {
        for (x = 0; x < kLogicalWidth; x += kBackgroundTileWidth) {
            error = MacSprites_Draw(
                (short)(kFirstBackgroundSprite + levelIndex), x, y);
            if (error != noErr) {
                return error;
            }
        }
    }

    error = DrawField(pack->maps[levelIndex]);
    if (error != noErr) {
        return error;
    }
    return DrawMapObjects(pack->maps[levelIndex]);
}
