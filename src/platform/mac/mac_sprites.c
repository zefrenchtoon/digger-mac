/*
 * Digger for Macintosh 68k
 * Draw masked, pre-scaled sprite resources into the offscreen video buffer.
 */

#include "mac_sprites.h"

#include <Memory.h>
#include <Resources.h>

#include "../../common/digger_resources.h"
#include "mac_video.h"

enum {
    kSpriteResourceBase = 128,
    kSpriteCount = 107,
    kSpriteHeaderSize = 16,
    kSpriteHasPixels = 0x0001,
    kSpriteHasMask = 0x0002,
    kMaskTransparency = 0x0004,
    kMaskShape = 0x0008,
    kPixelFormat1Bpp = 1,
    kPixelFormatIndexed8 = 2,
    kMaximumSpriteDimension = 128
};

static short gGraphicsRefNum = -1;

static unsigned short ReadBE16(const unsigned char *data)
{
    return (unsigned short)(((unsigned short)data[0] << 8) | data[1]);
}

static Boolean GetPackedBit(const unsigned char *data,
                            unsigned short stride,
                            unsigned short x,
                            unsigned short y)
{
    return (data[y * stride + x / 8] & (0x80 >> (x % 8))) != 0;
}

static OSErr DrawResource(short spriteIndex, short logicalX, short logicalY)
{
    short savedRefNum = CurResFile();
    short scaleVariant = MacVideo_GetScale() == kMacVideoScale1x ? 0 : 1;
    short resourceId = (short)(kSpriteResourceBase +
                               spriteIndex * 2 + scaleVariant);
    Handle sprite;
    const unsigned char *data;
    const unsigned char *pixels;
    const unsigned char *mask;
    unsigned long pixelBytes;
    unsigned long maskBytes;
    unsigned long expectedSize;
    Size resourceSize;
    unsigned short width;
    unsigned short height;
    unsigned short pixelFormat;
    unsigned short flags;
    unsigned short pixelStride;
    unsigned short maskStride;
    short scaleNumerator;
    short scaleDenominator;
    long destX;
    long destY;
    short clipLeft;
    short clipTop;
    short clipRight;
    short clipBottom;
    short x;
    short y;
    Rect dirtyRect;
    unsigned char *destination;
    OSErr error = noErr;

    UseResFile(gGraphicsRefNum);
    sprite = Get1Resource('DSPR', resourceId);
    if (sprite == NULL) {
        error = ResError();
        UseResFile(savedRefNum);
        return error == noErr ? resNotFound : error;
    }

    HLock(sprite);
    data = (const unsigned char *)*sprite;
    resourceSize = GetHandleSize(sprite);
    if (resourceSize < kSpriteHeaderSize ||
        ReadBE16(data) != DIGGER_RES_FORMAT_VERSION ||
        ReadBE16(data + 2) != (unsigned short)spriteIndex) {
        error = badFormat;
        goto cleanup;
    }

    width = ReadBE16(data + 8);
    height = ReadBE16(data + 10);
    pixelFormat = ReadBE16(data + 12);
    flags = ReadBE16(data + 14);
    if (width == 0 || height == 0 ||
        width > kMaximumSpriteDimension ||
        height > kMaximumSpriteDimension ||
        (flags & ~(kSpriteHasPixels | kSpriteHasMask |
                   kMaskTransparency | kMaskShape)) != 0 ||
        (!(flags & kSpriteHasPixels) &&
         (!(flags & kSpriteHasMask) || !(flags & kMaskShape))) ||
        ((flags & (kMaskTransparency | kMaskShape)) &&
         !(flags & kSpriteHasMask)) ||
        ((flags & kSpriteHasMask) &&
         (flags & (kMaskTransparency | kMaskShape)) != kMaskTransparency &&
         (flags & (kMaskTransparency | kMaskShape)) != kMaskShape)) {
        error = badFormat;
        goto cleanup;
    }

    if ((MacVideo_IsColor() && pixelFormat != kPixelFormatIndexed8) ||
        (!MacVideo_IsColor() && pixelFormat != kPixelFormat1Bpp)) {
        error = badFormat;
        goto cleanup;
    }

    pixelStride = (unsigned short)((width + 7) / 8);
    maskStride = pixelStride;
    pixelBytes = (flags & kSpriteHasPixels) ?
        (pixelFormat == kPixelFormat1Bpp ?
         (unsigned long)pixelStride * height :
         (unsigned long)width * height) : 0;
    maskBytes = (flags & kSpriteHasMask) ?
        (unsigned long)maskStride * height : 0;
    expectedSize = kSpriteHeaderSize + pixelBytes + maskBytes;
    if (expectedSize != (unsigned long)resourceSize) {
        error = badFormat;
        goto cleanup;
    }

    pixels = data + kSpriteHeaderSize;
    mask = pixels + pixelBytes;
    if (pixelFormat == kPixelFormatIndexed8) {
        unsigned long i;

        for (i = 0; i < pixelBytes; i++) {
            if (pixels[i] >= 16) {
                error = badFormat;
                goto cleanup;
            }
        }
    }

    if (MacVideo_GetScale() == kMacVideoScale15x) {
        scaleNumerator = 3;
        scaleDenominator = 2;
    } else if (MacVideo_GetScale() == kMacVideoScale2x) {
        scaleNumerator = 2;
        scaleDenominator = 1;
    } else {
        scaleNumerator = 1;
        scaleDenominator = 1;
    }
    destX = (long)logicalX * scaleNumerator / scaleDenominator;
    destY = (long)logicalY * scaleNumerator / scaleDenominator;
    if (destX + width <= 0 || destY + height <= 0 ||
        destX >= MacVideo_GetWidth() ||
        destY >= MacVideo_GetHeight()) {
        goto cleanup;
    }
    clipLeft = (short)(destX < 0 ? 0 : destX);
    clipTop = (short)(destY < 0 ? 0 : destY);
    clipRight = (short)(destX + width > MacVideo_GetWidth() ?
                        MacVideo_GetWidth() : destX + width);
    clipBottom = (short)(destY + height > MacVideo_GetHeight() ?
                         MacVideo_GetHeight() : destY + height);

    destination = MacVideo_GetPixels();
    if (destination == NULL) {
        error = paramErr;
        goto cleanup;
    }

    for (y = clipTop; y < clipBottom; y++) {
        unsigned short sourceY = (unsigned short)((long)y - destY);
        unsigned char *destinationRow =
            destination + y * MacVideo_GetRowBytes();

        for (x = clipLeft; x < clipRight; x++) {
            unsigned short sourceX = (unsigned short)((long)x - destX);

            if ((flags & kSpriteHasMask) &&
                GetPackedBit(mask, maskStride, sourceX, sourceY)) {
                continue;
            }

            if (pixelFormat == kPixelFormatIndexed8) {
                destinationRow[x] = (flags & kSpriteHasPixels) ?
                    pixels[sourceY * width + sourceX] : 0;
            } else {
                unsigned char pixelMask = (unsigned char)(0x80 >> (x & 7));
                unsigned char *destinationByte = &destinationRow[x >> 3];
                Boolean pixelOn = !(flags & kSpriteHasPixels) ||
                    GetPackedBit(pixels, pixelStride, sourceX, sourceY);

                if (pixelOn) {
                    *destinationByte |= pixelMask;
                } else {
                    *destinationByte &= (unsigned char)~pixelMask;
                }
            }
        }
    }

    SetRect(&dirtyRect, clipLeft, clipTop, clipRight, clipBottom);
    MacVideo_InvalidateRect(&dirtyRect);

cleanup:
    HUnlock(sprite);
    ReleaseResource(sprite);
    UseResFile(savedRefNum);
    return error;
}

OSErr MacSprites_Init(short graphicsRefNum)
{
    if (graphicsRefNum == -1) {
        return paramErr;
    }
    gGraphicsRefNum = graphicsRefNum;
    return noErr;
}

void MacSprites_Close(void)
{
    gGraphicsRefNum = -1;
}

OSErr MacSprites_Draw(short spriteIndex, short x, short y)
{
    if (gGraphicsRefNum == -1 || MacVideo_GetPixels() == NULL ||
        spriteIndex < 0 || spriteIndex >= kSpriteCount) {
        return paramErr;
    }
    return DrawResource(spriteIndex, x, y);
}
