/*
 * Digger for Macintosh 68k
 * Diagnostic viewer for the external sprite resources.
 */

#ifndef DIGGER_SPRITE_VIEWER_H
#define DIGGER_SPRITE_VIEWER_H

#include <Events.h>
#include <Windows.h>

Boolean SpriteViewer_Open(Boolean useColor, short screenWidth, short screenHeight);
Boolean SpriteViewer_HandleKey(const EventRecord *event);
WindowPtr SpriteViewer_GetWindow(void);
void SpriteViewer_Draw(WindowPtr window);
void SpriteViewer_Close(WindowPtr window);

#endif
