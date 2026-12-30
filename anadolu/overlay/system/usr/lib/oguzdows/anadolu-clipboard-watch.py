#!/usr/bin/env python3
"""OğuzDows Anadolu — masaüstü pano dinleyicisi (Faz 2 prototipi).

Pano değişimini izler; eşlenmiş her cihaza çerçeveli pano mesajını gönderir.
Eşlenmiş cihaz yoksa sessizce çıkar (otomatik başlatmada boşuna dönmez).

GÜVENLİK NOTU: Eşleme kaydında TLS `pin` varsa sertifika, gövde
gönderilmeden önce doğrulanır (uyuşmazlıkta hiçbir şey gitmez). Pin
yoksa eski prototip davranışı sürer: kimlik eşleme sırrıyla sağlanır,
bağlantı doğrulanmaz. Yeni eşlemelerde pin verilmesi beklenir.
"""
import http.client
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from anadolu_bridge.channel import PairedChannel        # noqa: E402
from anadolu_bridge.pairing_store import PairedStore    # noqa: E402
from anadolu_bridge.tls_pin import pinned_https_post    # noqa: E402

STORE_PATH = Path.home() / ".config" / "oguzdows-anadolu" / "paired.json"


def push_to_peers(text, store, channel) -> int:
    """Panoyu eşli cihazlara gönderir; başarılı gönderim sayısını döner."""
    framed = channel.outgoing(text)
    if framed is None or store.self_record is None:
        return 0
    own = store.self_record
    sent = 0
    for device in store.list_devices():
        try:
            status = pinned_https_post(
                device["host"], device["port"], "/v2/clipboard", framed,
                {
                    "X-Oguz-Device": own["id"],
                    "X-Oguz-Secret": own["secret"],
                    "Content-Type": "application/octet-stream",
                },
                expected_pin=device.get("pin"))
            if 200 <= status < 300:
                sent += 1
        except (OSError, ValueError, http.client.HTTPException):
            continue
    return sent


def main() -> int:
    store = PairedStore(STORE_PATH)
    own = store.ensure_self()
    if not store.devices and "--force" not in sys.argv:
        return 0  # eşlenmiş cihaz yok: dinleyiciye gerek yok
    try:
        import gi
        gi.require_version("Gtk", "3.0")
        gi.require_version("Gdk", "3.0")
        from gi.repository import Gdk, Gtk
    except Exception as exc:
        print(f"anadolu-clipboard-watch: Gtk kullanılamıyor: {exc}", file=sys.stderr)
        return 0

    channel = PairedChannel(store, own["id"])
    clipboard = Gtk.Clipboard.get_default(Gdk.DISPLAY)

    def on_owner_change(_clip):
        text = clipboard.wait_for_text()
        if text:
            push_to_peers(text, store, channel)

    clipboard.connect("owner-change", on_owner_change)
    Gtk.main()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
