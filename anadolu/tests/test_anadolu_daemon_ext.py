"""Anadolu Faz 2 (3. dilim) testleri: daemon uçları + toplama kancası."""
import hashlib
import io
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "anadolu"))

from bridge import clipboard_proto as cp        # noqa: E402
from bridge import pairing as pr                # noqa: E402
from bridge.daemon_ext import AnadoluRoutes     # noqa: E402

ID_B = "b" * 32
SEC_B = "2" * 64
FP_B = "f" * 64


def call(routes, method, path, body_obj=None, headers=None, raw=None):
    data = raw if raw is not None else json.dumps(body_obj).encode("utf-8")
    hdrs = {"content-length": str(len(data))}
    hdrs.update(headers or {})
    return routes.handle(method, path, hdrs, io.BytesIO(data))


def pair_b(routes):
    """B cihazını daemon'a eşler (kendi QR yükü + tarayıcı kaydı ile)."""
    payload_text = routes.store.own_pairing_payload("192.168.1.20", 49771)
    code, _ct, body = call(routes, "POST", "/v2/pair", {
        "payload": payload_text,
        "scanner": {"id": ID_B, "name": "Telefon B", "host": "192.168.1.21",
                    "port": 49771, "secret": SEC_B, "fp": FP_B},
    })
    return code, json.loads(body)


def auth_headers(device=ID_B, secret=SEC_B):
    return {"x-oguz-device": device, "x-oguz-secret": secret}


class PairRouteTests(unittest.TestCase):
    def test_pair_happy_and_rejections(self):
        with tempfile.TemporaryDirectory() as td:
            routes = AnadoluRoutes(Path(td) / "paired.json")
            code, value = pair_b(routes)
            self.assertEqual(code, 201)
            self.assertEqual(value["paired"], "Telefon B")
            self.assertTrue(routes.store.authenticate(ID_B, SEC_B))
            # başka cihazın yükü reddedilir
            other = pr.make_payload("9" * 32, "X", "10.0.0.2", 49771, "8" * 64, "7" * 64)
            code, _ct, _b = call(routes, "POST", "/v2/pair", {
                "payload": other,
                "scanner": {"id": ID_B, "name": "Telefon B", "host": "192.168.1.21",
                            "port": 49771, "secret": SEC_B, "fp": FP_B}})
            self.assertEqual(code, 403)
            # bozuk tarayıcı kaydı reddedilir
            own = routes.store.own_pairing_payload("192.168.1.20", 49771)
            code, _ct, _b = call(routes, "POST", "/v2/pair", {
                "payload": own,
                "scanner": {"id": "kısa", "name": "B", "host": "8.8.8.8",
                            "port": 1, "secret": "x", "fp": "y"}})
            self.assertEqual(code, 400)

    def test_pair_rate_limit(self):
        with tempfile.TemporaryDirectory() as td:
            routes = AnadoluRoutes(Path(td) / "paired.json", clock=lambda: 1000.0)
            codes = []
            for _ in range(21):
                code, _ct, _b = call(routes, "POST", "/v2/pair", {"payload": "bozuk", "scanner": {}})
                codes.append(code)
            self.assertEqual(codes[-1], 429)

    def test_ensure_self_persists(self):
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "paired.json"
            first = AnadoluRoutes(path).self_record
            second = AnadoluRoutes(path).self_record
            self.assertEqual(first["id"], second["id"])
            self.assertEqual(first["secret"], second["secret"])


class ClipboardRouteTests(unittest.TestCase):
    def test_clipboard_flow_and_auth(self):
        with tempfile.TemporaryDirectory() as td:
            applied = []
            routes = AnadoluRoutes(Path(td) / "paired.json",
                                   clipboard_apply=lambda text, origin: applied.append((text, origin)))
            code, _value = pair_b(routes)
            self.assertEqual(code, 201)
            peer = cp.ClipboardSync(ID_B)
            framed = cp.frame(cp.encode_message(peer.note_local("eşli panodan selam")))
            code, _ct, body = call(routes, "POST", "/v2/clipboard",
                                   headers=auth_headers(), raw=framed)
            self.assertEqual(code, 200)
            self.assertTrue(json.loads(body)["applied"])
            self.assertEqual(applied, [("eşli panodan selam", ID_B)])
            # eşsiz cihaz
            code, _ct, _b = call(routes, "POST", "/v2/clipboard",
                                 headers=auth_headers("9" * 32, "8" * 64), raw=framed)
            self.assertEqual(code, 401)
            # yanlış sır
            code, _ct, _b = call(routes, "POST", "/v2/clipboard",
                                 headers=auth_headers(ID_B, "0" * 64), raw=framed)
            self.assertEqual(code, 401)
            # köken sahteciliği: gövde A'dan, başlık B (sır geçerli ama köken tutmuyor)
            forged = cp.frame(cp.encode_message(
                cp.make_message("a" * 32, "sahte pano", seq=1)))
            code, _ct, _b = call(routes, "POST", "/v2/clipboard",
                                 headers=auth_headers(), raw=forged)
            self.assertEqual(code, 403)


class FolderAndPairedRouteTests(unittest.TestCase):
    def test_folders_and_paired(self):
        with tempfile.TemporaryDirectory() as td:
            routes = AnadoluRoutes(Path(td) / "paired.json")
            self.assertEqual(pair_b(routes)[0], 201)
            manifest = {"version": 1, "total_bytes": 1,
                        "entries": [{"path": "a.txt", "bytes": 1, "sha256": "0" * 64}]}
            code, _ct, body = call(routes, "POST", "/v2/folders",
                                   {"manifest": manifest}, headers=auth_headers())
            self.assertEqual(code, 201)
            self.assertEqual(json.loads(body)["file_count"], 1)
            bad = {"version": 1, "total_bytes": 1,
                   "entries": [{"path": "../kaçış.txt", "bytes": 1, "sha256": "0" * 64}]}
            code, _ct, _b = call(routes, "POST", "/v2/folders",
                                 {"manifest": bad}, headers=auth_headers())
            self.assertEqual(code, 400)
            code, _ct, body = call(routes, "GET", "/v2/paired", headers=auth_headers(), raw=b"")
            self.assertEqual(code, 200)
            value = json.loads(body)
            self.assertEqual(value["devices"][0]["name"], "Telefon B")
            self.assertNotIn("secret_digest", value["devices"][0])
            # Anadolu yolu olmayan istek ana hatta bırakılır
            self.assertIsNone(routes.handle("POST", "/v2/transfers", {}, io.BytesIO(b"")))


class WatcherAndAssemblyTests(unittest.TestCase):
    def test_watcher_compiles(self):
        src = (ROOT / "anadolu/overlay/system/usr/lib/oguzdows/anadolu-clipboard-watch.py"
               ).read_text(encoding="utf-8")
        compile(src, "anadolu-clipboard-watch.py", "exec")

    def test_assembly_hooks_daemon(self):
        with tempfile.TemporaryDirectory() as td:
            dest = Path(td) / "copy"
            res = subprocess.run(
                ["bash", str(ROOT / "anadolu/build-anadolu.sh"), "amd64",
                 "--assemble-only", "--dest", str(dest)],
                capture_output=True, text=True)
            self.assertEqual(res.returncode, 0, res.stdout + res.stderr)
            nearby = (dest / "system/usr/lib/oguzdows/bridge_nearby.py").read_text(encoding="utf-8")
            self.assertIn("def _anadolu_ext():", nearby)
            self.assertIn("_anadolu_ext().handle(method, path, headers, body)", nearby)
            self.assertTrue((dest / "system/usr/lib/oguzdows/anadolu_bridge/daemon_ext.py").is_file())
            self.assertTrue((dest / "system/usr/lib/oguzdows/anadolu-clipboard-watch.py").is_file())
            self.assertTrue((dest / "system/etc/xdg/autostart/oguzdows-anadolu-clipboard.desktop").is_file())


if __name__ == "__main__":
    unittest.main()
