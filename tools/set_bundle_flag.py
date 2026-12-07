"""Mark a MacBinary application as containing a Finder bundle."""

import argparse
from pathlib import Path
from typing import Sequence


MACBINARY_HEADER_SIZE = 128
MACBINARY_HEADER_CRC_OFFSET = 124
FINDER_FLAGS_HIGH_OFFSET = 73
FINDER_FLAGS_LOW_OFFSET = 101
FINDER_HAS_BUNDLE = 0x2000
FINDER_HAS_BEEN_INITED = 0x0100


def macbinary_header_crc(data: bytes) -> int:
    crc = 0
    for value in data:
        crc ^= value << 8
        for _ in range(8):
            if crc & 0x8000:
                crc = (crc << 1) ^ 0x1021
            else:
                crc <<= 1
            crc &= 0xFFFF
    return crc


def apply_bundle_flag(macbinary: bytes) -> bytes:
    if len(macbinary) < MACBINARY_HEADER_SIZE:
        raise ValueError("MacBinary file is shorter than its 128-byte header")

    header = macbinary[:MACBINARY_HEADER_SIZE]
    filename_length = header[1]
    if header[0] != 0 or not 1 <= filename_length <= 63:
        raise ValueError("Invalid MacBinary filename header")
    if header[65:69] != b"APPL":
        raise ValueError("MacBinary file type is not APPL")

    stored_crc = int.from_bytes(
        header[MACBINARY_HEADER_CRC_OFFSET : MACBINARY_HEADER_CRC_OFFSET + 2],
        "big",
    )
    if macbinary_header_crc(header[:MACBINARY_HEADER_CRC_OFFSET]) != stored_crc:
        raise ValueError("MacBinary header CRC does not match")

    flags = (header[FINDER_FLAGS_HIGH_OFFSET] << 8) | header[
        FINDER_FLAGS_LOW_OFFSET
    ]
    updated_flags = (flags | FINDER_HAS_BUNDLE) & ~FINDER_HAS_BEEN_INITED
    if updated_flags == flags:
        return macbinary

    updated = bytearray(macbinary)
    updated[FINDER_FLAGS_HIGH_OFFSET] = updated_flags >> 8
    updated[FINDER_FLAGS_LOW_OFFSET] = updated_flags & 0xFF
    updated[MACBINARY_HEADER_CRC_OFFSET : MACBINARY_HEADER_CRC_OFFSET + 2] = (
        macbinary_header_crc(updated[:MACBINARY_HEADER_CRC_OFFSET]).to_bytes(
            2, "big"
        )
    )
    return bytes(updated)


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--file", type=Path, required=True, help="MacBinary application"
    )
    arguments = parser.parse_args(argv)

    try:
        original = arguments.file.read_bytes()
        updated = apply_bundle_flag(original)
        if updated != original:
            arguments.file.write_bytes(updated)
    except (OSError, ValueError) as error:
        parser.error(str(error))

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
