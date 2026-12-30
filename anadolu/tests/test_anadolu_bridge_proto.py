"""Anadolu Faz 2 prototip modül testleri (yalnız standart kütüphane)."""
import hashlib
import json
import os
import socket
import sys
import tempfile
import threading
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "anadolu"))

from bridge import clipboard_proto as cp        # noqa: E402
from bridge import folder_proto as fp           # noqa: E402
from bridge import notifications as nt          # noqa: E402
from bridge import pairing as pr                # noqa: E402

ID_A = "a" * 32
ID_B = "b" * 32


class ClipboardTests(unittest.TestCase):
    def test_roundtrip_and_tamper(self):
        msg = cp.make_message(ID_A, "merhaba dünya", seq=1)
        parsed = cp.parse_message(cp.encode_message(msg))
        self.assertEqual(parsed["text"], "merhaba dünya")
        bad = dict(msg, sha256="0" * 64)
        with self.assertRaises(ValueError):
            cp.parse_message(bad)
        bad2 = dict(msg, extra=1)
        with self.assertRaises(ValueError):
            cp.parse_message(bad2)
        bad3 = dict(msg, seq=True)  # bool, int değildir
        with self.assertRaises(ValueError):
            cp.parse_message(bad3)

    def test_text_rules(self):
        cp.validate_text("satır1\nsatır2\tsekme")
        with self.assertRaises(ValueError):
            cp.validate_text("kötü\x00ağ")
        with self.assertRaises(ValueError):
            cp.validate_text("x" * (cp.MAX_TEXT_BYTES + 1))
        with self.assertRaises(ValueError):
            cp.validate_text(123)

    def test_echo_suppression_and_stale(self):
        a, b = cp.ClipboardSync(ID_A), cp.ClipboardSync(ID_B)
        m1 = a.note_local("selam")
        self.assertIsNotNone(m1)
        self.assertEqual(b.receive(m1), "selam")
        self.assertIsNone(b.receive(m1))          # aynı mesaj ikinci kez uygulanmaz
        self.assertIsNone(b.note_local("selam"))  # yankı: aynı içerik geri gönderilmez
        m2 = a.note_local("yeni metin")
        self.assertEqual(b.receive(m2), "yeni metin")
        stale = cp.make_message(ID_A, "eski", seq=1)
        self.assertIsNone(b.receive(stale))       # bayat sıra yok sayılır
        own = cp.make_message(ID_B, "kendi", seq=9)
        self.assertIsNone(b.receive(own))         # kendi kökeni yok sayılır

    def test_socketpair_two_processes(self):
        left, right = socket.socketpair()
        a, b = cp.ClipboardSync(ID_A), cp.ClipboardSync(ID_B)
        results = {}

        def receiver():
            raw = cp.read_frame(right)
            msg = cp.parse_message(raw)
            results["applied"] = b.receive(msg)

        thread = threading.Thread(target=receiver)
        thread.start()
        msg = a.note_local("soket üstünden pano")
        left.sendall(cp.frame(cp.encode_message(msg)))
        thread.join(timeout=5)
        left.close(); right.close()
        self.assertEqual(results.get("applied"), "soket üstünden pano")

    def test_frame_limit(self):
        with self.assertRaises(ValueError):
            cp.frame(b"x" * (cp.MAX_FRAME_BYTES + 1))


class FolderTests(unittest.TestCase):
    def _tree(self, tmp: Path):
        root = tmp / "klasor"
        (root / "alt").mkdir(parents=True)
        (root / "a.txt").write_text("bir", encoding="utf-8")
        (root / "alt" / "b.txt").write_text("iki", encoding="utf-8")
        os.symlink(root / "a.txt", root / "baglanti.txt")  # atlanmalı
        return root

    def test_build_and_validate(self):
        import tempfile
        with tempfile.TemporaryDirectory() as td:
            root = self._tree(Path(td))
            manifest = fp.build_manifest(root)
            paths = [e["path"] for e in manifest["entries"]]
            self.assertEqual(paths, ["a.txt", "alt/b.txt"])  # symlink yok, sıralı
            clean = fp.validate_manifest(manifest)
            self.assertEqual(clean["total_bytes"], 6)
            self.assertEqual(clean["entries"][0]["sha256"],
                             hashlib.sha256("bir".encode()).hexdigest())

    def test_rejects_traversal_and_duplicates(self):
        base = {"version": 1, "total_bytes": 1,
                "entries": [{"path": "../kaçış.txt", "bytes": 1, "sha256": "0" * 64}]}
        with self.assertRaises(ValueError):
            fp.validate_manifest(base)
        dup = {"version": 1, "total_bytes": 2,
               "entries": [{"path": "a.txt", "bytes": 1, "sha256": "0" * 64},
                           {"path": "a.txt", "bytes": 1, "sha256": "1" * 64}]}
        with self.assertRaises(ValueError):
            fp.validate_manifest(dup)
        bs = {"version": 1, "total_bytes": 1,
              "entries": [{"path": "a\\b.txt", "bytes": 1, "sha256": "0" * 64}]}
        with self.assertRaises(ValueError):
            fp.validate_manifest(bs)

    def test_total_mismatch_and_caps(self):
        wrong = {"version": 1, "total_bytes": 99,
                 "entries": [{"path": "a.txt", "bytes": 1, "sha256": "0" * 64}]}
        with self.assertRaises(ValueError):
            fp.validate_manifest(wrong)
        with tempfile.TemporaryDirectory() as td:
            root = self._tree(Path(td))
            with self.assertRaises(ValueError):
                fp.build_manifest(root, max_entries=1)

    def test_safe_target(self):
        import tempfile
        with tempfile.TemporaryDirectory() as td:
            dest = Path(td) / "hedef"
            ok = fp.safe_target(dest, "alt/dosya.txt")
            self.assertTrue(str(ok).startswith(str(dest.resolve())))
            with self.assertRaises(ValueError):
                fp.safe_target(dest, "../disari.txt")


class PairingTests(unittest.TestCase):
    def test_roundtrip(self):
        secret, fp_hash = "c" * 64, "d" * 64
        text = pr.make_payload(ID_A, "Masaüstü PC", "192.168.1.20", 49771, secret, fp_hash)
        self.assertTrue(text.startswith("ogzpair1:"))
        data = pr.parse_payload(text)
        self.assertEqual(data["name"], "Masaüstü PC")
        self.assertEqual(data["host"], "192.168.1.20")
        self.assertEqual(data["fp"], fp_hash)

    def test_rejects_bad_inputs(self):
        secret, fp_hash = "c" * 64, "d" * 64
        with self.assertRaises(ValueError):  # genel IP reddedilir
            pr.make_payload(ID_A, "PC", "8.8.8.8", 49771, secret, fp_hash)
        with self.assertRaises(ValueError):  # port aralığı
            pr.make_payload(ID_A, "PC", "10.0.0.2", 80, secret, fp_hash)
        with self.assertRaises(ValueError):  # yanlış önek
            pr.parse_payload("oguzkopru1:abcd")
        with self.assertRaises(ValueError):  # yinelenen JSON alanı
            import base64
            raw = b'{"v":1,"v":1}'
            bad = "ogzpair1:" + base64.urlsafe_b64encode(raw).decode().rstrip("=")
            pr.parse_payload(bad)


class NotificationTests(unittest.TestCase):
    def test_validate_and_caps(self):
        ok = nt.validate_notification(
            {"app": "Mesajlar", "title": "Selam", "body": "satır\niki", "ts": 5})
        self.assertEqual(ok["app"], "Mesajlar")
        with self.assertRaises(ValueError):
            nt.validate_notification(
                {"app": "x" * 65, "title": "t", "body": "b", "ts": 0})
        with self.assertRaises(ValueError):
            nt.validate_notification(
                {"app": "a", "title": "t", "body": "b\x07", "ts": 0})

    def test_gate_dedup_window_and_interval(self):
        now = [1000.0]
        gate = nt.NotificationGate(clock=lambda: now[0])
        ev = {"app": "Posta", "title": "Merhaba", "body": "içerik", "ts": 1}
        self.assertTrue(gate.allow(ev))
        self.assertFalse(gate.allow(ev))  # yinelenen bastırılır
        other = {"app": "Posta", "title": "Yeni", "body": "başka", "ts": 2}
        self.assertFalse(gate.allow(other))  # 2 sn aralığı dolmadı
        now[0] += 3
        self.assertTrue(gate.allow(other))
        now[0] += 61  # pencere geçti: aynı bildirim yeniden geçebilir
        self.assertTrue(gate.allow(ev))


if __name__ == "__main__":
    unittest.main()
