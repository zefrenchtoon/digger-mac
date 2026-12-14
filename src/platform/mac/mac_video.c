/*
 * Digger for Macintosh 68k
 * 1-bit and indexed-color offscreen buffers with dirty-region presentation.
 */

#include "mac_video.h"

#include <Memory.h>
#include <Quickdraw.h>
#include <Resources.h>
#include <string.h>

enum {
    kColorTableID = 128,
    kColorDepth = 8,
    kMaximumDirtyRects = 12,
    kRowBytesMask = 0x3FFF,
    kMenuBarHeight = 20,
    kWindowFrameWidth = 4,
    kWindowTitleHeight = 22
};

typedef struct MacVideoBuffer {
    short width;
    short height;
    short rowBytes;
    unsigned char *pixels;
    BitMap bitmap;
    GWorldPtr world;
    PixMapHandle pixMap;
    Handle colorTable;
    Boolean pixelsLocked;
} MacVideoBuffer;

static MacVideoBuffer gBuffer;
static WindowPtr gWindow;
static Boolean gUseColor;
static Boolean gHasQDExtensions;
static Boolean gFullScreen;
static short gGraphicsRefNum = -1;
static MacVideoScale gScale;
static Rect gDirtyRects[kMaximumDirtyRects];
static short gDirtyRectCount;

static Boolean RectsTouch(const Rect *left, const Rect *right)
{
    return left->left <= right->right && left->right >= right->left &&
           left->top <= right->bottom && left->bottom >= right->top;
}

static Rect RectUnion(const Rect *left, const Rect *right)
{
    Rect result;

    result.left = left->left < right->left ? left->left : right->left;
    result.top = left->top < right->top ? left->top : right->top;
    result.right = left->right > right->right ? left->right : right->right;
    result.bottom = left->bottom > right->bottom ?
                    left->bottom : right->bottom;
    return result;
}

static void AddDirtyRect(const Rect *rect)
{
    Rect bounds;
    Rect clipped;
    short i;

    SetRect(&bounds, 0, 0, gBuffer.width, gBuffer.height);
    if (!SectRect(rect, &bounds, &clipped)) {
        return;
    }

    for (i = 0; i < gDirtyRectCount; i++) {
        if (RectsTouch(&clipped, &gDirtyRects[i])) {
            clipped = RectUnion(&clipped, &gDirtyRects[i]);
            gDirtyRectCount--;
            gDirtyRects[i] = gDirtyRects[gDirtyRectCount];
            i = -1;
        }
    }

    if (gDirtyRectCount == kMaximumDirtyRects) {
        for (i = 1; i < gDirtyRectCount; i++) {
            gDirtyRects[0] = RectUnion(&gDirtyRects[0], &gDirtyRects[i]);
        }
        gDirtyRectCount = 1;
        gDirtyRects[0] = RectUnion(&gDirtyRects[0], &clipped);
        return;
    }

    gDirtyRects[gDirtyRectCount++] = clipped;
}

static void DisposeBuffer(MacVideoBuffer *buffer)
{
    if (buffer->world != NULL) {
        if (buffer->pixelsLocked) {
            UnlockPixels(buffer->pixMap);
        }
        DisposeGWorld(buffer->world);
    } else if (buffer->pixels != NULL) {
        DisposePtr((Ptr)buffer->pixels);
    }

    if (buffer->colorTable != NULL) {
        HUnlock(buffer->colorTable);
        ReleaseResource(buffer->colorTable);
    }
    memset(buffer, 0, sizeof(*buffer));
}

static OSErr CreateBuffer(MacVideoScale scale, MacVideoBuffer *buffer)
{
    Rect bounds;
    short width;
    short height;

    memset(buffer, 0, sizeof(*buffer));
    switch (scale) {
    case kMacVideoScale1x:
        width = 320;
        height = 200;
        break;
    case kMacVideoScale15x:
        if (gUseColor) {
            return paramErr;
        }
        width = 480;
        height = 300;
        break;
    case kMacVideoScale2x:
        if (!gUseColor) {
            return paramErr;
        }
        width = 640;
        height = 400;
        break;
    default:
        return paramErr;
    }

    buffer->width = width;
    buffer->height = height;
    SetRect(&bounds, 0, 0, width, height);

    if (gUseColor) {
        short savedRefNum = CurResFile();
        OSErr error;

        if (!gHasQDExtensions) {
            return paramErr;
        }

        UseResFile(gGraphicsRefNum);
        buffer->colorTable = Get1Resource('clut', kColorTableID);
        if (buffer->colorTable == NULL) {
            UseResFile(savedRefNum);
            return resNotFound;
        }
        HLock(buffer->colorTable);
        error = NewGWorld(&buffer->world, kColorDepth, &bounds,
                          (CTabHandle)buffer->colorTable, NULL, 0);
        UseResFile(savedRefNum);
        if (error != noErr) {
            DisposeBuffer(buffer);
            return error;
        }

        buffer->pixMap = GetGWorldPixMap(buffer->world);
        if (buffer->pixMap == NULL || !LockPixels(buffer->pixMap)) {
            DisposeBuffer(buffer);
            return memFullErr;
        }
        buffer->pixelsLocked = true;
        buffer->pixels = (unsigned char *)GetPixBaseAddr(buffer->pixMap);
        buffer->rowBytes =
            (short)((**buffer->pixMap).rowBytes & kRowBytesMask);
        if (buffer->pixels == NULL || buffer->rowBytes < width) {
            DisposeBuffer(buffer);
            return memFullErr;
        }
    } else {
        Size bytes;

        buffer->rowBytes = (short)(((width + 15) / 16) * 2);
        bytes = (Size)buffer->rowBytes * height;
        buffer->pixels = (unsigned char *)NewPtrClear(bytes);
        if (buffer->pixels == NULL) {
            DisposeBuffer(buffer);
            return memFullErr;
        }
        buffer->bitmap.baseAddr = (Ptr)buffer->pixels;
        buffer->bitmap.rowBytes = buffer->rowBytes;
        buffer->bitmap.bounds = bounds;
    }

    SetRect(&bounds, 0, 0, width, height);
    gDirtyRectCount = 0;
    AddDirtyRect(&bounds);
    return noErr;
}

static WindowPtr CreateVideoWindow(Boolean fullScreen,
                                   const MacVideoBuffer *buffer)
{
    Rect screenBounds = qd.screenBits.bounds;
    Rect bounds;
    short width;
    short height;
    short top;

    if (fullScreen) {
        bounds = screenBounds;
        bounds.top = (short)(bounds.top + kMenuBarHeight);
    } else {
        width = (short)(buffer->width + kWindowFrameWidth);
        height = (short)(buffer->height + kWindowTitleHeight);
        top = (short)(screenBounds.top + kMenuBarHeight);
        if (height < screenBounds.bottom - top) {
            top = (short)(top +
                (screenBounds.bottom - top - height) / 2);
        }
        SetRect(&bounds,
                (short)(screenBounds.left +
                        (screenBounds.right - screenBounds.left - width) / 2),
                top,
                (short)(screenBounds.left +
                        (screenBounds.right - screenBounds.left + width) / 2),
                (short)(top + height));
    }

    if (gUseColor) {
        return NewCWindow(NULL, &bounds,
                          fullScreen ? "\pDigger Video" : "\pDigger Video Test",
                          true,
                          fullScreen ? plainDBox : noGrowDocProc,
                          (WindowPtr)-1, true, 0);
    }
    return NewWindow(NULL, &bounds,
                     fullScreen ? "\pDigger Video" : "\pDigger Video Test",
                     true,
                     fullScreen ? plainDBox : noGrowDocProc,
                     (WindowPtr)-1, true, 0);
}

static BitMap *GetSourceBitmap(const MacVideoBuffer *buffer)
{
    if (gUseColor) {
        return (BitMap *)*buffer->pixMap;
    }
    return (BitMap *)&buffer->bitmap;
}

static BitMap *GetDestinationBitmap(WindowPtr window)
{
    if (gUseColor) {
        CGrafPtr colorPort = (CGrafPtr)window;

        if (colorPort->portPixMap == NULL) {
            return NULL;
        }
        return (BitMap *)*colorPort->portPixMap;
    }
    return (BitMap *)&window->portBits;
}

OSErr MacVideo_Open(Boolean useColor, Boolean hasQDExtensions,
                    short screenWidth, short screenHeight,
                    short graphicsRefNum, Boolean fullScreen)
{
    OSErr error;

    if (gWindow != NULL || screenWidth <= 0 || screenHeight <= 0 ||
        (useColor && graphicsRefNum == -1)) {
        return paramErr;
    }

    gUseColor = useColor;
    gHasQDExtensions = hasQDExtensions;
    gGraphicsRefNum = graphicsRefNum;
    gScale = useColor ? kMacVideoScale2x : kMacVideoScale15x;
    gFullScreen = fullScreen;

    error = CreateBuffer(gScale, &gBuffer);
    if (error != noErr) {
        return error;
    }
    gWindow = CreateVideoWindow(fullScreen, &gBuffer);
    if (gWindow == NULL) {
        DisposeBuffer(&gBuffer);
        return memFullErr;
    }

    SelectWindow(gWindow);
    MacVideo_InvalidateAll();
    MacVideo_Present();
    return noErr;
}

OSErr MacVideo_SetMode(Boolean fullScreen)
{
    WindowPtr newWindow;
    WindowPtr oldWindow;

    if (gWindow == NULL) {
        return paramErr;
    }
    if (gFullScreen == fullScreen) {
        return noErr;
    }

    newWindow = CreateVideoWindow(fullScreen, &gBuffer);
    if (newWindow == NULL) {
        return memFullErr;
    }
    oldWindow = gWindow;
    gWindow = newWindow;
    gFullScreen = fullScreen;
    SelectWindow(gWindow);
    DisposeWindow(oldWindow);
    MacVideo_InvalidateAll();
    MacVideo_Present();
    return noErr;
}

OSErr MacVideo_SetScale(MacVideoScale scale)
{
    MacVideoBuffer newBuffer;
    WindowPtr newWindow;
    WindowPtr oldWindow;
    MacVideoBuffer oldBuffer;
    OSErr error;

    if (gWindow == NULL || !MacVideo_ScaleSupported(gUseColor, scale)) {
        return paramErr;
    }
    if (gScale == scale) {
        return noErr;
    }

    error = CreateBuffer(scale, &newBuffer);
    if (error != noErr) {
        return error;
    }
    newWindow = CreateVideoWindow(gFullScreen, &newBuffer);
    if (newWindow == NULL) {
        DisposeBuffer(&newBuffer);
        return memFullErr;
    }

    oldWindow = gWindow;
    oldBuffer = gBuffer;
    gWindow = newWindow;
    gBuffer = newBuffer;
    gScale = scale;
    SelectWindow(gWindow);
    DisposeWindow(oldWindow);
    DisposeBuffer(&oldBuffer);
    MacVideo_InvalidateAll();
    MacVideo_Present();
    return noErr;
}

void MacVideo_Close(WindowPtr window)
{
    if (window == NULL || window != gWindow) {
        return;
    }

    DisposeWindow(gWindow);
    gWindow = NULL;
    DisposeBuffer(&gBuffer);
    gDirtyRectCount = 0;
    gGraphicsRefNum = -1;
}

WindowPtr MacVideo_GetWindow(void)
{
    return gWindow;
}

Boolean MacVideo_IsFullScreen(void)
{
    return gFullScreen;
}

Boolean MacVideo_ScaleSupported(Boolean useColor, MacVideoScale scale)
{
    if (scale == kMacVideoScale1x) {
        return true;
    }
    return useColor ? scale == kMacVideoScale2x :
                      scale == kMacVideoScale15x;
}

MacVideoScale MacVideo_GetScale(void)
{
    return gScale;
}

short MacVideo_GetWidth(void)
{
    return gBuffer.width;
}

short MacVideo_GetHeight(void)
{
    return gBuffer.height;
}

short MacVideo_GetRowBytes(void)
{
    return gBuffer.rowBytes;
}

Boolean MacVideo_IsColor(void)
{
    return gUseColor;
}

unsigned char *MacVideo_GetPixels(void)
{
    return gWindow == NULL ? NULL : gBuffer.pixels;
}

void MacVideo_InvalidateRect(const Rect *rect)
{
    if (rect != NULL && gWindow != NULL) {
        AddDirtyRect(rect);
    }
}

void MacVideo_FillRect(const Rect *rect, unsigned char pixel)
{
    Rect bounds;
    Rect clipped;
    short x;
    short y;

    if (rect == NULL || gWindow == NULL) {
        return;
    }
    SetRect(&bounds, 0, 0, gBuffer.width, gBuffer.height);
    if (!SectRect(rect, &bounds, &clipped)) {
        return;
    }

    for (y = clipped.top; y < clipped.bottom; y++) {
        unsigned char *row = gBuffer.pixels + y * gBuffer.rowBytes;

        if (gUseColor) {
            for (x = clipped.left; x < clipped.right; x++) {
                row[x] = pixel;
            }
        } else {
            for (x = clipped.left; x < clipped.right; x++) {
                unsigned char mask = (unsigned char)(0x80 >> (x & 7));
                unsigned char *byte = &row[x >> 3];

                if (pixel != 0) {
                    *byte |= mask;
                } else {
                    *byte &= (unsigned char)~mask;
                }
            }
        }
    }
    MacVideo_InvalidateRect(&clipped);
}

void MacVideo_InvalidateAll(void)
{
    Rect bounds;

    if (gWindow == NULL) {
        return;
    }
    SetRect(&bounds, 0, 0, gBuffer.width, gBuffer.height);
    gDirtyRectCount = 0;
    AddDirtyRect(&bounds);
}

void MacVideo_Present(void)
{
    BitMap *sourceBits;
    BitMap *destinationBits;
    Rect portRect;
    short destinationLeft;
    short destinationTop;
    short i;

    if (gWindow == NULL || gDirtyRectCount == 0) {
        return;
    }

    SetPort(gWindow);
    sourceBits = GetSourceBitmap(&gBuffer);
    destinationBits = GetDestinationBitmap(gWindow);
    if (sourceBits == NULL || destinationBits == NULL) {
        return;
    }

    portRect = gWindow->portRect;
    destinationLeft = (short)(portRect.left +
        ((portRect.right - portRect.left - gBuffer.width) / 2));
    destinationTop = (short)(portRect.top +
        ((portRect.bottom - portRect.top - gBuffer.height) / 2));
    for (i = 0; i < gDirtyRectCount; i++) {
        Rect destination = gDirtyRects[i];

        OffsetRect(&destination, destinationLeft, destinationTop);
        CopyBits(sourceBits, destinationBits, &gDirtyRects[i], &destination,
                 srcCopy, NULL);
    }
    gDirtyRectCount = 0;
}

void MacVideo_Draw(WindowPtr window)
{
    if (window == NULL || window != gWindow) {
        return;
    }
    MacVideo_InvalidateAll();
    MacVideo_Present();
}
