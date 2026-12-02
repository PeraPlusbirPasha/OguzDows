#!/usr/bin/env python3
"""A local, explicit .deb inspector and Polkit-backed installer."""
from __future__ import annotations

import os
import subprocess
import sys
import threading
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import local_tools

import gi
gi.require_version('Gtk', '3.0')
from gi.repository import Gio, GLib, Gtk

HELPER = ('/usr/bin/pkexec', '/usr/local/sbin/oguzdows-package-helper')


def label(text='', style=None):
    widget = Gtk.Label(label=text, xalign=0, wrap=True)
    widget.set_max_width_chars(82)
    if style:
        widget.get_style_context().add_class(style)
    return widget


def append_buffer(buffer, line):
    end = buffer.get_end_iter()
    buffer.insert(end, line[:4096] + '\n')
    # Keep a hostile package's maintainer output bounded in the UI. The full,
    # root-owned log remains at the path displayed below.
    start, end = buffer.get_bounds()
    if buffer.get_char_count() > 48000:
        cut = buffer.get_iter_at_offset(12000)
        buffer.delete(start, cut)


class PackageInstaller(Gtk.Application):
    def __init__(self):
        super().__init__(application_id='org.oguzdows.PackageInstaller', flags=Gio.ApplicationFlags.HANDLES_COMMAND_LINE)
        self.window = None
        self.path = None
        self.info = None
        self.busy = False
        self.pulse_source = 0

    def do_command_line(self, command_line):
        args = command_line.get_arguments()[1:]
        if len(args) > 1 or args and args[0].startswith('-'):
            command_line.printerr('Kullanım: oguzdows-package-installer [yerel-paket.deb]\n')
            return 2
        self.activate()
        if args:
            self.select_path(args[0])
        return 0

    def do_activate(self):
        if self.window is None:
            self.build()
        self.window.present()

    def build(self):
        self.window = Gtk.ApplicationWindow(application=self, title='OğuzDows · Yerel Paket')
        self.window.set_default_size(680, 560)
        self.window.set_size_request(480, 400)
        self.window.set_icon_name('oguzdows-package')
        self.window.connect('delete-event', self.closing)
        import ui_theme
        ui_theme.setup(self.window)
        header = Gtk.HeaderBar(title='Yerel .deb Paketi', subtitle='Önce incele · sonra yetkilendir')
        header.set_show_close_button(True)
        self.window.set_titlebar(header)
        body = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=13, margin=22)
        body.pack_start(label('Bu araç yalnızca seçtiğin yerel .deb dosyasını inceler. Paket kurmak, paketin betiklerini yönetici olarak çalıştırabilir; kaynağına güvenmeden devam etme.', 'heading'), False, False, 0)
        row = Gtk.Box(spacing=9)
        self.file_label = label('Bir .deb dosyası seçilmedi.', 'muted')
        self.choose = Gtk.Button(label='Yerel .deb seç…')
        self.choose.connect('clicked', self.choose_file)
        row.pack_start(self.file_label, True, True, 0); row.pack_end(self.choose, False, False, 0)
        body.pack_start(row, False, False, 0)
        self.details = Gtk.Grid(column_spacing=16, row_spacing=7)
        for index, title in enumerate(('Paket', 'Sürüm', 'Mimari', 'Dosya boyutu', 'Kurulum boyutu', 'Açıklama', 'Bağımlılıklar')):
            key = title.lower().replace(' ', '_').replace('ı', 'i').replace('ü', 'u').replace('ş', 's').replace('ğ', 'g').replace('ö', 'o')
            left = label(title, 'muted'); right = label('—')
            right.set_selectable(True)
            self.details.attach(left, 0, index, 1, 1); self.details.attach(right, 1, index, 1, 1)
            setattr(self, 'field_' + key, right)
        self.details.set_column_homogeneous(False)
        body.pack_start(self.details, False, False, 0)
        self.progress = Gtk.ProgressBar(show_text=True)
        self.progress.set_show_text(True); self.progress.set_text('Hazır')
        body.pack_start(self.progress, False, False, 0)
        self.status = label('Dosya seçildiğinde paket başlığı ve kurulu bağımlılık durumu yerel olarak okunur.', 'muted')
        body.pack_start(self.status, False, False, 0)
        self.log = Gtk.TextView(editable=False, cursor_visible=False, wrap_mode=Gtk.WrapMode.WORD_CHAR)
        self.log.get_style_context().add_class('monospace')
        scroll = Gtk.ScrolledWindow(); scroll.set_min_content_height(150); scroll.add(self.log)
        self.expander = Gtk.Expander(label='İşlem günlüğü')
        self.expander.add(scroll)
        body.pack_start(self.expander, True, True, 0)
        buttons = Gtk.Box(spacing=8)
        self.install = Gtk.Button(label='Yönetici onayıyla kur')
        self.install.get_style_context().add_class('suggested-action')
        self.install.set_sensitive(False); self.install.connect('clicked', self.confirm_install)
        close = Gtk.Button(label='Kapat'); close.connect('clicked', lambda *_: self.window.close())
        buttons.pack_end(close, False, False, 0); buttons.pack_end(self.install, False, False, 0)
        body.pack_start(buttons, False, False, 0)
        root = Gtk.ScrolledWindow(); root.set_policy(Gtk.PolicyType.NEVER, Gtk.PolicyType.AUTOMATIC); root.add(body)
        self.window.add(root); self.window.show_all()
        self.expander.set_expanded(False)

    def closing(self, *_args):
        if not self.busy:
            return False
        dialog = Gtk.MessageDialog(transient_for=self.window, modal=True, message_type=Gtk.MessageType.INFO,
                                   buttons=Gtk.ButtonsType.CLOSE, text='Paket işlemi sürüyor.')
        dialog.format_secondary_text('Yetkilendirilmiş paket yöneticisi zorla sonlandırılmaz. İşlem bitene kadar bu pencere açık kalır.')
        dialog.run(); dialog.destroy()
        return True

    def choose_file(self, *_args):
        dialog = Gtk.FileChooserDialog(title='Yerel .deb seç', transient_for=self.window,
                                       action=Gtk.FileChooserAction.OPEN)
        dialog.add_buttons('Vazgeç', Gtk.ResponseType.CANCEL, 'Seç', Gtk.ResponseType.ACCEPT)
        dialog.set_local_only(True)
        filter_ = Gtk.FileFilter(); filter_.set_name('Yerel .deb paketi'); filter_.add_pattern('*.deb'); filter_.add_pattern('*.DEB')
        dialog.add_filter(filter_)
        accepted = dialog.run() == Gtk.ResponseType.ACCEPT
        path = dialog.get_filename() if accepted else None
        dialog.destroy()
        if path:
            self.select_path(path)

    def select_path(self, path):
        if self.busy:
            return
        self.path, self.info = path, None
        self.file_label.set_text(Path(path).name)
        self.install.set_sensitive(False)
        self.status.set_text('Paket meta verisi ve kurulu bağımlılık durumu okunuyor…')
        self.progress.set_fraction(0); self.progress.set_text('İnceleniyor…')
        def worker():
            try:
                result, error = local_tools.inspect_deb(path), None
            except (local_tools.LocalToolError, OSError) as failure:
                result, error = None, str(failure)
            GLib.idle_add(self.inspected, path, result, error)
        threading.Thread(target=worker, name='oguzdows-deb-inspect', daemon=True).start()

    def inspected(self, path, result, error):
        if path != self.path or self.busy:
            return GLib.SOURCE_REMOVE
        if error:
            self.status.set_text('Paket incelenemedi: ' + error)
            self.progress.set_text('İnceleme başarısız'); return GLib.SOURCE_REMOVE
        self.info = result
        self.field_paket.set_text(result['package']); self.field_surum.set_text(result['version'])
        architecture = result['architecture'] + (' · bu sistem: ' + result['native_architecture'] if result['native_architecture'] else '')
        if result['architecture_state'] == 'different':
            architecture += ' · uyumsuz'
        self.field_mimari.set_text(architecture)
        self.field_dosya_boyutu.set_text(result['size_text']); self.field_kurulum_boyutu.set_text(result['installed_size_text'])
        self.field_aciklama.set_text(result['description'])
        deps = result['dependencies']
        summary = f"{deps['installed']} kurulu · {deps['missing']} çözümleme gerekli"
        if deps['uncertain']:
            summary += f" · {deps['uncertain']} elle denetlenecek"
        if deps['missing']:
            summary += ' · sağlayıcı / eksikler yalnız imzalı etkin depolardan kurulum sırasında çözümlenebilir'
        self.field_bagimliliklar.set_text(summary)
        allowed = result['architecture_state'] == 'compatible'
        self.install.set_sensitive(allowed)
        self.progress.set_fraction(1); self.progress.set_text('İnceleme hazır')
        self.status.set_text('Paket yerel olarak incelendi. ' + ('Yönetici onayıyla kurulabilir.' if allowed else 'Mimari uyumsuz olduğu için kurulum kapalı.'))
        return GLib.SOURCE_REMOVE

    def confirm_install(self, *_args):
        if self.busy or not self.info or not self.path:
            return
        dialog = Gtk.MessageDialog(transient_for=self.window, modal=True, message_type=Gtk.MessageType.WARNING,
                                   buttons=Gtk.ButtonsType.OK_CANCEL, text='Bu yerel paket kurulsun mu?')
        dialog.format_secondary_text('Paket: ' + self.info['package'] + '\nYalnız bu .deb ve gereken bağımlılıklar APT ile işlenecek. Paketler yönetici yetkisiyle betik çalıştırabilir; kaynağa güveniyorsan devam et.')
        dialog.set_default_response(Gtk.ResponseType.CANCEL)
        accepted = dialog.run() == Gtk.ResponseType.OK
        dialog.destroy()
        if accepted:
            self.start_install()

    def pulse(self):
        if not self.busy:
            self.pulse_source = 0
            return GLib.SOURCE_REMOVE
        self.progress.pulse()
        return GLib.SOURCE_CONTINUE

    def start_install(self):
        self.busy = True; self.choose.set_sensitive(False); self.install.set_sensitive(False)
        self.progress.set_fraction(0); self.progress.set_text('Yönetici onayı bekleniyor…')
        self.status.set_text('Yönetici kimliği doğrulanabilir. Yetkilendirme iptal edilirse hiçbir kurulum başlatılmaz.')
        self.expander.set_expanded(True)
        self.pulse_source = GLib.timeout_add(120, self.pulse)
        def worker():
            message, ok = 'Paket başlatılamadı.', False
            try:
                process = subprocess.Popen([*HELPER, 'install', self.path], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                           stderr=subprocess.STDOUT, text=True, errors='replace', bufsize=1)
                assert process.stdout is not None
                for line in process.stdout:
                    event = local_tools.parse_event(line.rstrip('\n'))
                    if event:
                        GLib.idle_add(self.event, event)
                        if event.get('event') == 'result':
                            message, ok = str(event.get('message', message)), event.get('ok') is True
                    else:
                        GLib.idle_add(self.log_line, line)
                code = process.wait()
                if code and not ok:
                    message = 'Paket kurulamadı veya yetkilendirme iptal edildi. ' + message
            except OSError as error:
                message = 'Yardımcı başlatılamadı: ' + str(error)
            GLib.idle_add(self.finished, ok, message)
        threading.Thread(target=worker, name='oguzdows-deb-install', daemon=True).start()

    def log_line(self, line):
        append_buffer(self.log.get_buffer(), line)
        return GLib.SOURCE_REMOVE

    def event(self, event):
        kind = event.get('event')
        if kind == 'log':
            self.log_line(event.get('line', ''))
        elif kind == 'stage':
            self.status.set_text(str(event.get('text', 'Paket işlemi sürüyor.'))[:1000])
            self.progress.set_text('Kuruluyor…')
        elif kind == 'result':
            self.log_line(str(event.get('message', '')))
        return GLib.SOURCE_REMOVE

    def notify(self, title, text):
        try:
            note = Gio.Notification.new(title); note.set_body(text[:500]); self.send_notification('package-result', note)
        except (GLib.Error, TypeError):
            pass

    def finished(self, ok, message):
        self.busy = False
        if self.pulse_source:
            GLib.source_remove(self.pulse_source); self.pulse_source = 0
        self.choose.set_sensitive(True); self.install.set_sensitive(self.info is not None and self.info['architecture_state'] == 'compatible')
        self.progress.set_fraction(1 if ok else 0); self.progress.set_text('Tamamlandı' if ok else 'Tamamlanamadı')
        self.status.set_text(message)
        self.notify('Paket kuruldu' if ok else 'Paket kurulamadı', message)
        try:
            import ui_feedback
            ui_feedback.play()
        except (ImportError, OSError):
            pass
        self.window.present()
        return GLib.SOURCE_REMOVE


def main():
    if os.geteuid() == 0:
        print('OğuzDows yerel paket aracı normal kullanıcı oturumunda açılır.', file=sys.stderr)
        return 1
    return PackageInstaller().run(sys.argv)


if __name__ == '__main__':
    raise SystemExit(main())
