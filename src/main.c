/*
 * Digger for Macintosh 68k
 * Application entry point: Toolbox initialisation, menus, event loop and a
 * diagnostic window describing the host machine and resource files.
 */

#include <Quickdraw.h>
#include <Fonts.h>
#include <Windows.h>
#include <Menus.h>
#include <TextEdit.h>
#include <Dialogs.h>
#include <Events.h>
#include <Memory.h>
#include <ToolUtils.h>
#include <Devices.h>
#include <OSUtils.h>
#include <TextUtils.h>
#include <stdio.h>
#include <string.h>

#include "platform/mac/mac_env.h"
#include "platform/mac/mac_game.h"
#include "platform/mac/mac_input.h"
#include "platform/mac/mac_levels.h"
#include "platform/mac/mac_sprites.h"
#include "platform/mac/mac_sound.h"
#include "platform/mac/mac_resfiles.h"
#include "platform/mac/sound_test.h"
#include "platform/mac/sprite_viewer.h"
#include "platform/mac/mac_video.h"
#include "platform/mac/mac_timing.h"

enum {
    kMenuBarID = 128,
    kMenuApple = 128,
    kMenuFile  = 129,
    kMenuGraphics = 130,
    kMenuSound = 131,
    kMenuDisplay = 132,
    kItemAbout = 1,
    kItemQuit  = 1,
    kItemSpriteViewer = 1,
    kItemLevelTest = 2,
    kItemSoundTest = 1,
    kItemVideoTest = 1,
    kItemWindowed = 2,
    kItemFullScreen = 3,
    kItemScale1x = 4,
    kItemScale15x = 5,
    kItemScale2x = 6,
    kAlertAbout = 128,
    kAlertMissingFiles = 129,
    kAlertViewerError = 130,
    kAlertSoundError = 131,
    kAlertLevelError = 132,
    kAlertVideoError = 133
};

#define DIAG_WINDOW_WIDTH  400
#define DIAG_WINDOW_HEIGHT 220
#define DIAG_LINE_HEIGHT   14
#define DIAG_MARGIN        10

static MacEnv     gEnv;
static DiggerLevelPack gLevelPack;
static OSErr      gLevelLoadError;
static WindowPtr  gDiagWindow;
static Boolean    gQuit;
static Boolean    gShowLevelTest;

static void InitToolbox(void)
{
    MaxApplZone();
    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(NULL);
    FlushEvents(everyEvent, 0);
    InitCursor();
}

static void SetupMenus(void)
{
    MenuHandle displayMenu;

    SetMenuBar(GetNewMBar(kMenuBarID));
    AppendResMenu(GetMenuHandle(kMenuApple), 'DRVR');
    displayMenu = GetMenuHandle(kMenuDisplay);
    if (MacEnv_WantsColor(&gEnv)) {
        DisableItem(displayMenu, kItemScale15x);
    } else {
        DisableItem(displayMenu, kItemScale2x);
    }
    DrawMenuBar();
}

static OSErr DrawVideoTestPattern(void)
{
    short width = MacVideo_GetWidth();
    short height = MacVideo_GetHeight();
    short i;
    OSErr error;

    for (i = 0; i < 16; i++) {
        Rect band;

        SetRect(&band,
                (short)((long)width * i / 16),
                0,
                (short)((long)width * (i + 1) / 16),
                (short)(height / 2));
        MacVideo_FillRect(&band, (unsigned char)i);
    }
    for (i = 0; i < 8; i++) {
        Rect block;
        short left = (short)((long)width * i / 8);
        short right = (short)((long)width * (i + 1) / 8);
        unsigned char value = (unsigned char)((i * 2 + 1) & 15);

        SetRect(&block, left, (short)(height / 2), right, height);
        MacVideo_FillRect(&block, value);
    }

    error = MacSprites_Draw(0, 20, 20);
    if (error != noErr) {
        return error;
    }
    error = MacSprites_Draw(21, 120, 60);
    if (error != noErr) {
        return error;
    }
    MacVideo_Present();
    return noErr;
}

static OSErr DrawActiveVideoTest(void)
{
    if (gShowLevelTest) {
        return MacGame_Start(&gLevelPack, 0);
    }
    MacGame_Stop();
    return DrawVideoTestPattern();
}

static void OpenVideoTest(Boolean showLevelTest)
{
    const ResFileInfo *graphics;
    OSErr error;

    if (MacVideo_GetWindow() != NULL) {
        SelectWindow(MacVideo_GetWindow());
        gShowLevelTest = showLevelTest;
        error = DrawActiveVideoTest();
        if (error != noErr) {
            Alert(kAlertVideoError, NULL);
        }
        return;
    }

    graphics = ResFiles_Get(MacEnv_WantsColor(&gEnv) ?
                            kResFileGraphicsColor : kResFileGraphicsBW);
    error = MacVideo_Open(MacEnv_WantsColor(&gEnv),
                          gEnv.hasQDExtensions,
                          gEnv.screenWidth, gEnv.screenHeight,
                          graphics->refNum, true);
    if (error != noErr) {
        Alert(kAlertVideoError, NULL);
        return;
    }
    gShowLevelTest = showLevelTest;
    error = MacSprites_Init(graphics->refNum);
    if (error == noErr) {
        error = DrawActiveVideoTest();
    }
    if (error != noErr) {
        MacSprites_Close();
        MacVideo_Close(MacVideo_GetWindow());
        gShowLevelTest = false;
        Alert(kAlertVideoError, NULL);
    }
}

static void SetVideoMode(Boolean fullScreen)
{
    OSErr error;

    if (MacVideo_GetWindow() == NULL) {
        return;
    }

    error = MacVideo_SetMode(fullScreen);
    if (error != noErr) {
        Alert(kAlertVideoError, NULL);
    }
}

static void SetVideoScale(MacVideoScale scale)
{
    OSErr error;

    if (MacVideo_GetWindow() == NULL ||
        !MacVideo_ScaleSupported(MacEnv_WantsColor(&gEnv), scale)) {
        return;
    }

    error = MacVideo_SetScale(scale);
    if (error != noErr) {
        Alert(kAlertVideoError, NULL);
        return;
    }
    error = DrawActiveVideoTest();
    if (error != noErr) {
        Alert(kAlertVideoError, NULL);
    }
}

static Boolean HandleVideoKey(const EventRecord *event)
{
    unsigned char character;

    if (MacVideo_GetWindow() == NULL ||
        FrontWindow() != MacVideo_GetWindow()) {
        return false;
    }

    character = (unsigned char)(event->message & charCodeMask);
    if ((event->modifiers & cmdKey) &&
        (character == 'w' || character == 'W')) {
        SetVideoMode(false);
        return true;
    }
    if (character == 0x1B) {
        SetVideoMode(!MacVideo_IsFullScreen());
        return true;
    }
    switch (character) {
    case '1':
        SetVideoScale(kMacVideoScale1x);
        return true;
    case '2':
        SetVideoScale(kMacVideoScale15x);
        return true;
    case '3':
        SetVideoScale(kMacVideoScale2x);
        return true;
    default:
        return false;
    }
}

static void DrawCLine(short line, const char *text)
{
    Str255 pstr;
    size_t len = strlen(text);

    if (len > 255) {
        len = 255;
    }
    pstr[0] = (unsigned char)len;
    memcpy(pstr + 1, text, len);

    MoveTo(DIAG_MARGIN, DIAG_MARGIN + DIAG_LINE_HEIGHT * (line + 1));
    DrawString(pstr);
}

static void PToC(const unsigned char *p, char *c, size_t size)
{
    size_t len = p[0];

    if (len >= size) {
        len = size - 1;
    }
    memcpy(c, p + 1, len);
    c[len] = '\0';
}

static void DrawDiagnostics(void)
{
    char buf[256];
    char name[64];
    char desc[128];
    short line = 0;
    int i;

    EraseRect(&gDiagWindow->portRect);
    TextFont(kFontIDMonaco);
    TextSize(9);

    sprintf(buf, "CPU %s  System %x.%x.%x  machine %d",
            MacEnv_ProcessorName(&gEnv),
            (gEnv.systemVersion >> 8) & 0xFF,
            (gEnv.systemVersion >> 4) & 0x0F,
            gEnv.systemVersion & 0x0F,
            gEnv.machineType);
    DrawCLine(line++, buf);

    sprintf(buf, "Screen %dx%d, %d bpp, Color QuickDraw: %s",
            gEnv.screenWidth, gEnv.screenHeight, gEnv.screenDepth,
            gEnv.hasColorQD ? "yes" : "no");
    DrawCLine(line++, buf);

    sprintf(buf, "Graphics set: %s",
            MacEnv_WantsColor(&gEnv) ? "Color" : "B&W");
    DrawCLine(line++, buf);
    line++;

    for (i = 0; i < kResFileCount; i++) {
        const ResFileInfo *info = ResFiles_Get((ResFileId)i);

        PToC(info->name, name, sizeof(name));
        if (info->refNum != -1) {
            sprintf(buf, "%-22s OK  v%d", name, info->formatVersion);
        } else {
            sprintf(buf, "%-22s %s (err %d)", name,
                    info->required ? "MISSING" : "absent", info->openError);
        }
        DrawCLine(line++, buf);

        if (info->refNum != -1) {
            PToC(info->description, desc, sizeof(desc));
            sprintf(buf, "    %s", desc);
            DrawCLine(line++, buf);
        }
    }

    if (gLevelLoadError == noErr) {
        sprintf(buf, "Levels: %u maps, bonus at %u",
                (unsigned)gLevelPack.levelCount,
                (unsigned)gLevelPack.bonusScore);
    } else {
        sprintf(buf, "Levels: unavailable (err %d)", gLevelLoadError);
    }
    DrawCLine(line, buf);
}

static void CreateDiagWindow(void)
{
    Rect bounds;
    short left = (gEnv.screenWidth - DIAG_WINDOW_WIDTH) / 2;
    short top = 60;

    SetRect(&bounds, left, top,
            left + DIAG_WINDOW_WIDTH, top + DIAG_WINDOW_HEIGHT);

    if (gEnv.hasColorQD) {
        gDiagWindow = NewCWindow(NULL, &bounds, "\pDigger",
                                 true, noGrowDocProc, (WindowPtr)-1,
                                 true, 0);
    } else {
        gDiagWindow = NewWindow(NULL, &bounds, "\pDigger",
                                true, noGrowDocProc, (WindowPtr)-1,
                                true, 0);
    }
    SetPort(gDiagWindow);
}

static void DoMenuCommand(long menuResult)
{
    short menuID = HiWord(menuResult);
    short item = LoWord(menuResult);

    if (menuID == kMenuApple) {
        if (item == kItemAbout) {
            Alert(kAlertAbout, NULL);
        } else {
            Str255 daName;
            GetMenuItemText(GetMenuHandle(kMenuApple), item, daName);
            OpenDeskAcc(daName);
        }
    } else if (menuID == kMenuFile && item == kItemQuit) {
        gQuit = true;
    } else if (menuID == kMenuGraphics) {
        if (item == kItemSpriteViewer) {
            if (!SpriteViewer_Open(MacEnv_WantsColor(&gEnv),
                                   gEnv.screenWidth, gEnv.screenHeight)) {
                Alert(kAlertViewerError, NULL);
            }
        } else if (item == kItemLevelTest) {
            OpenVideoTest(true);
        }
    } else if (menuID == kMenuSound && item == kItemSoundTest) {
        if (SoundTest_Open(gEnv.screenWidth, gEnv.screenHeight) != noErr) {
            Alert(kAlertSoundError, NULL);
        }
    } else if (menuID == kMenuDisplay) {
        switch (item) {
        case kItemVideoTest:
            OpenVideoTest(false);
            break;
        case kItemWindowed:
            SetVideoMode(false);
            break;
        case kItemFullScreen:
            SetVideoMode(true);
            break;
        case kItemScale1x:
            SetVideoScale(kMacVideoScale1x);
            break;
        case kItemScale15x:
            SetVideoScale(kMacVideoScale15x);
            break;
        case kItemScale2x:
            SetVideoScale(kMacVideoScale2x);
            break;
        }
    }
    HiliteMenu(0);
}

static void HandleMouseDown(EventRecord *event)
{
    WindowPtr window;
    short part = FindWindow(event->where, &window);

    switch (part) {
    case inMenuBar:
        DoMenuCommand(MenuSelect(event->where));
        break;
    case inSysWindow:
        SystemClick(event, window);
        break;
    case inDrag: {
        Rect limits = qd.screenBits.bounds;
        DragWindow(window, event->where, &limits);
        break;
    }
    case inGoAway:
        if (TrackGoAway(window, event->where)) {
            if (window == gDiagWindow) {
                gQuit = true;
            } else if (window == SoundTest_GetWindow()) {
                if (SoundTest_Close(window) != noErr) {
                    Alert(kAlertSoundError, NULL);
                }
            } else if (window == MacVideo_GetWindow()) {
                MacGame_Stop();
                MacSprites_Close();
                MacVideo_Close(window);
                gShowLevelTest = false;
            } else {
                SpriteViewer_Close(window);
            }
        }
        break;
    case inContent:
        if (window != FrontWindow()) {
            SelectWindow(window);
        }
        break;
    }
}

static void HandleEvent(EventRecord *event)
{
    switch (event->what) {
    case mouseDown:
        HandleMouseDown(event);
        break;
    case keyDown:
    case autoKey:
        {
            OSErr soundError;

            if (SoundTest_HandleKey(event, &soundError)) {
                if (soundError != noErr) {
                    Alert(kAlertSoundError, NULL);
                }
                break;
            }
        }
        if (SpriteViewer_HandleKey(event)) {
            break;
        }
        if (HandleVideoKey(event)) {
            break;
        }
        if (event->modifiers & cmdKey) {
            DoMenuCommand(MenuKey((char)(event->message & charCodeMask)));
        }
        break;
    case updateEvt: {
        WindowPtr window = (WindowPtr)event->message;
        BeginUpdate(window);
        if (window == gDiagWindow) {
            SetPort(window);
            DrawDiagnostics();
        } else if (window == SpriteViewer_GetWindow()) {
            SpriteViewer_Draw(window);
        } else if (window == SoundTest_GetWindow()) {
            SoundTest_Draw(window);
        } else if (window == MacVideo_GetWindow()) {
            MacVideo_Draw(window);
        }
        EndUpdate(window);
        break;
    }
    }
}

static void EventLoop(void)
{
    EventRecord event;
    Boolean soundErrorReported = false;
    Boolean gameWasActive = false;

    while (!gQuit) {
        Boolean gotEvent;
        Boolean gameActive;
        OSErr soundError;

        gameActive = MacGame_IsActive() &&
                     FrontWindow() == MacVideo_GetWindow();
        if (gEnv.hasWaitNextEvent) {
            unsigned long sleepTicks =
                MacSound_IsMusicActive() ? 1UL : 30UL;

            if (gameActive) {
                unsigned long frameTicks = MacTiming_TicksUntilFrame();

                if (frameTicks == 0) {
                    frameTicks = 1;
                }
                if (sleepTicks > frameTicks) {
                    sleepTicks = frameTicks;
                }
            }
            gotEvent = WaitNextEvent(everyEvent, &event, sleepTicks, NULL);
        } else {
            if (gameActive && MacTiming_TicksUntilFrame() > 0) {
                unsigned long finalTicks;

                Delay(1, &finalTicks);
            }
            SystemTask();
            gotEvent = GetNextEvent(everyEvent, &event);
        }
        if (gotEvent) {
            HandleEvent(&event);
        }
        soundError = MacSound_Update();
#ifdef DIGGER_AUDIO_DIAGNOSTICS
        SoundTest_Update();
#endif
        if (soundError != noErr) {
            if (!soundErrorReported) {
                Alert(kAlertSoundError, NULL);
                soundErrorReported = true;
            }
        } else {
            soundErrorReported = false;
        }

        gameActive = MacGame_IsActive() &&
                     FrontWindow() == MacVideo_GetWindow();
        if (gameActive) {
            OSErr gameError;

            if (!gameWasActive) {
                MacTiming_Init();
            }
            gameWasActive = true;
            if (MacTiming_FrameReady()) {
                gameError = MacGame_Update();
                if (gameError != noErr) {
                    MacGame_Stop();
                    gShowLevelTest = false;
                    Alert(kAlertVideoError, NULL);
                }
            }
        } else {
            gameWasActive = false;
        }
    }
}

int main(void)
{
    const ResFileInfo *levels;

    InitToolbox();
    MacEnv_Detect(&gEnv);
    MacInput_Init();
    MacTiming_Init();
    SetupMenus();

    if (!ResFiles_OpenAll(MacEnv_WantsColor(&gEnv))) {
        Alert(kAlertMissingFiles, NULL);
    }
    levels = ResFiles_Get(kResFileLevels);
    gLevelLoadError = MacLevels_Load(levels->refNum, &gLevelPack);
    if (gLevelLoadError != noErr && levels->refNum != -1) {
        Alert(kAlertLevelError, NULL);
    }

    CreateDiagWindow();
    EventLoop();

    if (MacVideo_GetWindow() != NULL) {
        MacGame_Stop();
        MacSprites_Close();
        MacVideo_Close(MacVideo_GetWindow());
    }
    if (MacSound_Shutdown() != noErr) {
        Alert(kAlertSoundError, NULL);
    }
    ResFiles_CloseAll();
    return 0;
}
