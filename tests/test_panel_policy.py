# SPDX-License-Identifier: GPL-3.0-only
import subprocess
import tempfile
import unittest
from pathlib import Path


class PanelPolicy(unittest.TestCase):
    def test_credits_silent_battery_and_banner_expiry(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "panel_policy"
            subprocess.run(
                [
                    "c++",
                    "-std=c++11",
                    "-fsanitize=address,undefined",
                    Path(__file__).with_name("panel_policy_harness.cpp"),
                    "-o",
                    exe,
                ],
                check=True,
            )
            subprocess.run([exe], check=True)
