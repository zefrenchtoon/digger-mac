/*
 * Digger for Macintosh 68k
 * In-memory representation of a level resource pack.
 */

#ifndef DIGGER_LEVEL_PACK_H
#define DIGGER_LEVEL_PACK_H

#define DIGGER_LEVEL_PACK_VERSION 1
#define DIGGER_LEVEL_COUNT 8
#define DIGGER_LEVEL_WIDTH 15
#define DIGGER_LEVEL_HEIGHT 10
#define DIGGER_LEVEL_CELLS (DIGGER_LEVEL_WIDTH * DIGGER_LEVEL_HEIGHT)

typedef struct DiggerLevelPack {
    unsigned short version;
    unsigned short levelCount;
    unsigned short bonusScore;
    unsigned char maps[DIGGER_LEVEL_COUNT][DIGGER_LEVEL_CELLS];
} DiggerLevelPack;

#endif
