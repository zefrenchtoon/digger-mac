/*
 * Digger for Macintosh 68k
 * Drawing pre-scaled sprite resources into the video buffer.
 */

#ifndef DIGGER_MAC_SPRITES_H
#define DIGGER_MAC_SPRITES_H

#include <Types.h>

OSErr MacSprites_Init(short graphicsRefNum);
void MacSprites_Close(void);
OSErr MacSprites_Draw(short spriteIndex, short x, short y);

#endif
