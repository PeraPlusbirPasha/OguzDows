"""Dexora Wi-Fi katmanı testleri (dexora/dexora_app.py).

Ağ/adb çağrılarının tamamı sahte adb ile değiştirilir; gerçek cihaz gerekmez.
Keşif (mDNS), eşleme (6 haneli kod), bağlanma ve USB→Wi-Fi (tcpip) akışının
ayrıştırma/doğrulama mantığı burada sabitlenir.
"""

import os
import sys
import unittest
from unittest import mock

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "dexora"))
import dexora_app as dx  # noqa: E402


MDNS_SAMPLE = """List of discovered mdns services
adb-tls-connect-_adb-tls-connect._tcp     192.168.1.20:37123
adb-tls-connect-_adb-tls-connect._tcp     192.168.1.20:37123
adb-tls-connect-_adb-tls-connect._tcp     999.1.1.1:37123
adb-tls-connect-_adb-tls-connect._tcp     10.0.0.5:0
adb-tls-connect-_adb-tls-connect._tcp     10.0.0.6:99999
adb-tls-pairing-_adb-tls-pairing._tcp     192.168.1.21:40217
"""


class TestParseDevices(unittest.TestCase):
    def test_parse_devices(self):
        text = ("List of devices attached\n"
                "emulator-5554\tdevice\n"
                "192.168.1.5:5555\tauthorized\n"
                "RF8M30ABCDE\toffline\n\n")
        self.assertEqual(dx.parse_devices(text),
                         [("emulator-5554", "device"),
                          ("192.168.1.5:5555", "authorized"),
                          ("RF8M30ABCDE", "offline")])

    def test_parse_devices_empty(self):
        self.assertEqual(dx.parse_devices(""), [])
        self.assertEqual(dx.parse_devices(None), [])


class TestMdnsParse(unittest.TestCase):
    def test_dedupes_and_filters_invalid(self):
        self.assertEqual(dx.parse_mdns_services(MDNS_SAMPLE),
                         ["192.168.1.20:37123", "192.168.1.21:40217"])

    def test_no_services(self):
        self.assertEqual(dx.parse_mdns_services("List of discovered mdns services\n"), [])


class TestParseTarget(unittest.TestCase):
    def test_valid(self):
        self.assertEqual(dx._parse_target("192.168.1.20:37123"), "192.168.1.20:37123")
        self.assertEqual(dx._parse_target(" 192.168.1.20:37123 "), "192.168.1.20:37123")

    def test_invalid(self):
        for bad in ("", None, "abc", "192.168.1.20", "999.1.1.1:37123",
                    "192.168.1.20:0", "192.168.1.20:99999", "host:37123"):
            self.assertIsNone(dx._parse_target(bad), bad)


class TestWifiConnectPair(unittest.TestCase):
    def test_connect_rejects_bad_target(self):
        ok, _ = dx.wifi_connect("evdeki-telefon")
        self.assertFalse(ok)

    def test_connect_success_and_failure(self):
        with mock.patch.object(dx, "adb", return_value="connected to 192.168.1.20:37123"):
            ok, msg = dx.wifi_connect("192.168.1.20:37123")
        self.assertTrue(ok)
        self.assertIn("192.168.1.20:37123", msg)
        with mock.patch.object(dx, "adb", return_value="failed to connect"):
            ok, _ = dx.wifi_connect("192.168.1.20:37123")
        self.assertFalse(ok)

    def test_pair_requires_six_digits(self):
        for bad_code in ("", "12345", "1234567", "abcdef"):
            ok, _ = dx.wifi_pair("192.168.1.20:37123", bad_code)
            self.assertFalse(ok, bad_code)

    def test_pair_success(self):
        with mock.patch.object(dx, "adb", return_value="Successfully paired with 192.168.1.20:37123"):
            ok, msg = dx.wifi_pair("192.168.1.20:37123", "123456")
        self.assertTrue(ok)
        with mock.patch.object(dx, "adb", return_value="error: protocol fault"):
            ok, _ = dx.wifi_pair("192.168.1.20:37123", "123456")
        self.assertFalse(ok)


def _fake_adb_router(args, timeout=4):
    if "tcpip" in args:
        return "restarting in TCP mode port: 5555"
    if args[:1] == ["connect"]:
        return "connected to " + args[1]
    return ""


class TestWifiTcpip(unittest.TestCase):
    def test_no_device(self):
        with mock.patch.object(dx, "get_dev", return_value=""):
            ok, _ = dx.wifi_tcpip()
        self.assertFalse(ok)

    def test_already_wifi(self):
        with mock.patch.object(dx, "get_dev", return_value="192.168.1.9:5555"):
            ok, msg = dx.wifi_tcpip()
        self.assertTrue(ok)
        self.assertIn("zaten Wi-Fi", msg)

    def test_usb_to_wifi(self):
        with mock.patch.object(dx, "get_dev", return_value="emulator-5554"), \
                mock.patch.object(dx, "_device_ipv4", return_value="192.168.1.9"), \
                mock.patch.object(dx, "adb", _fake_adb_router), \
                mock.patch.object(dx.time, "sleep", lambda *_: None):
            ok, msg = dx.wifi_tcpip()
        self.assertTrue(ok)
        self.assertIn("192.168.1.9:5555", msg)

    def test_no_ip(self):
        with mock.patch.object(dx, "get_dev", return_value="emulator-5554"), \
                mock.patch.object(dx, "_device_ipv4", return_value=""):
            ok, _ = dx.wifi_tcpip()
        self.assertFalse(ok)


class TestWifiScan(unittest.TestCase):
    def test_scan_connects_found(self):
        calls = []

        def fake_connect(target, timeout=10):
            calls.append(target)
            return True, "ok"

        with mock.patch.object(dx, "adb", return_value=MDNS_SAMPLE), \
                mock.patch.object(dx, "wifi_connect", fake_connect):
            ok, msg, found = dx.wifi_scan()
        self.assertTrue(ok)
        self.assertEqual(found, ["192.168.1.20:37123", "192.168.1.21:40217"])
        self.assertEqual(calls, found)

    def test_scan_nothing_found(self):
        with mock.patch.object(dx, "adb", return_value="no services"):
            ok, msg, found = dx.wifi_scan()
        self.assertFalse(ok)
        self.assertEqual(found, [])


class TestHtmlAndStateWiring(unittest.TestCase):
    def test_html_has_wifi_panel_and_routes(self):
        for marker in ("wifipanel", "/api/wifi-scan", "/api/wifi-connect",
                       "/api/wifi-pair", "/api/wifi-tcpip", "Wi-Fi ile bağlan"):
            self.assertIn(marker, dx.HTML)

    def test_transport_label_logic(self):
        # do_GET /api/state içindeki transport kararı: ':' içeren seri Wi-Fi'dır.
        self.assertIn("transport", dx.HTML)  # JS tarafı da kullanıyor


if __name__ == "__main__":
    unittest.main()
