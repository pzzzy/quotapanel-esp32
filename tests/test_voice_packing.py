import re
import unittest
import wave
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class VoicePacking(unittest.TestCase):
    def test_compressed_warnings_decode_to_the_original_pcm(self):
        header = (ROOT / "firmware/src/voices.generated.h").read_text()
        for name in ("warning_10", "warning_5"):
            with self.subTest(clip=name):
                with wave.open(str(ROOT / f"assets/voice/{name}.wav")) as clip:
                    original = clip.readframes(clip.getnframes())
                size = re.search(rf"voice_{name}_pcm_bytes = (\d+);", header)
                encoded = re.search(
                    rf"voice_{name}\[\] PROGMEM = {{([^}}]*)}};", header
                )
                packed = bytes(map(int, encoded[1].strip().rstrip(",").split(",")))
                self.assertEqual(int(size[1]), len(original))
                self.assertLess(len(packed), len(original))
                self.assertEqual(zlib.decompress(packed), original)
