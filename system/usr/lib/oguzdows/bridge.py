#!/usr/bin/env python3
"""OğuzKöprü: nearby OğuzDows devices → select file → recipient accepts. PC and Pi."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import subprocess
import sys
import threading

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bridge_core as core
import bridge_nearby as nearby
from bridge_legacy import dropped_paths
from desktop_state import atomic_json
from product_info import product_info


def settings_path():
    return Path(os.environ.get('XDG_CONFIG_HOME', str(Path.home() / '.config'))) / 'oguzdows/bridge.json'


def island_status_path():
    return Path(os.environ.get('XDG_STATE_HOME', str(Path.home() / '.local/state'))) / 'oguzdows/bridge-island.json'


def read_settings():
    try:
        value = json.loads(settings_path().read_text())
        return {'name': nearby.text(value['name'])}
    except (OSError, ValueError, KeyError, TypeError):
        return {}


def human_size(size):
    for unit in ('B', 'KiB', 'MiB', 'GiB'):
        if size < 1024 or unit == 'GiB':
            return f'{size:.1f} {unit}' if unit != 'B' else f'{size} B'
        size /= 1024


def application():
    import gi
    gi.require_version('Gtk', '3.0')
    gi.require_version('Gdk', '3.0')
    from gi.repository import Gdk, Gio, GLib, Gtk, Pango
    import ui_theme

    class NearbyBridge(Gtk.Application):
        def __init__(self):
            super().__init__(application_id='org.oguzdows.Bridge', flags=Gio.ApplicationFlags.FLAGS_NONE)
            self.window = None
            self.device = nearby.identity(**read_settings())
            self.session = None
            self.monitor = None
            self.server = None
            self.discovery = None
            self.selected = None
            self.jobs = {}
            self.closed = False
            self.starting = False
            self.generation = 0
            self.pool = ThreadPoolExecutor(max_workers=3, thread_name_prefix='oguzkopru-files')
            self.signature = None
            self.island_status = None

        @staticmethod
        def label(value, style=None):
            result = Gtk.Label(label=value, xalign=0)
            result.set_line_wrap(True)
            result.set_line_wrap_mode(Pango.WrapMode.WORD_CHAR)
            result.set_max_width_chars(60)
            if style:
                result.get_style_context().add_class(style)
            return result

        @staticmethod
        def button(title, callback, primary=False):
            result = Gtk.Button(label=title)
            result.get_child().set_line_wrap(True)
            if primary:
                result.get_style_context().add_class('suggested-action')
            result.connect('clicked', lambda *_: callback())
            return result

        @staticmethod
        def clear(box):
            for child in box.get_children():
                child.destroy()

        def tell(self, value):
            if not self.closed:
                self.status.set_text(value)

        def publish_island_status(self, incoming=()):
            """Publish only a bounded aggregate for the optional island.

            The island never receives file names, addresses, PINs, destinations
            or consent controls. The actual approve/reject/cancel decisions
            remain in this focused OğuzKöprü window.
            """
            active = [row for row in incoming if row.get('status') in {'pending', 'approved', 'receiving'}]
            active += [row for row in self.jobs.values() if not row.get('done')]
            total = sum(max(0, int(row.get('bytes', row.get('total', 0)))) for row in active)
            current = sum(max(0, int(row.get('progress', row.get('current', 0)))) for row in active)
            value = {'schema': 1, 'active': min(8, len(active)), 'progress': round(min(1, current / max(1, total)), 3)}
            if value != self.island_status:
                atomic_json(island_status_path(), value)
                self.island_status = value

        def do_activate(self):
            if self.window:
                self.window.present()
                return
            self.window = Gtk.ApplicationWindow(application=self, title='OğuzKöprü · Yakındaki cihazlar')
            screen = self.window.get_screen()
            self.window.set_default_size(min(820, screen.get_width() - 24), min(780, screen.get_height() - 24))
            self.window.set_size_request(300, 340)
            self.window.set_icon_name('network-workgroup')
            self.window.connect('destroy', self.shutdown)
            header = Gtk.HeaderBar(title='OğuzKöprü', subtitle='Aynı ağda. Bir dokunuşla.')
            header.set_show_close_button(True)
            self.window.set_titlebar(header)
            ui_theme.setup(self.window)
            css = Gtk.CssProvider()
            css.load_from_data(b'.nearby-title { font-size: 29px; font-weight: 800; } .nearby-muted { opacity: .72; } .nearby-device { border-radius: 16px; padding: 12px; } .nearby-section { font-size: 18px; font-weight: 700; }')
            Gtk.StyleContext.add_provider_for_screen(screen, css, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION + 1)
            scroll = Gtk.ScrolledWindow()
            scroll.set_policy(Gtk.PolicyType.NEVER, Gtk.PolicyType.AUTOMATIC)
            root = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=10, margin=20)
            scroll.add(root)
            self.window.add(scroll)
            root.pack_start(self.label('Yakınındakine gönder.', 'nearby-title'), False, False, 0)
            root.pack_start(self.label('Cihazı seç → dosyanı seç → alıcı kabul etsin. Davet, şifre veya kod kopyalamak yok.', 'nearby-muted'), False, False, 0)
            own = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=6)
            own.get_style_context().add_class('card')
            own.pack_start(self.label('BU CİHAZ', 'nearby-muted'), False, False, 0)
            self.name = Gtk.Entry()
            self.name.set_text(self.device['name'])
            self.name.set_max_length(80)
            self.name.set_placeholder_text('Cihaz adı')
            self.name.connect('activate', self.rename)
            self.name.connect('focus-out-event', self.rename)
            own.pack_start(self.name, False, False, 0)
            own.pack_start(self.label(self.device['os']), False, False, 0)
            visibility = Gtk.Box(spacing=12)
            visibility.pack_start(self.label('Yerel ağda görünür'), True, True, 0)
            self.visible = Gtk.Switch()
            self.visible.set_active(True)
            self.visible.connect('notify::active', self.toggle_visibility)
            visibility.pack_end(self.visible, False, False, 0)
            own.pack_start(visibility, False, False, 0)
            self.notify = Gtk.CheckButton(label='Bildirimleri telefona gönder')
            self.notify.set_tooltip_text('Masaüstü bildirimlerini onaylı telefonda göster · varsayılan kapalı')
            self.notify.connect('toggled', self.toggle_notifications)
            own.pack_start(self.notify, False, False, 0)
            root.pack_start(own, False, False, 0)
            self.status = self.label('Yakındaki cihazlar aranıyor…')
            root.pack_start(self.status, False, False, 0)
            row = Gtk.Box(spacing=8)
            row.pack_start(self.label('Yakındaki cihazlar', 'nearby-section'), True, True, 0)
            row.pack_end(self.button('Yenile', self.refresh), False, False, 0)
            root.pack_start(row, False, False, 0)
            self.devices_box = Gtk.FlowBox()
            self.devices_box.set_selection_mode(Gtk.SelectionMode.NONE)
            self.devices_box.set_min_children_per_line(1)
            self.devices_box.set_max_children_per_line(2)
            self.devices_box.set_column_spacing(10)
            self.devices_box.set_row_spacing(10)
            self.devices_box.set_homogeneous(True)
            root.pack_start(self.devices_box, False, False, 0)
            self.empty = self.label('Diğer cihazda da OğuzKöprü 2’yi aç. Aynı Wi-Fi/Ethernet’te görünür cihazlar burada adları ve sürümleriyle belirir.', 'nearby-muted')
            root.pack_start(self.empty, False, False, 0)
            self.target_label = self.label('Önce bir cihaz seç.')
            root.pack_start(self.target_label, False, False, 0)
            self.send_button = self.button('Dosya seç ve gönder', self.choose, True)
            self.send_button.set_sensitive(False)
            root.pack_start(self.send_button, False, False, 0)
            self.drop = Gtk.EventBox()
            self.drop.add(self.label('veya seçtiğin cihaza göndermek için dosyayı buraya bırak', 'nearby-muted'))
            self.drop.set_size_request(-1, 60)
            self.drop.drag_dest_set(Gtk.DestDefaults.ALL, [Gtk.TargetEntry.new('text/uri-list', 0, 0)], Gdk.DragAction.COPY)
            self.drop.connect('drag-data-received', self.drop_files)
            root.pack_start(self.drop, False, False, 0)
            root.pack_start(self.label('Aktarımlar', 'nearby-section'), False, False, 0)
            self.transfers_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=10)
            root.pack_start(self.transfers_box, False, False, 0)
            self.destination_label = self.label('Alınanlar: ' + str(nearby.default_downloads()), 'nearby-muted')
            root.pack_start(self.destination_label, False, False, 0)
            root.pack_start(self.button('Kayıt klasörünü seç…', self.choose_folder), False, False, 0)
            root.pack_start(self.label('Alıcıda tek Kabul et / Reddet. Kabul edilen dosya SHA-256 doğrulamasından sonra otomatik kaydedilir; mevcut dosyalar ezilmez. 4 GiB/dosya, 8 dosya, 8 GiB/kuyruk.', 'nearby-muted'), False, False, 0)
            root.pack_start(self.label('Yalnız güvendiğin ağda kullan. Cihaz adı ve sürümü cihazın kendi beyanıdır; doğrulanmış kimlik değildir. Dosyalar seçilen cihazın TLS kanalından gider. İnternet, otomatik açma, kurulum veya uzaktan kontrol yok.', 'nearby-muted'), False, False, 0)
            advanced = Gtk.Expander(label='Gelişmiş · ayrı izinli ekran paylaşımı')
            advanced.add(self.button('Eski ekran paylaşım aracını aç', self.legacy_screen))
            root.pack_start(advanced, False, False, 0)
            self.window.show_all()
            self.start()
            GLib.timeout_add(700, self.tick)

        def rename(self, *_args):
            try:
                name = nearby.text(self.name.get_text())
                self.device['name'] = name
                target = settings_path()
                target.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
                tmp = target.with_suffix('.tmp')
                tmp.write_text(json.dumps({'name': name}, ensure_ascii=False) + '\n')
                tmp.chmod(0o600)
                os.replace(tmp, target)
                if self.session:
                    self.session.device['name'] = name
                if self.discovery:
                    self.discovery.device['name'] = name
                    self.discovery.announce()
            except (OSError, ValueError) as error:
                self.tell('Cihaz adı kaydedilemedi: ' + nearby.error_message(error))
            return False

        def start(self):
            if self.starting or self.server or self.closed:
                return
            self.starting = True
            generation = self.generation
            def work():
                session = nearby.NearbySession(self.device)
                server = discovery = None
                try:
                    server = core.Server(session).start()
                    discovery = nearby.Discovery(self.device, server.port, server.pin).start()
                    error = None
                except Exception as failure:
                    if server:
                        server.close()
                    else:
                        session.close()
                    error = nearby.error_message(failure)
                def done():
                    self.starting = False
                    if self.closed or generation != self.generation:
                        if discovery:
                            discovery.close()
                        if server:
                            server.close()
                        return False
                    if error:
                        self.tell(error)
                    else:
                        self.session, self.server, self.discovery = session, server, discovery
                        if self.notify.get_active():
                            self.start_notification_monitor()
                        self.tell('Görünürsün. Bir cihaz seçip dosya gönderebilirsin.')
                    return False
                GLib.idle_add(done)
            self.pool.submit(work)

        def toggle_visibility(self, *_args):
            if self.visible.get_active():
                self.start()
            else:
                self.stop_network()
                self.tell('Görünürlük kapalı. Keşif, alım ve bekleyen gönderimler durduruldu.')

        def start_notification_monitor(self):
            if not self.session or (self.monitor and self.monitor.running):
                return
            monitor = nearby.NotificationMonitor(self.session.publish_notification)
            if monitor.start():
                self.monitor = monitor
                self.tell('Masaüstü bildirimleri izleniyor. Telefon aboneliğini aşağıdan onayla.')
            else:
                self.tell(monitor.error or 'Masaüstü bildirimleri izlenemedi.')

        def stop_notification_monitor(self):
            monitor, self.monitor = self.monitor, None
            if monitor:
                monitor.stop()

        def toggle_notifications(self, *_args):
            if self.notify.get_active():
                self.start_notification_monitor()
            else:
                self.stop_notification_monitor()

        def refresh(self):
            if self.discovery:
                self.discovery.announce()
            elif self.visible.get_active():
                self.start()
            self.signature = None

        def select(self, device):
            self.selected = dict(device)
            self.target_label.set_text('Gönderilecek cihaz: ' + device['name'] + '\n' + device['os'])
            self.send_button.set_sensitive(True)
            self.signature = None

        def choose(self):
            if not self.selected:
                self.tell('Önce yakındaki cihazlardan birini seç.')
                return
            dialog = Gtk.FileChooserDialog(title='Seç ve gönder · ' + self.selected['name'], transient_for=self.window, action=Gtk.FileChooserAction.OPEN)
            dialog.add_buttons('Vazgeç', Gtk.ResponseType.CANCEL, 'Gönder', Gtk.ResponseType.OK)
            dialog.set_select_multiple(True)
            paths = dialog.get_filenames() if dialog.run() == Gtk.ResponseType.OK else []
            dialog.destroy()
            if paths:
                self.send_files(paths)

        def drop_files(self, _widget, context, _x, _y, selection, _kind, when):
            success = False
            try:
                self.send_files(dropped_paths(selection.get_uris()))
                success = True
            except ValueError as error:
                self.tell(str(error))
            Gtk.drag_finish(context, success, False, when)

        def send_files(self, paths):
            if not self.selected or not self.discovery:
                raise ValueError('Önce görünür bir cihaz seç.')
            if not 1 <= len(paths) <= nearby.MAX_ITEMS or len([j for j in self.jobs.values() if not j['done']]) + len(paths) > nearby.MAX_ITEMS:
                self.tell('En çok 8 dosya aynı anda gönderilebilir.')
                return
            live = {row['id']: row for row in self.discovery.directory.snapshot()}
            selected = self.selected
            if selected['id'] not in live or live[selected['id']]['pin'] != selected['pin']:
                self.tell('Seçtiğin cihaz artık görünür değil. Yenile ve yeniden seç.')
                return
            try:
                selections = [(source, nearby.selected_size(source)) for source in paths]
                reserved = sum(j['reserved'] for j in self.jobs.values() if not j['done'])
                if reserved + sum(size for _, size in selections) > nearby.BUDGET:
                    raise core.Denied(413)
            except (OSError, ValueError, core.Denied) as error:
                self.tell(nearby.error_message(error))
                return
            for source, expected_size in selections:
                ident = core.token()
                cancel = threading.Event()
                row = dict(name=Path(source).name, target=selected['name'], status='Dosya hazırlanıyor', current=0, total=expected_size, reserved=expected_size, done=False, cancel=cancel, client=None)
                self.jobs[ident] = row
                def update(status, current, total, item=row):
                    def apply():
                        item.update(status=status, current=current, total=total)
                        return False
                    GLib.idle_add(apply)
                def work(source=source, target=dict(selected), row=row, update=update, cancel=cancel, expected_size=expected_size):
                    try:
                        if cancel.is_set():
                            raise InterruptedError('Gönderim iptal edildi')
                        with nearby.StagedFile(source, expected_size=expected_size, cancelled=cancel.is_set) as staged:
                            row['client'] = nearby.NearbyClient(target)
                            row['client'].send(self.device, staged, update, cancel.is_set)
                    except Exception as error:
                        update(nearby.error_message(error), row['current'], row['total'])
                    finally:
                        row['client'] = None
                        GLib.idle_add(lambda item=row: item.update(done=True) or False)
                self.pool.submit(work)
            # Bounded UI history; active jobs are never dropped.
            finished = [key for key, value in self.jobs.items() if value['done']]
            for key in finished[:-24]:
                self.jobs.pop(key, None)
            self.signature = None

        def accept(self, ident, allow):
            try:
                self.session.approve(ident, allow)
                self.tell('Kabul edildi. Dosya otomatik alınacak ve kayıt klasörüne yazılacak.' if allow else 'Dosya reddedildi.')
            except Exception as error:
                self.tell(nearby.error_message(error))
            self.signature = None

        def accept_subscription(self, ident, allow):
            try:
                self.session.approve_notification_subscription(ident, allow)
                self.tell('Bildirim aboneliği onaylandı.' if allow else 'Bildirim aboneliği reddedildi.')
            except Exception as error:
                self.tell(nearby.error_message(error))
            self.signature = None

        def choose_folder(self):
            dialog = Gtk.FileChooserDialog(title='Alınan dosyaların kayıt klasörü', transient_for=self.window, action=Gtk.FileChooserAction.SELECT_FOLDER)
            dialog.add_buttons('Vazgeç', Gtk.ResponseType.CANCEL, 'Bu klasörü kullan', Gtk.ResponseType.OK)
            folder = dialog.get_filename() if dialog.run() == Gtk.ResponseType.OK else None
            dialog.destroy()
            if folder and self.session:
                with self.session.lock:
                    if any(row['status'] in {'approved', 'receiving'} for row in self.session.transfers.values()):
                        self.tell('Devam eden alım varken kayıt klasörü değiştirilemez.')
                        return
                    self.session.destination = Path(folder)
                self.destination_label.set_text('Alınanlar: ' + folder)

        def tick(self):
            if self.closed:
                return False
            if self.session:
                try:
                    self.session.live()
                except core.Denied:
                    self.visible.set_active(False)
                    self.tell('Bir saatlik görünürlük doldu. Devam etmek için görünürlüğü aç.')
            devices = self.discovery.directory.snapshot() if self.discovery else []
            incoming = self.session.snapshot() if self.session else []
            subscriptions = self.session.notification_subscriptions() if self.session else []
            try:
                self.publish_island_status(incoming)
            except (OSError, ValueError, TypeError):
                # The transfer UI remains authoritative if this optional,
                # same-user visual receipt cannot be refreshed.
                pass
            signature = repr((devices, incoming, subscriptions, [{k: v for k, v in row.items() if k not in {'cancel', 'client'}} for row in self.jobs.values()], self.selected))
            if signature == self.signature:
                return True
            self.signature = signature
            self.clear(self.devices_box)
            for device in devices:
                content = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=7, margin=10)
                selected = self.selected and self.selected['id'] == device['id']
                glyph = {'pc': 'computer-symbolic', 'pi': 'network-server-symbolic', 'android': 'phone-symbolic',
                         'cardputer': 'input-keyboard-symbolic'}[device['kind']]
                content.pack_start(Gtk.Image.new_from_icon_name(glyph, Gtk.IconSize.DIALOG), False, False, 0)
                content.pack_start(self.label(('✓ ' if selected else '') + device['name'], 'nearby-section'), False, False, 0)
                content.pack_start(self.label(device['os'], 'nearby-muted'), False, False, 0)
                content.pack_start(self.label(device['host'], 'nearby-muted'), False, False, 0)
                button = Gtk.Button()
                button.get_style_context().add_class('nearby-device')
                button.add(content)
                button.connect('clicked', lambda _button, value=dict(device): self.select(value))
                self.devices_box.add(button)
            self.empty.set_visible(not devices)
            self.devices_box.show_all()
            active_ids = {row['id'] for row in devices}
            self.send_button.set_sensitive(bool(self.selected and self.selected['id'] in active_ids and self.discovery))
            self.clear(self.transfers_box)
            for subscription in subscriptions:
                card = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=6, margin=8)
                card.get_style_context().add_class('card')
                card.pack_start(self.label(subscription['device']['name'] + ' · bildirim almak istiyor'), False, False, 0)
                card.pack_start(self.label(subscription['device']['os'], 'nearby-muted'), False, False, 0)
                labels = {'pending': 'Masaüstü bildirimlerini bu telefona gönderelim mi?',
                          'approved': 'Bildirimler telefonda · metin yalnız bellekte tutulur',
                          'rejected': 'Bildirim aboneliği reddedildi', 'expired': 'Bildirim aboneliğinin süresi doldu',
                          'cancelled': 'Bildirim aboneliği kapatıldı'}
                card.pack_start(self.label(labels.get(subscription['status'], subscription['status'])), False, False, 0)
                if subscription['status'] == 'pending':
                    buttons = Gtk.Box(spacing=8)
                    buttons.pack_start(self.button('Kabul et', lambda ident=subscription['id']: self.accept_subscription(ident, True), True), True, True, 0)
                    buttons.pack_start(self.button('Reddet', lambda ident=subscription['id']: self.accept_subscription(ident, False)), True, True, 0)
                    card.pack_start(buttons, False, False, 0)
                self.transfers_box.pack_start(card, False, False, 0)
            for item in incoming:
                card = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=6, margin=8)
                card.get_style_context().add_class('card')
                card.pack_start(self.label(item['sender']['name'] + ' → bu cihaz'), False, False, 0)
                card.pack_start(self.label(item['sender']['os'], 'nearby-muted'), False, False, 0)
                card.pack_start(self.label(item['name'] + ' · ' + human_size(item['bytes'])), False, False, 0)
                labels = {'pending': 'Dosya almak istiyor musun?', 'approved': 'Kabul edildi · gönderici başlatıyor', 'receiving': 'Alınıyor',
                          'completed': 'Alındı ve kaydedildi', 'rejected': 'Reddedildi', 'expired': 'Süresi doldu', 'cancelled': 'İptal edildi', 'failed': 'Aktarım başarısız; dosya kaydedilmedi'}
                card.pack_start(self.label(labels.get(item['status'], item['status'])), False, False, 0)
                if item['status'] == 'pending':
                    buttons = Gtk.Box(spacing=8)
                    buttons.pack_start(self.button('Kabul et', lambda ident=item['id']: self.accept(ident, True), True), True, True, 0)
                    buttons.pack_start(self.button('Reddet', lambda ident=item['id']: self.accept(ident, False)), True, True, 0)
                    card.pack_start(buttons, False, False, 0)
                elif item['status'] == 'receiving':
                    bar = Gtk.ProgressBar()
                    bar.set_fraction(item['progress'] / max(1, item['bytes']))
                    card.pack_start(bar, False, False, 0)
                    card.pack_start(self.button('İptal et', lambda ident=item['id']: self.session.cancel(ident)), False, False, 0)
                if item.get('saved_to'):
                    saved = self.label(item['saved_to'], 'nearby-muted')
                    saved.set_selectable(True)
                    card.pack_start(saved, False, False, 0)
                self.transfers_box.pack_start(card, False, False, 0)
            for item in self.jobs.values():
                card = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=6, margin=8)
                card.get_style_context().add_class('card')
                card.pack_start(self.label(item['name'] + ' → ' + item['target']), False, False, 0)
                card.pack_start(self.label(item['status']), False, False, 0)
                if not item['done']:
                    bar = Gtk.ProgressBar()
                    bar.set_fraction(item['current'] / max(1, item['total']))
                    card.pack_start(bar, False, False, 0)
                    card.pack_start(self.button('İptal et', lambda row=item: self.cancel_job(row)), False, False, 0)
                self.transfers_box.pack_start(card, False, False, 0)
            if not incoming and not subscriptions and not self.jobs:
                self.transfers_box.pack_start(self.label('Henüz aktarım yok.', 'nearby-muted'), False, False, 0)
            self.transfers_box.show_all()
            return True

        def legacy_screen(self):
            subprocess.Popen([sys.executable, '-I', str(Path(__file__).resolve()), '--legacy-screen'],
                             stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

        @staticmethod
        def cancel_job(row):
            row['cancel'].set()
            if row['client']:
                row['client'].abort()

        def stop_network(self):
            self.stop_notification_monitor()
            self.generation += 1
            for row in self.jobs.values():
                self.cancel_job(row)
            discovery, server = self.discovery, self.server
            self.discovery = self.server = self.session = None
            self.selected = None
            self.signature = None
            try:
                self.island_status = {'schema': 1, 'active': 0, 'progress': 0.0}
                atomic_json(island_status_path(), self.island_status)
            except (OSError, ValueError):
                pass
            self.send_button.set_sensitive(False)
            def close():
                if discovery:
                    discovery.close()
                if server:
                    server.close()
            threading.Thread(target=close, name='oguzkopru-stop', daemon=True).start()

        def shutdown(self, *_args):
            if self.closed:
                return
            self.stop_network()
            self.closed = True
            self.pool.shutdown(wait=False, cancel_futures=False)

    return NearbyBridge()


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--version', action='store_true')
    parser.add_argument('--legacy-screen', action='store_true', help='Ayrı eski ekran paylaşımı aracı; yeni dosya akışı değildir')
    args = parser.parse_args(argv)
    if args.version:
        product = product_info()
        print(f"OğuzKöprü {product['version']} · {product['codename']} · protocol 2 · nearby LAN TLS / one recipient consent")
        return 0
    if args.legacy_screen:
        import bridge_legacy
        return bridge_legacy.gui()
    return application().run([sys.argv[0]])


if __name__ == '__main__':
    raise SystemExit(main())
