import hashlib
import json
import ssl
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch, MagicMock
from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives.asymmetric import ec

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from wifi_update import sign, verify, PinnedHTTPS, private_write, upload, IdentityError
from wifi_update import health, reauth, reauth_operation, reboot
from flash import verify_bundle


class WifiUpdate(unittest.TestCase):
    def setUp(self):
        self.key = ec.generate_private_key(ec.SECP256R1())
        self.bundle = sign(bytes(range(256)), 100, "0.1.0-alpha.4", self.key)

    def test_compiled_and_distributed_public_keys_match(self):
        public = (ROOT / "assets/ota-public-key.pem").read_text()
        header = (ROOT / "firmware/src/ota_public_key.h").read_text()
        self.assertIn(public, header)
        self.assertNotIn("PRIVATE KEY", header)

    def test_reboot_checks_boot_identity_after_lost_ack_without_replaying(self):
        before = {"bootId": 1, "uptime": 5, "audio": {"volume": 99}}
        old_boot = {**before, "uptime": 7}
        new_boot = {**before, "bootId": 2, "uptime": 1}
        with (
            patch(
                "wifi_update.request",
                side_effect=[before, OSError(), old_boot, new_boot],
            ) as send,
            patch("wifi_update.time.sleep"),
            patch("builtins.print"),
        ):
            self.assertEqual(reboot({}), new_boot)
        self.assertEqual(
            [call.args[1:3] for call in send.call_args_list],
            [
                ("GET", "/v1/status"),
                ("POST", "/v1/reboot"),
                ("GET", "/v1/status"),
                ("GET", "/v1/status"),
            ],
        )

    def test_lost_callback_reply_is_recovered_without_replaying_code(self):
        with patch(
            "wifi_update.request",
            side_effect=[
                OSError("lost reply"),
                {"state": "complete", "persisted": True},
            ],
        ) as send:
            self.assertTrue(
                reauth_operation(
                    {}, None, "finish", code="test-code", state="test-state"
                )["persisted"]
            )
        before, after = [json.loads(call.args[3]) for call in send.call_args_list]
        self.assertEqual(before["action"], "finish")
        self.assertEqual(after, {"action": "result", "id": before["id"]})

    def test_wifi_reauth_waits_for_post_exchange_poll(self):
        snapshots = [
            {
                "wifiReauth": True,
                "connection": {"accounts": [{"reauthRequired": True}, {"ok": True}]},
            },
            {"connection": {"polls": 5, "accounts": [{"ok": True}]}},
            {"connection": {"polls": 6, "accounts": [{"ok": True}]}},
        ]
        with (
            patch("wifi_update.request", side_effect=snapshots) as get,
            patch("wifi_update.browser_login", return_value={"polls": 5}) as login,
            patch("wifi_update.time.sleep"),
            patch("builtins.print"),
        ):
            reauth({}, None, None, False)
        self.assertEqual(login.call_args.args[:2], (0, False))
        self.assertEqual(get.call_count, 3)

    def test_health_distinguishes_fresh_stale_and_incomplete_data(self):
        slot = {
            "ok": True,
            "ageSeconds": 90,
            "requests": [
                {"endpoint": "usage", "http": 200},
                {"endpoint": "reset-credits", "http": 200},
            ],
        }
        connection = {
            "accounts": [slot, slot],
            "pollDurationMs": 13000,
            "historyPersistent": True,
        }
        status = {
            "state": "ready",
            "loopAgeMs": 150,
            "audio": {"ready": True, "volume": 0},
            "accountsHealthy": True,
            "connection": connection,
        }
        with patch("builtins.print"):
            self.assertTrue(health(status))
            for change in (
                {"pendingVerify": True},
                {"state": "updating"},
                {"loopAgeMs": 3000},
                {"audio": {"ready": False}},
                {"accountsHealthy": False},
            ):
                self.assertFalse(health({**status, **change}))
            for change in (
                {"historyPersistent": False},
                {"accounts": [slot]},
                {"accounts": [slot, {**slot, "ageSeconds": 91}]},
                {"accounts": [slot, {**slot, "ageSeconds": None}]},
                {"accounts": [slot, {**slot, "requests": slot["requests"][:1]}]},
            ):
                self.assertFalse(
                    health({**status, "connection": {**connection, **change}})
                )
            # Earlier firmware has no per-slot timestamp or storage diagnostics.
            old = {k: v for k, v in slot.items() if k != "ageSeconds"}
            self.assertTrue(health({**status, "connection": {"accounts": [old, old]}}))

    def test_health_names_affected_account_without_dumping_the_report(self):
        with patch("builtins.print") as output:
            self.assertFalse(
                health(
                    {
                        "connection": {
                            "accounts": [
                                {},
                                {"reauthRequired": True, "private": "hidden"},
                            ]
                        }
                    }
                )
            )
        lines = " ".join(c.args[0] for c in output.call_args_list)
        self.assertIn("reauth --account 2", lines)
        self.assertNotIn("hidden", lines)

    def test_signed_out_device_is_recovered_before_attempting_upload(self):
        before = {
            "minimumSequence": 99,
            "connection": {"accounts": [{"reauthRequired": True}, {}]},
        }
        with patch("wifi_update.request", return_value=before) as send:
            with self.assertRaisesRegex(RuntimeError, "reauth"):
                upload({}, self.bundle, self.key.public_key())
        self.assertEqual(send.call_count, 1)
        self.assertEqual(send.call_args.args[1], "GET")

    def test_interrupted_sign_in_retries_only_the_result_query(self):
        with (
            patch(
                "wifi_update.request",
                side_effect=[
                    TimeoutError(),
                    TimeoutError(),
                    {"state": "running"},
                    OSError(),
                    {"state": "complete", "persisted": True},
                ],
            ) as send,
            patch("wifi_update.time.sleep"),
        ):
            self.assertTrue(
                reauth_operation({}, None, "finish", code="once")["persisted"]
            )
        jobs = [json.loads(c.args[3]) for c in send.call_args_list]
        self.assertEqual(jobs[1:], [{"action": "result", "id": jobs[0]["id"]}] * 4)

    def test_reauth_stops_on_identity_change(self):
        with (
            patch(
                "wifi_update.request",
                side_effect=[{"state": "queued"}, IdentityError("pin")],
            ) as send,
            patch("wifi_update.time.sleep"),
        ):
            with self.assertRaises(IdentityError):
                reauth_operation({}, None, "finish", code="once")
        self.assertEqual(send.call_count, 2)

    def test_sign_in_survives_connection_loss_during_verification(self):
        with (
            patch(
                "wifi_update.request",
                side_effect=[
                    {"wifiReauth": True},
                    TimeoutError(),
                    {"connection": {"polls": 2, "accounts": [{}, {"ok": True}]}},
                ],
            ),
            patch("wifi_update.browser_login", return_value={"polls": 1}) as login,
            patch("wifi_update.time.sleep"),
            patch("builtins.print"),
        ):
            reauth({}, None, 2, False)
        login.assert_called_once()

    def test_signature_image_and_metadata_are_all_bound(self):
        self.assertEqual(verify(self.bundle, self.key.public_key())["sequence"], 100)
        for position in (0, 8, 40, 44, 48, 80, 112, 144, 176, len(self.bundle) - 1):
            corrupted = bytearray(self.bundle)
            corrupted[position] ^= 1
            with self.assertRaises((ValueError, InvalidSignature)):
                verify(bytes(corrupted), self.key.public_key())
        with self.assertRaises(InvalidSignature):
            verify(self.bundle, ec.generate_private_key(ec.SECP256R1()).public_key())
        for bad in (self.bundle[:-1], self.bundle + b"x", self.bundle[:100]):
            with self.assertRaises(ValueError):
                verify(bad, self.key.public_key())

    def test_replay_downgrade_bounds_and_version(self):
        for floor in (100, 101, 0xFFFFFFFF):
            with self.assertRaises(ValueError):
                verify(self.bundle, self.key.public_key(), floor)
        for seq, ver, size in (
            (0, "a", 256),
            (2**32, "a", 256),
            (1, "a", 255),
            (1, "a", 0x400001),
            (1, "a" * 32, 256),
            (1, "bad\x00x", 256),
        ):
            with self.assertRaises(ValueError):
                sign(b"x" * size, seq, ver, self.key)

    def test_native_metadata_parser_matches_signed_format(self):
        with tempfile.TemporaryDirectory() as tmp:
            bundle = Path(tmp) / "update.qpu"
            bundle.write_bytes(self.bundle)
            exe = str(Path(tmp) / "format")
            subprocess.run(
                [
                    "c++",
                    "-std=c++17",
                    "-fsanitize=address,undefined",
                    str(ROOT / "tests/ota_format_harness.cpp"),
                    "-o",
                    exe,
                ],
                check=True,
            )
            subprocess.run([exe, str(bundle)], check=True)

    def test_pin_checked_before_any_http_credential_is_sent(self):
        pin = hashlib.sha256(b"trusted cert").hexdigest()
        conn = PinnedHTTPS("device.invalid", pin)
        sock = MagicMock()
        sock.getpeercert.return_value = b"attacker cert"

        def connect(_):
            conn.sock = sock

        with patch("http.client.HTTPSConnection.connect", connect):
            with self.assertRaises(ssl.SSLError):
                conn.request(
                    "GET", "/v1/status", headers={"Authorization": "Bearer private"}
                )
        sock.sendall.assert_not_called()
        sock.close.assert_called_once()

    def test_lost_upload_acknowledgement_checks_health_without_resending(self):
        ready = {
            "sequence": 100,
            "version": "0.1.0-alpha.4",
            "pendingVerify": False,
            "state": "ready",
            "accountsHealthy": True,
            "runningSlot": "ota_0",
        }
        with (
            patch(
                "wifi_update.request",
                side_effect=[{"minimumSequence": 99}, TimeoutError("reboot"), ready],
            ) as requests,
            patch("wifi_update.time.sleep"),
        ):
            self.assertEqual(upload({}, self.bundle, self.key.public_key()), ready)
            self.assertEqual(
                [call.args[1] for call in requests.call_args_list],
                ["GET", "POST", "GET"],
            )

    def test_identity_failure_is_not_treated_as_a_lost_ack(self):
        with patch(
            "wifi_update.request",
            side_effect=[{"minimumSequence": 99}, IdentityError("wrong pin")],
        ) as requests:
            with self.assertRaises(IdentityError):
                upload({}, self.bundle, self.key.public_key())
            self.assertEqual(requests.call_count, 2)

    def test_private_profile_never_overwrites(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "profile.json"
            private_write(path, "test")
            self.assertEqual(path.stat().st_mode & 0o777, 0o600)
            with self.assertRaises(FileExistsError):
                private_write(path, "replacement")
            self.assertEqual(path.read_text(), "test")

    def test_migration_bundle_only_resets_ota_metadata(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            meta = {
                "chip": "esp32s3",
                "flashBytes": 16777216,
                "layout": "ota-v1",
                "files": {},
            }
            for name, offset in (
                ("bootloader.bin", 0),
                ("partitions.bin", 0x8000),
                ("firmware.bin", 0x10000),
                ("ota-data-reset.bin", 0x230000),
            ):
                data = b"\xff" * 8192 if name == "ota-data-reset.bin" else b"x" * 32
                (root / name).write_bytes(data)
                meta["files"][name] = {
                    "offset": offset,
                    "bytes": len(data),
                    "sha256": hashlib.sha256(data).hexdigest(),
                }
            (root / "manifest.json").write_text(json.dumps(meta))
            self.assertEqual(verify_bundle(root)[-2], "0x230000")
            meta["files"]["ota-data-reset.bin"]["offset"] = 0x210000
            (root / "manifest.json").write_text(json.dumps(meta))
            with self.assertRaises(RuntimeError):
                verify_bundle(root)
