import unittest

from tools.set_bundle_flag import (
    FINDER_HAS_BEEN_INITED,
    FINDER_HAS_BUNDLE,
    FINDER_FLAGS_HIGH_OFFSET,
    FINDER_FLAGS_LOW_OFFSET,
    MACBINARY_HEADER_CRC_OFFSET,
    apply_bundle_flag,
    macbinary_header_crc,
)


def make_macbinary(file_type=b"APPL", flags=0x0102):
    header = bytearray(128)
    header[1] = 1
    header[2] = ord("A")
    header[65:69] = file_type
    header[69:73] = b"DIGR"
    header[FINDER_FLAGS_HIGH_OFFSET] = flags >> 8
    header[FINDER_FLAGS_LOW_OFFSET] = flags & 0xFF
    header[MACBINARY_HEADER_CRC_OFFSET : MACBINARY_HEADER_CRC_OFFSET + 2] = (
        macbinary_header_crc(header[:MACBINARY_HEADER_CRC_OFFSET]).to_bytes(
            2, "big"
        )
    )
    return bytes(header) + b"application data"


class SetBundleFlagTests(unittest.TestCase):
    def test_sets_bundle_flag_clears_initialized_bit_and_updates_crc(self):
        source = make_macbinary()

        updated = apply_bundle_flag(source)

        flags = (updated[FINDER_FLAGS_HIGH_OFFSET] << 8) | updated[
            FINDER_FLAGS_LOW_OFFSET
        ]
        self.assertTrue(flags & FINDER_HAS_BUNDLE)
        self.assertFalse(flags & FINDER_HAS_BEEN_INITED)
        self.assertTrue(flags & 0x0002)
        self.assertEqual(updated[74], source[74])
        stored_crc = int.from_bytes(
            updated[
                MACBINARY_HEADER_CRC_OFFSET : MACBINARY_HEADER_CRC_OFFSET + 2
            ],
            "big",
        )
        self.assertEqual(
            stored_crc,
            macbinary_header_crc(updated[:MACBINARY_HEADER_CRC_OFFSET]),
        )
        self.assertEqual(updated[128:], source[128:])

    def test_is_idempotent(self):
        updated = apply_bundle_flag(make_macbinary(flags=0x2002))

        self.assertEqual(apply_bundle_flag(updated), updated)

    def test_rejects_non_application_file(self):
        with self.assertRaisesRegex(ValueError, "type is not APPL"):
            apply_bundle_flag(make_macbinary(file_type=b"DSND"))

    def test_rejects_invalid_header_crc(self):
        source = bytearray(make_macbinary())
        source[10] ^= 0x01

        with self.assertRaisesRegex(ValueError, "CRC"):
            apply_bundle_flag(bytes(source))

    def test_crc_matches_macbinary_reference_vector(self):
        self.assertEqual(macbinary_header_crc(b"123456789"), 0x31C3)


if __name__ == "__main__":
    unittest.main()
