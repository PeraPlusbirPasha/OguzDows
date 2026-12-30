"""Anadolu Faz 2 (2. dilim) testleri: eşleme deposu + eşli pano kanalı."""
import json
import os
import socket
import stat
import sys
import tempfile
import threading
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "anadolu"))

from bridge import clipboard_proto as cp        # noqa: E402
from bridge import pairing as pr                # noqa: E402
from bridge.channel import PairedChannel        # noqa: E402
from bridge.pairing_store import PairedStore    # noqa: E402

ID_A, ID_B, ID_C = "a" * 32, "b" * 32, "c" * 32
SEC_A, SEC_B, SEC_C = "1" * 64, "2" * 64, "3" * 64
FP_A, FP_B = "e" * 64, "f" * 64


def payload(device_id, name, secret, fp, host="192.168.1.20"):
    text = pr.make_payload(device_id, name, host, 49771, secret, fp)
    return pr.parse_payload(text)


class StoreTests(unittest.TestCase):
    def test_pair_authenticate_revoke_persist(self):
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "paired.json"
            store = PairedStore(path)
            record = store.pair(payload(ID_B, "Telefon B", SEC_B, FP_B))
            self.assertNotIn("secret", record)
            self.assertEqual(stat.S_IMODE(os.stat(path).st_mode), 0o600)
            self.assertTrue(store.authenticate(ID_B, SEC_B))
            self.assertFalse(store.authenticate(ID_B, SEC_A))
            self.assertFalse(store.authenticate(ID_C, SEC_B))
            raw = path.read_text(encoding="utf-8")
            self.assertNotIn(SEC_B, raw)  # sır düz metin saklanmaz
            listing = store.list_devices()
            self.assertEqual(listing[0]["name"], "Telefon B")
            self.assertNotIn("secret_digest", listing[0])
            reopened = PairedStore(path)  # kalıcılık
            self.assertTrue(reopened.authenticate(ID_B, SEC_B))
            self.assertTrue(reopened.revoke(ID_B))
            self.assertFalse(reopened.revoke(ID_B))
            self.assertFalse(reopened.authenticate(ID_B, SEC_B))

    def test_corrupt_store_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "paired.json"
            path.write_text("{bozuk", encoding="utf-8")
            with self.assertRaises(ValueError):
                PairedStore(path)


class ChannelTests(unittest.TestCase):
    def _paired_channels(self, td):
        store_a = PairedStore(Path(td) / "a.json")
        store_b = PairedStore(Path(td) / "b.json")
        store_a.pair(payload(ID_B, "Cihaz B", SEC_B, FP_B))
        store_b.pair(payload(ID_A, "Cihaz A", SEC_A, FP_A))
        return PairedChannel(store_a, ID_A), PairedChannel(store_b, ID_B)

    def test_socketpair_exchange(self):
        with tempfile.TemporaryDirectory() as td:
            chan_a, chan_b = self._paired_channels(td)
            left, right = socket.socketpair()
            applied = {}

            def receiver():
                raw = cp.read_frame(right)
                applied["text"] = chan_b.receive_payload(raw, ID_A, SEC_A)

            thread = threading.Thread(target=receiver)
            thread.start()
            left.sendall(chan_a.outgoing("eşli kanaldan selam"))
            thread.join(timeout=5)
            left.close(); right.close()
            self.assertEqual(applied.get("text"), "eşli kanaldan selam")
            self.assertIsNone(chan_a.outgoing("eşli kanaldan selam"))  # yankı yok

    def test_unpaired_and_wrong_secret_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            chan_a, chan_b = self._paired_channels(td)
            frame = chan_a.outgoing("gizli pano")
            payload_bytes = frame[4:]
            with self.assertRaises(PermissionError):
                chan_b.receive_payload(payload_bytes, ID_C, SEC_C)     # eşli değil
            with self.assertRaises(PermissionError):
                chan_b.receive_payload(payload_bytes, ID_A, SEC_B)     # yanlış sır

    def test_origin_spoof_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            chan_a, chan_b = self._paired_channels(td)
            # A adına yazılmış mesaj, B kimliğiyle sunuluyor (B sırrı geçerli):
            forged = cp.encode_message(cp.make_message(ID_A, "sahte", seq=1))
            with self.assertRaises(PermissionError):
                chan_b.receive_payload(forged, ID_B, SEC_B)


if __name__ == "__main__":
    unittest.main()
