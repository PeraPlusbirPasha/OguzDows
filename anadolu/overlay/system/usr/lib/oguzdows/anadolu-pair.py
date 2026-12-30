#!/usr/bin/env python3
"""OğuzDows Anadolu — masaüstü eşleme yardımcısı (Faz 2 prototipi).

Bu cihazın `ogzpair1:` eşleme yükünü üretir ve gösterir. Yük, bu cihazla
kalıcı eşleme kurmak için gereken sırrı taşır; parolayla aynı özenle
yalnız eşlemek istediğin cihazla paylaşılmalıdır. QR resminin kendisi bu
prototipte üretilmez: GUI, yapıştırılabilir yük metnini (kopyalama
düğmesiyle) gösterir; `--text` aynı metni uçbirime basar.

Kullanım:
  anadolu-pair.py [--host 192.168.1.20] [--port 49771] [--name "Masaüstü PC"]
  anadolu-pair.py --text
"""
from __future__ import annotations

import argparse
import ipaddress
import socket
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

STORE_PATH = Path.home() / ".config" / "oguzdows-anadolu" / "paired.json"
_LOCAL_NETS = tuple(ipaddress.IPv4Network(n) for n in
                    ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16",
                     "169.254.0.0/16", "127.0.0.0/8"))


def validate_local_host(value) -> str:
    try:
        ip = ipaddress.IPv4Address(value)
    except (ValueError, TypeError) as exc:
        raise ValueError("Yalnız sayısal yerel IPv4 adresi kullan") from exc
    if not any(ip in net for net in _LOCAL_NETS):
        raise ValueError("Yalnız yerel ağ adresi kabul edilir")
    return str(ip)


def detect_local_host(explicit=None) -> str:
    """Açıkça verilen adresi doğrular; yoksa bu cihazın yerel IPv4'ünü bulur."""
    if explicit:
        return validate_local_host(explicit)
    candidates = []
    try:
        hostname = socket.gethostname()
    except OSError:
        hostname = ""
    if hostname:
        try:
            for info in socket.getaddrinfo(hostname, None, socket.AF_INET,
                                            socket.SOCK_DGRAM):
                candidates.append(info[4][0])
        except (OSError, UnicodeError):
            pass
        try:
            candidates.append(socket.gethostbyname(hostname))
        except OSError:
            pass
    for candidate in candidates:
        try:
            return validate_local_host(candidate)
        except ValueError:
            continue
    raise ValueError("Yerel IPv4 bulunamadı; adresi --host ile ver")


def build_payload(store, host, port) -> str:
    """Depodaki kendi kimliğinden eşleme yükünü üretir (sır yalnızca yükte)."""
    return store.own_pairing_payload(validate_local_host(host), port)


def text_for(payload: str, host: str, port: int, name: str) -> str:
    return (
        "OğuzDows Anadolu eşleme kodu\n"
        f"Cihaz: {name} · {host}:{port}\n"
        "Bu kodu yalnızca eşlemek istediğin cihazla paylaş; parola gibi davran.\n\n"
        f"{payload}\n"
    )


def show_gui(payload: str, host: str, port: int, name: str) -> bool:
    """Gtk penceresi; Gtk yoksa False (çağıran metin çıktısına düşer)."""
    try:
        import gi
        gi.require_version("Gtk", "3.0")
        gi.require_version("Gdk", "3.0")
        from gi.repository import Gdk, Gtk
    except Exception as exc:
        print(f"anadolu-pair: Gtk kullanılamıyor: {exc}", file=sys.stderr)
        return False

    win = Gtk.Window(title="OğuzDows Anadolu — cihaz eşleme")
    win.set_default_size(620, 360)
    win.set_border_width(24)
    outer = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=14)
    win.add(outer)

    heading = Gtk.Label()
    heading.set_markup("<b>Telefonunu veya diğer cihazı eşle</b>")
    heading.set_xalign(0)
    outer.pack_start(heading, False, False, 0)

    intro = Gtk.Label(label=(
        f"{name} ({host}:{port}) için eşleme kodu hazır. Kodu karşılıklı "
        "cihazda tara ya da yapıştır. Bu kod, bu cihazla kalıcı eşleme "
        "kurmak için gereken sırrı taşır; yalnızca eşlemek istediğin "
        "cihazla paylaş ve kimseye yayınlama."))
    intro.set_line_wrap(True)
    intro.set_xalign(0)
    outer.pack_start(intro, False, False, 0)

    view = Gtk.TextView()
    view.set_editable(False)
    view.set_wrap_mode(Gtk.WrapMode.WORD_CHAR)
    buf = view.get_buffer()
    buf.set_text(payload)
    frame = Gtk.Frame(label="Eşleme kodu (ogzpair1:...)")
    frame.add(view)
    outer.pack_start(frame, True, True, 0)

    buttons = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=10)
    copy_btn = Gtk.Button(label="Kodu kopyala")
    close_btn = Gtk.Button(label="Kapat")

    def on_copy(_btn):
        clipboard = Gtk.Clipboard.get(Gdk.SELECTION_CLIPBOARD)
        clipboard.set_text(payload, -1)
        clipboard.store()

    def on_close(_btn):
        win.destroy()
        Gtk.main_quit()

    copy_btn.connect("clicked", on_copy)
    close_btn.connect("clicked", on_close)
    win.connect("destroy", Gtk.main_quit)
    buttons.pack_start(copy_btn, False, False, 0)
    buttons.pack_end(close_btn, False, False, 0)
    outer.pack_start(buttons, False, False, 0)

    win.show_all()
    Gtk.main()
    return True


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(
        description="OğuzDows Anadolu eşleme kodu üretir ve gösterir")
    parser.add_argument("--host", help="yerel IPv4 adresi (varsayılan: otomatik)")
    parser.add_argument("--port", type=int, default=49771,
                        help="köprü bağlantı noktası (varsayılan: 49771)")
    parser.add_argument("--name", help="bu cihazın görünen adı (ilk üretimde)")
    parser.add_argument("--text", action="store_true",
                        help="Gtk açmadan kodu uçbirime bas")
    args = parser.parse_args(argv)

    try:
        # İçe aktarma bilerek burada: betik, repo testlerinde paketsiz de
        # yüklenebilsin (kurulu imajda anadolu_bridge paketi yanındadır).
        from anadolu_bridge.pairing_store import PairedStore

        store = PairedStore(STORE_PATH)
        own = store.ensure_self(args.name)
        host = detect_local_host(args.host)
        payload = build_payload(store, host, args.port)
    except (OSError, ValueError) as exc:
        print(f"anadolu-pair: {exc}", file=sys.stderr)
        return 2

    if args.text or not show_gui(payload, host, args.port, own["name"]):
        sys.stdout.write(text_for(payload, host, args.port, own["name"]))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
