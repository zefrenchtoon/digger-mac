## Sprite source data

The original CHARDES files have no headers. `cga.spr` and `vga.spr` each
contain 107 records of 1,024 bytes. Each record is a 32x32 byte-per-pixel
buffer. `mkg.c` supplies the logical sprite width and height and defines
special layouts for masks and background tiles.

For regular sprites, the CGA source contributes `width * 4` by `height`
pixels. VGA contributes `width * 8` by `height * 2` pixels. CGA color values
are read from the low three bits; the `ccol` mapping in `mkg.c` maps these to
four logical colors. Value 7 is transparent. VGA values 0-15 are palette
indices; `0xff` is transparent for ordinary sprites.

VGA mask records 80-85 use the low nibble to form the collision shape. These
are not ordinary transparency masks. Background sprites 87-94 are assembled
from two regions of their source record and do not have masks.

### Sprite catalogue

Dimensions are the extracted CGA and VGA pixel dimensions before the
generated scale variants. Mask-only records are marked in the final column.

| Index | Names | CGA size | VGA size | Notes |
|---:|---|---:|---:|---|
| 0 | `emerald` | 16x10 | 32x20 | |
| 1-18 | `sbag`, `rbag`, `lbag`, `fbag`, `gold1`, `gold2`, `gold3`, `nobbin3`, `nobbin2`, `nobbin1`, `nobbind`, `rhobbin1`, `rhobbin2`, `rhobbin3`, `rhobbind`, `lhobbin1`, `lhobbin2`, `lhobbin3` | 16x15 | 32x30 | |
| 19 | `lhobbind` | 16x14 | 32x28 | |
| 20 | `bonus` | 16x15 | 32x30 | |
| 21-44 | `rdigger3`, `rxdigger3`, `rdigger2`, `rxdigger2`, `rdigger1`, `rxdigger1`, `ldigger3`, `lxdigger3`, `ldigger2`, `lxdigger2`, `ldigger1`, `lxdigger1`, `udigger3`, `uxdigger3`, `udigger2`, `uxdigger2`, `udigger1`, `uxdigger1`, `ddigger3`, `dxdigger3`, `ddigger2`, `dxdigger2`, `ddigger1`, `dxdigger1` | 16x15 | 32x30 | |
| 45-68 | `rbigger3`, `rxbigger3`, `rbigger2`, `rxbigger2`, `rbigger1`, `rxbigger1`, `lbigger3`, `lxbigger3`, `lbigger2`, `lxbigger2`, `lbigger1`, `lxbigger1`, `ubigger3`, `uxbigger3`, `ubigger2`, `uxbigger2`, `ubigger1`, `uxbigger1`, `dbigger3`, `dxbigger3`, `dbigger2`, `dxbigger2`, `dbigger1`, `dxbigger1` | 16x15 | 32x30 | |
| 69-75 | `grave5`, `grave4`, `grave3`, `grave2`, `grave1`, `diggerd`, `biggerd` | 16x15 | 32x30 | |
| 76-79 | `liferight`, `lifeleft`, `elife`, `leftlife` | 16x12 | 32x24 | |
| 80-81 | `rightblob`, `leftblob` | 8x18 | 16x36 | VGA mask only |
| 82-85 | `topblob`, `bottomblob`, `furryblob`, `squareblob` | 24x6 or 24x8 | 48x12 or 48x16 | VGA mask only |
| 86 | `edigger` | 16x15 | 32x30 | Mask only |
| 87-94 | `back1` through `back8` | 20x4 | 40x8 | Background tiles |
| 95-106 | `fire1`, `fire2`, `fire3`, `exp1`, `exp2`, `exp3`, `fire1b`, `fire2b`, `fire3b`, `exp1b`, `exp2b`, `exp3b` | 8x8 | 16x16 | |

`cgatext.spr` and `vgatext.spr` contain 40 headerless 32x32 records in the
order `ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.:_ `. The used glyphs are 12x12
pixels for CGA and 24x24 for VGA. CGA nonzero pixels form a glyph mask. VGA
pixels retain their low-nibble palette index; `0xff` is converted to index 15.

`ctitle.bmp` is a 320x200 4-bit RLE4 bitmap. `vtitle.bmp` is a 640x400 4-bit
RLE4 bitmap. Their respective palettes are retained for color graphics, while
the CGA title and sprites are converted to 1-bit ordered-dither patterns.

## Generated resources

`tools/spr2rez.py` reads the metadata in `mkg.c`, the four CHARDES records,
and both title bitmaps. It emits the generated Rez sources in
`res/generated/`. CMake regenerates build-tree copies when Python 3 and local
reference inputs are available; the committed sources are the fallback. The
converter uses only the Python standard library and writes four PNG sprite
sheets to the preview directory.

Each resource file keeps the identity resources from `res/files/` and adds
the generated resources listed below. All multibyte values are unsigned
big-endian integers.

### `DSPR` sprite resources

The resource ID is `128 + spriteIndex * 2 + variant`. Variant 0 is x1;
variant 1 is x1.5 in the B&W file and x2 in the color file. Sprite indices
match the `gnames` order from `mkg.c`.

The 16-byte header contains eight 16-bit fields:

| Offset | Field | Meaning |
|---:|---|---|
| 0 | version | Format version, currently 1 |
| 2 | sprite index | Index in `mkg.c` |
| 4 | scale numerator | Requested logical scale |
| 6 | scale denominator | Requested logical scale |
| 8 | width | Variant width in pixels |
| 10 | height | Variant height in pixels |
| 12 | pixel format | 1: packed 1-bit; 2: 8-bit palette indices |
| 14 | flags | Pixel, mask, and mask-semantics flags |

The pixel payload follows the header, then the optional mask. Packed 1-bit
rows are MSB-first with a stride of `(width + 7) / 8` bytes. In B&W sprite
pixels, 1 means black. Color sprite pixels are palette indices 0-15. Mask
rows use the same packed layout; ordinary masks have 1 for transparent.
Shape masks preserve the source-specific mask data: set bits leave the
destination unchanged, while clear bits draw the sprite pixel. Mask-only
terrain shapes draw color zero through the clear bits: black in B&W and
palette index 0 in color.

Flags are `0x0001` for pixel data, `0x0002` for mask data, `0x0004` for a
transparency mask, and `0x0008` for a source-shape mask. If pixel or mask data
is absent, its flag is clear and its payload is omitted.

B&W variants are x1 (320x200 logical source) and x1.5 (480x300). The CGA
colors are dithered with a 4x4 Bayer matrix before scaling. Color x1 is
sampled from the VGA data at 320x200; color x2 retains the native 640x400
pixels.

### `DFNT` font resources

Resource IDs 128 and 129 contain the x1 and larger font variants. The
16-byte header fields are version, scale numerator, scale denominator, width,
height, glyph count, pixel format, and reserved; each field is 16 bits.
Header field 12 selects packed 1-bit glyph masks or 8-bit palette indices.
The 40 ASCII character codes follow the header, then fixed-size glyphs in the
same order. B&W font bits mark glyph pixels; color font pixels retain their
palette indices.

### `DTIL` title resources

Resource IDs 128 and 129 contain the x1 and larger title variants. The
16-byte header fields are version, scale numerator, scale denominator, width,
height, pixel format, and two reserved fields; each field is 16 bits. The
pixel data follows the header, using the `DSPR` packed 1-bit or 8-bit indexed
pixel layout. B&W variants are 320x200 and 480x300; color variants are
320x200 and 640x400.

### `clut` color table

The color graphics file has a standard QuickDraw `clut` resource with ID 128
and 16 entries. Its payload is the standard `ColorTable` layout: a 32-bit
seed, 16-bit flags, 16-bit entry count minus one, then 16 `ColorSpec` records.
Each record contains a 16-bit palette index and three 16-bit RGB components.

## Sound source inventory

`spec/digsrc/sounds.txt` names the game's sound events. `sound.c` implements
their timing and music sequences; `newsnd.c` and `newsnd2.c` translate the
speaker timer state into digital samples.

| Sound | Source routine or sequence | Playback |
|---|---|---|
| Background music | `backgjingle[]`, `music(1)` | Looping note sequence |
| Bonus music | `bonusjingle[]`, `music(0)` | Looping note sequence |
| Death music | `dirge[]`, `music(2)` | Looping note sequence |
| Level-complete jingle | `newlevjingle[]`, `soundlevdone()` | One-shot sequence |
| Firing and explosion | `soundfire()` / `soundexplode()` | Per-fireball effects |
| Emerald sounds | `soundem()` / `soundemerald()` | One-shot and eight pitches |
| Bag wobble and fall | `soundwobble()` / `soundfall()` | Loop and captured sweep |
| Bag breaking and gold | `soundbreak()` / `soundgold()` | One-shot effects |
| Bonus start and end | `soundbonus()` | Repeating effect |
| Monster eaten | `soundeatm()` | One-shot effect |
| Extra life | `sound1up()` | One-shot effect |
| Digger dying | `soundddie()` | One-shot effect |

The sound interrupt updates the timer state at approximately 72.8 Hz. The
speaker emulation is driven by timer periods and effect envelopes rather than
recorded source audio. The conversion stage must preserve these event timings;
music remains represented as note sequences for runtime synthesis.

## Generated sound resources

`tools/snd2rez.py` reads `sound.c`, generates the effect samples from their
timer-period sequences, and copies the music note data into the `Digger Sounds`
resource file. The output is committed in `res/generated/sounds.r` and
regenerated by CMake when Python 3 and the local source file are available.

### `snd ` sampled-sound resources

Sound effects use standard format 2 Sound Manager resources at IDs 128-146.
They contain mono, unsigned 8-bit PCM at 11,025 Hz. The generated waveform
maps timer periods to square-wave samples at values 88 and 168 around silence
at 128; a timer period of zero is silence. The firing sound uses a fixed random
seed so generated resources remain reproducible.

| IDs | Sounds |
|---:|---|
| 128-130 | Firing, explosion, emerald pickup |
| 131-138 | Emerald pitches 1-8 |
| 139-146 | Bag wobble, bag falling, bag breaking, gold, bonus, monster eaten, extra life, Digger dying |

The resource begins with format 2, a zero reference count, one `bufferCmd`
with a data offset, and a standard `SoundHeader`. The header starts at byte 14:

| Offset | Field | Meaning |
|---:|---|---|
| 0 | sample pointer | Zero; sample data follows the header |
| 4 | sample count | Number of unsigned 8-bit samples |
| 8 | sample rate | 16.16 fixed-point samples per second |
| 12 | loop start | First sample of a loop, or zero |
| 16 | loop end | Exclusive loop end, or zero |
| 20 | encoding | Zero for standard 8-bit samples |
| 21 | base frequency | MIDI note 60 |

The bag-wobble and bonus effects have loop points. The bag-fall sample captures
365 sound ticks because the original effect continuously changes pitch.
For compatibility with Sound Manager versions before System 7, playback uses
the low-level `bufferCmd` interface rather than `SndPlay`; the resource header
is validated and its sample Handle remains locked during playback.

### `DSEQ` music sequences

Music and the level-complete jingle use `DSEQ` resources at IDs 128-131. The
24-byte header and note records are big-endian:

| Offset | Field | Meaning |
|---:|---|---|
| 0 | version | Format version, currently 1 |
| 2 | sequence ID | 0: bonus, 1: background, 2: death, 3: level complete |
| 4 | timer clock | Original speaker timer clock, 1,193,181 Hz |
| 8 | tick divisor | Original update divisor, 16,384 |
| 10 | note count | Number of following note records |
| 12 | flags | Bit 0 marks a looping sequence |
| 14 | maximum volume | Original music envelope value |
| 16 | attack rate | Original music envelope value |
| 18 | sustain level | Original music envelope value |
| 20 | decay rate | Original music envelope value |
| 22 | release rate | Original music envelope value |

Each eight-byte note record contains a 16-bit timer period, duration in sound
ticks, note width in ticks, the nearest MIDI note, and one reserved byte. MIDI
note 255 marks the `0x7d00` timer period, which is a rest. Note width marks
when the release stage starts. Bonus, background, and death music use their
original duration scales (3, 6, and 10 ticks per source unit) and note-width
rules; the level-complete sequence uses 20 ticks per note with no music
envelope. The first three sequences loop; the level-complete jingle does not.

The Sound Manager backend uses the MIDI value to play notes on `noteSynth` and
converts sound ticks to the synth's half-millisecond duration units. It maps
the original per-tick volume envelope to a per-note amplitude and queues
`quietCmd` after each timed note. Effects use a separate `sampledSynth`
channel. **Sound > Sound Test** provides an interactive resource check.

## Level resources

The original DLF level file stores a 16-bit little-endian bonus-life threshold
followed by eight 15x10 maps as 1,200 ASCII bytes. `tools/lev2rez.py` splits
the maps into eight raw `'DLEV'` resources and writes a `'DIDX'` index. The
index's version, level count, score and resource IDs are encoded as
big-endian 16-bit values for the Macintosh resource format. The default
threshold is 20,000; `--bonus-score` can set a different value when
generating a custom pack.

`'DIDX'` resource 128 has a 22-byte payload:

| Offset | Field | Meaning |
|---:|---|---|
| 0 | version | Format version, currently 1 |
| 2 | level count | Number of indexed levels |
| 4 | bonus score | Score threshold for an extra life |
| 6 | resource IDs | Eight 16-bit `'DLEV'` IDs, in play order |

Each `'DLEV'` resource contains exactly 150 bytes in row-major order. Resource
IDs 128-135 represent levels 1-8; each byte is one ASCII cell:

| Symbol | Meaning |
|---|---|
| `S` | Sphere |
| `B` | Bag |
| `H` | Horizontal tunnel |
| `V` | Vertical tunnel |
| `C` | Crystal |
| Space | Earth |

The generated source is committed in `res/generated/levels.r` and regenerated
by CMake when Python 3 and `spec/digsrc/main.c` are available locally.

At launch, `MacLevels_Load` checks the index size, pack version, level count,
and unique positive resource IDs. It then verifies that every map contains
exactly 150 bytes and only supported cell symbols. The application receives
the pack only after all eight maps pass validation.

## Finder icons

`tools/icon2rez.py` converts `res/icons/digger.ico` into classic Finder icon
resources in `res/generated/finder_icons.r`. The original Digger icon is used
for the application; the four resource files receive category-specific icons.
Each icon has a 32x32 and 16x16 monochrome mask/bitmap and 4-bit color variant.
`BNDL` maps each icon family through `'ICN#'` and each file reference through
`'FREF'`. The Finder locates the related `'ics#'`, `'icl4'` and `'ics4'`
resources using the same resource ID. The monochrome variants target System 6,
while the 4-bit color variants are available to System 7. Monochrome icons are
verified under System 6.0.5 on the Macintosh SE in Snow through Infinite Mac.
The application includes a `'DIGR'` signature resource with ID 0, referenced
by `'BNDL'`. Its Finder `hasBundle` flag must be set for the Finder to register
the bundle. The build sets this flag and clears `hasBeenInited` in the
MacBinary header before the file is copied to the HFS disk image. Finder caches
icon information in each volume's Desktop database; rebuild it after
installing an updated application if the icons do not refresh.
