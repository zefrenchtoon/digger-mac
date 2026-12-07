import re
import struct
import tempfile
import unittest
from pathlib import Path

from tools.lev2rez import (
    DEFAULT_BONUS_SCORE,
    FIRST_LEVEL_RESOURCE_ID,
    FORMAT_VERSION,
    INDEX_RESOURCE_ID,
    LEVEL_COUNT,
    LEVEL_HEIGHT,
    LEVEL_WIDTH,
    encode_index,
    generate,
    parse_levels,
)


PROJECT_ROOT = Path(__file__).resolve().parents[1]
LEVEL_SOURCE = PROJECT_ROOT / "spec" / "digsrc" / "main.c"


def make_levels():
    return tuple(
        tuple(
            bytes((ord("SBHVC "[row % 6]),)) * LEVEL_WIDTH
            for row in range(LEVEL_HEIGHT)
        )
        for _ in range(LEVEL_COUNT)
    )


def make_source(levels):
    maps = []
    for level in levels:
        maps.append(
            "{\n"
            + ",\n".join(f'    "{row.decode("ascii")}"' for row in level)
            + "\n}"
        )
    return (
        "Sint3 leveldat[8][MHEIGHT][MWIDTH] = {\n"
        + ",\n".join(maps)
        + "\n};\n"
    )


def read_resource(text, resource_type, resource_id):
    match = re.search(
        rf"data '{re.escape(resource_type)}' \({resource_id}, .*?\) "
        rf"\{{(.*?)\n\}};",
        text,
        re.DOTALL,
    )
    if match is None:
        raise AssertionError(f"Missing {resource_type} resource {resource_id}")
    hex_data = "".join(re.findall(r'\$"([0-9A-F]+)"', match.group(1)))
    return bytes.fromhex(hex_data)


class Lev2RezTests(unittest.TestCase):
    def test_extracts_row_major_level_maps(self):
        levels = make_levels()
        parsed = parse_levels(make_source(levels))

        self.assertEqual(len(parsed), LEVEL_COUNT)
        self.assertEqual(len(parsed[0]), LEVEL_WIDTH * LEVEL_HEIGHT)
        self.assertEqual(parsed, tuple(b"".join(level) for level in levels))

    def test_rejects_invalid_level_rows_and_symbols(self):
        levels = [list(level) for level in make_levels()]
        levels[0][0] = b"C" * (LEVEL_WIDTH - 1)
        with self.assertRaisesRegex(ValueError, "Expected 15 cells"):
            parse_levels(make_source(levels))

        levels = [list(level) for level in make_levels()]
        levels[0] = levels[0][:-1]
        with self.assertRaisesRegex(ValueError, "Expected 10 rows"):
            parse_levels(make_source(levels))

        levels = [list(level) for level in make_levels()]
        levels[0][0] = b"X" + b"C" * (LEVEL_WIDTH - 1)
        with self.assertRaisesRegex(ValueError, "Unknown level cell symbols"):
            parse_levels(make_source(levels))

    def test_index_encodes_version_bonus_threshold_and_resource_ids(self):
        index = encode_index()

        self.assertEqual(
            struct.unpack(f">HHH{LEVEL_COUNT}H", index),
            (
                FORMAT_VERSION,
                LEVEL_COUNT,
                DEFAULT_BONUS_SCORE,
                *range(
                    FIRST_LEVEL_RESOURCE_ID,
                    FIRST_LEVEL_RESOURCE_ID + LEVEL_COUNT,
                ),
            ),
        )
        with self.assertRaises(ValueError):
            encode_index(0x10000)

    def test_generation_emits_index_and_eight_raw_level_resources(self):
        levels = make_levels()
        with tempfile.TemporaryDirectory() as temporary_directory:
            temporary = Path(temporary_directory)
            source_path = temporary / "main.c"
            output_path = temporary / "levels.r"
            source_path.write_text(make_source(levels), encoding="ascii")

            generate(source_path, output_path, bonus_score=12345)
            text = output_path.read_text(encoding="ascii")

        index = read_resource(text, "DIDX", INDEX_RESOURCE_ID)
        self.assertEqual(
            struct.unpack(f">HHH{LEVEL_COUNT}H", index),
            (
                FORMAT_VERSION,
                LEVEL_COUNT,
                12345,
                *range(
                    FIRST_LEVEL_RESOURCE_ID,
                    FIRST_LEVEL_RESOURCE_ID + LEVEL_COUNT,
                ),
            ),
        )
        for level_number, level in enumerate(levels):
            resource = read_resource(
                text, "DLEV", FIRST_LEVEL_RESOURCE_ID + level_number
            )
            self.assertEqual(resource, b"".join(level))
            self.assertEqual(len(resource), LEVEL_WIDTH * LEVEL_HEIGHT)

    @unittest.skipUnless(
        LEVEL_SOURCE.is_file(), "Original level source is not available"
    )
    def test_original_source_contains_eight_valid_levels(self):
        levels = parse_levels(LEVEL_SOURCE.read_text(encoding="latin-1"))

        self.assertEqual(len(levels), 8)
        self.assertTrue(all(len(level) == 150 for level in levels))
        self.assertTrue(
            all(set(level) <= set(b" SBHVC") for level in levels)
        )


if __name__ == "__main__":
    unittest.main()
