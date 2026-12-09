#!/usr/bin/env python3
"""OğuzDows Cep Cihazı Yükleyici — verified local Cardputer ADV flashing only."""
from __future__ import annotations

import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading

import gi
gi.require_version('Gtk', '3.0')
from gi.repository import GLib, Gtk

from cardputer_manifest import FirmwareManifestError, esptool_command, verified_flash_plan

APP_ID = 'io.github.peraplusbirpasha.OguzDows.CardputerFlasher'
ESPTOOL_PATHS = ('/usr/bin/esptool.py', '/usr/bin/esptool')
PROGRESS = re.compile(r'\(\s*(\d{1,3})\s*%\)')


def installed_esptool():
    for path in ESPTOOL_PATHS:
        if os.path.isfile(path) and os.access(path, os.X_OK):
            return path
    return None


class CardputerFlasher(Gtk.Application):
    def __init__(self):
        super().__init__(application_id=APP_ID, flags=0)
        self.plan = None
        self.staging = None
        self.port = None
        self.process = None
        self.cancelled = False

    def do_shutdown(self):
        if self.process and self.process.poll() is None:
            self.process.terminate()
            try: self.process.wait(timeout=3)
            except subprocess.TimeoutExpired: self.process.kill()
        self._discard_plan()
        super().do_shutdown()

    def do_activate(self):
        if getattr(self, 'window', None):
            self.window.present(); return
        self.window = Gtk.ApplicationWindow(application=self, title='OğuzDows Cep Cihazı Yükleyici')
        self.window.set_border_width(18); self.window.set_default_size(680, 500)
        root = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=12); self.window.add(root)
        title = Gtk.Label(); title.set_markup('<b>Cardputer ADV · doğrulanmış yerel firmware</b>'); title.set_xalign(0); root.pack_start(title, False, False, 0)
        warning = Gtk.Label(label='Bu araç yalnız M5Stack Cardputer ADV için hazırlanmış yerel manifestleri kabul eder. Yanlış seri porta yazmak başka bir ESP32 cihazının firmware’ini silebilir. Mevcut PC/Pi imaj yazıcısı kullanılmaz.')
        warning.set_line_wrap(True); warning.set_xalign(0); root.pack_start(warning, False, False, 0)
        self.file_button = Gtk.FileChooserButton(title='Firmware manifestini seç (.json)', action=Gtk.FileChooserAction.OPEN)
        self.file_button.add_filter(self._filter('Manifest JSON', '*.json')); self.file_button.connect('file-set', self._manifest_selected); root.pack_start(self.file_button, False, False, 0)
        port_box = Gtk.Box(spacing=8); root.pack_start(port_box, False, False, 0)
        self.port_combo = Gtk.ComboBoxText(); self._refresh_ports(); port_box.pack_start(self.port_combo, True, True, 0)
        refresh = Gtk.Button(label='Portları yenile'); refresh.connect('clicked', lambda *_: self._refresh_ports()); port_box.pack_start(refresh, False, False, 0)
        self.summary = Gtk.Label(label='Manifest seçilmedi. Firmware indirme veya ağ erişimi yapılmaz.'); self.summary.set_line_wrap(True); self.summary.set_xalign(0); root.pack_start(self.summary, False, False, 0)
        self.progress = Gtk.ProgressBar(); self.progress.set_show_text(True); self.progress.set_text('Hazır'); root.pack_start(self.progress, False, False, 0)
        output = Gtk.ScrolledWindow(); output.set_policy(Gtk.PolicyType.AUTOMATIC, Gtk.PolicyType.AUTOMATIC); output.set_vexpand(True)
        self.log = Gtk.TextView(); self.log.set_editable(False); self.log.set_cursor_visible(False); self.log.set_monospace(True); output.add(self.log); root.pack_start(output, True, True, 0)
        actions = Gtk.Box(spacing=8); root.pack_start(actions, False, False, 0)
        self.flash_button = Gtk.Button(label='Doğrula ve yükle'); self.flash_button.set_sensitive(False); self.flash_button.connect('clicked', self._flash); actions.pack_end(self.flash_button, False, False, 0)
        self.cancel_button = Gtk.Button(label='İptal'); self.cancel_button.set_sensitive(False); self.cancel_button.connect('clicked', self._cancel); actions.pack_end(self.cancel_button, False, False, 0)
        recovery = Gtk.Label(label='Kurtarma: flash başarısız olursa kabloyu ayırma, araç günlüğünü sakla ve manifestteki HTTPS kurtarma belgesini aç. İptal, bir kesim yazılırken cihazı yarım bırakabilir; ardından üreticinin bootloader yönergesiyle doğrulanmış firmware’i yeniden yaz.')
        recovery.set_line_wrap(True); recovery.set_xalign(0); root.pack_start(recovery, False, False, 0)
        self.window.show_all()

    @staticmethod
    def _filter(title, pattern):
        item = Gtk.FileFilter(); item.set_name(title); item.add_pattern(pattern); return item

    def _append(self, line):
        buffer = self.log.get_buffer(); buffer.insert(buffer.get_end_iter(), line.rstrip() + '\n')

    def _refresh_ports(self):
        current = self.port_combo.get_active_id()
        self.port_combo.remove_all()
        candidates = []
        serial_by_id = '/dev/serial/by-id'
        if os.path.isdir(serial_by_id):
            candidates.extend(os.path.join(serial_by_id, name) for name in sorted(os.listdir(serial_by_id)))
        for prefix in ('/dev/ttyACM', '/dev/ttyUSB'):
            candidates.extend(prefix + str(index) for index in range(32) if os.path.exists(prefix + str(index)))
        for path in candidates:
            self.port_combo.append(path, path)
        if current and current in candidates: self.port_combo.set_active_id(current)
        elif candidates: self.port_combo.set_active(0)

    def _discard_plan(self):
        self.plan = None
        if self.staging:
            shutil.rmtree(self.staging, ignore_errors=True)
            self.staging = None

    def _manifest_selected(self, *_args):
        self._discard_plan(); self.flash_button.set_sensitive(False)
        chosen = self.file_button.get_filename()
        if not chosen: return
        try:
            # esptool later receives only this 0700/private copy, never the
            # user-selected source pathname that could change after hashing.
            self.staging = tempfile.mkdtemp(prefix='oguzdows-cep-')
            self.plan = verified_flash_plan(chosen, staging_directory=self.staging)
            total = sum(row['size'] for row in self.plan['artifacts'])
            self.summary.set_text('İmza + SHA-256 doğrulandı: %s · %s · %d kesim · %d bayt. Kaynak: %s' % (self.plan['board'], self.plan['version'], len(self.plan['artifacts']), total, self.plan['source_revision']))
            self._append('Yayın imzası ve tüm yerel SHA-256 değerleri doğrulandı; kesimler özel hazırlık alanına kopyalandı.')
            has_esptool = installed_esptool() is not None
            self.flash_button.set_sensitive(has_esptool)
            if not has_esptool:
                # bookworm tabanlı i386 / Pi imajlarında esptool paketi yok.
                self._append('Bu imajda esptool yok; yazma kapalı. Web Serial yükleyicisini kullan.')

        except FirmwareManifestError as error:
            self._discard_plan()
            self.summary.set_text('Manifest reddedildi: ' + str(error)); self._append('RED: ' + str(error))

    def _flash(self, *_args):
        if not self.plan: return
        port = self.port_combo.get_active_id()
        try:
            command = esptool_command(port, self.plan, installed_esptool())
        except FirmwareManifestError as error:
            self._append('RED: ' + str(error)); return
        self.cancelled = False; self.flash_button.set_sensitive(False); self.cancel_button.set_sensitive(True)
        self.progress.set_fraction(0.05); self.progress.set_text('ESP32-S3 ve flash planı doğrulanıyor…')
        self._append('Çalıştırılıyor: ' + ' '.join(command[:9]) + ' …')
        threading.Thread(target=self._run_flash, args=(command,), daemon=True).start()

    def _run_flash(self, command):
        try:
            self.process = subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace', bufsize=1)
            for line in self.process.stdout:
                GLib.idle_add(self._append, line)
                progress = PROGRESS.search(line)
                if progress:
                    GLib.idle_add(self._update_progress, int(progress.group(1)))
            code = self.process.wait()
            GLib.idle_add(self._finished, code)
        except OSError as error:
            GLib.idle_add(self._append, 'Başlatılamadı: ' + str(error)); GLib.idle_add(self._finished, 127)

    def _update_progress(self, percent):
        # esptool text is advisory, so reserve the final segment for its verify step.
        percent = max(0, min(100, percent))
        self.progress.set_fraction(0.05 + percent * 0.90 / 100.0)
        self.progress.set_text('Yazılıyor: %d%% · ardından esptool doğrulaması' % percent)
        return False

    def _finished(self, code):
        self.process = None; self.cancel_button.set_sensitive(False)
        if code == 0 and not self.cancelled:
            self.progress.set_fraction(1); self.progress.set_text('Tamamlandı ve esptool doğruladı. Cihazı güvenle yeniden başlat.')
            self._append('BAŞARILI: esptool ESP32-S3 kimliğini ve yazılan kesimleri doğruladı.')
        else:
            self.progress.set_fraction(0); self.progress.set_text('Yükleme tamamlanmadı — kurtarma yönergesini izle.')
            self._append('TAMAMLANMADI: cihazı yeniden bootloader moduna alıp doğrulanmış manifest ile tekrar dene.')
        self._discard_plan(); self.flash_button.set_sensitive(False)
        return False

    def _cancel(self, *_args):
        if self.process and self.process.poll() is None:
            self.cancelled = True; self.cancel_button.set_sensitive(False); self._append('İptal istendi; esptool güvenli noktada sonlandırılıyor…'); self.process.terminate()


if __name__ == '__main__':
    CardputerFlasher().run(sys.argv)
