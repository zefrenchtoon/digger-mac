/*
 * Digger for Macintosh 68k
 * Diagnostic viewer for the external sprite resources.
 */

#include "sprite_viewer.h"

#include <Quickdraw.h>
#include <Memory.h>
#include <Resources.h>
#include <stdio.h>
#include <string.h>

#include "../../common/digger_resources.h"
#include "mac_resfiles.h"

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
    kViewerWidth = 360,
    kViewerHeight = 220,
    kViewerImageTop = 60
};

static WindowPtr gViewerWindow;
static short gGraphicsRefNum = -1;
static short gSpriteIndex;
static short gScaleVariant = 1;
static Boolean gUseColor;

static unsigned short ReadBE16(const unsigned char *data)
{
    return (unsigned short)(((unsigned short)data[0] << 8) | data[1]);
}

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

static Boolean ReadColorTable(RGBColor colors[16])
{
    Handle table = Get1Resource('clut', 128);
    const unsigned char *data;
    short resourceIndex;
    short count;
    short i;
    Boolean seen[16];

    if (table == NULL) {
        return false;
    }

    HLock(table);
    data = (const unsigned char *)*table;
    if (GetHandleSize(table) < 136) {
        HUnlock(table);
        ReleaseResource(table);
        return false;
    }

    count = (short)(ReadBE16(data + 6) + 1);
    if (count != 16) {
        HUnlock(table);
        ReleaseResource(table);
        return false;
    }

    for (i = 0; i < 16; i++) {
        seen[i] = false;
    }
    for (i = 0; i < count; i++) {
        const unsigned char *entry = data + 8 + i * 8;

        resourceIndex = (short)ReadBE16(entry);
        if (resourceIndex < 0 || resourceIndex >= 16 || seen[resourceIndex]) {
            HUnlock(table);
            ReleaseResource(table);
            return false;
        }
        seen[resourceIndex] = true;
        colors[resourceIndex].red = ReadBE16(entry + 2);
        colors[resourceIndex].green = ReadBE16(entry + 4);
        colors[resourceIndex].blue = ReadBE16(entry + 6);
    }

    HUnlock(table);
    ReleaseResource(table);
    return true;
}

static Boolean GetMaskBit(
    const unsigned char *mask,
    unsigned short stride,
    unsigned short x,
    unsigned short y)
{
    return (mask[y * stride + x / 8] & (0x80 >> (x % 8))) != 0;
}

static void DrawResourceError(const char *message)
{
    DrawCString(12, 72, message);
}

static void DrawSpriteResource(void)
{
    short savedRefNum = CurResFile();
    short resourceId = (short)(kSpriteResourceBase +
                               gSpriteIndex * 2 + gScaleVariant);
    Handle sprite;
    const unsigned char *data;
    const unsigned char *pixels;
    const unsigned char *mask;
    Size resourceSize;
    unsigned short index;
    unsigned short width;
    unsigned short height;
    unsigned short pixelFormat;
    unsigned short flags;
    unsigned short pixelStride;
    unsigned short maskStride;
    unsigned long pixelBytes = 0;
    unsigned long maskBytes = 0;
    unsigned long requiredSize;
    unsigned short x;
    unsigned short y;
    short imageLeft;
    short imageTop;
    RGBColor palette[16];
    RGBColor black = { 0, 0, 0 };
    Str255 resourceName;
    short actualId;
    ResType actualType;

    UseResFile(gGraphicsRefNum);
    sprite = Get1Resource('DSPR', resourceId);
    if (sprite == NULL) {
        UseResFile(savedRefNum);
        DrawResourceError("Sprite resource is unavailable.");
        return;
    }

    HLock(sprite);
    data = (const unsigned char *)*sprite;
    resourceSize = GetHandleSize(sprite);
    if (resourceSize < kSpriteHeaderSize ||
        ReadBE16(data) != DIGGER_RES_FORMAT_VERSION) {
        HUnlock(sprite);
        ReleaseResource(sprite);
        UseResFile(savedRefNum);
        DrawResourceError("Sprite resource has an invalid header.");
        return;
    }

    index = ReadBE16(data + 2);
    width = ReadBE16(data + 8);
    height = ReadBE16(data + 10);
    pixelFormat = ReadBE16(data + 12);
    flags = ReadBE16(data + 14);
    if (index != gSpriteIndex || width == 0 || height == 0 ||
        width > 64 || height > 64 ||
        (flags & ~(kSpriteHasPixels | kSpriteHasMask |
                   kMaskTransparency | kMaskShape)) != 0) {
        HUnlock(sprite);
        ReleaseResource(sprite);
        UseResFile(savedRefNum);
        DrawResourceError("Sprite resource metadata is invalid.");
        return;
    }

    pixelStride = (unsigned short)((width + 7) / 8);
    maskStride = pixelStride;
    if (flags & kSpriteHasPixels) {
        if (pixelFormat == kPixelFormat1Bpp) {
            pixelBytes = (unsigned long)pixelStride * height;
        } else if (pixelFormat == kPixelFormatIndexed8) {
            pixelBytes = (unsigned long)width * height;
        } else {
            pixelBytes = 0xFFFFFFFFUL;
        }
    }
    if (flags & kSpriteHasMask) {
        if ((flags & (kMaskTransparency | kMaskShape)) !=
            kMaskTransparency &&
            (flags & (kMaskTransparency | kMaskShape)) != kMaskShape) {
            pixelBytes = 0xFFFFFFFFUL;
        }
        maskBytes = (unsigned long)maskStride * height;
    } else if (flags & (kMaskTransparency | kMaskShape)) {
        pixelBytes = 0xFFFFFFFFUL;
    }
    requiredSize = kSpriteHeaderSize + pixelBytes + maskBytes;
    if (pixelBytes == 0xFFFFFFFFUL ||
        requiredSize != (unsigned long)resourceSize) {
        HUnlock(sprite);
        ReleaseResource(sprite);
        UseResFile(savedRefNum);
        DrawResourceError("Sprite resource payload is truncated.");
        return;
    }

    pixels = data + kSpriteHeaderSize;
    mask = pixels + pixelBytes;
    if (gUseColor && !ReadColorTable(palette)) {
        HUnlock(sprite);
        ReleaseResource(sprite);
        UseResFile(savedRefNum);
        DrawResourceError("Color table resource is unavailable.");
        return;
    }

    GetResInfo(sprite, &actualId, &actualType, resourceName);
    if (gUseColor && pixelFormat != kPixelFormatIndexed8) {
        HUnlock(sprite);
        ReleaseResource(sprite);
        UseResFile(savedRefNum);
        DrawResourceError("Color sprite has an unsupported pixel format.");
        return;
    }
    if (!gUseColor && pixelFormat != kPixelFormat1Bpp) {
        HUnlock(sprite);
        ReleaseResource(sprite);
        UseResFile(savedRefNum);
        DrawResourceError("B&W sprite has an unsupported pixel format.");
        return;
    }
    if (gUseColor && (flags & kSpriteHasPixels)) {
        unsigned long byteIndex;

        for (byteIndex = 0; byteIndex < pixelBytes; byteIndex++) {
            if (pixels[byteIndex] >= 16) {
                HUnlock(sprite);
                ReleaseResource(sprite);
                UseResFile(savedRefNum);
                DrawResourceError("Color sprite has an invalid palette index.");
                return;
            }
        }
    }

    MoveTo(12, 32);
    DrawString(resourceName);

    imageLeft = (short)((gViewerWindow->portRect.right - width) / 2);
    imageTop = (short)(kViewerImageTop +
                       (gViewerWindow->portRect.bottom - kViewerImageTop -
                        height) / 2);
    ForeColor(blackColor);

    for (y = 0; y < height; y++) {
        for (x = 0; x < width; x++) {
            Boolean drawPixel = false;
            RGBColor color = black;

            if (flags & kSpriteHasPixels) {
                if (pixelFormat == kPixelFormat1Bpp) {
                    unsigned char value =
                        pixels[y * pixelStride + x / 8] & (0x80 >> (x % 8));
                    drawPixel = value != 0;
                } else {
                    unsigned char colorIndex = pixels[y * width + x];
                    color = palette[colorIndex];
                    drawPixel = true;
                }
                if (drawPixel && (flags & kSpriteHasMask) &&
                    (flags & kMaskTransparency) &&
                    GetMaskBit(mask, maskStride, x, y)) {
                    drawPixel = false;
                }
            } else if (flags & kSpriteHasMask) {
                Boolean maskBit = GetMaskBit(mask, maskStride, x, y);
                drawPixel = (flags & kMaskShape) ? maskBit : !maskBit;
            }

            if (drawPixel) {
                if (gUseColor) {
                    SetCPixel(imageLeft + x, imageTop + y, &color);
                } else {
                    Rect pixelRect;
                    SetRect(&pixelRect,
                            imageLeft + x, imageTop + y,
                            imageLeft + x + 1, imageTop + y + 1);
                    PaintRect(&pixelRect);
                }
            }
        }
    }

    HUnlock(sprite);
    ReleaseResource(sprite);
    UseResFile(savedRefNum);
}

Boolean SpriteViewer_Open(Boolean useColor, short screenWidth, short screenHeight)
{
    Rect bounds;
    const ResFileInfo *graphics;
    short left;
    short top;

    if (gViewerWindow != NULL) {
        SelectWindow(gViewerWindow);
        return true;
    }

    gUseColor = useColor;
    graphics = ResFiles_Get(useColor ? kResFileGraphicsColor : kResFileGraphicsBW);
    gGraphicsRefNum = graphics->refNum;
    if (gGraphicsRefNum == -1) {
        return false;
    }

    left = (short)((screenWidth - kViewerWidth) / 2);
    top = (short)((screenHeight - kViewerHeight) / 2);
    SetRect(&bounds, left, top, left + kViewerWidth, top + kViewerHeight);
    if (useColor) {
        gViewerWindow = NewCWindow(NULL, &bounds, "\pDigger Sprite Viewer",
                                   true, noGrowDocProc, (WindowPtr)-1,
                                   true, 0);
    } else {
        gViewerWindow = NewWindow(NULL, &bounds, "\pDigger Sprite Viewer",
                                  true, noGrowDocProc, (WindowPtr)-1,
                                  true, 0);
    }
    if (gViewerWindow == NULL) {
        gGraphicsRefNum = -1;
        return false;
    }

    gSpriteIndex = 0;
    gScaleVariant = 1;
    SetPort(gViewerWindow);
    SpriteViewer_Draw(gViewerWindow);
    return true;
}

Boolean SpriteViewer_HandleKey(const EventRecord *event)
{
    unsigned char keyCode;

    if (gViewerWindow == NULL || FrontWindow() != gViewerWindow) {
        return false;
    }

    keyCode = (unsigned char)((event->message >> 8) & 0xFF);
    switch (keyCode) {
    case 0x7B:
        gSpriteIndex = (short)((gSpriteIndex + kSpriteCount - 1) % kSpriteCount);
        break;
    case 0x7C:
        gSpriteIndex = (short)((gSpriteIndex + 1) % kSpriteCount);
        break;
    case 0x7D:
        gScaleVariant = 0;
        break;
    case 0x7E:
        gScaleVariant = 1;
        break;
    default:
        return false;
    }

    SpriteViewer_Draw(gViewerWindow);
    return true;
}

WindowPtr SpriteViewer_GetWindow(void)
{
    return gViewerWindow;
}

void SpriteViewer_Draw(WindowPtr window)
{
    char controls[128];

    if (window == NULL || window != gViewerWindow) {
        return;
    }

    SetPort(window);
    EraseRect(&window->portRect);
    DrawCString(12, 18, "Sprite Viewer");
    sprintf(controls, "%s  Left/Right: sprite  Up/Down: scale",
            gUseColor ? "Color" : "B&W");
    DrawCString(12, 50, controls);
    DrawSpriteResource();
}

void SpriteViewer_Close(WindowPtr window)
{
    if (window == NULL || window != gViewerWindow) {
        return;
    }

    DisposeWindow(gViewerWindow);
    gViewerWindow = NULL;
    gGraphicsRefNum = -1;
}
