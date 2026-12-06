import re
import struct
import subprocess
import tempfile
import unittest
import wave
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class VoicePacking(unittest.TestCase):
    def test_all_embedded_clips_decode_to_the_original_pcm(self):
        header = (ROOT / "firmware/src/voices.generated.h").read_text()
        for path in sorted((ROOT / "assets/voice").glob("*.wav")):
            name = path.stem
            with self.subTest(clip=name):
                with wave.open(str(path)) as clip:
                    self.assertEqual(
                        (clip.getframerate(), clip.getsampwidth(), clip.getnchannels()),
                        (22050, 2, 1),
                    )
                    original = clip.readframes(clip.getnframes())
                size = re.search(rf"voice_{name}_pcm_bytes = (\d+);", header)
                encoded = re.search(
                    rf"voice_{name}\[\] PROGMEM = {{([^}}]*)}};", header
                )
                packed = bytes(map(int, encoded[1].strip().rstrip(",").split(",")))
                self.assertEqual(int(size[1]), len(original))
                self.assertLess(len(packed), len(original))
                delta = zlib.decompress(packed)
                sample = 0
                decoded = bytearray()
                for (step,) in struct.iter_unpack("<H", delta):
                    sample = (sample + step) & 0xFFFF
                    decoded.extend(struct.pack("<H", sample))
                self.assertEqual(decoded, original)

    def test_sign_in_latch_survives_reboot_and_rearms_after_live_poll(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "sign-in-alert"
            subprocess.run(
                [
                    "c++",
                    "-std=c++11",
                    str(ROOT / "tests/sign_in_alert_harness.cpp"),
                    "-o",
                    str(exe),
                ],
                check=True,
            )
            subprocess.run([exe], check=True)
