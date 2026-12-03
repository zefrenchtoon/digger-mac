/*
 * Digger for Macintosh 68k
 * Sound Manager playback for external sound resources.
 */

#include "mac_sound.h"

#include <Memory.h>
#include <Resources.h>
#include <Sound.h>
#include <string.h>

#ifdef DIGGER_AUDIO_DIAGNOSTICS
#include "sound_test.h"

#define TRACE_SOUND_CALL(result, operation, detail, call) do { \
    SoundTest_TraceCall((operation), (detail));                \
    (result) = (call);                                        \
    SoundTest_TraceReturn(result);                            \
} while (0)
#else
#define TRACE_SOUND_CALL(result, operation, detail, call) ((result) = (call))
#endif

enum {
    kDSEQResourceBase = 128,
    kDSEQHeaderSize = 24,
    kDSEQNoteSize = 8,
    kDSEQVersion = 1,
    kDSEQFlagLoop = 0x0001,
    kDSEQRestNote = 0xFF,
    kSoundResourceFormat2 = 2,
    kSoundResourceHeaderSize = 6,
    kSoundCommandSize = 8,
    kSoundHeaderSize = 22,
    kSoundDataOffsetFlag = 0x8000,
    kMaxDSEQDurationTicks = 1000,
    kMaxMusicCommandsPerUpdate = 16,
    kMusicInitialVolume = 8,
    kMusicMaximumVolume = 50
};

#define DSEQ_TIMER_CLOCK_HZ 0x1234DDUL
#define DSEQ_TICK_DIVISOR 0x4000UL
#define DSEQ_HALF_MS_PER_TICK_NUMERATOR (2000UL * DSEQ_TICK_DIVISOR)

typedef struct DSEQEnvelope {
    unsigned short maximum;
    unsigned short attack;
    unsigned short sustain;
    unsigned short decay;
    unsigned short release;
} DSEQEnvelope;

static SndChannelPtr gEffectsChannel;
static SndChannelPtr gMusicChannel;
static Handle gEffectResource;
static Handle gMusicResource;
static short gSoundsRefNum = -1;
static Boolean gInitialized;
static Boolean gMusicActive;
static Boolean gMusicLoops;
static short gMusicSequenceId;
static unsigned short gMusicNoteCount;
static unsigned short gMusicNoteIndex;
static unsigned long gMusicHalfMsRemainder;
static short gMusicVolume = kMusicInitialVolume;
static DSEQEnvelope gMusicEnvelope;
static SndCommand gPendingMusicCommands[3];
static short gPendingMusicCount;
static short gPendingMusicIndex;

static unsigned short ReadBE16(const unsigned char *data)
{
    return (unsigned short)(((unsigned short)data[0] << 8) | data[1]);
}

static unsigned long ReadBE32(const unsigned char *data)
{
    return ((unsigned long)data[0] << 24) |
           ((unsigned long)data[1] << 16) |
           ((unsigned long)data[2] << 8) |
           (unsigned long)data[3];
}

static OSErr FindSoundHeaderOffset(Handle resource, unsigned long *offset)
{
    const unsigned char *data = (const unsigned char *)*resource;
    Size resourceSize = GetHandleSize(resource);
    unsigned long headerOffset;
    unsigned long sampleLength;
    unsigned long remaining;

    if (resourceSize < kSoundResourceHeaderSize + kSoundCommandSize ||
        ReadBE16(data) != kSoundResourceFormat2 ||
        ReadBE16(data + 4) != 1 ||
        ReadBE16(data + kSoundResourceHeaderSize) !=
            (kSoundDataOffsetFlag | bufferCmd) ||
        ReadBE16(data + kSoundResourceHeaderSize + 2) != 0) {
        return badFormat;
    }

    headerOffset = ReadBE32(data + kSoundResourceHeaderSize + 4);
    if (headerOffset < kSoundResourceHeaderSize + kSoundCommandSize ||
        headerOffset > (unsigned long)resourceSize ||
        (unsigned long)resourceSize - headerOffset < kSoundHeaderSize) {
        return badFormat;
    }

    sampleLength = ReadBE32(data + headerOffset + 4);
    remaining = (unsigned long)resourceSize - headerOffset - kSoundHeaderSize;
    if (sampleLength == 0 || sampleLength != remaining) {
        return badFormat;
    }

    *offset = headerOffset;
    return noErr;
}

static void SetCommand(SndCommand *command, short cmd, short param1,
                       long param2)
{
    command->cmd = cmd;
    command->param1 = param1;
    command->param2 = param2;
}

static void ReleaseHandle(Handle *resource)
{
    if (*resource != NULL) {
        HUnlock(*resource);
        ReleaseResource(*resource);
        *resource = NULL;
    }
}

static OSErr GetSoundResource(OSType type, short resourceId, Handle *resource)
{
    short savedRefNum;
    OSErr error;

    *resource = NULL;
    if (gSoundsRefNum == -1) {
        return fnfErr;
    }

    savedRefNum = CurResFile();
    UseResFile(gSoundsRefNum);
    *resource = Get1Resource(type, resourceId);
    error = (*resource == NULL) ? ResError() : noErr;
    UseResFile(savedRefNum);

    if (*resource == NULL) {
        return (error == noErr) ? resNotFound : error;
    }
    HLock(*resource);
    return noErr;
}

static OSErr ValidateDSEQ(Handle resource, short resourceId)
{
    const unsigned char *data = (const unsigned char *)*resource;
    Size resourceSize = GetHandleSize(resource);
    unsigned short noteCount;
    unsigned short flags;
    unsigned long expectedSize;
    unsigned short index;

    if (resourceSize < kDSEQHeaderSize ||
        ReadBE16(data) != kDSEQVersion ||
        ReadBE16(data + 2) != (unsigned short)(resourceId - kDSEQResourceBase) ||
        ReadBE32(data + 4) != DSEQ_TIMER_CLOCK_HZ ||
        ReadBE16(data + 8) != DSEQ_TICK_DIVISOR) {
        return badFormat;
    }

    noteCount = ReadBE16(data + 10);
    flags = ReadBE16(data + 12);
    expectedSize = kDSEQHeaderSize +
                   (unsigned long)noteCount * kDSEQNoteSize;
    if (noteCount == 0 || expectedSize != (unsigned long)resourceSize ||
        (flags & ~kDSEQFlagLoop) != 0 ||
        ReadBE16(data + 14) > kMusicMaximumVolume ||
        ReadBE16(data + 16) > kMusicMaximumVolume ||
        ReadBE16(data + 18) > kMusicMaximumVolume ||
        ReadBE16(data + 20) > kMusicMaximumVolume ||
        ReadBE16(data + 22) > kMusicMaximumVolume) {
        return badFormat;
    }

    for (index = 0; index < noteCount; index++) {
        const unsigned char *note =
            data + kDSEQHeaderSize + (unsigned long)index * kDSEQNoteSize;
        unsigned short period = ReadBE16(note);
        unsigned short duration = ReadBE16(note + 2);
        unsigned char midiNote = note[6];

        if (period == 0 || duration == 0 ||
            duration > kMaxDSEQDurationTicks ||
            (midiNote > 127 && midiNote != kDSEQRestNote) ||
            ((period == 0x7D00) != (midiNote == kDSEQRestNote)) ||
            note[7] != 0) {
            return badFormat;
        }
    }
    return noErr;
}

static unsigned short MusicNoteAverageVolume(
    unsigned short duration,
    unsigned short noteWidth)
{
    unsigned long totalVolume = 0;
    unsigned short tickCount = (unsigned short)(duration + 1);
    short volume = gMusicVolume;
    short stage = 0;
    unsigned short noteTick = 0;
    unsigned short tick;

    if (gMusicSequenceId == 3) {
        gMusicVolume = kMusicMaximumVolume;
        return kMusicMaximumVolume;
    }

    for (tick = 0; tick < tickCount; tick++) {
        noteTick++;
        if (noteTick >= noteWidth) {
            stage = 2;
        }
        if (stage == 0) {
            if (volume + gMusicEnvelope.attack >= gMusicEnvelope.maximum) {
                stage = 1;
                volume = gMusicEnvelope.maximum;
            } else {
                volume += gMusicEnvelope.attack;
            }
        } else if (stage == 1) {
            if (volume - gMusicEnvelope.decay <= gMusicEnvelope.sustain) {
                volume = gMusicEnvelope.sustain;
            } else {
                volume -= gMusicEnvelope.decay;
            }
        } else if (volume - gMusicEnvelope.release <= 1) {
            volume = 1;
        } else {
            volume -= gMusicEnvelope.release;
        }
        totalVolume += (unsigned short)volume;
    }

    gMusicVolume = volume;
    return (unsigned short)((totalVolume + tickCount / 2) / tickCount);
}

static short MusicDurationHalfMilliseconds(unsigned short duration)
{
    unsigned long total = 0;
    unsigned short ticks = (unsigned short)(duration + 1);

    while (ticks-- > 0) {
        unsigned long numerator =
            DSEQ_HALF_MS_PER_TICK_NUMERATOR + gMusicHalfMsRemainder;
        total += numerator / DSEQ_TIMER_CLOCK_HZ;
        gMusicHalfMsRemainder = numerator % DSEQ_TIMER_CLOCK_HZ;
    }
    return (short)total;
}

static OSErr PrepareMusicCommands(void)
{
    const unsigned char *data;
    const unsigned char *note;
    unsigned short duration;
    unsigned short noteWidth;
    unsigned short volume;
    unsigned char midiNote;
    short durationHalfMilliseconds;

    if (!gMusicActive || gPendingMusicCount != 0) {
        return noErr;
    }
    if (gMusicNoteIndex == gMusicNoteCount) {
        if (gMusicLoops) {
            gMusicNoteIndex = 0;
        } else {
            gMusicActive = false;
            ReleaseHandle(&gMusicResource);
            return noErr;
        }
    }

    data = (const unsigned char *)*gMusicResource;
    note = data + kDSEQHeaderSize +
           (unsigned long)gMusicNoteIndex * kDSEQNoteSize;
    gMusicNoteIndex++;
    duration = ReadBE16(note + 2);
    noteWidth = ReadBE16(note + 4);
    midiNote = note[6];
    durationHalfMilliseconds =
        MusicDurationHalfMilliseconds(duration);
    volume = MusicNoteAverageVolume(duration, noteWidth);
    if (durationHalfMilliseconds <= 0 ||
        durationHalfMilliseconds > 0x7FFF) {
        return badFormat;
    }

    if (midiNote == kDSEQRestNote) {
        SetCommand(&gPendingMusicCommands[0], restCmd,
                   durationHalfMilliseconds, 0);
        gPendingMusicCount = 1;
    } else {
        SetCommand(&gPendingMusicCommands[0], ampCmd,
                   (short)(volume * 5), 0);
        SetCommand(&gPendingMusicCommands[1], noteCmd,
                   durationHalfMilliseconds, midiNote);
        SetCommand(&gPendingMusicCommands[2], quietCmd, 0, 0);
        gPendingMusicCount = 3;
    }
    gPendingMusicIndex = 0;
    return noErr;
}

static OSErr QueueMusicCommands(void)
{
    short queued = 0;

    while (gMusicActive && queued < kMaxMusicCommandsPerUpdate) {
        OSErr error = PrepareMusicCommands();

        if (error != noErr) {
            return error;
        }
        if (!gMusicActive) {
            break;
        }

        while (gPendingMusicIndex < gPendingMusicCount &&
               queued < kMaxMusicCommandsPerUpdate) {
            SndCommand *command = &gPendingMusicCommands[gPendingMusicIndex];

            TRACE_SOUND_CALL(error, "Music SndDoCommand", command->cmd,
                             SndDoCommand(gMusicChannel, command, true));
            if (error == queueFull) {
                return noErr;
            }
            if (error != noErr) {
                return error;
            }
            gPendingMusicIndex++;
            queued++;
        }
        if (gPendingMusicIndex == gPendingMusicCount) {
            gPendingMusicCount = 0;
            gPendingMusicIndex = 0;
        }
    }
    return noErr;
}

OSErr MacSound_Initialize(short soundRefNum)
{
    OSErr error;

    if (gInitialized) {
        return noErr;
    }
    if (gEffectsChannel != NULL || gMusicChannel != NULL) {
        error = MacSound_Shutdown();
        if (error != noErr) {
            return error;
        }
    }
    if (soundRefNum == -1) {
        return fnfErr;
    }

    gSoundsRefNum = soundRefNum;
    error = SndNewChannel(&gEffectsChannel, sampledSynth, 0, NULL);
    if (error != noErr) {
        gEffectsChannel = NULL;
        gSoundsRefNum = -1;
        return error;
    }

    error = SndNewChannel(&gMusicChannel, noteSynth, 0, NULL);
    if (error != noErr) {
        OSErr disposeError = SndDisposeChannel(gEffectsChannel, true);

        if (disposeError == noErr) {
            gEffectsChannel = NULL;
            gSoundsRefNum = -1;
        }
        return error;
    }

    gMusicVolume = kMusicInitialVolume;
    gInitialized = true;
    return noErr;
}

OSErr MacSound_PlayEffect(short resourceId)
{
    Handle resource;
    SndCommand command;
    unsigned long soundHeaderOffset;
    OSErr error;

    if (!gInitialized) {
        return paramErr;
    }
    error = MacSound_StopEffects();
    if (error != noErr) {
        return error;
    }

    error = GetSoundResource('snd ', resourceId, &resource);
    if (error != noErr) {
        return error;
    }

    error = FindSoundHeaderOffset(resource, &soundHeaderOffset);
    if (error != noErr) {
        ReleaseHandle(&resource);
        return error;
    }

    SetCommand(&command, bufferCmd, 0,
               (long)(Ptr)(*resource + soundHeaderOffset));
    TRACE_SOUND_CALL(error, "Effect SndDoImmediate", command.cmd,
                     SndDoImmediate(gEffectsChannel, &command));
    if (error != noErr) {
        ReleaseHandle(&resource);
        return error;
    }
    gEffectResource = resource;
    return noErr;
}

OSErr MacSound_PlayMusic(short resourceId)
{
    Handle resource;
    const unsigned char *data;
    OSErr error;

    if (!gInitialized) {
        return paramErr;
    }
    if (resourceId < kDSEQResourceBase ||
        resourceId > kDSEQResourceBase + 3) {
        return paramErr;
    }

    error = GetSoundResource('DSEQ', resourceId, &resource);
    if (error != noErr) {
        return error;
    }
    error = ValidateDSEQ(resource, resourceId);
    if (error != noErr) {
        ReleaseHandle(&resource);
        return error;
    }
    error = MacSound_StopMusic();
    if (error != noErr) {
        ReleaseHandle(&resource);
        return error;
    }

    data = (const unsigned char *)*resource;
    gMusicResource = resource;
    gMusicSequenceId = (short)ReadBE16(data + 2);
    gMusicLoops = (ReadBE16(data + 12) & kDSEQFlagLoop) != 0;
    gMusicNoteCount = ReadBE16(data + 10);
    gMusicNoteIndex = 0;
    gMusicHalfMsRemainder = 0;
    gMusicEnvelope.maximum = ReadBE16(data + 14);
    gMusicEnvelope.attack = ReadBE16(data + 16);
    gMusicEnvelope.sustain = ReadBE16(data + 18);
    gMusicEnvelope.decay = ReadBE16(data + 20);
    gMusicEnvelope.release = ReadBE16(data + 22);
    gPendingMusicCount = 0;
    gPendingMusicIndex = 0;
    if (gMusicSequenceId == 3) {
        gMusicVolume = kMusicMaximumVolume;
    }
    gMusicActive = true;
    error = QueueMusicCommands();
    if (error != noErr) {
        MacSound_StopMusic();
    }
    return error;
}

OSErr MacSound_StopEffects(void)
{
    SndCommand command;
    OSErr error;

    if (gEffectsChannel == NULL) {
        return noErr;
    }
    SetCommand(&command, quietCmd, 0, 0);
    TRACE_SOUND_CALL(error, "Effect SndDoImmediate", command.cmd,
                     SndDoImmediate(gEffectsChannel, &command));
    if (error != noErr) {
        return error;
    }
    SetCommand(&command, flushCmd, 0, 0);
    TRACE_SOUND_CALL(error, "Effect SndDoImmediate", command.cmd,
                     SndDoImmediate(gEffectsChannel, &command));
    if (error != noErr) {
        return error;
    }
    ReleaseHandle(&gEffectResource);
    return noErr;
}

OSErr MacSound_StopMusic(void)
{
    SndCommand command;
    OSErr error;

    if (gMusicChannel == NULL) {
        return noErr;
    }
    SetCommand(&command, quietCmd, 0, 0);
    TRACE_SOUND_CALL(error, "Music SndDoImmediate", command.cmd,
                     SndDoImmediate(gMusicChannel, &command));
    if (error != noErr) {
        return error;
    }
    SetCommand(&command, flushCmd, 0, 0);
    TRACE_SOUND_CALL(error, "Music SndDoImmediate", command.cmd,
                     SndDoImmediate(gMusicChannel, &command));
    if (error != noErr) {
        return error;
    }

    gMusicActive = false;
    gPendingMusicCount = 0;
    gPendingMusicIndex = 0;
    gMusicNoteIndex = 0;
    gMusicHalfMsRemainder = 0;
    ReleaseHandle(&gMusicResource);
    return noErr;
}

OSErr MacSound_StopAll(void)
{
    OSErr effectsError = MacSound_StopEffects();
    OSErr musicError = MacSound_StopMusic();

    return (effectsError != noErr) ? effectsError : musicError;
}

OSErr MacSound_Update(void)
{
    OSErr error;

    if (!gInitialized) {
        return noErr;
    }

    if (gEffectResource != NULL) {
        SCStatus status;

        memset(&status, 0, sizeof(status));
        TRACE_SOUND_CALL(error, "Effect SndChannelStatus", sizeof(status),
                         SndChannelStatus(gEffectsChannel,
                                          (short)sizeof(status), &status));
        if (error != noErr) {
            return error;
        }
        if (!status.scChannelBusy) {
            ReleaseHandle(&gEffectResource);
        }
    }
    error = QueueMusicCommands();
    if (error != noErr) {
        MacSound_StopMusic();
    }
    return error;
}

OSErr MacSound_Shutdown(void)
{
    OSErr firstError = noErr;
    OSErr error;

    if (!gInitialized && gEffectsChannel == NULL && gMusicChannel == NULL) {
        return noErr;
    }

    error = MacSound_StopAll();
    if (error != noErr) {
        firstError = error;
    }

    if (gEffectsChannel != NULL) {
        error = SndDisposeChannel(gEffectsChannel, true);
        if (error == noErr) {
            gEffectsChannel = NULL;
            ReleaseHandle(&gEffectResource);
        } else if (firstError == noErr) {
            firstError = error;
        }
    }
    if (gMusicChannel != NULL) {
        error = SndDisposeChannel(gMusicChannel, true);
        if (error == noErr) {
            gMusicChannel = NULL;
            ReleaseHandle(&gMusicResource);
        } else if (firstError == noErr) {
            firstError = error;
        }
    }
    if (gEffectsChannel == NULL && gMusicChannel == NULL) {
        gInitialized = false;
        gSoundsRefNum = -1;
    }
    return firstError;
}
