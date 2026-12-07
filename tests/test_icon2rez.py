import re
import tempfile
import unittest
from pathlib import Path

from tools.icon2rez import decode_ico, generate


PROJECT_ROOT = Path(__file__).resolve().parents[1]
ICON_SOURCE = PROJECT_ROOT / "res" / "icons" / "digger.ico"


def read_icon_payload(text, resource_type, resource_id):
    match = re.search(
        rf"resource '{re.escape(resource_type)}' "
        rf"\({resource_id}, purgeable\) \{{(.*?)\n\}};",
        text,
        re.DOTALL,
    )
    if match is None:
        raise AssertionError(f"Missing {resource_type} resource {resource_id}")
    hex_data = "".join(re.findall(r'\$"([0-9A-F ]+)"', match.group(1)))
    return bytes.fromhex(hex_data)


class Icon2RezTests(unittest.TestCase):
    def test_decodes_supplied_32_pixel_icon_and_transparency(self):
        pixels = decode_ico(ICON_SOURCE.read_bytes())

        self.assertEqual(len(pixels), 32 * 32)
        self.assertTrue(any(pixel[3] == 0 for pixel in pixels))
        self.assertTrue(any(pixel[3] == 255 for pixel in pixels))

    def test_generates_classic_icons_and_file_type_bundle(self):
        with tempfile.TemporaryDirectory() as temporary_directory:
            output_path = Path(temporary_directory) / "icons.r"
            generate(ICON_SOURCE, output_path)
            text = output_path.read_text(encoding="ascii")

        for resource_id in range(128, 133):
            self.assertEqual(
                len(read_icon_payload(text, "ICN#", resource_id)), 256
            )
            self.assertEqual(
                len(read_icon_payload(text, "ics#", resource_id)), 64
            )
            self.assertEqual(
                len(read_icon_payload(text, "icl4", resource_id)), 512
            )
            self.assertEqual(
                len(read_icon_payload(text, "ics4", resource_id)), 128
            )

        color_icons = [
            read_icon_payload(text, "icl4", resource_id)
            for resource_id in range(128, 133)
        ]
        self.assertEqual(len(set(color_icons)), len(color_icons))
        for file_type in ("APPL", "DSND", "DGBW", "DGCL", "DLVL"):
            self.assertIn(f"'{file_type}',", text)
        self.assertIn("type 'DIGR' as 'STR ';", text)
        self.assertIn("resource 'DIGR' (0, purgeable)", text)
        self.assertRegex(
            text,
            r"resource 'BNDL' \(128, purgeable\) \{\s*'DIGR',\s*0,",
        )
        bundle_match = re.search(
            r"resource 'BNDL' \(128, purgeable\) \{(.*?)\n\};",
            text,
            re.DOTALL,
        )
        self.assertIsNotNone(bundle_match)
        bundle = bundle_match.group(1)
        mapped_types = re.findall(
            r"^\s*'([^']+)', \{$", bundle, re.MULTILINE
        )
        self.assertEqual(mapped_types, ["ICN#", "FREF"])
        self.assertIn("'DIGR',", text)

    def test_rejects_non_ico_data(self):
        with self.assertRaisesRegex(ValueError, "ICO file is too small"):
            decode_ico(b"bad")


if __name__ == "__main__":
    unittest.main()
