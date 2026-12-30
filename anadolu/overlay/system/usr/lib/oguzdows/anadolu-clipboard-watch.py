#!/usr/bin/env python3
"""OğuzDows Anadolu — masaüstü pano dinleyicisi (Faz 2 prototipi).

Pano değişimini izler; eşlenmiş her cihaza çerçeveli pano mesajını gönderir.
Eşlenmiş cihaz yoksa sessizce çıkar (otomatik başlatmada boşuna dönmez).

GÜVENLİK NOTU (prototip): gönderim doğrulanmamış TLS bağlamıyla yapılır;
kimlik doğrulama eşleme sırrıyla sağlanır ancak bağlantı parmak izi henüz
TLS pin'ine bağlı değildir. Bu, Faz 2 dilimlerinin bilinen sınırıdır —
gerçek dağıtımda pin doğrulaması zorunludur.
"""
import json
import ssl
import sys
import urllib.error
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from anadolu_bridge.channel import PairedChannel        # noqa: E402
from anadolu_bridge.pairing_store import PairedStore    # noqa: E402

STORE_PATH = Path.home() / ".config" / "oguzdows-anadolu" / "paired.json"


def push_to_peers(text, store, channel) -> int:
    """Panoyu eşli cihazlara gönderir; başarılı gönderim sayısını döner."""
    framed = channel.outgoing(text)
    if framed is None or store.self_record is None:
        return 0
    own = store.self_record
    sent = 0
    context = ssl._create_unverified_context()  # prototip sınırı (bkz. üst not)
    for device in store.list_devices():
        request = urllib.request.Request(
            f"https://{device['host']}:{device['port']}/v2/clipboard",
            data=framed, method="POST",
            headers={
                "X-Oguz-Device": own["id"],
                "X-Oguz-Secret": own["secret"],
                "Content-Type": "application/octet-stream",
            })
        try:
            with urllib.request.urlopen(request, timeout=3, context=context) as response:
                if 200 <= response.status < 300:
                    sent += 1
        except (urllib.error.URLError, OSError, ValueError):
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
