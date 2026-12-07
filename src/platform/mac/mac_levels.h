/*
 * Digger for Macintosh 68k
 * Loading and validation of the external level resource pack.
 */

#ifndef DIGGER_MAC_LEVELS_H
#define DIGGER_MAC_LEVELS_H

#include "common/level_pack.h"

#include <Types.h>

OSErr MacLevels_Load(short levelsRefNum, DiggerLevelPack *pack);

#endif
