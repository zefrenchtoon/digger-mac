/*
 * Digger for Macintosh 68k
 * Shared definitions for the external resource files.
 *
 * Each asset family lives in its own resource file stored next to the
 * application. Every file carries a 'DFMT' (128) resource holding the
 * format version as a big-endian 16-bit integer and a 'STR ' (128)
 * resource holding a human readable description.
 */

#ifndef DIGGER_RESOURCES_H
#define DIGGER_RESOURCES_H

#define DIGGER_CREATOR 'DIGR'

#define DIGGER_FILETYPE_SOUNDS   'DSND'
#define DIGGER_FILETYPE_GFX_BW   'DGBW'
#define DIGGER_FILETYPE_GFX_CLR  'DGCL'
#define DIGGER_FILETYPE_LEVELS   'DLVL'

#define DIGGER_RES_FORMAT_TYPE   'DFMT'
#define DIGGER_RES_FORMAT_ID     128
#define DIGGER_RES_DESC_ID       128

#define DIGGER_RES_FORMAT_VERSION 1

#endif
