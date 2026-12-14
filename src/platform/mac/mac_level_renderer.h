/*
 * Digger for Macintosh 68k
 * Static level background and terrain rendering.
 */

#ifndef DIGGER_MAC_LEVEL_RENDERER_H
#define DIGGER_MAC_LEVEL_RENDERER_H

#include "mac_levels.h"

OSErr MacLevelRenderer_InitField(const unsigned char *map,
                                 unsigned short field[DIGGER_LEVEL_CELLS]);
OSErr MacLevelRenderer_Draw(const DiggerLevelPack *pack, short levelIndex,
                            unsigned short field[DIGGER_LEVEL_CELLS]);

#endif
