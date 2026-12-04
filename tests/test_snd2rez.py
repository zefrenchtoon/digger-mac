import re
import struct
import tempfile
import unittest
from pathlib import Path

from tools.snd2rez import (
    DSEQ_END_MARKER,
    DSEQ_FLAG_LOOP,
    DSEQ_HEADER_SIZE,
    SAMPLE_RATE_HZ,
    SND_HEADER_OFFSET,
    TIMER_CLOCK_HZ,
    TIMER_TICK_DIVISOR,
    build_effects,
    build_sequences,
    encode_sequence,
    encode_sound_resource,
    generate,
    parse_c_array,
    period_to_midi,
    render_pcm,
)


PROJECT_ROOT = Path(__file__).resolve().parents[1]
SOUND_SOURCE = PROJECT_ROOT / "spec" / "digsrc" / "sound.c"
SOUND_SOURCE_AVAILABLE = SOUND_SOURCE.is_file()


def read_resource(text, resource_type, resource_id):
    match = re.search(
        rf"data '{re.escape(resource_type)}' \({resource_id}, .*?\) \{{(.*?)\n\}};",
        text,
        re.DOTALL,
    )
    if match is None:
        raise AssertionError(f"Missing {resource_type} resource {resource_id}")
    hex_data = "".join(re.findall(r'\$"([0-9A-F]+)"', match.group(1)))
    return bytes.fromhex(hex_data)


class Snd2RezTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if SOUND_SOURCE_AVAILABLE:
            cls.source = SOUND_SOURCE.read_text(encoding="latin-1")

    @unittest.skipUnless(
        SOUND_SOURCE_AVAILABLE, "Original sound source is not available"
    )
    def test_source_music_arrays_and_sequences(self):
        bonus = parse_c_array(self.source, "bonusjingle")
        self.assertEqual(bonus[-1], DSEQ_END_MARKER)

        sequences = build_sequences(self.source)
        self.assertEqual([sequence.resource_id for sequence in sequences],
                         [128, 129, 130, 131])
        self.assertEqual([sequence.sequence_id for sequence in sequences],
                         [0, 1, 2, 3])
        self.assertTrue(all(sequence.loops for sequence in sequences[:3]))
        self.assertFalse(sequences[3].loops)
        self.assertEqual(sequences[0].notes[0].duration, 6)
        self.assertEqual(sequences[0].notes[0].note_width, 3)
        self.assertEqual(sequences[1].notes[0].note_width, 12)
        self.assertEqual(sequences[2].notes[0].note_width, 10)
        self.assertEqual(len(sequences[3].notes), 11)
        self.assertTrue(all(note.duration == 20 for note in sequences[3].notes))
        self.assertEqual(sequences[0].notes[0].midi_note, 60)
        self.assertEqual(sequences[2].notes[0].midi_note, 0xFF)

    def test_timer_periods_convert_to_midi_notes(self):
        self.assertEqual(period_to_midi(2712), 69)
        self.assertEqual(period_to_midi(0x7D00), 0xFF)
        with self.assertRaises(ValueError):
            period_to_midi(0)

    @unittest.skipUnless(
        SOUND_SOURCE_AVAILABLE, "Original sound source is not available"
    )
    def test_dseq_encoding_has_expected_header_and_note_pairs(self):
        sequence = build_sequences(self.source)[0]
        data = encode_sequence(sequence)

        self.assertEqual(len(data), DSEQ_HEADER_SIZE + len(sequence.notes) * 8)
        self.assertEqual(
            struct.unpack_from(">HHIHHHHHHHH", data),
            (
                1,
                0,
                TIMER_CLOCK_HZ,
                TIMER_TICK_DIVISOR,
                len(sequence.notes),
                DSEQ_FLAG_LOOP,
                50,
                20,
                20,
                10,
                4,
            ),
        )
        self.assertEqual(
            struct.unpack_from(">HHHBB", data, DSEQ_HEADER_SIZE),
            (
                sequence.notes[0].period,
                sequence.notes[0].duration,
                sequence.notes[0].note_width,
                sequence.notes[0].midi_note,
                0,
            ),
        )

    @unittest.skipUnless(
        SOUND_SOURCE_AVAILABLE, "Original sound source is not available"
    )
    def test_effect_inventory_and_source_timing(self):
        effects = build_effects(self.source)
        by_id = {effect.resource_id: effect for effect in effects}

        self.assertEqual(len(effects), 19)
        self.assertEqual(len(by_id), 19)
        self.assertGreater(len(by_id[128].periods), 400)
        self.assertEqual(by_id[129].periods[0], 1500 - (1500 >> 3))
        self.assertEqual(by_id[130].periods, (1000,))
        self.assertEqual(len(by_id[131].periods), 56)
        self.assertEqual(by_id[139].periods[:16], (2000,) * 16)
        self.assertTrue(by_id[139].loops)
        self.assertEqual(len(by_id[143].periods), 16)
        self.assertTrue(by_id[143].loops)
        self.assertEqual(len(by_id[142].periods), 31)
        self.assertEqual(len(by_id[145].periods), 96)

    def test_pcm_sample_rate_and_silence(self):
        samples = render_pcm((1000, 0, 2000), SAMPLE_RATE_HZ)
        expected_length = (
            3 * SAMPLE_RATE_HZ * TIMER_TICK_DIVISOR // TIMER_CLOCK_HZ
        )

        self.assertEqual(len(samples), expected_length)
        self.assertEqual(set(samples), {128, 88, 168})
        self.assertEqual(render_pcm((0,)), bytes((128,)) * (
            SAMPLE_RATE_HZ * TIMER_TICK_DIVISOR // TIMER_CLOCK_HZ
        ))

    @unittest.skipUnless(
        SOUND_SOURCE_AVAILABLE, "Original sound source is not available"
    )
    def test_sound_resource_contains_standard_format_2_sample(self):
        effect = build_effects(self.source)[1]
        data = encode_sound_resource(effect)

        self.assertEqual(struct.unpack_from(">HHH", data), (2, 0, 1))
        self.assertEqual(
            struct.unpack_from(">HHI", data, 6),
            (0x8051, 0, SND_HEADER_OFFSET),
        )
        self.assertEqual(struct.unpack_from(">IIIII", data, SND_HEADER_OFFSET),
                         (0, len(data) - SND_HEADER_OFFSET - 22,
                          SAMPLE_RATE_HZ << 16, 0, 0))
        self.assertEqual(data[SND_HEADER_OFFSET + 20:SND_HEADER_OFFSET + 22],
                         bytes((0, 60)))

        looping = next(effect for effect in build_effects(self.source)
                       if effect.resource_id == 139)
        loop_data = encode_sound_resource(looping)
        loop_start, loop_end = struct.unpack_from(
            ">II", loop_data, SND_HEADER_OFFSET + 12
        )
        self.assertEqual((loop_start, loop_end),
                         (0, len(loop_data) - SND_HEADER_OFFSET - 22))

    @unittest.skipUnless(
        SOUND_SOURCE_AVAILABLE, "Original sound source is not available"
    )
    def test_generation_emits_all_sfx_and_music_resources(self):
        with tempfile.TemporaryDirectory() as temporary_directory:
            output_path = Path(temporary_directory) / "sounds.r"
            generate(SOUND_SOURCE, output_path)
            text = output_path.read_text(encoding="ascii")

        dseq_ids = re.findall(r"data 'DSEQ' \((\d+),", text)
        snd_ids = re.findall(r"data 'snd ' \((\d+),", text)
        self.assertEqual(dseq_ids, ["128", "129", "130", "131"])
        self.assertEqual(len(snd_ids), 19)
        self.assertEqual(len(set(snd_ids)), 19)

        fire = read_resource(text, "snd ", 128)
        self.assertEqual(struct.unpack_from(">HHH", fire), (2, 0, 1))
        music = read_resource(text, "DSEQ", 128)
        self.assertEqual(struct.unpack_from(">HH", music), (1, 0))


if __name__ == "__main__":
    unittest.main()
