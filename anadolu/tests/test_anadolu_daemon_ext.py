"""Anadolu Faz 2 (3. dilim) testleri: daemon uçları + toplama kancası."""
import hashlib
import importlib.util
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
from bridge import notifications as nt          # noqa: E402
from bridge import pairing as pr                # noqa: E402
from bridge.daemon_ext import AnadoluRoutes     # noqa: E402
from bridge.pairing_store import PairedStore    # noqa: E402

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


class NotificationRouteTests(unittest.TestCase):
    def test_notifications_flow_gate_and_auth(self):
        with tempfile.TemporaryDirectory() as td:
            now = [1000.0]
            shown = []
            routes = AnadoluRoutes(Path(td) / "paired.json",
                                   clock=lambda: now[0],
                                   notification_apply=lambda ev, dev: shown.append((ev, dev)))
            self.assertEqual(pair_b(routes)[0], 201)
            event = {"app": "Mesajlar", "title": "Selam",
                     "body": "satır\niçerik", "ts": 123}
            # eşsiz cihaz reddedilir, geri çağrı çalışmaz
            code, _ct, _b = call(routes, "POST", "/v2/notifications", event,
                                 headers=auth_headers("9" * 32, "8" * 64))
            self.assertEqual(code, 401)
            self.assertEqual(shown, [])
            # geçerli bildirim: gösterilir ve kayıt listesine girer
            code, _ct, body = call(routes, "POST", "/v2/notifications", event,
                                   headers=auth_headers())
            self.assertEqual(code, 201)
            value = json.loads(body)
            self.assertTrue(value["shown"])
            self.assertEqual(value["fingerprint"], nt.fingerprint(event))
            self.assertEqual(shown, [(event, ID_B)])
            self.assertEqual(routes.notifications[-1]["device"], ID_B)
            # aynı bildirim yinelenen sayılır
            code, _ct, body = call(routes, "POST", "/v2/notifications", event,
                                   headers=auth_headers())
            self.assertEqual(code, 200)
            value = json.loads(body)
            self.assertFalse(value["shown"])
            self.assertEqual(value["reason"], "duplicate_or_throttled")
            self.assertEqual(len(shown), 1)
            # aynı uygulamadan farklı bildirim de aralık kapısına takılır
            other = {"app": "Mesajlar", "title": "Yeni", "body": "başka", "ts": 124}
            code, _ct, body = call(routes, "POST", "/v2/notifications", other,
                                   headers=auth_headers())
            self.assertEqual(code, 200)
            self.assertFalse(json.loads(body)["shown"])
            now[0] += 3
            code, _ct, body = call(routes, "POST", "/v2/notifications", other,
                                   headers=auth_headers())
            self.assertEqual(code, 201)
            self.assertTrue(json.loads(body)["shown"])
            self.assertEqual(len(shown), 2)
            # bozuk şema ve yinelenen JSON alanı reddedilir
            bad = dict(event, surprise=1)
            code, _ct, _b = call(routes, "POST", "/v2/notifications", bad,
                                 headers=auth_headers())
            self.assertEqual(code, 400)
            raw = b'{"app":"a","app":"b","title":"t","body":"b","ts":1}'
            code, _ct, _b = call(routes, "POST", "/v2/notifications",
                                 headers=auth_headers(), raw=raw)
            self.assertEqual(code, 400)

    def test_notification_apply_failure_is_500(self):
        with tempfile.TemporaryDirectory() as td:
            def boom(_ev, _dev):
                raise RuntimeError("gösterilemedi")

            routes = AnadoluRoutes(Path(td) / "paired.json",
                                   notification_apply=boom)
            self.assertEqual(pair_b(routes)[0], 201)
            event = {"app": "Posta", "title": "Merhaba", "body": "içerik", "ts": 1}
            code, _ct, _b = call(routes, "POST", "/v2/notifications", event,
                                 headers=auth_headers())
            self.assertEqual(code, 500)
            self.assertEqual(len(routes.notifications), 0)


class PairHelperTests(unittest.TestCase):
    def _load_pair_script(self):
        path = (ROOT / "anadolu/overlay/system/usr/lib/oguzdows/anadolu-pair.py")
        spec = importlib.util.spec_from_file_location("anadolu_pair_test", path)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        return module

    def test_pair_script_compiles_and_desktop_points_to_it(self):
        src = (ROOT / "anadolu/overlay/system/usr/lib/oguzdows/anadolu-pair.py"
               ).read_text(encoding="utf-8")
        compile(src, "anadolu-pair.py", "exec")
        desk = (ROOT / "anadolu/overlay/system/usr/share/applications/"
                "oguzdows-anadolu-pair.desktop").read_text(encoding="utf-8")
        self.assertIn("Exec=/usr/bin/python3 /usr/lib/oguzdows/anadolu-pair.py", desk)

    def test_pair_helpers_validate_host_and_build_payload(self):
        module = self._load_pair_script()
        self.assertEqual(module.detect_local_host("10.0.0.5"), "10.0.0.5")
        with self.assertRaises(ValueError):
            module.detect_local_host("8.8.8.8")
        with tempfile.TemporaryDirectory() as td:
            store = PairedStore(Path(td) / "paired.json")
            own = store.ensure_self("Masaüstü PC")
            payload = module.build_payload(store, "192.168.1.20", 49771)
            data = pr.parse_payload(payload)
            self.assertEqual(data["id"], own["id"])
            self.assertEqual(data["host"], "192.168.1.20")
            self.assertEqual(data["name"], "Masaüstü PC")
            text = module.text_for(payload, "192.168.1.20", 49771, own["name"])
            self.assertIn(payload, text)
            self.assertIn("192.168.1.20:49771", text)

    def test_pair_helpers_list_and_revoke_without_secret(self):
        module = self._load_pair_script()
        with tempfile.TemporaryDirectory() as td:
            store = PairedStore(Path(td) / "paired.json")
            self.assertEqual(module.format_devices(store.list_devices()),
                             "Eşli cihaz yok.\n")
            peer = pr.parse_payload(pr.make_payload(
                ID_B, "Telefon B", "192.168.1.21", 49771, SEC_B, FP_B))
            store.pair(peer)
            listing = module.format_devices(store.list_devices())
            self.assertIn("Telefon B", listing)
            self.assertIn("192.168.1.21:49771", listing)
            self.assertIn(ID_B, listing)
            self.assertNotIn("secret_digest", listing)
            self.assertNotIn(SEC_B, listing)
            self.assertTrue(module.revoke_device(store, ID_B))
            self.assertFalse(module.revoke_device(store, ID_B))
            self.assertEqual(store.list_devices(), [])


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
            self.assertIn("def _anadolu_notify(event, _device_id):", nearby)
            self.assertIn("notification_apply=_anadolu_notify", nearby)
            self.assertIn("def _anadolu_clipboard(text, _device_id):", nearby)
            self.assertIn("clipboard_apply=_anadolu_clipboard", nearby)
            self.assertIn("GLib.idle_add(_apply_pano)", nearby)
            self.assertTrue((dest / "system/usr/lib/oguzdows/anadolu_bridge/daemon_ext.py").is_file())
            self.assertTrue((dest / "system/usr/lib/oguzdows/anadolu-clipboard-watch.py").is_file())
            self.assertTrue((dest / "system/etc/xdg/autostart/oguzdows-anadolu-clipboard.desktop").is_file())
            self.assertTrue((dest / "system/usr/lib/oguzdows/anadolu-pair.py").is_file())
            self.assertTrue((dest / "system/usr/share/applications/oguzdows-anadolu-pair.desktop").is_file())
            compile((dest / "system/usr/lib/oguzdows/anadolu-pair.py").read_text(encoding="utf-8"),
                    "anadolu-pair.py", "exec")


if __name__ == "__main__":
    unittest.main()
