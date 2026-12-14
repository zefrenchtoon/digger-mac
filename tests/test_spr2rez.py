import re
import struct
import tempfile
import unittest
from pathlib import Path

from tools.spr2rez import (
    SpriteSpec,
    _make_bw_sprites,
    decode_rle4_bitmap,
    decode_rle4_bitmap_bytes,
    generate,
    pack_1bpp_rows,
    parse_sprite_specs,
    resize_nearest,
)


PROJECT_ROOT = Path(__file__).resolve().parents[1]
SPEC_DIR = PROJECT_ROOT / "spec" / "digsrc"
SPRITE_SOURCE_FILES = (
    "mkg.c",
    "cga.spr",
    "vga.spr",
    "cgatext.spr",
    "vgatext.spr",
    "ctitle.bmp",
    "vtitle.bmp",
)
SPRITE_SOURCES_AVAILABLE = all(
    (SPEC_DIR / source).is_file() for source in SPRITE_SOURCE_FILES
)


def make_rle4_bmp(width, height, encoded_pixels):
    palette = b"".join(bytes((index, index, index, 0)) for index in range(16))
    pixel_offset = 14 + 40 + len(palette)
    dib_header = struct.pack(
        "<IiiHHIIiiII",
        40,
        width,
        height,
        1,
        4,
        2,
        len(encoded_pixels),
        0,
        0,
        16,
        16,
    )
    file_size = pixel_offset + len(encoded_pixels)
    file_header = struct.pack("<2sIHHI", b"BM", file_size, 0, 0, pixel_offset)
    return file_header + dib_header + palette + encoded_pixels


def read_resource(text, resource_type, resource_id):
    match = re.search(
        rf"data '{resource_type}' \({resource_id}, .*?\) \{{(.*?)\n\}};",
        text,
        re.DOTALL,
    )
    if match is None:
        raise AssertionError(f"Missing {resource_type} resource {resource_id}")
    hex_data = "".join(re.findall(r'\$"([0-9A-F]+)"', match.group(1)))
    return bytes.fromhex(hex_data)


class Spr2RezTests(unittest.TestCase):
    @unittest.skipUnless(
        SPRITE_SOURCES_AVAILABLE, "Original sprite sources are not available"
    )
    def test_metadata_matches_mkg_sprite_count(self):
        sprites = parse_sprite_specs(SPEC_DIR / "mkg.c")

        self.assertEqual(len(sprites), 107)
        self.assertEqual((sprites[0].name, sprites[0].width, sprites[0].height),
                         ("emerald", 4, 10))
        self.assertEqual((sprites[80].name, sprites[80].width, sprites[80].height),
                         ("rightblob", 2, 18))
        self.assertEqual((sprites[87].name, sprites[87].width, sprites[87].height),
                         ("back1", 5, 4))

    def test_rle4_encoded_runs_and_absolute_runs(self):
        encoded = make_rle4_bmp(
            4,
            1,
            bytes((4, 0x12, 0, 0, 0, 1)),
        )
        self.assertEqual(decode_rle4_bitmap_bytes(encoded)[:3],
                         (4, 1, [1, 2, 1, 2]))

        absolute = make_rle4_bmp(
            3,
            1,
            bytes((0, 3, 0x12, 0x30, 0, 0, 0, 1)),
        )
        self.assertEqual(decode_rle4_bitmap_bytes(absolute)[:3],
                         (3, 1, [1, 2, 3]))

    @unittest.skipUnless(
        SPRITE_SOURCES_AVAILABLE, "Original sprite sources are not available"
    )
    def test_original_title_bitmaps_decode(self):
        bw_width, bw_height, bw_pixels, bw_palette = decode_rle4_bitmap(
            SPEC_DIR / "ctitle.bmp"
        )
        color_width, color_height, color_pixels, color_palette = decode_rle4_bitmap(
            SPEC_DIR / "vtitle.bmp"
        )

        self.assertEqual((bw_width, bw_height, len(bw_pixels)), (320, 200, 64000))
        self.assertEqual((color_width, color_height, len(color_pixels)), (640, 400, 256000))
        self.assertEqual(len(bw_palette), 16)
        self.assertEqual(len(color_palette), 16)

    def test_nearest_scaling_and_row_packing(self):
        width, height, scaled = resize_nearest([0, 1, 2, 3], 2, 2, 3, 2)

        self.assertEqual((width, height), (3, 3))
        self.assertEqual(scaled, bytes((0, 0, 1, 0, 0, 1, 2, 2, 3)))
        self.assertEqual(pack_1bpp_rows([1, 0, 1], 3, 1), b"\xA0")

    def test_bw_mask_only_sprites_preserve_shape_mask_semantics(self):
        specs = [
            SpriteSpec(80, "rightblob", 2, 18),
            SpriteSpec(81, "leftblob", 2, 18),
            SpriteSpec(82, "topblob", 6, 6),
            SpriteSpec(83, "bottomblob", 6, 6),
            SpriteSpec(84, "furryblob", 6, 8),
            SpriteSpec(85, "squareblob", 6, 6),
            SpriteSpec(86, "edigger", 4, 15),
        ]
        resources, _, _ = _make_bw_sprites(
            specs, [bytes(1024) for _ in specs], ()
        )
        rez_text = "\n".join(
            line for resource in resources for line in resource
        )

        for sprite_index in range(80, 87):
            expected_flags = 0x000A if sprite_index < 86 else 0x0006
            for variant in range(2):
                payload = read_resource(
                    rez_text,
                    "DSPR",
                    128 + sprite_index * 2 + variant,
                )
                header = struct.unpack_from(">HHHHHHHH", payload)
                self.assertEqual(header[7], expected_flags)
                self.assertEqual(
                    len(payload),
                    16 + ((header[4] + 7) // 8) * header[5],
                )

        committed_bw_text = (
            PROJECT_ROOT / "res" / "generated" / "graphics_bw_sprites.r"
        ).read_text(encoding="ascii")
        for sprite_index in range(80, 86):
            for variant in range(2):
                payload = read_resource(
                    committed_bw_text,
                    "DSPR",
                    128 + sprite_index * 2 + variant,
                )
                self.assertEqual(
                    struct.unpack_from(">HHHHHHHH", payload)[7], 0x000A
                )

    @unittest.skipUnless(
        SPRITE_SOURCES_AVAILABLE, "Original sprite sources are not available"
    )
    def test_generation_outputs_complete_resources_and_previews(self):
        with tempfile.TemporaryDirectory() as temporary_directory:
            temporary = Path(temporary_directory)
            bw_output = temporary / "graphics_bw.r"
            color_output = temporary / "graphics_color.r"
            preview_dir = temporary / "previews"
            generate(SPEC_DIR, bw_output, color_output, preview_dir)

            bw_text = bw_output.read_text(encoding="ascii")
            color_text = color_output.read_text(encoding="ascii")
            bw_sprite_ids = re.findall(r"data 'DSPR' \((\d+),", bw_text)
            color_sprite_ids = re.findall(r"data 'DSPR' \((\d+),", color_text)

            self.assertEqual(len(bw_sprite_ids), 214)
            self.assertEqual(len(set(bw_sprite_ids)), 214)
            self.assertEqual(len(color_sprite_ids), 214)
            self.assertEqual(len(set(color_sprite_ids)), 214)
            self.assertEqual(bw_text.count("data 'DFNT'"), 2)
            self.assertEqual(bw_text.count("data 'DTIL'"), 2)
            self.assertEqual(color_text.count("data 'DFNT'"), 2)
            self.assertEqual(color_text.count("data 'DTIL'"), 2)
            self.assertEqual(color_text.count("data 'clut'"), 1)

            bw_sprite = read_resource(bw_text, "DSPR", 128)
            self.assertEqual(
                struct.unpack_from(">HHHHHHHH", bw_sprite),
                (1, 0, 1, 1, 16, 10, 1, 7),
            )
            self.assertEqual(len(bw_sprite), 16 + 20 + 20)

            color_sprite = read_resource(color_text, "DSPR", 128)
            self.assertEqual(
                struct.unpack_from(">HHHHHHHH", color_sprite),
                (1, 0, 1, 1, 16, 10, 2, 7),
            )
            self.assertEqual(len(color_sprite), 16 + 160 + 20)
            self.assertTrue(all(value < 16 for value in color_sprite[16:176]))

            blob_mask = read_resource(color_text, "DSPR", 128 + 80 * 2)
            self.assertEqual(
                struct.unpack_from(">HHHHHHHH", blob_mask),
                (1, 80, 1, 1, 8, 18, 2, 10),
            )
            self.assertEqual(len(blob_mask), 16 + 18)

            previews = sorted(preview_dir.glob("*.png"))
            self.assertEqual(len(previews), 4)
            for preview in previews:
                self.assertEqual(preview.read_bytes()[:8], b"\x89PNG\r\n\x1a\n")


if __name__ == "__main__":
    unittest.main()
