/*
 * Digger for Macintosh 68k
 * Timed input and player movement for the level preview.
 */

#ifndef DIGGER_MAC_GAME_H
#define DIGGER_MAC_GAME_H

#include "mac_levels.h"

Boolean MacGame_IsActive(void);
OSErr MacGame_Start(const DiggerLevelPack *pack, short levelIndex);
void MacGame_Stop(void);
OSErr MacGame_Update(void);

#endif
