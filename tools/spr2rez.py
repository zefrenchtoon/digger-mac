#!/usr/bin/env python3
"""Convert Digger CHARDES sprite, font, and title assets to Rez resources."""

from __future__ import annotations

import argparse
import re
import struct
import zlib
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable, Sequence


RESOURCE_ID_BASE = 128
RESOURCE_VERSION = 1
PIXEL_FORMAT_1BPP = 1
PIXEL_FORMAT_INDEXED8 = 2
FLAG_HAS_PIXELS = 0x0001
FLAG_HAS_MASK = 0x0002
FLAG_MASK_TRANSPARENCY = 0x0004
FLAG_MASK_SHAPE = 0x0008
FONT_CODES = b"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.:_ "
CGACOLOR_TO_PALETTE = (0, 1, 3, 7)
CGACOLOR_MAP = (0, 0, 1, 0, 2, 0, 3, 0)
BAYER_4X4 = (
    (0, 8, 2, 10),
    (12, 4, 14, 6),
    (3, 11, 1, 9),
    (15, 7, 13, 5),
)


@dataclass(frozen=True)
class SpriteSpec:
    index: int
    name: str
    width: int
    height: int


@dataclass(frozen=True)
class SpriteView:
    name: str
    width: int
    height: int
    pixel_format: int
    pixels: bytes
    mask: bytes
    mask_kind: int


def _initializer(source: str, declaration: str) -> str:
    match = re.search(
        declaration + r"\s*=\s*\{(.*?)\}\s*;",
        source,
        re.DOTALL,
    )
    if match is None:
        raise ValueError(f"Cannot find {declaration} initializer in mkg.c")
    return match.group(1)


def parse_sprite_specs(mkg_path: Path) -> list[SpriteSpec]:
    source = mkg_path.read_text(encoding="latin-1")
    count_match = re.search(r"^\s*#define\s+nspr\s+(\d+)", source, re.MULTILINE)
    if count_match is None:
        raise ValueError("Cannot find nspr definition in mkg.c")
    expected_count = int(count_match.group(1))

    names = re.findall(
        r'"([^"]+)"',
        _initializer(source, r"char\s*\*\s*gnames\s*\[\s*\]"),
    )

    def parse_dimensions(name: str) -> list[int]:
        values = re.findall(
            r"\d+",
            _initializer(source, rf"int\s+{name}\s*\[\s*\]"),
        )
        return [int(value) for value in values]

    heights = parse_dimensions("heights")
    widths = parse_dimensions("widths")
    if not (len(names) == len(heights) == len(widths) == expected_count):
        raise ValueError(
            "mkg.c sprite metadata count mismatch: "
            f"{len(names)} names, {len(widths)} widths, "
            f"{len(heights)} heights, expected {expected_count}"
        )
    if len(set(names)) != len(names):
        raise ValueError("mkg.c contains duplicate sprite names")
    return [
        SpriteSpec(index, names[index], widths[index], heights[index])
        for index in range(expected_count)
    ]


def load_records(path: Path, expected_count: int) -> list[bytes]:
    source = path.read_bytes()
    expected_size = expected_count * 1024
    if len(source) != expected_size:
        raise ValueError(
            f"{path} has {len(source)} bytes; expected {expected_size}"
        )
    return [source[offset : offset + 1024] for offset in range(0, len(source), 1024)]


def decode_rle4_bitmap_bytes(source: bytes, label: str = "bitmap") -> tuple[
    int, int, list[int], list[tuple[int, int, int]]
]:
    if len(source) < 54 or source[:2] != b"BM":
        raise ValueError(f"{label} is not a supported BMP file")

    pixel_offset = struct.unpack_from("<I", source, 10)[0]
    dib_size = struct.unpack_from("<I", source, 14)[0]
    if dib_size < 40 or len(source) < 14 + dib_size:
        raise ValueError(f"{label} has an unsupported BMP header")

    width, signed_height, planes, bits_per_pixel, compression = struct.unpack_from(
        "<iiHHI", source, 18
    )
    colors_used = struct.unpack_from("<I", source, 46)[0]
    if (
        width <= 0
        or signed_height <= 0
        or planes != 1
        or bits_per_pixel != 4
        or compression != 2
    ):
        raise ValueError(f"{label} must be a bottom-up 4-bit RLE BMP")

    height = signed_height
    palette_count = colors_used or 16
    palette_start = 14 + dib_size
    palette_end = palette_start + palette_count * 4
    if palette_count < 16 or palette_end > len(source) or pixel_offset < palette_end:
        raise ValueError(f"{label} has an incomplete 16-colour palette")

    palette = []
    for index in range(16):
        blue, green, red, _reserved = struct.unpack_from(
            "<BBBB", source, palette_start + index * 4
        )
        palette.append((red, green, blue))

    pixels = [0] * (width * height)
    position = pixel_offset
    encoded_x = 0
    encoded_y = 0

    def write_pixel(x: int, y: int, value: int) -> None:
        if x < 0 or x >= width or y < 0 or y >= height:
            raise ValueError(f"{label} RLE data writes outside the bitmap")
        pixels[(height - 1 - y) * width + x] = value

    while position + 1 < len(source):
        count, value = source[position], source[position + 1]
        position += 2
        if count:
            high, low = value >> 4, value & 0x0F
            for offset in range(count):
                write_pixel(
                    encoded_x + offset,
                    encoded_y,
                    high if offset % 2 == 0 else low,
                )
            encoded_x += count
            continue

        if value == 0:
            encoded_x = 0
            encoded_y += 1
        elif value == 1:
            break
        elif value == 2:
            if position + 1 >= len(source):
                raise ValueError(f"{label} has a truncated RLE delta")
            encoded_x += source[position]
            encoded_y += source[position + 1]
            position += 2
        else:
            literal_count = value
            byte_count = (literal_count + 1) // 2
            if position + byte_count > len(source):
                raise ValueError(f"{label} has truncated RLE literals")
            for offset in range(literal_count):
                packed = source[position + offset // 2]
                nibble = packed >> 4 if offset % 2 == 0 else packed & 0x0F
                write_pixel(encoded_x + offset, encoded_y, nibble)
            encoded_x += literal_count
            position += byte_count
            if byte_count % 2:
                position += 1
                if position > len(source):
                    raise ValueError(f"{label} has truncated RLE padding")

    return width, height, pixels, palette


def decode_rle4_bitmap(path: Path) -> tuple[
    int, int, list[int], list[tuple[int, int, int]]
]:
    return decode_rle4_bitmap_bytes(path.read_bytes(), str(path))


def resize_nearest(
    pixels: Sequence[int], width: int, height: int, numerator: int, denominator: int
) -> tuple[int, int, bytes]:
    if width <= 0 or height <= 0 or numerator <= 0 or denominator <= 0:
        raise ValueError("Raster dimensions and scale must be positive")
    out_width = max(1, (width * numerator + denominator // 2) // denominator)
    out_height = max(1, (height * numerator + denominator // 2) // denominator)
    output = bytearray(out_width * out_height)
    for y in range(out_height):
        source_y = min(height - 1, y * denominator // numerator)
        for x in range(out_width):
            source_x = min(width - 1, x * denominator // numerator)
            output[y * out_width + x] = pixels[source_y * width + source_x]
    return out_width, out_height, bytes(output)


def pack_1bpp_rows(pixels: Sequence[int], width: int, height: int) -> bytes:
    stride = (width + 7) // 8
    output = bytearray(stride * height)
    for y in range(height):
        for x in range(width):
            if pixels[y * width + x]:
                output[y * stride + x // 8] |= 0x80 >> (x % 8)
    return bytes(output)


def luminance(rgb: tuple[int, int, int]) -> int:
    red, green, blue = rgb
    return (299 * red + 587 * green + 114 * blue) // 1000


def bw_pixel(luma: int, x: int, y: int) -> int:
    threshold = BAYER_4X4[y % 4][x % 4] * 16 + 8
    return int(luma < threshold)


def _cga_source_pixels(record: bytes, spec: SpriteSpec) -> list[int]:
    width = spec.width * 4
    return [
        record[y * 32 + x]
        for y in range(spec.height)
        for x in range(width)
    ]


def _vga_source_pixels(record: bytes, width: int, height: int) -> list[int]:
    return [record[y * 32 + x] for y in range(height) for x in range(width)]


def _cga_mask(record: bytes, spec: SpriteSpec) -> list[int]:
    source_width = spec.width * 4
    return [
        int(record[y * 32 + x] & 0x07 == 0x07)
        for y in range(spec.height)
        for x in range(source_width)
    ]


def _vga_mask(record: bytes, spec: SpriteSpec) -> tuple[int, int, list[int], int]:
    if spec.index in (80, 81):
        width, height = spec.width * 8, 36
        mask = []
        for y in range(32):
            mask.extend(
                int(record[y * 32 + x] & 0x0F != 0)
                for x in range(width)
            )
        for y in range(4):
            mask.extend(
                int(record[y * 32 + 16 + x] & 0x0F != 0)
                for x in range(width)
            )
        return width, height, mask, FLAG_MASK_SHAPE

    if spec.index in (82, 83, 84, 85):
        width, height = spec.width * 8, spec.height * 2
        mask = []
        for y in range(height):
            mask.extend(
                int(record[y * 32 + x] & 0x0F != 0)
                for x in range(32)
            )
            mask.extend(
                int(record[(y + 16) * 32 + x] & 0x0F != 0)
                for x in range(width - 32)
            )
        return width, height, mask, FLAG_MASK_SHAPE

    width, height = spec.width * 8, spec.height * 2
    mask = [
        int(record[y * 32 + x] & 0x80 != 0)
        for y in range(height)
        for x in range(width)
    ]
    return width, height, mask, FLAG_MASK_TRANSPARENCY


def _vga_background_pixels(record: bytes, spec: SpriteSpec) -> tuple[int, int, list[int]]:
    width, height = spec.width * 8, 8
    pixels = []
    for y in range(height):
        pixels.extend(record[y * 32 + x] & 0x0F for x in range(32))
        pixels.extend(record[(y + 16) * 32 + x] & 0x0F for x in range(width - 32))
    return width, height, pixels


def _format_sprite_resource(
    spec: SpriteSpec,
    scale_num: int,
    scale_den: int,
    width: int,
    height: int,
    pixel_format: int,
    pixels: bytes | None,
    mask: bytes | None,
    mask_kind: int,
) -> bytes:
    flags = 0
    if pixels is not None:
        flags |= FLAG_HAS_PIXELS
    if mask is not None:
        flags |= FLAG_HAS_MASK | mask_kind
    header = struct.pack(
        ">HHHHHHHH",
        RESOURCE_VERSION,
        spec.index,
        scale_num,
        scale_den,
        width,
        height,
        pixel_format,
        flags,
    )
    return header + (pixels or b"") + (mask or b"")


def _format_font_resource(
    scale_num: int,
    scale_den: int,
    width: int,
    height: int,
    pixel_format: int,
    glyphs: Sequence[bytes],
) -> bytes:
    header = struct.pack(
        ">HHHHHHHH",
        RESOURCE_VERSION,
        scale_num,
        scale_den,
        width,
        height,
        len(FONT_CODES),
        pixel_format,
        0,
    )
    return header + FONT_CODES + b"".join(glyphs)


def _format_title_resource(
    scale_num: int,
    scale_den: int,
    width: int,
    height: int,
    pixel_format: int,
    pixels: bytes,
) -> bytes:
    header = struct.pack(
        ">HHHHHHHH",
        RESOURCE_VERSION,
        scale_num,
        scale_den,
        width,
        height,
        pixel_format,
        0,
        0,
    )
    return header + pixels


def _rez_data(data: bytes) -> list[str]:
    return [
        f'    $"{data[offset : offset + 32].hex().upper()}"'
        for offset in range(0, len(data), 32)
    ]


def _rez_resource(
    resource_type: str, resource_id: int, name: str, data: bytes
) -> list[str]:
    return [
        f'data \'{resource_type}\' ({resource_id}, "{name}") {{',
        *_rez_data(data),
        "};",
        "",
    ]


def _write_rez(path: Path, resources: Iterable[Sequence[str]]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    lines = ['#include "MacTypes.r"', ""]
    for resource in resources:
        lines.extend(resource)
    path.write_text("\n".join(lines), encoding="ascii", newline="\n")


def _make_bw_sprites(
    specs: Sequence[SpriteSpec],
    records: Sequence[bytes],
    cga_palette: Sequence[tuple[int, int, int]],
) -> tuple[list[list[str]], list[SpriteView], list[SpriteView]]:
    resources: list[list[str]] = []
    scale_views: list[list[SpriteView]] = [[], []]

    for spec, record in zip(specs, records):
        source_width = spec.width * 4
        has_pixels = spec.index < 80 or spec.index >= 87
        has_mask = spec.index < 87 or spec.index >= 95
        source_values = _cga_source_pixels(record, spec)
        source_bits = []
        if has_pixels:
            for index, value in enumerate(source_values):
                color = CGACOLOR_MAP[value & 0x07]
                palette_index = CGACOLOR_TO_PALETTE[color]
                x, y = index % source_width, index // source_width
                source_bits.append(
                    bw_pixel(luminance(cga_palette[palette_index]), x, y)
                )
        source_mask = _cga_mask(record, spec) if has_mask else None

        for variant, (scale_num, scale_den) in enumerate(((1, 1), (3, 2))):
            if has_pixels:
                width, height, scaled_bits = resize_nearest(
                    source_bits, source_width, spec.height, scale_num, scale_den
                )
                pixel_data = pack_1bpp_rows(scaled_bits, width, height)
            else:
                width, height, pixel_data = (
                    source_width,
                    spec.height,
                    None,
                )
                if scale_num != scale_den:
                    width, height = (
                        (source_width * scale_num + scale_den // 2) // scale_den,
                        (spec.height * scale_num + scale_den // 2) // scale_den,
                    )

            if source_mask is not None:
                mask_width, mask_height, scaled_mask = resize_nearest(
                    source_mask, source_width, spec.height, scale_num, scale_den
                )
                if (mask_width, mask_height) != (width, height):
                    raise ValueError(f"Scaled CGA mask dimensions differ for {spec.name}")
                mask_data = pack_1bpp_rows(scaled_mask, width, height)
                mask_kind = (
                    FLAG_MASK_SHAPE
                    if 80 <= spec.index <= 85
                    else FLAG_MASK_TRANSPARENCY
                )
            else:
                mask_data = None
                mask_kind = 0

            resource_id = RESOURCE_ID_BASE + spec.index * 2 + variant
            variant_name = "x1" if variant == 0 else "x1.5"
            payload = _format_sprite_resource(
                spec,
                scale_num,
                scale_den,
                width,
                height,
                PIXEL_FORMAT_1BPP,
                pixel_data,
                mask_data,
                mask_kind,
            )
            resources.append(
                _rez_resource(
                    "DSPR",
                    resource_id,
                    f"Sprite {spec.index:03d} {spec.name} {variant_name}",
                    payload,
                )
            )
            scale_views[variant].append(
                SpriteView(
                    spec.name,
                    width,
                    height,
                    PIXEL_FORMAT_1BPP,
                    bytes(scaled_bits) if has_pixels else b"",
                    bytes(scaled_mask) if source_mask is not None else b"",
                    mask_kind,
                )
            )
    return resources, scale_views[0], scale_views[1]


def _make_color_sprites(
    specs: Sequence[SpriteSpec], records: Sequence[bytes]
) -> tuple[list[list[str]], list[SpriteView], list[SpriteView]]:
    resources: list[list[str]] = []
    scale_views: list[list[SpriteView]] = [[], []]
    data_indices = set(range(80)) | set(range(87, len(specs)))

    for spec, record in zip(specs, records):
        has_pixels = spec.index in data_indices
        source_mask = None
        mask_kind = 0

        if 87 <= spec.index <= 94:
            source_width, source_height, source_values = _vga_background_pixels(
                record, spec
            )
        else:
            source_width, source_height = spec.width * 8, spec.height * 2
            source_values = (
                _vga_source_pixels(record, source_width, source_height)
                if has_pixels
                else []
            )
        if spec.index <= 86 or spec.index >= 95:
            mask_width, mask_height, source_mask, mask_kind = _vga_mask(record, spec)
            if (mask_width, mask_height) != (source_width, source_height):
                raise ValueError(f"VGA sprite and mask dimensions differ for {spec.name}")

        for variant, (scale_num, source_num, source_den) in enumerate(
            ((1, 1, 2), (2, 1, 1))
        ):
            if has_pixels:
                width, height, scaled_values = resize_nearest(
                    source_values, source_width, source_height, source_num, source_den
                )
                if 87 <= spec.index <= 94:
                    pixel_data = bytes(value & 0x0F for value in scaled_values)
                else:
                    pixel_data = bytes(
                        0 if value == 0xFF else value & 0x0F
                        for value in scaled_values
                    )
                if source_mask is not None:
                    mask_width, mask_height, scaled_mask = resize_nearest(
                        source_mask,
                        source_width,
                        source_height,
                        source_num,
                        source_den,
                    )
                    if (mask_width, mask_height) != (width, height):
                        raise ValueError(
                            f"Scaled VGA mask dimensions differ for {spec.name}"
                        )
                    mask_data = pack_1bpp_rows(scaled_mask, width, height)
                else:
                    mask_data = None
            else:
                width, height, scaled_mask = resize_nearest(
                    source_mask or [], source_width, source_height, source_num, source_den
                )
                pixel_data = None
                mask_data = pack_1bpp_rows(scaled_mask, width, height)

            payload = _format_sprite_resource(
                spec,
                scale_num,
                1,
                width,
                height,
                PIXEL_FORMAT_INDEXED8,
                pixel_data,
                mask_data,
                mask_kind if mask_data is not None else 0,
            )
            resource_id = RESOURCE_ID_BASE + spec.index * 2 + variant
            variant_name = "x1" if variant == 0 else "x2"
            resources.append(
                _rez_resource(
                    "DSPR",
                    resource_id,
                    f"Sprite {spec.index:03d} {spec.name} {variant_name}",
                    payload,
                )
            )
            scale_views[variant].append(
                SpriteView(
                    spec.name,
                    width,
                    height,
                    PIXEL_FORMAT_INDEXED8,
                    pixel_data or b"",
                    bytes(scaled_mask) if mask_data is not None else b"",
                    mask_kind,
                )
            )
    return resources, scale_views[0], scale_views[1]


def _make_bw_fonts(records: Sequence[bytes]) -> list[list[str]]:
    resources = []
    source_glyphs = []
    for record in records:
        glyph = [
            int(record[y * 32 + x] != 0)
            for y in range(12)
            for x in range(12)
        ]
        source_glyphs.append(glyph)

    for variant, (scale_num, scale_den) in enumerate(((1, 1), (3, 2))):
        glyphs = []
        width = height = 12
        for source in source_glyphs:
            width, height, scaled = resize_nearest(source, 12, 12, scale_num, scale_den)
            glyphs.append(pack_1bpp_rows(scaled, width, height))
        payload = _format_font_resource(
            scale_num,
            scale_den,
            width,
            height,
            PIXEL_FORMAT_1BPP,
            glyphs,
        )
        resources.append(
            _rez_resource(
                "DFNT",
                RESOURCE_ID_BASE + variant,
                "Digger B&W Font x1" if variant == 0 else "Digger B&W Font x1.5",
                payload,
            )
        )
    return resources


def _make_color_fonts(records: Sequence[bytes]) -> list[list[str]]:
    resources = []
    source_glyphs = [
        [record[y * 32 + x] & 0x0F for y in range(24) for x in range(24)]
        for record in records
    ]
    for variant, (scale_num, source_num, source_den) in enumerate(
        ((1, 1, 2), (2, 1, 1))
    ):
        glyphs = []
        for source in source_glyphs:
            width, height, scaled = resize_nearest(
                source, 24, 24, source_num, source_den
            )
            glyphs.append(scaled)
        payload = _format_font_resource(
            scale_num,
            1,
            width,
            height,
            PIXEL_FORMAT_INDEXED8,
            glyphs,
        )
        resources.append(
            _rez_resource(
                "DFNT",
                RESOURCE_ID_BASE + variant,
                "Digger Color Font x1" if variant == 0 else "Digger Color Font x2",
                payload,
            )
        )
    return resources


def _make_bw_titles(
    pixels: Sequence[int],
    palette: Sequence[tuple[int, int, int]],
) -> list[list[str]]:
    source_width, source_height = 320, 200
    source_bits = [
        bw_pixel(luminance(palette[value]), index % source_width, index // source_width)
        for index, value in enumerate(pixels)
    ]
    resources = []
    for variant, (scale_num, scale_den) in enumerate(((1, 1), (3, 2))):
        width, height, scaled = resize_nearest(
            source_bits, source_width, source_height, scale_num, scale_den
        )
        payload = _format_title_resource(
            scale_num,
            scale_den,
            width,
            height,
            PIXEL_FORMAT_1BPP,
            pack_1bpp_rows(scaled, width, height),
        )
        resources.append(
            _rez_resource(
                "DTIL",
                RESOURCE_ID_BASE + variant,
                "Digger B&W Title x1" if variant == 0 else "Digger B&W Title x1.5",
                payload,
            )
        )
    return resources


def _make_color_titles(pixels: Sequence[int]) -> list[list[str]]:
    resources = []
    for variant, (scale_num, source_num, source_den) in enumerate(
        ((1, 1, 2), (2, 1, 1))
    ):
        width, height, scaled = resize_nearest(
            pixels, 640, 400, source_num, source_den
        )
        payload = _format_title_resource(
            scale_num,
            1,
            width,
            height,
            PIXEL_FORMAT_INDEXED8,
            bytes(value & 0x0F for value in scaled),
        )
        resources.append(
            _rez_resource(
                "DTIL",
                RESOURCE_ID_BASE + variant,
                "Digger Color Title x1" if variant == 0 else "Digger Color Title x2",
                payload,
            )
        )
    return resources


def _make_clut_resource(palette: Sequence[tuple[int, int, int]]) -> list[str]:
    table = bytearray(struct.pack(">IHH", 0, 0, len(palette) - 1))
    for index, (red, green, blue) in enumerate(palette):
        table.extend(
            struct.pack(
                ">HHHH",
                index,
                red * 257,
                green * 257,
                blue * 257,
            )
        )
    return _rez_resource("clut", RESOURCE_ID_BASE, "Digger VGA Palette", bytes(table))


def write_png(path: Path, width: int, height: int, rgb: bytes) -> None:
    if len(rgb) != width * height * 3:
        raise ValueError("PNG buffer size does not match dimensions")

    def chunk(tag: bytes, data: bytes) -> bytes:
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(
            ">I", zlib.crc32(body) & 0xFFFFFFFF
        )

    scanlines = b"".join(
        b"\x00" + rgb[y * width * 3 : (y + 1) * width * 3]
        for y in range(height)
    )
    png = (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(scanlines, 9))
        + chunk(b"IEND", b"")
    )
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(png)


def _write_sprite_sheet(
    path: Path,
    sprites: Sequence[SpriteView],
    palette: Sequence[tuple[int, int, int]] | None,
) -> None:
    columns = 10
    cell_width = max(sprite.width for sprite in sprites) + 4
    cell_height = max(sprite.height for sprite in sprites) + 4
    rows = (len(sprites) + columns - 1) // columns
    width, height = columns * cell_width, rows * cell_height
    canvas = bytearray([224] * (width * height * 3))

    for index, sprite in enumerate(sprites):
        left = (index % columns) * cell_width + 2
        top = (index // columns) * cell_height + 2
        mask = sprite.mask
        for y in range(sprite.height):
            for x in range(sprite.width):
                pixel_index = y * sprite.width + x
                if sprite.pixels:
                    value = sprite.pixels[pixel_index]
                    if sprite.pixel_format == PIXEL_FORMAT_1BPP:
                        color = (0, 0, 0) if value else (255, 255, 255)
                    else:
                        color = palette[value] if palette is not None else (0, 0, 0)
                    if mask and sprite.mask_kind == FLAG_MASK_TRANSPARENCY:
                        if mask[pixel_index]:
                            color = (192, 192, 192)
                elif mask:
                    color = (
                        (0, 0, 0)
                        if mask[pixel_index]
                        else (255, 255, 255)
                    )
                else:
                    color = (255, 255, 255)

                offset = ((top + y) * width + left + x) * 3
                canvas[offset : offset + 3] = bytes(color)
    write_png(path, width, height, bytes(canvas))


def _load_inputs(spec_dir: Path) -> tuple[
    list[SpriteSpec],
    list[bytes],
    list[bytes],
    list[bytes],
    list[bytes],
    tuple[int, int, list[int], list[tuple[int, int, int]]],
    tuple[int, int, list[int], list[tuple[int, int, int]]],
]:
    specs = parse_sprite_specs(spec_dir / "mkg.c")
    cga_records = load_records(spec_dir / "cga.spr", len(specs))
    vga_records = load_records(spec_dir / "vga.spr", len(specs))
    cga_font = load_records(spec_dir / "cgatext.spr", len(FONT_CODES))
    vga_font = load_records(spec_dir / "vgatext.spr", len(FONT_CODES))
    cga_title = decode_rle4_bitmap(spec_dir / "ctitle.bmp")
    vga_title = decode_rle4_bitmap(spec_dir / "vtitle.bmp")
    if (cga_title[0], cga_title[1]) != (320, 200):
        raise ValueError("ctitle.bmp must be 320x200")
    if (vga_title[0], vga_title[1]) != (640, 400):
        raise ValueError("vtitle.bmp must be 640x400")
    if len(cga_title[3]) < 8 or len(vga_title[3]) != 16:
        raise ValueError("Title bitmaps must contain the expected colour tables")
    return (
        specs,
        cga_records,
        vga_records,
        cga_font,
        vga_font,
        cga_title,
        vga_title,
    )


def generate(
    spec_dir: Path,
    bw_output: Path,
    color_output: Path,
    preview_dir: Path | None = None,
) -> None:
    (
        specs,
        cga_records,
        vga_records,
        cga_font_records,
        vga_font_records,
        cga_title,
        vga_title,
    ) = _load_inputs(spec_dir)

    bw_resources, bw_x1, bw_x1_5 = _make_bw_sprites(
        specs, cga_records, cga_title[3]
    )
    bw_resources.extend(_make_bw_fonts(cga_font_records))
    bw_resources.extend(_make_bw_titles(cga_title[2], cga_title[3]))
    color_resources, color_x1, color_x2 = _make_color_sprites(specs, vga_records)
    color_resources.extend(_make_color_fonts(vga_font_records))
    color_resources.extend(_make_color_titles(vga_title[2]))
    color_resources.append(_make_clut_resource(vga_title[3]))

    _write_rez(bw_output, bw_resources)
    _write_rez(color_output, color_resources)

    if preview_dir is not None:
        _write_sprite_sheet(preview_dir / "sprites_bw_x1.png", bw_x1, None)
        _write_sprite_sheet(preview_dir / "sprites_bw_x1_5.png", bw_x1_5, None)
        _write_sprite_sheet(
            preview_dir / "sprites_color_x1.png", color_x1, vga_title[3]
        )
        _write_sprite_sheet(
            preview_dir / "sprites_color_x2.png", color_x2, vga_title[3]
        )


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--spec", type=Path, default=Path("spec/digsrc"))
    parser.add_argument(
        "--bw-output",
        type=Path,
        default=Path("res/generated/graphics_bw_sprites.r"),
    )
    parser.add_argument(
        "--color-output",
        type=Path,
        default=Path("res/generated/graphics_color_sprites.r"),
    )
    parser.add_argument(
        "--preview-dir", type=Path, default=Path("build/sprite-previews")
    )
    args = parser.parse_args(argv)
    generate(args.spec, args.bw_output, args.color_output, args.preview_dir)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
