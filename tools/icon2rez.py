#!/usr/bin/env python3
"""Convert the Digger ICO and resource-file glyphs to classic Mac icons."""

from __future__ import annotations

import argparse
import struct
from pathlib import Path
from typing import Sequence


ICON_SIZE = 32
SMALL_ICON_SIZE = 16
CREATOR = "DIGR"

MAC_ICON_PALETTE = (
    (255, 255, 255),
    (252, 243, 5),
    (255, 100, 2),
    (221, 8, 6),
    (242, 8, 132),
    (70, 0, 165),
    (0, 0, 212),
    (2, 171, 234),
    (31, 183, 20),
    (0, 100, 17),
    (86, 44, 5),
    (144, 113, 58),
    (192, 192, 192),
    (128, 128, 128),
    (64, 64, 64),
    (0, 0, 0),
)

ICON_ENTRIES = (
    (128, "Digger", "APPL"),
    (129, "Digger Sounds", "DSND"),
    (130, "Digger B&W Graphics", "DGBW"),
    (131, "Digger Color Graphics", "DGCL"),
    (132, "Digger Levels", "DLVL"),
)

RGBA = tuple[int, int, int, int]
IconPixels = tuple[int | None, ...]


def decode_ico(data: bytes) -> tuple[RGBA, ...]:
    if len(data) < 22:
        raise ValueError("ICO file is too small")
    reserved, image_type, image_count = struct.unpack_from("<HHH", data)
    if reserved != 0 or image_type != 1 or image_count != 1:
        raise ValueError("Expected an ICO file containing one image")

    width_byte, height_byte, _, _, _, _, image_size, image_offset = (
        struct.unpack_from("<BBBBHHII", data, 6)
    )
    width = width_byte or 256
    height = height_byte or 256
    image_end = image_offset + image_size
    if width != ICON_SIZE or height != ICON_SIZE or image_end > len(data):
        raise ValueError("Expected one 32x32 ICO image")

    header_size = struct.unpack_from("<I", data, image_offset)[0]
    if header_size < 40 or image_offset + header_size > image_end:
        raise ValueError("Unsupported ICO bitmap header")
    (
        bitmap_width,
        bitmap_height,
        planes,
        bits_per_pixel,
        compression,
        _,
        _,
        _,
        colors_used,
        _,
    ) = struct.unpack_from("<iiHHIIiiII", data, image_offset + 4)
    if (
        bitmap_width != ICON_SIZE
        or abs(bitmap_height) != ICON_SIZE * 2
        or planes != 1
        or bits_per_pixel != 4
        or compression != 0
    ):
        raise ValueError("Expected an uncompressed 4-bit 32x32 ICO bitmap")

    palette_count = colors_used or 16
    if not 1 <= palette_count <= 16:
        raise ValueError("ICO palette must contain at most 16 colors")
    palette_offset = image_offset + header_size
    palette_end = palette_offset + palette_count * 4
    xor_stride = ((ICON_SIZE * bits_per_pixel + 31) // 32) * 4
    and_stride = ((ICON_SIZE + 31) // 32) * 4
    xor_offset = palette_end
    and_offset = xor_offset + xor_stride * ICON_SIZE
    if and_offset + and_stride * ICON_SIZE > image_end:
        raise ValueError("ICO bitmap data is truncated")

    palette = []
    for palette_index in range(palette_count):
        blue, green, red, _ = struct.unpack_from(
            "<BBBB", data, palette_offset + palette_index * 4
        )
        palette.append((red, green, blue))

    top_down = bitmap_height < 0
    pixels: list[RGBA | None] = [None] * (ICON_SIZE * ICON_SIZE)
    for stored_row in range(ICON_SIZE):
        row = stored_row if top_down else ICON_SIZE - stored_row - 1
        xor_row = data[xor_offset + stored_row * xor_stride :]
        and_row = data[and_offset + stored_row * and_stride :]
        for x in range(ICON_SIZE):
            packed = xor_row[x // 2]
            palette_index = packed >> 4 if x % 2 == 0 else packed & 0x0F
            if palette_index >= palette_count:
                raise ValueError("ICO pixel references a missing palette entry")
            masked = (and_row[x // 8] & (0x80 >> (x % 8))) != 0
            red, green, blue = palette[palette_index]
            pixels[row * ICON_SIZE + x] = (
                red,
                green,
                blue,
                0 if masked else 255,
            )
    return tuple(pixel for pixel in pixels if pixel is not None)


def _nearest_palette_index(color: tuple[int, int, int]) -> int:
    red, green, blue = color
    return min(
        range(len(MAC_ICON_PALETTE)),
        key=lambda index: sum(
            (channel - palette_channel) ** 2
            for channel, palette_channel in zip(
                (red, green, blue), MAC_ICON_PALETTE[index]
            )
        ),
    )


def _quantize_rgba(pixels: Sequence[RGBA]) -> IconPixels:
    return tuple(
        None if alpha == 0 else _nearest_palette_index((red, green, blue))
        for red, green, blue, alpha in pixels
    )


def _set_pixel(
    pixels: list[int | None], x: int, y: int, color: int
) -> None:
    if 0 <= x < ICON_SIZE and 0 <= y < ICON_SIZE:
        pixels[y * ICON_SIZE + x] = color


def _fill_rect(
    pixels: list[int | None],
    left: int,
    top: int,
    right: int,
    bottom: int,
    color: int,
) -> None:
    for y in range(top, bottom + 1):
        for x in range(left, right + 1):
            _set_pixel(pixels, x, y, color)


def _draw_line(
    pixels: list[int | None],
    x0: int,
    y0: int,
    x1: int,
    y1: int,
    color: int,
) -> None:
    dx = abs(x1 - x0)
    sx = 1 if x0 < x1 else -1
    dy = -abs(y1 - y0)
    sy = 1 if y0 < y1 else -1
    error = dx + dy

    while True:
        _set_pixel(pixels, x0, y0, color)
        if x0 == x1 and y0 == y1:
            break
        doubled_error = 2 * error
        if doubled_error >= dy:
            error += dy
            x0 += sx
        if doubled_error <= dx:
            error += dx
            y0 += sy


def _draw_document_frame(pixels: list[int | None]) -> None:
    _fill_rect(pixels, 4, 2, 27, 29, 15)
    _fill_rect(pixels, 5, 3, 26, 28, 0)
    _fill_rect(pixels, 22, 3, 26, 7, 12)
    _draw_line(pixels, 22, 3, 26, 7, 15)
    _draw_line(pixels, 22, 3, 22, 7, 15)
    _draw_line(pixels, 22, 7, 26, 7, 15)


def _draw_speaker_icon() -> IconPixels:
    pixels: list[int | None] = [None] * (ICON_SIZE * ICON_SIZE)
    _draw_document_frame(pixels)
    _fill_rect(pixels, 8, 13, 11, 19, 15)
    for y in range(10, 23):
        extent = 5 - abs(y - 16)
        if extent >= 0:
            _fill_rect(pixels, 12, y, 12 + extent, y, 15)
    _draw_line(pixels, 20, 12, 22, 14, 7)
    _draw_line(pixels, 22, 14, 22, 18, 7)
    _draw_line(pixels, 22, 18, 20, 20, 7)
    _draw_line(pixels, 24, 10, 27, 13, 6)
    _draw_line(pixels, 27, 13, 27, 19, 6)
    _draw_line(pixels, 27, 19, 24, 22, 6)
    return tuple(pixels)


def _draw_bw_graphics_icon() -> IconPixels:
    pixels: list[int | None] = [None] * (ICON_SIZE * ICON_SIZE)
    _draw_document_frame(pixels)
    shades = (0, 12, 14, 15)
    for row in range(4):
        for column in range(4):
            shade = shades[(row + column) % len(shades)]
            left = 8 + column * 4
            top = 9 + row * 4
            _fill_rect(pixels, left, top, left + 3, top + 3, shade)
    _draw_line(pixels, 7, 8, 24, 8, 15)
    _draw_line(pixels, 7, 25, 24, 25, 15)
    _draw_line(pixels, 7, 8, 7, 25, 15)
    _draw_line(pixels, 24, 8, 24, 25, 15)
    return tuple(pixels)


def _draw_color_graphics_icon() -> IconPixels:
    pixels: list[int | None] = [None] * (ICON_SIZE * ICON_SIZE)
    _draw_document_frame(pixels)
    colors = ((3, 1), (8, 2), (6, 7), (5, 4))
    for tile, (fill, accent) in enumerate(colors):
        left = 8 + (tile % 2) * 8
        top = 9 + (tile // 2) * 8
        _fill_rect(pixels, left, top, left + 7, top + 7, 15)
        _fill_rect(pixels, left + 1, top + 1, left + 6, top + 6, fill)
        _fill_rect(pixels, left + 2, top + 2, left + 3, top + 3, accent)
    return tuple(pixels)


def _draw_levels_icon() -> IconPixels:
    pixels: list[int | None] = [None] * (ICON_SIZE * ICON_SIZE)
    _draw_document_frame(pixels)
    for row in range(3):
        for column in range(4):
            left = 8 + column * 4
            top = 10 + row * 4
            _fill_rect(pixels, left, top, left + 3, top + 3, 10)
            if (row + column) % 2 == 0:
                _fill_rect(pixels, left + 1, top + 1, left + 2, top + 2, 11)
    _fill_rect(pixels, 9, 14, 18, 15, 0)
    _fill_rect(pixels, 17, 14, 18, 21, 0)
    _fill_rect(pixels, 21, 10, 22, 11, 8)
    _fill_rect(pixels, 20, 11, 23, 12, 8)
    _fill_rect(pixels, 21, 13, 22, 14, 8)
    _fill_rect(pixels, 9, 19, 10, 20, 7)
    _fill_rect(pixels, 8, 20, 11, 21, 7)
    _fill_rect(pixels, 9, 22, 10, 23, 7)
    return tuple(pixels)


def _downsample(pixels: IconPixels) -> IconPixels:
    return tuple(
        pixels[(y * 2 + 1) * ICON_SIZE + x * 2 + 1]
        for y in range(SMALL_ICON_SIZE)
        for x in range(SMALL_ICON_SIZE)
    )


def _luminance(color: tuple[int, int, int]) -> int:
    red, green, blue = color
    return (299 * red + 587 * green + 114 * blue) // 1000


def _pack_monochrome(pixels: IconPixels, size: int) -> bytes:
    row_bytes = (size + 7) // 8
    bitmap = bytearray(row_bytes * size)
    mask = bytearray(row_bytes * size)
    for y in range(size):
        for x in range(size):
            color_index = pixels[y * size + x]
            if color_index is None:
                continue
            offset = y * row_bytes + x // 8
            bit = 0x80 >> (x % 8)
            mask[offset] |= bit
            if _luminance(MAC_ICON_PALETTE[color_index]) < 160:
                bitmap[offset] |= bit
    return bytes(bitmap + mask)


def _pack_color_4bit(pixels: IconPixels) -> bytes:
    packed = bytearray()
    for offset in range(0, len(pixels), 2):
        high = pixels[offset] or 0
        low = pixels[offset + 1] or 0
        packed.append((high << 4) | low)
    return bytes(packed)


def _hex_lines(data: bytes, indent: str = "        ") -> list[str]:
    return [
        indent + '$"' + " ".join(
            f"{byte:02X}" for byte in data[offset : offset + 16]
        ) + '"'
        for offset in range(0, len(data), 16)
    ]


def _format_icon_list_resource(
    resource_id: int, bitmap: bytes, mask: bytes, small: bool = False
) -> str:
    type_name = "ics#" if small else "ICN#"
    bitmap_size = 32 if small else 128
    return "\n".join(
        [
            f"resource '{type_name}' ({resource_id}, purgeable) {{",
            "    {",
            '        $"'
            + " ".join(f"{byte:02X}" for byte in bitmap[:bitmap_size])
            + '",',
            '        $"'
            + " ".join(f"{byte:02X}" for byte in mask[:bitmap_size])
            + '"',
            "    }",
            "};",
        ]
    )


def _format_color_resource(
    resource_type: str, resource_id: int, payload: bytes
) -> str:
    return "\n".join(
        [
            f"resource '{resource_type}' ({resource_id}, purgeable) {{",
            *_hex_lines(payload),
            "};",
        ]
    )


def _format_bundle() -> str:
    mappings = "\n".join(
        f"            {resource_id}, {resource_id};"
        for resource_id, _, _ in ICON_ENTRIES
    )
    sections = [f"        'ICN#', {{\n{mappings}\n        }}"]
    fref_mappings = "\n".join(
        f"            {resource_id}, {resource_id};"
        for resource_id, _, _ in ICON_ENTRIES
    )
    sections.append(f"        'FREF', {{\n{fref_mappings}\n        }}")
    return "\n".join(
        [
            "resource 'BNDL' (128, purgeable) {",
            f"    '{CREATOR}',",
            "    0,",
            "    {",
            ",\n".join(sections),
            "    }",
            "};",
        ]
    )


def _format_signature() -> str:
    return "\n".join(
        [
            f"type '{CREATOR}' as 'STR ';",
            f"resource '{CREATOR}' (0, purgeable) {{",
            '    "Digger for Macintosh 68k 0.1d0"',
            "};",
        ]
    )


def generate(source_path: Path, output_path: Path) -> None:
    application_icon = _quantize_rgba(decode_ico(source_path.read_bytes()))
    icons = (
        application_icon,
        _draw_speaker_icon(),
        _draw_bw_graphics_icon(),
        _draw_color_graphics_icon(),
        _draw_levels_icon(),
    )
    resources = ['#include "Icons.r"', ""]

    for (resource_id, name, file_type), pixels in zip(ICON_ENTRIES, icons):
        large_bitmap_and_mask = _pack_monochrome(pixels, ICON_SIZE)
        small_pixels = _downsample(pixels)
        small_bitmap_and_mask = _pack_monochrome(
            small_pixels, SMALL_ICON_SIZE
        )
        large_bitmap = large_bitmap_and_mask[:128]
        large_mask = large_bitmap_and_mask[128:]
        small_bitmap = small_bitmap_and_mask[:32]
        small_mask = small_bitmap_and_mask[32:]

        resources.extend(
            [
                f"/* {name} ({file_type}) */",
                _format_icon_list_resource(
                    resource_id, large_bitmap, large_mask
                ),
                _format_icon_list_resource(
                    resource_id, small_bitmap, small_mask, small=True
                ),
                _format_color_resource(
                    "icl4", resource_id, _pack_color_4bit(pixels)
                ),
                _format_color_resource(
                    "ics4", resource_id, _pack_color_4bit(small_pixels)
                ),
                "",
                f"resource 'FREF' ({resource_id}, purgeable) {{",
                f"    '{file_type}',",
                f"    {resource_id},",
                '    ""',
                "};",
                "",
            ]
        )

    resources.extend([_format_signature(), "", _format_bundle(), ""])
    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_text("\n".join(resources), encoding="ascii", newline="\n")


def main(argv: Sequence[str] | None = None) -> int:
    project_root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--source",
        type=Path,
        default=project_root / "res" / "icons" / "digger.ico",
        help="32x32 4-bit Digger ICO file",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=project_root / "res" / "generated" / "finder_icons.r",
        help="output Rez source",
    )
    arguments = parser.parse_args(argv)
    generate(arguments.source, arguments.output)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
