#!/usr/bin/env python3
"""Convert Digger's original level maps to Macintosh Rez resources."""

from __future__ import annotations

import argparse
import ast
import re
import struct
from pathlib import Path
from typing import Sequence


LEVEL_COUNT = 8
LEVEL_HEIGHT = 10
LEVEL_WIDTH = 15
FIRST_LEVEL_RESOURCE_ID = 128
INDEX_RESOURCE_ID = 128
FORMAT_VERSION = 1
DEFAULT_BONUS_SCORE = 20000
CELL_SYMBOLS = frozenset(" SBHVC")

LEVEL_DECLARATION = re.compile(
    r"\bSint3\s+leveldat\s*\[\s*8\s*\]\s*"
    r"\[\s*MHEIGHT\s*\]\s*\[\s*MWIDTH\s*\]\s*="
)
C_COMMENTS = re.compile(r"/\*.*?\*/|//[^\r\n]*", re.DOTALL)
C_STRINGS = re.compile(r'"(?:\\.|[^"\\])*"')
C_INITIALIZER_TOKENS = re.compile(r'"(?:\\.|[^"\\])*"|[{}]')


def _strip_comments(source: str) -> str:
    return C_COMMENTS.sub("", source)


def _read_initializer(source: str) -> str:
    source = _strip_comments(source)
    declaration = LEVEL_DECLARATION.search(source)
    if declaration is None:
        raise ValueError("Cannot find leveldat[8][MHEIGHT][MWIDTH] in source")

    start = declaration.end()
    while start < len(source) and source[start].isspace():
        start += 1
    if start == len(source) or source[start] != "{":
        raise ValueError("leveldat initializer must begin with '{'")

    depth = 0
    in_string = False
    escaped = False
    for position in range(start, len(source)):
        character = source[position]
        if in_string:
            if escaped:
                escaped = False
            elif character == "\\":
                escaped = True
            elif character == '"':
                in_string = False
        elif character == '"':
            in_string = True
        elif character == "{":
            depth += 1
        elif character == "}":
            depth -= 1
            if depth == 0:
                return source[start + 1 : position]

    raise ValueError("Unterminated leveldat initializer")


def parse_levels(source: str) -> tuple[bytes, ...]:
    initializer = _read_initializer(source)
    remaining = C_STRINGS.sub("", initializer)
    if re.sub(r"[\s{},]", "", remaining):
        raise ValueError("leveldat initializer contains unexpected tokens")

    levels = []
    current_rows = None
    depth = 0
    for token in C_INITIALIZER_TOKENS.finditer(initializer):
        value = token.group(0)
        if value == "{":
            if depth != 0:
                raise ValueError("Unexpected nested level initializer")
            current_rows = []
            depth = 1
            continue
        if value == "}":
            if depth != 1 or current_rows is None:
                raise ValueError("Unexpected closing brace in leveldat")
            if len(current_rows) != LEVEL_HEIGHT:
                raise ValueError(
                    f"Expected {LEVEL_HEIGHT} rows per level, "
                    f"found {len(current_rows)}"
                )
            levels.append(b"".join(current_rows))
            current_rows = None
            depth = 0
            continue
        if depth != 1 or current_rows is None:
            raise ValueError("Level row found outside a level initializer")

        try:
            row = ast.literal_eval(value)
            encoded_row = row.encode("ascii")
        except (SyntaxError, ValueError, UnicodeEncodeError, AttributeError) as error:
            raise ValueError("Level rows must contain ASCII strings") from error
        if len(encoded_row) != LEVEL_WIDTH:
            raise ValueError(
                f"Expected {LEVEL_WIDTH} cells per row, found {len(encoded_row)}"
            )
        unknown_symbols = set(row) - CELL_SYMBOLS
        if unknown_symbols:
            symbols = ", ".join(sorted(repr(symbol) for symbol in unknown_symbols))
            raise ValueError(f"Unknown level cell symbols: {symbols}")
        current_rows.append(encoded_row)

    if depth != 0 or current_rows is not None:
        raise ValueError("Unterminated level initializer")
    if len(levels) != LEVEL_COUNT:
        raise ValueError(f"Expected {LEVEL_COUNT} levels, found {len(levels)}")
    return tuple(levels)


def encode_index(bonus_score: int = DEFAULT_BONUS_SCORE) -> bytes:
    if not isinstance(bonus_score, int) or not 0 <= bonus_score <= 0xFFFF:
        raise ValueError("Bonus score must fit in an unsigned 16-bit value")
    resource_ids = range(
        FIRST_LEVEL_RESOURCE_ID, FIRST_LEVEL_RESOURCE_ID + LEVEL_COUNT
    )
    return struct.pack(
        f">HHH{LEVEL_COUNT}H",
        FORMAT_VERSION,
        LEVEL_COUNT,
        bonus_score,
        *resource_ids,
    )


def _format_data_resource(
    resource_type: str, resource_id: int, name: str, payload: bytes
) -> str:
    lines = [f'data \'{resource_type}\' ({resource_id}, "{name}") {{']
    for offset in range(0, len(payload), 16):
        hex_bytes = "".join(
            f"{byte:02X}" for byte in payload[offset : offset + 16]
        )
        lines.append('    $"' + hex_bytes + '"')
    lines.append("};")
    return "\n".join(lines)


def generate(
    source_path: Path,
    output_path: Path,
    bonus_score: int = DEFAULT_BONUS_SCORE,
) -> None:
    levels = parse_levels(source_path.read_text(encoding="latin-1"))
    resources = [
        _format_data_resource(
            "DIDX",
            INDEX_RESOURCE_ID,
            "Level index",
            encode_index(bonus_score),
        )
    ]
    resources.extend(
        _format_data_resource(
            "DLEV",
            FIRST_LEVEL_RESOURCE_ID + level_number,
            f"Level {level_number + 1}",
            level,
        )
        for level_number, level in enumerate(levels)
    )

    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_text(
        "/* Generated by tools/lev2rez.py; do not edit. */\n\n"
        + "\n\n".join(resources)
        + "\n",
        encoding="ascii",
        newline="\n",
    )


def main(argv: Sequence[str] | None = None) -> int:
    project_root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--source",
        type=Path,
        default=project_root / "spec" / "digsrc" / "main.c",
        help="source main.c file",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=project_root / "res" / "generated" / "levels.r",
        help="output Rez source",
    )
    parser.add_argument(
        "--bonus-score",
        type=int,
        default=DEFAULT_BONUS_SCORE,
        help="level-pack bonus-life score threshold",
    )
    arguments = parser.parse_args(argv)
    generate(arguments.source, arguments.output, arguments.bonus_score)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
