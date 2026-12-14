/*
 * Digger for Macintosh 68k
 * Application resources: menus, alerts, version and memory requirements.
 */

#include "Menus.r"
#include "Dialogs.r"
#include "MacTypes.r"
#include "Processes.r"

resource 'MBAR' (128) {
    { 128, 129, 130, 131, 132 }
};

resource 'MENU' (128) {
    128, textMenuProc, 0x7FFFFFFD, enabled, apple,
    {
        "About Digger...", noIcon, noKey, noMark, plain;
        "-", noIcon, noKey, noMark, plain
    }
};

resource 'MENU' (129) {
    129, textMenuProc, allEnabled, enabled, "File",
    {
        "Quit", noIcon, "Q", noMark, plain
    }
};

resource 'MENU' (130) {
    130, textMenuProc, allEnabled, enabled, "Graphics",
    {
        "Sprite Viewer", noIcon, "V", noMark, plain;
        "Level Test", noIcon, "L", noMark, plain
    }
};

resource 'MENU' (131) {
    131, textMenuProc, allEnabled, enabled, "Sound",
    {
        "Sound Test", noIcon, "T", noMark, plain
    }
};

resource 'MENU' (132) {
    132, textMenuProc, allEnabled, enabled, "Display",
    {
        "Video Test", noIcon, "D", noMark, plain;
        "Windowed", noIcon, "W", noMark, plain;
        "Full Screen", noIcon, "F", noMark, plain;
        "1x Scale", noIcon, "1", noMark, plain;
        "1.5x Scale", noIcon, "2", noMark, plain;
        "2x Scale", noIcon, "3", noMark, plain
    }
};

resource 'ALRT' (128) {
    { 60, 60, 180, 400 },
    128,
    {
        OK, visible, sound1,
        OK, visible, sound1,
        OK, visible, sound1,
        OK, visible, sound1
    },
    centerMainScreen
};

resource 'DITL' (128) {
    {
        { 85, 250, 105, 320 },
        Button { enabled, "OK" };

        { 10, 20, 75, 320 },
        StaticText { disabled,
            "Digger for Macintosh 68k\n"
            "Based on Digger Remastered by Andrew Jenner.\n"
            "Distributed under the GNU GPL v2." }
    }
};

resource 'ALRT' (129) {
    { 60, 60, 180, 400 },
    129,
    {
        OK, visible, sound1,
        OK, visible, sound1,
        OK, visible, sound1,
        OK, visible, sound1
    },
    centerMainScreen
};

resource 'DITL' (129) {
    {
        { 85, 250, 105, 320 },
        Button { enabled, "OK" };

        { 10, 20, 75, 320 },
        StaticText { disabled,
            "Some Digger resource files are missing or have an "
            "incompatible version. Keep them in the same folder "
            "as the application." }
    }
};

resource 'ALRT' (130) {
    { 60, 60, 180, 400 },
    130,
    {
        OK, visible, sound1,
        OK, visible, sound1,
        OK, visible, sound1,
        OK, visible, sound1
    },
    centerMainScreen
};

resource 'DITL' (130) {
    {
        { 85, 250, 105, 320 },
        Button { enabled, "OK" };

        { 10, 20, 75, 320 },
        StaticText { disabled,
            "The sprite viewer could not be opened." }
    }
};

resource 'ALRT' (131) {
    { 60, 60, 180, 400 },
    131,
    {
        OK, visible, sound1,
        OK, visible, sound1,
        OK, visible, sound1,
        OK, visible, sound1
    },
    centerMainScreen
};

resource 'DITL' (131) {
    {
        { 85, 250, 105, 320 },
        Button { enabled, "OK" };

        { 10, 20, 75, 320 },
        StaticText { disabled,
            "The Sound Manager could not perform the requested operation." }
    }
};

resource 'ALRT' (132) {
    { 60, 60, 180, 400 },
    132,
    {
        OK, visible, sound1,
        OK, visible, sound1,
        OK, visible, sound1,
        OK, visible, sound1
    },
    centerMainScreen
};

resource 'DITL' (132) {
    {
        { 85, 250, 105, 320 },
        Button { enabled, "OK" };

        { 10, 20, 75, 320 },
        StaticText { disabled,
            "The level data is invalid or could not be loaded." }
    }
};

resource 'ALRT' (133) {
    { 60, 60, 180, 400 },
    133,
    {
        OK, visible, sound1,
        OK, visible, sound1,
        OK, visible, sound1,
        OK, visible, sound1
    },
    centerMainScreen
};

resource 'DITL' (133) {
    {
        { 85, 250, 105, 320 },
        Button { enabled, "OK" };

        { 10, 20, 75, 320 },
        StaticText { disabled,
            "The video buffer or display window could not be created." }
    }
};

resource 'vers' (1) {
    0x00, 0x01, development, 0x00,
    verUS,
    "0.1d0",
    "0.1d0, GNU GPL v2"
};

resource 'SIZE' (-1) {
    reserved,
    ignoreSuspendResumeEvents,
    reserved,
    cannotBackground,
    needsActivateOnFGSwitch,
    backgroundAndForeground,
    dontGetFrontClicks,
    ignoreChildDiedEvents,
    is32BitCompatible,
    notHighLevelEventAware,
    onlyLocalHLEvents,
    notStationeryAware,
    dontUseTextEditServices,
    reserved,
    reserved,
    reserved,
    1024 * 1024,
    768 * 1024
};
