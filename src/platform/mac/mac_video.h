/*
 * Digger for Macintosh 68k
 * Offscreen rendering and display presentation.
 */

#ifndef DIGGER_MAC_VIDEO_H
#define DIGGER_MAC_VIDEO_H

#include <Events.h>
#include <Types.h>
#include <Windows.h>

typedef enum MacVideoScale {
    kMacVideoScale1x,
    kMacVideoScale15x,
    kMacVideoScale2x
} MacVideoScale;

OSErr MacVideo_Open(Boolean useColor, Boolean hasQDExtensions,
                    short screenWidth, short screenHeight,
                    short graphicsRefNum, Boolean fullScreen);
OSErr MacVideo_SetMode(Boolean fullScreen);
OSErr MacVideo_SetScale(MacVideoScale scale);
void MacVideo_Close(WindowPtr window);
WindowPtr MacVideo_GetWindow(void);
Boolean MacVideo_IsFullScreen(void);
Boolean MacVideo_ScaleSupported(Boolean useColor, MacVideoScale scale);
MacVideoScale MacVideo_GetScale(void);
short MacVideo_GetWidth(void);
short MacVideo_GetHeight(void);
short MacVideo_GetRowBytes(void);
Boolean MacVideo_IsColor(void);
/* Monochrome rows are MSB-first; color bytes are palette indices. */
unsigned char *MacVideo_GetPixels(void);
void MacVideo_InvalidateRect(const Rect *rect);
void MacVideo_FillRect(const Rect *rect, unsigned char pixel);
void MacVideo_InvalidateAll(void);
void MacVideo_Present(void);
void MacVideo_Draw(WindowPtr window);

#endif
