#!/usr/bin/env python3
"""OğuzDows Anadolu — ilk açılış turu (Faz 1, deneysel kanal).

Kullanıcıyı dört adımda sistemle tanıştırır. Bir kez gösterildikten sonra
~/.config/oguzdows-anadolu/tour-v1.done işaretini bırakır ve yeniden açılmaz.
Zorla göstermek için: anadolu-tour.py --force
"""
import os
import sys

MARKER = os.path.expanduser("~/.config/oguzdows-anadolu/tour-v1.done")

STEPS = [
    ("Cihazlarını bağla",
     "Aynı ağdaki telefonun, Pi'in ve diğer bilgisayarların OğuzKöprü ile "
     "görünür. Kod yok: cihazı seç, dosyayı gönder, karşı taraf bir kez kabul etsin."),
    ("Telefonunu yönet",
     "Dexora ile telefon ekranını bilgisayardan görüp kullanabilirsin. "
     "Masaüstü menüsünden Dexora'yı aç."),
    ("Rıfkı'ya sor",
     "Yerel asistan Rıfkı internete çıkmadan cevap verir: saat, tarih, "
     "hesap makinesi ve sistem özeti gibi sorular."),
    ("Deneysel kanaldasın",
     "Anadolu, OğuzDows'un deneysel kardeşidir; yeni fikirler burada denenir. "
     "Bir şey ters giderse ana sürüm (3.1.x Devrim) her zaman yanındadır."),
]


def already_shown() -> bool:
    return os.path.exists(MARKER)


def mark_shown() -> None:
    try:
        os.makedirs(os.path.dirname(MARKER), exist_ok=True)
        with open(MARKER, "w", encoding="utf-8") as fh:
            fh.write("1\n")
    except OSError:
        pass


def main() -> int:
    if already_shown() and "--force" not in sys.argv:
        return 0
    try:
        import gi
        gi.require_version("Gtk", "3.0")
        from gi.repository import Gtk
    except Exception as exc:  # canlı sistemde gi vardır; yoksa sessizce çık
        print(f"anadolu-tour: Gtk kullanılamıyor: {exc}", file=sys.stderr)
        return 0

    win = Gtk.Window(title="OğuzDows Anadolu'ya hoş geldin")
    # Plasma paneli (alt görev çubuğu) altında kalmamak için pencere
    # çalışma alanına sığdırılır ve ortalanır; kapat düğmesi görünür kalır.
    screen = win.get_screen()
    win.set_default_size(min(580, screen.get_width() - 32),
                         min(440, screen.get_height() - 120))
    win.set_position(Gtk.WindowPosition.CENTER)
    win.set_border_width(24)

    outer = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=16)
    win.add(outer)

    heading = Gtk.Label()
    heading.set_markup("<b><big>Anadolu deneysel kanalına hoş geldin</big></b>")
    heading.set_xalign(0)
    outer.pack_start(heading, False, False, 0)

    intro = Gtk.Label(label="Bu kısa tur, seni sistemin üç dostluğuyla tanıştırır. "
                            "Kapatmak için aşağıdaki düğmeye basman yeterli.")
    intro.set_line_wrap(True)
    intro.set_xalign(0)
    outer.pack_start(intro, False, False, 0)

    for title, body in STEPS:
        box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=2)
        t = Gtk.Label()
        t.set_markup(f"<b>{title}</b>")
        t.set_xalign(0)
        b = Gtk.Label(label=body)
        b.set_line_wrap(True)
        b.set_xalign(0)
        box.pack_start(t, False, False, 0)
        box.pack_start(b, False, False, 0)
        outer.pack_start(box, False, False, 0)

    button = Gtk.Button(label="Anladım, kapat")
    button.set_halign(Gtk.Align.END)

    def on_close(_widget):
        mark_shown()
        Gtk.main_quit()

    button.connect("clicked", on_close)
    win.connect("destroy", lambda _w: (mark_shown(), Gtk.main_quit()))
    outer.pack_end(button, False, False, 0)

    win.show_all()
    Gtk.main()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
