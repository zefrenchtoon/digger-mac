#!/usr/bin/env python3
"""Convert Digger PC-speaker sounds and music to Macintosh Rez resources."""

from __future__ import annotations

import argparse
import math
import re
import struct
from dataclasses import dataclass
from pathlib import Path


TIMER_CLOCK_HZ = 0x1234DD
TIMER_TICK_DIVISOR = 0x4000
SAMPLE_RATE_HZ = 11025
SAMPLE_AMPLITUDE = 40

RESOURCE_ID_BASE = 128
RESOURCE_VERSION = 1
DSEQ_HEADER_SIZE = 24
DSEQ_FLAG_LOOP = 0x0001
DSEQ_END_MARKER = 0x7D64
DSEQ_REST_PERIOD = 0x7D00
DSEQ_REST_MIDI_NOTE = 0xFF
SND_FORMAT_2 = 2
SND_BUFFER_COMMAND = 0x8051
SND_HEADER_OFFSET = 14
FALL_CAPTURE_TICKS = 365

MUSIC_ENVELOPES = {
    0: (50, 20, 20, 10, 4),
    1: (50, 50, 8, 15, 1),
    2: (50, 50, 25, 5, 1),
}


@dataclass(frozen=True)
class Note:
    period: int
    duration: int
    note_width: int
    midi_note: int


@dataclass(frozen=True)
class Sequence:
    resource_id: int
    name: str
    sequence_id: int
    notes: tuple[Note, ...]
    envelope: tuple[int, int, int, int, int]
    loops: bool


@dataclass(frozen=True)
class SoundEffect:
    resource_id: int
    name: str
    periods: tuple[int, ...]
    loops: bool = False


def parse_c_array(source: str, name: str) -> list[int]:
    source = re.sub(r"/\*.*?\*/|//[^\n]*", "", source, flags=re.DOTALL)
    match = re.search(
        rf"\b(?:Sint\d+|int)\s+{re.escape(name)}\s*"
        r"(?:\[\s*\d*\s*\])?\s*=\s*\{(.*?)\}\s*;",
        source,
        re.DOTALL,
    )
    if match is None:
        raise ValueError(f"Cannot find {name} initializer in sound.c")
    values = re.findall(
        r"0[xX][0-9a-fA-F]+|(?<![A-Za-z0-9_])\d+(?![A-Za-z0-9_])",
        match.group(1),
    )
    return [int(value, 0) for value in values]


def _music_notes(
    source: str, name: str, duration_scale: int, width_mode: str
) -> tuple[Note, ...]:
    values = parse_c_array(source, name)
    if not values or values[-1] != DSEQ_END_MARKER:
        raise ValueError(f"{name} must end with 0x{DSEQ_END_MARKER:04x}")
    values = values[:-1]
    if not values or len(values) % 2:
        raise ValueError(f"{name} must contain period/duration pairs")

    notes = []
    for period, duration in zip(values[::2], values[1::2]):
        ticks = duration * duration_scale
        if width_mode == "background":
            note_width = 12
        elif width_mode == "bonus":
            note_width = ticks - 3
        else:
            note_width = ticks - 10
        if (
            period > 0xFFFF
            or ticks <= 0
            or ticks > 0xFFFF
            or note_width < 0
            or note_width > 0xFFFF
        ):
            raise ValueError(f"{name} contains a note outside the DSEQ range")
        notes.append(Note(period, ticks, note_width, period_to_midi(period)))
    return tuple(notes)


def period_to_midi(period: int) -> int:
    if period <= 0 or period > 0xFFFF:
        raise ValueError("Timer period must fit in an unsigned 16-bit value")
    if period == DSEQ_REST_PERIOD:
        return DSEQ_REST_MIDI_NOTE
    frequency = TIMER_CLOCK_HZ / period
    midi_note = round(69 + 12 * math.log2(frequency / 440))
    return max(0, min(127, midi_note))


def build_sequences(source: str) -> list[Sequence]:
    music = [
        (0, "Bonus music", "bonusjingle", 3, "bonus", MUSIC_ENVELOPES[0]),
        (1, "Background music", "backgjingle", 6, "background", MUSIC_ENVELOPES[1]),
        (2, "Death music", "dirge", 10, "death", MUSIC_ENVELOPES[2]),
    ]
    sequences = [
        Sequence(
            RESOURCE_ID_BASE + sequence_id,
            label,
            sequence_id,
            _music_notes(source, array_name, duration_scale, width_mode),
            envelope,
            True,
        )
        for (
            sequence_id,
            label,
            array_name,
            duration_scale,
            width_mode,
            envelope,
        ) in music
    ]

    level_periods = parse_c_array(source, "newlevjingle")
    if not level_periods or any(period > 0xFFFF for period in level_periods):
        raise ValueError("newlevjingle contains no notes or an invalid period")
    level_notes = tuple(
        Note(period, 20, 0, period_to_midi(period)) for period in level_periods
    )
    sequences.append(
        Sequence(
            RESOURCE_ID_BASE + 3,
            "Level-complete jingle",
            3,
            level_notes,
            (0, 0, 0, 0, 0),
            False,
        )
    )
    return sequences


def _fire_periods() -> tuple[int, ...]:
    periods = []
    value = 500
    fire_tick = 0
    random_state = 0
    active = True

    while active and len(periods) < 1024:
        if fire_tick == 1:
            fire_tick = 0
            value += value // 55
            random_state = (random_state * 0x15A4E35 + 1) & 0x7FFFFFFF
            period = value + random_state % max(1, value >> 3)
            if value > 30000:
                active = False
        else:
            fire_tick += 1
            period = 0
        periods.append(period)

    if active:
        raise ValueError("Fire sound did not reach its source stop condition")
    return tuple(periods)


def _explosion_periods() -> tuple[int, ...]:
    value = 1500
    duration = 10
    periods = []
    while duration:
        value -= value >> 3
        duration -= 1
        periods.append(value)
    return tuple(periods)


def _emerald_periods(period: int) -> tuple[int, ...]:
    duration = 7
    note_tick = 0
    periods = []
    while duration:
        periods.append(period if note_tick in (0, 1) else 0)
        note_tick += 1
        if note_tick > 7:
            note_tick = 0
            duration -= 1
    return tuple(periods)


def _fall_periods() -> tuple[int, ...]:
    value = 1000
    tick_in_pair = 0
    rising = False
    periods = []
    for _ in range(FALL_CAPTURE_TICKS):
        period = 0
        if tick_in_pair < 1:
            tick_in_pair += 1
            if rising:
                period = value
        else:
            tick_in_pair = 0
            if rising:
                value += 50
                rising = False
            else:
                rising = True
        periods.append(period)
    return tuple(periods)


def _gold_periods() -> tuple[int, ...]:
    value1, value2 = 500, 4000
    duration = 30
    high = False
    periods = []
    while True:
        finished = duration == 0
        if not finished:
            duration -= 1
        if high:
            high = False
            period = value1
        else:
            high = True
            period = value2
        value1 += value1 >> 4
        value2 -= value2 >> 4
        periods.append(period)
        if finished:
            break
    return tuple(periods)


def _bonus_periods() -> tuple[int, ...]:
    return (1230,) * 6 + (0,) * 2 + (1513,) * 6 + (0,) * 2


def _eat_monster_periods() -> tuple[int, ...]:
    value = 2000
    duration = 20
    repetitions = 3
    periods = []
    while repetitions:
        period = 0
        if duration:
            if duration % 4 == 1:
                period = value
            elif duration % 4 == 3:
                period = value - (value >> 4)
            duration -= 1
            value -= value >> 4
        else:
            duration = 20
            repetitions -= 1
            value = 2000
        periods.append(period)
    return tuple(periods)


def _death_periods() -> tuple[int, ...]:
    value = 20000
    tick = 0
    periods = []
    while True:
        tick += 1
        if tick <= 10:
            value = 20000 - tick * 1000
        else:
            value += 500
        periods.append(value)
        if value > 30000:
            return tuple(periods)


def _extra_life_periods() -> tuple[int, ...]:
    duration = 96
    periods = []
    while duration:
        if (duration // 3) % 2:
            periods.append((duration << 2) + 600)
        else:
            periods.append(0)
        duration -= 1
    return tuple(periods)


def build_effects(source: str) -> list[SoundEffect]:
    emerald_periods = parse_c_array(source, "emfreqs")
    if len(emerald_periods) != 8 or any(
        period <= 0 or period > 0xFFFF for period in emerald_periods
    ):
        raise ValueError("emfreqs must contain eight valid timer periods")

    effects = [
        SoundEffect(128, "Firing", _fire_periods()),
        SoundEffect(129, "Explosion", _explosion_periods()),
        SoundEffect(130, "Emerald pickup", (1000,)),
    ]
    effects.extend(
        SoundEffect(
            131 + index,
            f"Emerald {index + 1}",
            _emerald_periods(period),
        )
        for index, period in enumerate(emerald_periods)
    )
    effects.extend(
        [
            SoundEffect(
                139,
                "Bag wobble",
                (2000,) * 16 + (2500,) * 16 + (3000,) * 16 + (2500,) * 16,
                True,
            ),
            SoundEffect(140, "Bag falling", _fall_periods()),
            SoundEffect(141, "Bag breaking", (15000,) * 3),
            SoundEffect(142, "Gold", _gold_periods()),
            SoundEffect(143, "Bonus", _bonus_periods(), True),
            SoundEffect(144, "Monster eaten", _eat_monster_periods()),
            SoundEffect(145, "Extra life", _extra_life_periods()),
            SoundEffect(146, "Digger dying", _death_periods()),
        ]
    )
    return effects


def render_pcm(periods: tuple[int, ...], sample_rate: int = SAMPLE_RATE_HZ) -> bytes:
    if sample_rate <= 0:
        raise ValueError("Sample rate must be positive")

    output = bytearray()
    sample_remainder = 0
    phase = 0
    step_cache: dict[int, int] = {}
    for period in periods:
        sample_remainder += sample_rate * TIMER_TICK_DIVISOR
        sample_count, sample_remainder = divmod(
            sample_remainder, TIMER_CLOCK_HZ
        )
        if period <= 0:
            output.extend(bytes((128,)) * sample_count)
            continue

        phase_step = step_cache.get(period)
        if phase_step is None:
            phase_step = (
                (TIMER_CLOCK_HZ << 32) + (period * sample_rate // 2)
            ) // (period * sample_rate)
            step_cache[period] = phase_step
        for _ in range(sample_count):
            phase = (phase + phase_step) & 0xFFFFFFFF
            output.append(
                128 + SAMPLE_AMPLITUDE
                if phase < 0x80000000
                else 128 - SAMPLE_AMPLITUDE
            )
    return bytes(output)


def encode_sequence(sequence: Sequence) -> bytes:
    max_volume, attack, sustain, decay, release = sequence.envelope
    flags = DSEQ_FLAG_LOOP if sequence.loops else 0
    header = struct.pack(
        ">HHIHHHHHHHH",
        RESOURCE_VERSION,
        sequence.sequence_id,
        TIMER_CLOCK_HZ,
        TIMER_TICK_DIVISOR,
        len(sequence.notes),
        flags,
        max_volume,
        attack,
        sustain,
        decay,
        release,
    )
    if len(header) != DSEQ_HEADER_SIZE:
        raise ValueError("DSEQ header size mismatch")
    notes = b"".join(
        struct.pack(
            ">HHHBB",
            note.period,
            note.duration,
            note.note_width,
            note.midi_note,
            0,
        )
        for note in sequence.notes
    )
    return header + notes


def encode_sound_resource(effect: SoundEffect, sample_rate: int = SAMPLE_RATE_HZ) -> bytes:
    samples = render_pcm(effect.periods, sample_rate)
    if not samples or len(samples) > 0xFFFFFFFF:
        raise ValueError(f"{effect.name} has an invalid sample length")

    loop_start = 0
    loop_end = len(samples) if effect.loops else 0
    sound_header = struct.pack(
        ">IIIIIBB",
        0,
        len(samples),
        sample_rate << 16,
        loop_start,
        loop_end,
        0,
        60,
    )
    command = struct.pack(">HHI", SND_BUFFER_COMMAND, 0, SND_HEADER_OFFSET)
    prefix = struct.pack(">HHH", SND_FORMAT_2, 0, 1)
    return prefix + command + sound_header + samples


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


def generate(source_path: Path, output_path: Path) -> None:
    source = source_path.read_text(encoding="latin-1")
    sequences = build_sequences(source)
    effects = build_effects(source)
    resources = [
        _format_data_resource(
            "DSEQ", sequence.resource_id, sequence.name, encode_sequence(sequence)
        )
        for sequence in sequences
    ]
    resources.extend(
        _format_data_resource(
            "snd ", effect.resource_id, effect.name, encode_sound_resource(effect)
        )
        for effect in effects
    )
    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_text(
        "/* Generated by tools/snd2rez.py; do not edit. */\n\n"
        + "\n\n".join(resources)
        + "\n",
        encoding="ascii",
        newline="\n",
    )


def main() -> None:
    project_root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--source",
        type=Path,
        default=project_root / "spec" / "digsrc" / "sound.c",
        help="source sound.c file",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=project_root / "res" / "generated" / "sounds.r",
        help="output Rez source",
    )
    arguments = parser.parse_args()
    generate(arguments.source, arguments.output)


if __name__ == "__main__":
    main()
