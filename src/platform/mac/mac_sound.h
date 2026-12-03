/*
 * Digger for Macintosh 68k
 * Sound Manager playback for external sound resources.
 */

#ifndef DIGGER_MAC_SOUND_H
#define DIGGER_MAC_SOUND_H

#include <Types.h>

OSErr MacSound_Initialize(short soundRefNum);
OSErr MacSound_PlayEffect(short resourceId);
OSErr MacSound_PlayMusic(short resourceId);
Boolean MacSound_IsMusicActive(void);
OSErr MacSound_StopEffects(void);
OSErr MacSound_StopMusic(void);
OSErr MacSound_StopAll(void);
OSErr MacSound_Update(void);
OSErr MacSound_Shutdown(void);

#endif
