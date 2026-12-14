**Digger for Macintosh 68k** is a port of [Digger Remastered](http://www.digger.org) to the classic
Macintosh, built with the [Retro68](https://github.com/autc04/Retro68)
cross-compilation toolchain.

A single 68000 application runs on both:

| Machine | CPU | Display | QuickDraw | System |
|---|---|---|---|---|
| Macintosh SE | 68000 | 512x342, black and white | Classic | 6.0.5 or later |
| Macintosh IIsi | 68030 | 640x480, 256 colours | Color | 7.x |

Color QuickDraw is detected at launch and the matching graphics file is
loaded. The application includes monochrome Finder icon resources for System 6
and 4-bit color icons for System 7. Color icons display in System 7, and
monochrome icons have been verified in System 6.0.5 on the Macintosh SE using
Snow through Infinite Mac. The Finder caches icon information in the volume's
Desktop database, which may need rebuilding after installing an updated
application. The build marks the application as containing a Finder bundle and
supplies the matching `'DIGR'` signature resource so the Finder can register
its `'BNDL'` resources.

## Project status

Development follows the step-by-step plan described in
[docs/PLAN.md](docs/PLAN.md): build bootstrap, sprites, sounds, levels and
finally the game engine. Sprite, font, and title-screen resources are
generated for both display modes. Sound effects and music sequences are
stored in the separate sound resource file. The diagnostic window remains
the launch screen. Choose **Graphics > Sprite Viewer** to browse the sprites,
**Sound > Sound Test** to audition effects and music, or **Display > Video
Test** to exercise the offscreen video backend and scaled sprite blitter. The
video test starts full-screen below the menu bar; Escape or Command-W switches
to windowed mode. The menu remains available in either mode. Keys 1, 2, and 3
select the available scale modes. On the Macintosh SE, the choices are x1 and
x1.5; on the Macintosh IIsi, they are x1 and x2. In the sound test,
Left/Right selects effects, Up/Down selects music, Space plays an effect, M
plays music, and S stops playback. **Graphics > Level Test** draws the first
loaded level with its background tiles, terrain masks, bags, emeralds, and
starting Digger. Arrow keys move the preview Digger at the fixed game-frame
rate; movement has been verified on the Macintosh SE/System 6 and
Macintosh IIsi/System 7. The Digger now excavates terrain as it moves; this
new rendering behavior still needs emulator validation. Bags and emeralds
remain static level objects. Level resources are validated and loaded at
launch. Game-engine implementation remains in progress.

## AI disclaimer

I rely on generative AI for a substantial part of this project's research,
design, and implementation. I am primarily a Java and TypeScript/HTML5
developer, with very limited knowledge of C/C++ and the classic Macintosh
Toolbox. This is mainly a hobby project for fun. AI-generated code and advice
can be wrong, so changes need validation on the target environments where
possible.

## Distribution layout

The game is made of an application and four resource files that must stay in
the same folder:

| Finder name | Type | Content |
|---|---|---|
| `Digger` | `APPL` | Application |
| `Digger Sounds` | `DSND` | Sound effects and music |
| `Digger B&W Graphics` | `DGBW` | 1-bit sprites, font and title screen |
| `Digger Color Graphics` | `DGCL` | 8-bit sprites, font, title screen and palette |
| `Digger Levels` | `DLVL` | Level layouts |

All files use the creator code `DIGR`. The colour graphics file can be
omitted on black and white machines.

## Repository layout

```text
CMakeLists.txt      Build definition (Retro68 toolchain)
build.sh, build.ps1 Docker build scripts
cmake/              CMake helpers (resource files, disk image)
docs/               Plan, architecture and format documentation
res/app/            Application resources (menus, alerts, version)
res/files/          Sources of the external resource files
res/icons/          Source ICO for the application icon
res/generated/      Committed generated asset resources (fallback)
src/                C sources
  common/           Definitions shared by every layer
  platform/mac/     Macintosh Toolbox layer
tools/              Asset conversion scripts (Python 3)
tests/              Asset conversion tests
```

## Reference materials

The original DOS sources and Macintosh reference media are not included in
this repository, out of respect for their respective owners. Any local
`spec/` directory is ignored by Git.

## Building

### Prerequisites

- Docker (Docker Desktop on Windows).
- Git Bash or PowerShell.
- Python 3 in the Retro68 container image.

The Retro68 toolchain is provided by the `ghcr.io/autc04/retro68` image; no
local installation is required.

### Build commands

From Git Bash:

```bash
./build.sh
./build.sh --clean --build-dir build-retro68
```

From PowerShell:

```powershell
.\build.ps1
.\build.ps1 -Clean -BuildDir build-retro68
```

Both scripts mount the project in the container and run:

```bash
cmake -S . -B build-retro68 \
  -DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/m68k-apple-macos/cmake/retro68.toolchain.cmake
cmake --build build-retro68
```

Python 3 is required to set the application's Finder bundle flag. When source
inputs under `spec/digsrc` are available, CMake also regenerates the graphics,
sound and level Rez sources. Otherwise, it uses the committed generated
sources in `res/generated/`. The converters use only the Python standard
library.

To regenerate sprites, sounds and levels manually, provide authorized source
files under `spec/digsrc` first:

```bash
python tools/spr2rez.py --spec spec/digsrc
python tools/snd2rez.py --source spec/digsrc/sound.c
python tools/lev2rez.py --source spec/digsrc/main.c
```

Regenerate the application and resource-file Finder icons with:

```bash
python tools/icon2rez.py
```

The icon converter creates distinct Finder icons for the four resource files.
Preview sheets are written to `build/sprite-previews/`. Run the converter tests
with:

```bash
python -m unittest discover -s tests
```

Tests that require the original source files are skipped when they are not
available locally.

### Build outputs

| File | Description |
|---|---|
| `build-retro68/DiggerMac.dsk` | 1.4 MB HFS disk image with the application and all resource files |
| `build-retro68/Digger.bin` | Application (MacBinary) |
| `build-retro68/Digger *.bin` | Resource files (MacBinary) |

```mermaid
flowchart LR
    C[src/*.c] --> GCC[m68k gcc] --> APP[Digger.bin]
    R1[res/app/*.r] --> REZ1[Rez] --> APP
    GEN[tools/*.py] -->|generated .r| GRES[generated/*.r]
    GRES --> REZ2
    R2[res/files/*.r] --> REZ2[Rez] --> RES[Digger *.bin]
    APP --> HFS[hfsutils]
    RES --> HFS
    HFS --> DSK[DiggerMac.dsk]
```

## Testing

- Macintosh SE: Snow through [Infinite Mac](https://infinitemac.org) with
  System 6.0.5.
- Macintosh IIsi: [Basilisk II](https://basilisk.cebix.net/) with System 7.1
  in 256 colours, including the hosted emulator at
  [Infinite Mac](https://infinitemac.org).

Mount `DiggerMac.dsk` in the emulator, copy the folder content to the
startup disk if needed, then launch `Digger`.

### Audio diagnostic disk

Run `.\build.ps1 -AudioDiagnostics` in PowerShell or
`./build.sh --audio-diagnostics` in Bash to produce
`build-audio-diag/DiggerMac-AudioDiag.dsk`, separate from the normal image.

Open the diagnostic image in Snow through Infinite Mac with System 6.0.5,
then launch `Digger` from the **Digger Audio Diag** volume. Open
**Sound > Sound Test** and check that the window title is
**Digger Audio Diagnostic**.

1. Press Space to play **Firing**. If the system bombs, photograph or
   transcribe the last visible trace lines and the error ID before restarting.
2. Relaunch the app, select **Background** with the Down Arrow, and press M.
   If the system freezes, capture the last visible trace lines.

Trace entries are buffered in memory and redrawn at most every 30 ticks.
The newest entry is at the bottom. `...` means no return was recorded;
`->` shows the returned error code (`0` means success). Brackets show the
command number (`3` quiet, `4` flush, `42` frequency, `43` amplitude,
`81` sample buffer). Effect samples play asynchronously, so a successful
return does not mean playback has ended.

## License

Digger Remastered is Copyright (c) Andrew Jenner 1998-2004 and distributed
under the GNU General Public License version 2. This port is distributed
under the same license; see [COPYING](COPYING).
