#!/usr/bin/env python3
"""A local raw-image writer with a deliberately narrow removable-USB target list."""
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

HELPER = ('/usr/bin/pkexec', '/usr/local/sbin/oguzdows-image-helper')


def label(text='', style=None):
    widget = Gtk.Label(label=text, xalign=0, wrap=True)
    widget.set_max_width_chars(82)
    if style:
        widget.get_style_context().add_class(style)
    return widget


def duration(seconds):
    try:
        seconds = max(0, int(seconds))
    except (TypeError, ValueError):
        return 'hesaplanıyor'
    if seconds < 60:
        return f'{seconds} sn'
    if seconds < 3600:
        return f'{seconds // 60} dk {seconds % 60:02} sn'
    return f'{seconds // 3600} sa {seconds % 3600 // 60:02} dk'


class ImageFlasher(Gtk.Application):
    def __init__(self):
        super().__init__(application_id='org.oguzdows.ImageFlasher', flags=Gio.ApplicationFlags.HANDLES_COMMAND_LINE)
        self.window = None
        self.image = None
        self.image_info = None
        self.targets = []
        self.busy = False

    def do_command_line(self, command_line):
        args = command_line.get_arguments()[1:]
        if len(args) > 1 or args and args[0].startswith('-'):
            command_line.printerr('Kullanım: oguzdows-image-flasher [yerel-imaj.iso]\n')
            return 2
        self.activate()
        if args:
            self.select_image(args[0])
        return 0

    def do_activate(self):
        if self.window is None:
            self.build()
        self.window.present()

    def build(self):
        self.window = Gtk.ApplicationWindow(application=self, title='OğuzDows · İmaj Yazıcı')
        self.window.set_default_size(720, 580); self.window.set_size_request(490, 420)
        self.window.set_icon_name('oguzdows-flasher')
        self.window.connect('delete-event', self.closing)
        import ui_theme
        ui_theme.setup(self.window)
        header = Gtk.HeaderBar(title='İmaj Yazıcı', subtitle='Yalnız çıkarılabilir USB · açık onay')
        header.set_show_close_button(True); self.window.set_titlebar(header)
        body = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=13, margin=22)
        body.pack_start(label('Bir ham .iso, .img, .raw, .bin veya .dd imajı seç. İç / sistem diskleri listelenmez ve yardımcının içinde yeniden reddedilir. Hedef USB’deki tüm veri silinir.', 'heading'), False, False, 0)
        source = Gtk.Box(spacing=9)
        self.source_label = label('Yerel imaj seçilmedi.', 'muted')
        self.source_button = Gtk.Button(label='İmaj seç…'); self.source_button.connect('clicked', self.choose_image)
        source.pack_start(self.source_label, True, True, 0); source.pack_end(self.source_button, False, False, 0)
        body.pack_start(source, False, False, 0)
        target_row = Gtk.Box(spacing=9)
        self.targets_combo = Gtk.ComboBoxText(); self.targets_combo.set_hexpand(True)
        self.targets_combo.connect('changed', lambda *_: self.refresh_ready())
        self.scan_button = Gtk.Button(label='USB’leri yenile'); self.scan_button.connect('clicked', self.scan_targets)
        target_row.pack_start(self.targets_combo, True, True, 0); target_row.pack_end(self.scan_button, False, False, 0)
        body.pack_start(target_row, False, False, 0)
        self.target_note = label('Yalnız USB taşıma aygıtları gösterilir. Bir aygıtı çıkarıp yeniden taktıysan listeyi yenile.', 'muted')
        body.pack_start(self.target_note, False, False, 0)
        self.verify = Gtk.CheckButton(label='Yazdıktan sonra USB’yi okuyarak doğrula (önerilir)')
        self.verify.set_active(True); self.verify.get_child().set_line_wrap(True)
        body.pack_start(self.verify, False, False, 0)
        self.progress = Gtk.ProgressBar(show_text=True); self.progress.set_text('Hazır')
        body.pack_start(self.progress, False, False, 0)
        self.speed = label('Hız ve tahmini süre, yazma başladığında görünür.', 'muted')
        body.pack_start(self.speed, False, False, 0)
        self.status = label('Henüz hiçbir disk hedefi seçilmedi.', 'muted')
        body.pack_start(self.status, False, False, 0)
        self.log = Gtk.TextView(editable=False, cursor_visible=False, wrap_mode=Gtk.WrapMode.WORD_CHAR)
        self.log.get_style_context().add_class('monospace')
        scroll = Gtk.ScrolledWindow(); scroll.set_min_content_height(130); scroll.add(self.log)
        self.expander = Gtk.Expander(label='İşlem günlüğü'); self.expander.add(scroll)
        body.pack_start(self.expander, True, True, 0)
        buttons = Gtk.Box(spacing=8)
        self.write = Gtk.Button(label='USB’ye yaz…'); self.write.get_style_context().add_class('destructive-action')
        self.write.set_sensitive(False); self.write.connect('clicked', self.confirm_write)
        close = Gtk.Button(label='Kapat'); close.connect('clicked', lambda *_: self.window.close())
        buttons.pack_end(close, False, False, 0); buttons.pack_end(self.write, False, False, 0)
        body.pack_start(buttons, False, False, 0)
        outer = Gtk.ScrolledWindow(); outer.set_policy(Gtk.PolicyType.NEVER, Gtk.PolicyType.AUTOMATIC); outer.add(body)
        self.window.add(outer); self.window.show_all(); self.expander.set_expanded(False)
        self.scan_targets()

    def closing(self, *_args):
        if not self.busy:
            return False
        dialog = Gtk.MessageDialog(transient_for=self.window, modal=True, message_type=Gtk.MessageType.INFO,
                                   buttons=Gtk.ButtonsType.CLOSE, text='USB yazma işlemi sürüyor.')
        dialog.format_secondary_text('Ham disk yazma zorla sonlandırılmaz. İşlem bitene kadar bu pencere açık kalır; USB’yi çıkarmayın.')
        dialog.run(); dialog.destroy()
        return True

    def choose_image(self, *_args):
        dialog = Gtk.FileChooserDialog(title='Yerel imaj seç', transient_for=self.window, action=Gtk.FileChooserAction.OPEN)
        dialog.add_buttons('Vazgeç', Gtk.ResponseType.CANCEL, 'Seç', Gtk.ResponseType.ACCEPT); dialog.set_local_only(True)
        filter_ = Gtk.FileFilter(); filter_.set_name('Ham disk imajı')
        for pattern in ('*.iso', '*.img', '*.raw', '*.bin', '*.dd', '*.ISO', '*.IMG', '*.RAW', '*.BIN', '*.DD'):
            filter_.add_pattern(pattern)
        dialog.add_filter(filter_)
        accepted = dialog.run() == Gtk.ResponseType.ACCEPT
        path = dialog.get_filename() if accepted else None
        dialog.destroy()
        if path:
            self.select_image(path)

    def select_image(self, path):
        if self.busy:
            return
        try:
            info = local_tools.image_file(path)
        except (local_tools.LocalToolError, OSError) as error:
            self.image, self.image_info = None, None
            self.source_label.set_text('İmaj seçilemedi: ' + str(error)); self.refresh_ready(); return
        self.image, self.image_info = path, info
        self.source_label.set_text(Path(path).name + ' · ' + info['size_text'])
        self.status.set_text('İmaj hazır. USB hedefini dikkatle seç.')
        self.refresh_ready()

    def scan_targets(self, *_args):
        if self.busy:
            return
        self.scan_button.set_sensitive(False); self.targets_combo.set_sensitive(False)
        self.target_note.set_text('Çıkarılabilir USB aygıtları yerel olarak listeleniyor…')
        def worker():
            try:
                targets, error = local_tools.list_removable_targets(), None
            except (local_tools.LocalToolError, OSError) as failure:
                targets, error = [], str(failure)
            GLib.idle_add(self.scanned, targets, error)
        threading.Thread(target=worker, name='oguzdows-usb-scan', daemon=True).start()

    def scanned(self, targets, error):
        self.targets = targets
        self.targets_combo.remove_all()
        if error:
            self.target_note.set_text('USB listesi alınamadı: ' + error)
        elif not targets:
            self.target_note.set_text('Yazılabilir çıkarılabilir USB bulunamadı. İç / sistem diskleri bilinçli olarak gösterilmez.')
        else:
            for target in targets:
                suffix = ' · bağlı bölümler yazmadan önce ayrılacak' if target['mounted'] else ''
                self.targets_combo.append(target['path'], target['path'] + ' · ' + target['label'] + suffix)
            self.targets_combo.set_active(0)
            self.target_note.set_text('Yalnız USB taşıma aygıtları seçilebilir. Yardımcı, yazmadan hemen önce hedefi tekrar doğrular.')
        self.scan_button.set_sensitive(True); self.targets_combo.set_sensitive(bool(targets))
        self.refresh_ready()
        return GLib.SOURCE_REMOVE

    def selected_target(self):
        identifier = self.targets_combo.get_active_id()
        return next((item for item in self.targets if item['path'] == identifier), None)

    def refresh_ready(self):
        target = self.selected_target()
        size_ok = bool(target and self.image_info and self.image_info['size'] <= target['size'])
        self.write.set_sensitive(not self.busy and size_ok)
        if target and self.image_info and not size_ok:
            self.status.set_text('İmaj seçili USB’den büyük; yazma kapalı.')

    def confirm_write(self, *_args):
        target = self.selected_target()
        if self.busy or not target or not self.image_info:
            return
        dialog = Gtk.Dialog(title='USB verisini silerek yaz', transient_for=self.window, modal=True)
        dialog.add_buttons('Vazgeç', Gtk.ResponseType.CANCEL, 'Yazmayı başlat', Gtk.ResponseType.OK)
        content = dialog.get_content_area(); content.set_spacing(10); content.set_border_width(14)
        content.pack_start(label('Hedef: ' + target['path'] + '\n' + target['label'] + '\n\nBu USB’deki tüm veriler silinir. İç / sistem diskleri bu araçta hedef olamaz.', 'heading'), False, False, 0)
        content.pack_start(label('Devam etmek için aygıt adını yaz: ' + target['name']), False, False, 0)
        entry = Gtk.Entry(); entry.set_activates_default(True); content.pack_start(entry, False, False, 0)
        dialog.set_default_response(Gtk.ResponseType.CANCEL); dialog.show_all()
        accepted = dialog.run() == Gtk.ResponseType.OK and entry.get_text().strip() == target['name']
        dialog.destroy()
        if not accepted:
            self.status.set_text('Yazma başlatılmadı; hedef adı onaylanmadı.')
            return
        self.start_write(target)

    def start_write(self, target):
        self.busy = True; self.source_button.set_sensitive(False); self.scan_button.set_sensitive(False)
        self.targets_combo.set_sensitive(False); self.write.set_sensitive(False); self.verify.set_sensitive(False)
        self.progress.set_fraction(0); self.progress.set_text('Yönetici onayı bekleniyor…')
        self.status.set_text('Yönetici kimliği doğrulanabilir. Yetkilendirme iptal edilirse hiçbir USB’ye yazılmaz.')
        self.expander.set_expanded(True)
        verify = '1' if self.verify.get_active() else '0'
        def worker():
            message, ok = 'İmaj yazma başlatılamadı.', False
            try:
                process = subprocess.Popen([*HELPER, 'write', self.image, target['path'], verify], stdin=subprocess.DEVNULL,
                                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace', bufsize=1)
                assert process.stdout is not None
                for line in process.stdout:
                    event = local_tools.parse_event(line.rstrip('\n'))
                    if event:
                        GLib.idle_add(self.event, event, verify == '1')
                        if event.get('event') == 'result':
                            message, ok = str(event.get('message', message)), event.get('ok') is True
                    else:
                        GLib.idle_add(self.log_line, line)
                code = process.wait()
                if code and not ok:
                    message = 'İmaj yazılamadı veya yetkilendirme iptal edildi. ' + message
            except OSError as error:
                message = 'Yardımcı başlatılamadı: ' + str(error)
            GLib.idle_add(self.finished, ok, message)
        threading.Thread(target=worker, name='oguzdows-image-write', daemon=True).start()

    def log_line(self, line):
        buffer = self.log.get_buffer(); end = buffer.get_end_iter(); buffer.insert(end, str(line)[:4096] + '\n')
        if buffer.get_char_count() > 48000:
            start = buffer.get_start_iter(); buffer.delete(start, buffer.get_iter_at_offset(12000))
        return GLib.SOURCE_REMOVE

    def event(self, event, verifies):
        kind = event.get('event')
        if kind == 'stage':
            self.status.set_text(str(event.get('text', 'İmaj işlemi sürüyor.'))[:1000])
        elif kind == 'progress':
            try:
                done, total, elapsed = int(event['done']), int(event['total']), float(event['elapsed'])
                ratio = min(1, max(0, done / total)) if total else 0
                phase = event.get('phase')
                fraction = .80 + .20 * ratio if verifies and phase == 'verify' else (.80 * ratio if verifies else ratio)
                speed = done / elapsed if elapsed > 0 else 0
                eta = (total - done) / speed if speed > 0 else None
                self.progress.set_fraction(fraction); self.progress.set_text('Doğrulanıyor…' if phase == 'verify' else 'Yazılıyor…')
                self.speed.set_text(local_tools.human_size(done) + ' / ' + local_tools.human_size(total) +
                                    ' · ' + local_tools.human_size(speed) + '/sn · kalan ' + duration(eta))
            except (KeyError, TypeError, ValueError, ZeroDivisionError):
                pass
        elif kind == 'result':
            self.log_line(str(event.get('message', '')))
        return GLib.SOURCE_REMOVE

    def notify(self, title, text):
        try:
            note = Gio.Notification.new(title); note.set_body(text[:500]); self.send_notification('image-result', note)
        except (GLib.Error, TypeError):
            pass

    def finished(self, ok, message):
        self.busy = False; self.source_button.set_sensitive(True); self.scan_button.set_sensitive(True)
        self.targets_combo.set_sensitive(bool(self.targets)); self.verify.set_sensitive(True)
        self.progress.set_fraction(1 if ok else 0); self.progress.set_text('Tamamlandı' if ok else 'Tamamlanamadı')
        self.status.set_text(message); self.speed.set_text('Günlük: /var/log/oguzdows/image-flasher.log')
        self.refresh_ready(); self.notify('USB imajı hazır' if ok else 'USB imajı yazılamadı', message)
        try:
            import ui_feedback
            ui_feedback.play()
        except (ImportError, OSError):
            pass
        self.window.present()
        return GLib.SOURCE_REMOVE


def main():
    if os.geteuid() == 0:
        print('OğuzDows imaj yazıcı normal kullanıcı oturumunda açılır.', file=sys.stderr)
        return 1
    return ImageFlasher().run(sys.argv)


if __name__ == '__main__':
    raise SystemExit(main())
