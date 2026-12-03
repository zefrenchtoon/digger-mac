/*
 * Digger for Macintosh 68k
 * Interactive sound-resource test window.
 */

#ifndef DIGGER_SOUND_TEST_H
#define DIGGER_SOUND_TEST_H

#include <Events.h>
#include <Windows.h>

OSErr SoundTest_Open(short screenWidth, short screenHeight);
Boolean SoundTest_HandleKey(const EventRecord *event, OSErr *error);
WindowPtr SoundTest_GetWindow(void);
void SoundTest_Draw(WindowPtr window);
OSErr SoundTest_Close(WindowPtr window);

#ifdef DIGGER_AUDIO_DIAGNOSTICS
void SoundTest_Update(void);
void SoundTest_TraceCall(const char *operation, short detail);
void SoundTest_TraceReturn(OSErr result);
#endif

#endif
