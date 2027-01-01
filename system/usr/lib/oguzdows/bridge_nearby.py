#!/usr/bin/env python3
"""OğuzKöprü/2: bounded LAN discovery and one-recipient-consent file transfers.

Discovery is SELF-ADVERTISED, not authenticated identity. TLS is pinned to the
selected announcement before metadata/file bytes are sent; this does not make
an untrusted LAN safe against impersonation. No passwords, invitation secrets,
address book, remote input, executable launch or internet/subnet scanning.
"""
from __future__ import annotations

from collections import deque
import hashlib
import hmac
import ipaddress
import json
import os
from pathlib import Path
import platform
import re
import secrets
import shutil
import socket
import stat
import subprocess
import tempfile
import threading
import time
import unicodedata

import bridge_core as core

PROTOCOL = 2
GROUP = '239.255.79.71'
PORT = 49771
MAX_BEACON = 1200
MAX_DEVICES = 64
STALE = 12
HEARTBEAT = 3
MAX_FILE = 4 * 1024**3
BUDGET = 8 * 1024**3
MAX_ITEMS = 8
VISIBLE_TTL = 60 * 60
REQUEST_TTL = 120
TRANSFER_TTL = 30 * 60
NOTIFICATION_TTL = 60 * 60
MAX_NOTIFICATIONS = 64
MAX_NOTIFICATION_SUBSCRIPTIONS = 4
NOTIFICATION_TERMINAL = {'rejected', 'expired', 'cancelled'}
TERMINAL = {'completed', 'rejected', 'cancelled', 'expired', 'failed'}


def text(value, maximum=80):
    if (not isinstance(value, str) or not value.strip() or len(value) > maximum
            or len(value.encode('utf-8')) > maximum * 4
            or any(unicodedata.category(ch).startswith('C') for ch in value)):
        raise ValueError('Geçersiz cihaz adı / sürüm bilgisi')
    return value.strip()


def file_metadata(value):
    if not isinstance(value, dict) or set(value) != {'name', 'bytes', 'sha256'}:
        raise ValueError('Dosya bilgisi gerekli')
    name = core.safe_name(value['name'])
    if len(name.encode('utf-8')) > 200:
        raise ValueError('Dosya adı en çok 200 UTF-8 bayt olabilir')
    size, digest = value['bytes'], value['sha256']
    if type(size) is not int or not 0 <= size <= MAX_FILE or not re.fullmatch('[a-f0-9]{64}', str(digest)):
        raise ValueError('En çok 4 GiB dosya ve gerçek SHA-256 gerekli')
    return dict(name=name, bytes=size, sha256=digest)


def notification_event(value):
    if not isinstance(value, dict) or set(value) != {'app', 'title', 'body', 'ts'}:
        raise ValueError('Bildirim alanları uygun değil')
    if type(value['ts']) is not int or not 0 <= value['ts'] <= 9_999_999_999:
        raise ValueError('Bildirim zaman damgası uygun değil')

    def clean(field, maximum, *, allow_newline=False):
        text_value = value[field]
        if not isinstance(text_value, str) or len(text_value) > maximum:
            raise ValueError('Bildirim metni uygun değil')
        for ch in text_value:
            if ch in ('\n', '\t') and allow_newline:
                continue
            if unicodedata.category(ch).startswith('C'):
                raise ValueError('Bildirim metni uygun değil')
        return text_value

    app = clean('app', 64).strip()
    if not app:
        raise ValueError('Bildirim uygulama adı boş olamaz')
    return dict(app=app, title=clean('title', 120).strip(),
                body=clean('body', 480, allow_newline=True), ts=value['ts'])


def notify_args_to_event(args, ts=None):
    """Map freedesktop Notify (sssusa{sv}i) arguments to a notification event."""
    if not isinstance(args, (tuple, list)) or len(args) < 6:
        raise ValueError('Notify çağrısı uygun değil')
    return notification_event(dict(app=args[0], title=args[3], body=args[4],
                                    ts=int(time.time()) if ts is None else ts))


def no_duplicates(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError('Yinelenen protokol alanı')
        result[key] = value
    return result


def decode_json(raw, limit=8192):
    if len(raw) > limit:
        raise ValueError('Protokol boyut sınırı')
    return json.loads(raw.decode('utf-8', errors='strict'), object_pairs_hook=no_duplicates)


def interfaces():
    """Local addresses/broadcasts only; never scan, resolve names or call a WAN service."""
    try:
        result = subprocess.run(['ip', '-j', '-4', 'addr', 'show', 'up'], capture_output=True,
                                text=True, timeout=3, check=True)
        values = []
        for interface in json.loads(result.stdout):
            for row in interface.get('addr_info', []):
                host = row.get('local', '')
                if core.local_address(host) and not ipaddress.IPv4Address(host).is_loopback:
                    broadcast = str(ipaddress.IPv4Interface(f"{host}/{row['prefixlen']}").network.broadcast_address)
                    values.append((host, broadcast))
        return values[:16]
    except (OSError, ValueError, KeyError, subprocess.SubprocessError):
        return []


def identity(root=Path('/'), name=None):
    from product_info import product_info
    product = product_info()
    release = {}
    try:
        release = dict(line.split('=', 1) for line in (root / 'etc/os-release').read_text().splitlines() if '=' in line)
    except OSError:
        pass
    build = {}
    try:
        build = json.loads((root / 'usr/share/oguzdows/build-info.json').read_text())
    except (OSError, ValueError):
        pass
    arch = str(build.get('arch') or platform.machine())[:24]
    kind = 'pi' if arch in {'armhf', 'arm64', 'armv6l', 'armv7l', 'aarch64'} else 'pc'
    base = release.get('VERSION_CODENAME', '').strip('"')
    label = f"OğuzDows {product['version']} · {'Raspberry Pi' if kind == 'pi' else 'PC'} {arch}"
    if base:
        label += ' · ' + base.capitalize()
    fallback = socket.gethostname()[:80] or 'OğuzDows cihazı'
    return dict(id=secrets.token_hex(16), name=text(name or fallback), os=text(label, 128), kind=kind)


def descriptor(value):
    if not isinstance(value, dict) or set(value) != {'id', 'name', 'os', 'kind'}:
        raise ValueError('Cihaz bilgisi gerekli')
    if not re.fullmatch('[a-f0-9]{32}', str(value['id'])) or value['kind'] not in {'pc', 'pi', 'android', 'cardputer'}:
        raise ValueError('Cihaz türü / kimliği')
    return dict(id=value['id'], name=text(value['name']), os=text(value['os'], 128), kind=value['kind'])


def advertisement(device, port, pin, kind='hello'):
    device = descriptor(device)
    if type(port) is not int or not 1024 <= port <= 65535 or not re.fullmatch('[a-f0-9]{64}', str(pin)) or kind not in {'hello', 'bye'}:
        raise ValueError('Yerel servis bilgisi')
    raw = json.dumps(dict(service='oguzkopru', protocol=PROTOCOL, kind=kind, device=device, port=port, pin=pin),
                     ensure_ascii=False, separators=(',', ':')).encode('utf-8')
    if len(raw) > MAX_BEACON:
        raise ValueError('Keşif paketi çok büyük')
    return raw


def parse_advertisement(raw, source):
    if not core.local_address(source) or ipaddress.IPv4Address(source).is_multicast:
        raise ValueError('Yalnız yerel IPv4')
    value = decode_json(raw, MAX_BEACON)
    if (not isinstance(value, dict) or set(value) != {'service', 'protocol', 'kind', 'device', 'port', 'pin'}
            or value['service'] != 'oguzkopru' or type(value['protocol']) is not int or value['protocol'] != PROTOCOL):
        raise ValueError('Uyumlu OğuzKöprü 2 cihazı değil')
    advertisement(value['device'], value['port'], value['pin'], value['kind'])
    # Never trust an address/URL supplied in the payload. Only the UDP source IP.
    return dict(descriptor(value['device']), host=source, port=value['port'], pin=value['pin'], event=value['kind'])


class Directory:
    def __init__(self, own_id, clock=time.monotonic):
        self.own_id, self.clock = own_id, clock
        self.lock = threading.RLock()
        self.devices = {}

    def ingest(self, raw, source):
        value = parse_advertisement(raw, source)
        if value['id'] == self.own_id:
            return False
        with self.lock:
            self.expire()
            old = self.devices.get(value['id'])
            if value['event'] == 'bye':
                if old and (old['host'], old['pin']) == (value['host'], value['pin']):
                    del self.devices[value['id']]
                return False
            if old and (old['host'], old['pin']) != (value['host'], value['pin']):
                return False  # Do not silently retarget a currently visible device.
            if old is None and len(self.devices) >= MAX_DEVICES:
                return False
            self.devices[value['id']] = dict(value, seen=self.clock())
            return old is None

    def expire(self):
        with self.lock:
            now = self.clock()
            for key in [key for key, row in self.devices.items() if now - row['seen'] > STALE]:
                del self.devices[key]

    def snapshot(self):
        with self.lock:
            self.expire()
            return [dict(row) for row in sorted(self.devices.values(), key=lambda row: (row['name'].casefold(), row['id']))]


class Discovery:
    def __init__(self, device, port, pin, *, group=GROUP, discovery_port=PORT, addresses=None):
        self.device, self.port, self.pin = descriptor(device), port, pin
        advertisement(self.device, port, pin)
        self.group, self.discovery_port = group, discovery_port
        self.addresses = interfaces() if addresses is None else addresses
        self.directory = Directory(self.device['id'])
        self.stop_event = threading.Event()
        self.socket = None
        self.error = ''
        self.send_lock = threading.Lock()
        self.received = deque(maxlen=100)

    def start(self):
        try:
            sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM, socket.IPPROTO_UDP)
            self.socket = sock
            sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
            sock.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_TTL, 1)
            sock.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_LOOP, 1)
            sock.bind(('', self.discovery_port))
            joined = False
            for address in ['0.0.0.0', *[item[0] for item in self.addresses]]:
                try:
                    sock.setsockopt(socket.IPPROTO_IP, socket.IP_ADD_MEMBERSHIP,
                                    socket.inet_aton(self.group) + socket.inet_aton(address))
                    joined = True
                except OSError:
                    pass
            if not joined:
                self.error = 'Çoklu yayın engelli; yerel yayın deneniyor. Misafir ağında cihazlar görünmeyebilir.'
            sock.settimeout(.5)
            self.thread = threading.Thread(target=self._run, name='oguzkopru-nearby', daemon=True)
            self.thread.start()
            return self
        except OSError:
            if self.socket:
                self.socket.close()
            self.socket = None
            raise OSError('Yerel keşif açılamadı. Ağ bağlantısını ve UDP 49771 iznini kontrol et.') from None

    def announce(self, kind='hello', destination=None):
        if not self.socket:
            return
        raw = advertisement(self.device, self.port, self.pin, kind)
        with self.send_lock:
            destinations = [(destination, self.discovery_port)] if destination else [(self.group, self.discovery_port)]
            if not destination:
                destinations += [(broadcast, self.discovery_port) for _, broadcast in self.addresses]
            sent = False
            for target in destinations:
                try:
                    self.socket.sendto(raw, target)
                    sent = True
                except OSError:
                    pass
            # Multicast explicitly on each connected private interface, not only the default route.
            if not destination:
                for address, _ in self.addresses:
                    try:
                        self.socket.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_IF, socket.inet_aton(address))
                        self.socket.sendto(raw, (self.group, self.discovery_port))
                        sent = True
                    except OSError:
                        pass
                try:
                    self.socket.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_IF, socket.inet_aton('0.0.0.0'))
                except OSError:
                    pass
            if not sent:
                self.error = 'Ağa duyuru gönderilemedi. Wi-Fi/Ethernet ve yerel ağ izinlerini kontrol et.'

    def _run(self):
        next_hello = 0
        while not self.stop_event.is_set():
            now = time.monotonic()
            if now >= next_hello:
                self.announce()
                next_hello = now + HEARTBEAT
            try:
                raw, (source, _) = self.socket.recvfrom(MAX_BEACON + 1)
                now = time.monotonic()
                while self.received and now - self.received[0] > 1:
                    self.received.popleft()
                if len(self.received) >= 50:
                    continue
                self.received.append(now)
                if self.directory.ingest(raw, source):
                    self.announce(destination=source)
            except socket.timeout:
                self.directory.expire()
            except (ValueError, UnicodeError, TypeError):
                continue
            except OSError:
                break

    def close(self):
        if self.stop_event.is_set():
            return
        self.announce('bye')
        self.stop_event.set()
        if self.socket:
            self.socket.close()
        if hasattr(self, 'thread') and threading.current_thread() is not self.thread:
            self.thread.join(2)
        with self.directory.lock:
            self.directory.devices.clear()


def default_downloads():
    try:
        result = subprocess.run(['xdg-user-dir', 'DOWNLOAD'], capture_output=True, text=True, timeout=3, check=True)
        folder = Path(result.stdout.strip())
        if folder.is_absolute() and folder != Path.home():
            return folder / 'OguzKopru'
    except (OSError, subprocess.SubprocessError):
        pass
    return Path.home() / 'Downloads/OguzKopru'


def publish_no_overwrite(source, directory, name):
    """Expose only verified bytes, atomically; even a target-symlink race cannot overwrite."""
    directory = Path(directory)
    stem, suffix = Path(name).stem, Path(name).suffix
    for count in range(1000):
        target = directory / (name if count == 0 else f'{stem} ({count}){suffix}')
        try:
            os.link(source, target, follow_symlinks=False)
            return target
        except FileExistsError:
            continue
    raise FileExistsError('Aynı isimde çok fazla dosya var; farklı kayıt klasörü seç.')


class NearbySession:
    max_file = MAX_FILE
    local_only = True
    visibility_ttl = VISIBLE_TTL

    def __init__(self, device, destination=None, clock=time.monotonic):
        self.device = descriptor(device)
        self.clock, self.started = clock, clock()
        self.destination = Path(destination) if destination is not None else default_downloads()
        self.root = Path(tempfile.mkdtemp(prefix='oguzkopru-nearby-'))
        self.root.chmod(0o700)
        self.lock = threading.RLock()
        self.closed = False
        self.transfers = {}
        self.attempts = deque()
        self.notifications = deque(maxlen=MAX_NOTIFICATIONS)
        self.notification_seq = 0
        self.subscriptions = {}
        self.sub_attempts = deque()
        self._recent_notifications = deque()
        self._last_notification_by_app = {}

    def live(self):
        if self.closed or self.clock() - self.started > VISIBLE_TTL:
            raise core.Denied(410)

    def _cleanup(self):
        now = self.clock()
        for row in self.transfers.values():
            if row['status'] not in TERMINAL and now > row['until']:
                row['status'] = 'expired'
                if row.get('temporary'):
                    Path(row['temporary']).unlink(missing_ok=True)
        terminal = [key for key, row in self.transfers.items() if row['status'] in TERMINAL]
        for key in terminal[:-32]:
            self.transfers.pop(key)

    def snapshot(self):
        with self.lock:
            self._cleanup()
            # No capability hashes, private temporary paths or reusable credentials in UI reports.
            return [{key: value for key, value in row.items() if key not in {'capability_hash', 'temporary'}}
                    for row in self.transfers.values()]

    def offer(self, value):
        if not isinstance(value, dict) or set(value) != {'sender', 'file'}:
            raise ValueError('Gönderen ve dosya bilgisi gerekli')
        sender, item = descriptor(value['sender']), file_metadata(value['file'])
        with self.lock:
            self.live()
            self._cleanup()
            now = self.clock()
            while self.attempts and now - self.attempts[0] > 60:
                self.attempts.popleft()
            if len(self.attempts) >= 20:
                raise core.Denied(429)
            self.attempts.append(now)
            active = [row for row in self.transfers.values() if row['status'] not in TERMINAL]
            if len(active) >= MAX_ITEMS or sum(row['bytes'] for row in active) + item['bytes'] > BUDGET:
                raise core.Denied(413)
            ident, capability = secrets.token_hex(16), core.token()
            self.transfers[ident] = dict(item, id=ident, sender=sender, status='pending', progress=0,
                                        until=now + REQUEST_TTL, capability_hash=core.digest(capability.encode()))
            return dict(id=ident, token=capability, status='pending')

    def approve(self, ident, allow):
        with self.lock:
            self.live()
            self._cleanup()
            row = self.transfers[ident]
            if row['status'] != 'pending':
                raise core.Denied(409)
            if not allow:
                row['status'] = 'rejected'
                return
            self.destination.mkdir(mode=0o700, parents=True, exist_ok=True)
            reserved = sum(item['bytes'] - item['progress'] for item in self.transfers.values()
                           if item['status'] in {'approved', 'receiving'})
            if shutil.disk_usage(self.destination).free < reserved + row['bytes'] + 16 * 1024**2:
                raise core.Denied(507)
            fd, path = tempfile.mkstemp(prefix='.oguzkopru-', dir=self.destination)
            os.close(fd)
            row.update(status='approved', temporary=path, until=self.clock() + TRANSFER_TTL)

    def _authorized(self, ident, header):
        self.live()
        self._cleanup()
        row = self.transfers.get(ident)
        if not row or not header.startswith('Bearer ') or not hmac.compare_digest(
                row['capability_hash'], core.digest(header[7:].encode())):
            raise core.Denied(403)
        return row

    def cancel(self, ident):
        with self.lock:
            row = self.transfers[ident]
            if row['status'] in TERMINAL:
                return
            row['status'] = 'cancelled'
            if row.get('temporary'):
                Path(row['temporary']).unlink(missing_ok=True)

    def _cleanup_notifications(self):
        now = self.clock()
        for row in self.subscriptions.values():
            if row['status'] in {'pending', 'approved'} and now > row['until']:
                row['status'] = 'expired'
        while len(self.subscriptions) > 12:
            oldest = next((key for key, row in self.subscriptions.items()
                           if row['status'] in NOTIFICATION_TERMINAL), None)
            if oldest is None:
                break
            del self.subscriptions[oldest]

    def publish_notification(self, value):
        """Store one validated desktop notification in memory only; True if kept."""
        event = notification_event(value)
        with self.lock:
            self.live()
            self._cleanup_notifications()
            now = self.clock()
            while self._recent_notifications and now - self._recent_notifications[0][0] > 60:
                self._recent_notifications.popleft()
            fingerprint = hashlib.sha256(
                f"{event['app']}\x00{event['title']}\x00{event['body']}".encode('utf-8')).hexdigest()
            if any(fingerprint == old for _t, old in self._recent_notifications):
                return False
            last = self._last_notification_by_app.get(event['app'])
            if last is not None and now - last < 2:
                return False
            self._recent_notifications.append((now, fingerprint))
            while len(self._recent_notifications) > 256:
                self._recent_notifications.popleft()
            self._last_notification_by_app[event['app']] = now
            self.notification_seq += 1
            self.notifications.append(dict(event, seq=self.notification_seq))
            return True

    def subscribe_notifications(self, value):
        if not isinstance(value, dict) or set(value) != {'device'}:
            raise ValueError('Bildirim aboneliği için cihaz bilgisi gerekli')
        device = descriptor(value['device'])
        with self.lock:
            self.live()
            self._cleanup_notifications()
            now = self.clock()
            while self.sub_attempts and now - self.sub_attempts[0] > 60:
                self.sub_attempts.popleft()
            if len(self.sub_attempts) >= 20:
                raise core.Denied(429)
            self.sub_attempts.append(now)
            for key in [key for key, row in self.subscriptions.items()
                        if row['device']['id'] == device['id']]:
                del self.subscriptions[key]
            active = [row for row in self.subscriptions.values()
                      if row['status'] in {'pending', 'approved'}]
            if len(active) >= MAX_NOTIFICATION_SUBSCRIPTIONS:
                raise core.Denied(429)
            ident, capability = secrets.token_hex(16), core.token()
            self.subscriptions[ident] = dict(
                id=ident, device=device, status='pending', until=now + REQUEST_TTL,
                capability_hash=core.digest(capability.encode()), from_seq=self.notification_seq)
            return dict(id=ident, token=capability, status='pending')

    def approve_notification_subscription(self, ident, allow):
        with self.lock:
            self.live()
            self._cleanup_notifications()
            row = self.subscriptions.get(ident)
            if row is None:
                raise core.Denied(404)
            if row['status'] == 'expired':
                raise core.Denied(410)
            if row['status'] != 'pending':
                raise core.Denied(409)
            if allow:
                row.update(status='approved', until=self.clock() + NOTIFICATION_TTL,
                           from_seq=self.notification_seq)
            else:
                row.update(status='rejected', until=self.clock() + REQUEST_TTL)

    def _subscription_by_token(self, header):
        self.live()
        self._cleanup_notifications()
        if not header.startswith('Bearer '):
            raise core.Denied(403)
        wanted = core.digest(header[7:].encode())
        for row in self.subscriptions.values():
            if hmac.compare_digest(row['capability_hash'], wanted):
                return row
        raise core.Denied(403)

    def notification_status(self, header):
        with self.lock:
            row = self._subscription_by_token(header)
            return dict(id=row['id'], status=row['status'])

    def poll_notifications(self, header, since):
        if type(since) is not int or since < 0:
            raise ValueError('Bildirim sırası uygun değil')
        with self.lock:
            row = self._subscription_by_token(header)
            if row['status'] == 'expired':
                raise core.Denied(410)
            if row['status'] != 'approved':
                raise core.Denied(403)
            start = max(since, row['from_seq'])
            events = [dict(event) for event in self.notifications if event['seq'] > start]
            return dict(notifications=events, last=self.notification_seq)

    def unsubscribe_notifications(self, header):
        with self.lock:
            row = self._subscription_by_token(header)
            row.update(status='cancelled', until=self.clock())
            return dict(id=row['id'], status='cancelled')

    def notification_subscriptions(self):
        with self.lock:
            self._cleanup_notifications()
            return [dict(id=row['id'], device=dict(row['device']), status=row['status'])
                    for row in sorted(self.subscriptions.values(),
                                      key=lambda item: (item['device']['name'].casefold(), item['id']))]

    def route(self, method, path, headers, body):
        length = int(headers.get('content-length', '0'))
        def reply(value, code=200):
            return code, 'application/json', json.dumps(value, ensure_ascii=False, separators=(',', ':')).encode()
        with self.lock:
            self.live()
        if method == 'POST' and path == '/v2/transfers':
            if not 0 < length <= 8192:
                raise core.Denied(413)
            raw = body.read(length)
            if len(raw) != length:
                raise ValueError('Eksik istek')
            return reply(self.offer(decode_json(raw)), 201)
        if method == 'POST' and path == '/v2/notifications/subscribe':
            if not 0 < length <= 8192:
                raise core.Denied(413)
            raw = body.read(length)
            if len(raw) != length:
                raise ValueError('Eksik istek')
            return reply(self.subscribe_notifications(decode_json(raw)), 201)
        subscription = re.fullmatch(r'/v2/notifications/subscribe/([a-f0-9]{32})', path)
        if subscription:
            if method != 'GET':
                raise core.Denied(404)
            return reply(self.notification_status(headers.get('authorization', '')))
        if method == 'POST' and path == '/v2/notifications/poll':
            if not 0 < length <= 8192:
                raise core.Denied(413)
            raw = body.read(length)
            if len(raw) != length:
                raise ValueError('Eksik istek')
            value = decode_json(raw)
            if not isinstance(value, dict) or set(value) != {'since'}:
                raise ValueError('Bildirim sorgusu uygun değil')
            return reply(self.poll_notifications(headers.get('authorization', ''), value['since']))
        if method == 'POST' and path == '/v2/notifications/unsubscribe':
            if length != 0:
                raise core.Denied(413)
            return reply(self.unsubscribe_notifications(headers.get('authorization', '')))
        match = re.fullmatch(r'/v2/transfers/([a-f0-9]{32})(/cancel)?', path)
        if not match:
            raise core.Denied(404)
        ident = match[1]
        with self.lock:
            row = self._authorized(ident, headers.get('authorization', ''))
            if method == 'POST' and match[2] == '/cancel':
                self.cancel(ident)
                return reply(dict(id=ident, status=row['status']))
            if match[2]:
                raise core.Denied(404)
            if method == 'GET':
                return reply(dict(id=ident, status=row['status'], bytes=row['bytes'], progress=row['progress'], sha256=row['sha256']))
            if method != 'PUT' or row['status'] != 'approved' or length != row['bytes']:
                raise core.Denied(403)
            row['status'] = 'receiving'
            temporary = Path(row['temporary'])
        try:
            remaining, hasher = length, hashlib.sha256()
            # The exclusively allocated, private temp already belongs to this approved request.
            with temporary.open('r+b') as output:
                while remaining:
                    with self.lock:
                        checked = self._authorized(ident, headers.get('authorization', ''))
                        if checked['status'] != 'receiving':
                            raise core.Denied(410)
                    chunk = body.read(min(65536, remaining))
                    if not chunk:
                        raise ValueError('Aktarım kesildi')
                    output.write(chunk)
                    hasher.update(chunk)
                    remaining -= len(chunk)
                    with self.lock:
                        row['progress'] = length - remaining
                output.flush()
                os.fsync(output.fileno())
            if not hmac.compare_digest(hasher.hexdigest(), row['sha256']):
                raise ValueError('SHA-256 uyuşmadı; dosya kaydedilmedi')
            with self.lock:
                self._authorized(ident, headers.get('authorization', ''))
                if row['status'] != 'receiving':
                    raise core.Denied(410)
                saved = publish_no_overwrite(temporary, self.destination, row['name'])
                row.update(status='completed', saved_to=str(saved))
            return reply(dict(id=ident, status='completed', bytes=length, sha256=hasher.hexdigest()), 201)
        except Exception:
            with self.lock:
                if row['status'] not in TERMINAL:
                    row['status'] = 'failed'
            raise
        finally:
            temporary.unlink(missing_ok=True)

    def close(self):
        with self.lock:
            if self.closed:
                return
            for row in self.subscriptions.values():
                row['status'] = 'cancelled'
            for ident in self.transfers:
                self.cancel(ident)
            self.closed = True
        shutil.rmtree(self.root, ignore_errors=True)


OPEN_RO = os.O_RDONLY | getattr(os, 'O_NONBLOCK', 0) | getattr(os, 'O_NOFOLLOW', 0)


def selected_size(source):
    source = Path(source)
    file_metadata(dict(name=source.name, bytes=0, sha256='0'*64))
    fd = os.open(source, OPEN_RO)
    try:
        info = os.fstat(fd)
        if not stat.S_ISREG(info.st_mode) or not 0 <= info.st_size <= MAX_FILE:
            raise ValueError('Yalnız seçilmiş normal dosya; en çok 4 GiB')
        return info.st_size
    finally:
        os.close(fd)


class StagedFile:
    """Immutable bounded snapshot, not an open-ended remote filesystem permission."""
    def __init__(self, source, *, expected_size=None, cancelled=lambda: False):
        source = Path(source)
        core.safe_name(source.name)
        self.root = Path(tempfile.mkdtemp(prefix='oguzkopru-send-'))
        self.root.chmod(0o700)
        self.path = self.root / 'selected'
        fd = -1
        try:
            fd = os.open(source, OPEN_RO)
            info = os.fstat(fd)
            if not stat.S_ISREG(info.st_mode) or not 0 <= info.st_size <= MAX_FILE:
                raise ValueError('Yalnız seçilmiş normal dosya; en çok 4 GiB')
            if expected_size is not None and info.st_size != expected_size:
                raise ValueError('Seçilen dosyanın boyutu değişti; yeniden seç.')
            if cancelled():
                raise InterruptedError('Gönderim iptal edildi')
            if shutil.disk_usage(self.root).free < info.st_size + 16 * 1024**2:
                raise core.Denied(507)
            hasher, size = hashlib.sha256(), 0
            with os.fdopen(fd, 'rb') as input_file, self.path.open('xb') as output:
                fd = -1
                while chunk := input_file.read(65536):
                    if cancelled():
                        raise InterruptedError('Gönderim iptal edildi')
                    if size % (4 * 1024**2) == 0 and shutil.disk_usage(self.root).free < 16 * 1024**2:
                        raise core.Denied(507)
                    size += len(chunk)
                    if size > info.st_size:
                        raise ValueError('Seçilen dosya değişti')
                    hasher.update(chunk)
                    output.write(chunk)
            if size != info.st_size:
                raise ValueError('Seçilen dosya değişti')
            self.metadata = file_metadata(dict(name=source.name, bytes=size, sha256=hasher.hexdigest()))
        except Exception:
            self.close()
            raise
        finally:
            if fd != -1:
                os.close(fd)

    def close(self):
        shutil.rmtree(self.root, ignore_errors=True)

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.close()


class NotificationMonitor:
    """Watch session-bus Notify calls via BecomeMonitor; text is never logged.

    A dedicated connection is required: after BecomeMonitor the connection may
    only receive messages. If the bus refuses monitoring (sandbox/Flatpak), the
    feature is simply unavailable and `error` explains why.
    """

    MATCH = "type='method_call',interface='org.freedesktop.Notifications',member='Notify'"

    def __init__(self, callback):
        self.callback = callback
        self.error = ''
        self._ready = threading.Event()
        self._thread = None
        self._loop = None
        self._connection = None

    @property
    def running(self):
        return bool(self._thread and self._thread.is_alive() and self._ready.is_set())

    def start(self):
        if self.running:
            return True
        try:
            import gi
            gi.require_version('Gio', '2.0')
            gi.require_version('GLib', '2.0')
            from gi.repository import Gio, GLib
        except Exception:
            self.error = 'Python GObject (gi) bulunamadı; masaüstü bildirimleri izlenemiyor.'
            return False

        def run():
            try:
                address = Gio.dbus_address_get_for_bus_sync(Gio.BusType.SESSION, None)
                connection = Gio.DBusConnection.new_for_address_sync(
                    address,
                    Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION,
                    None, None)
                self._connection = connection
                connection.call_sync(
                    'org.freedesktop.DBus', '/org/freedesktop/DBus', 'org.freedesktop.DBus.Monitoring',
                    'BecomeMonitor', Gio.Variant('(as)', ([self.MATCH],)),
                    Gio.VariantType.new('as'), Gio.DBusCallFlags.NONE, -1, None)

                def on_message(bus, message, incoming):
                    try:
                        if (message.get_message_type() == Gio.DBusMessageType.METHOD_CALL
                                and message.get_interface() == 'org.freedesktop.Notifications'
                                and message.get_member() == 'Notify'
                                and message.get_body() is not None):
                            self.callback(notify_args_to_event(message.get_body().unpack()))
                    except Exception:
                        pass  # Never log notification text or malformed calls.
                    return Gio.DBusMessageFilteringResult.PASS_THROUGH

                connection.add_filter(on_message, None)
                self._ready.set()
                loop = GLib.MainLoop()
                self._loop = loop
                loop.run()
            except Exception:
                self.error = 'Oturum DBus izlemesi açılamadı; bildirim izleme kullanılamıyor.'
                self._ready.set()
            finally:
                self._loop = None

        self._thread = threading.Thread(target=run, name='oguzkopru-notify', daemon=True)
        self._thread.start()
        if not self._ready.wait(3):
            self.error = 'Oturum DBus izlemesi zamanında açılamadı.'
            self.stop()
            return False
        return self.running

    def stop(self):
        loop, self._loop = self._loop, None
        if loop is not None:
            try:
                loop.quit()
            except Exception:
                pass
        thread = self._thread
        if thread is not None and thread is not threading.current_thread():
            thread.join(2)
        self._thread = None
        connection, self._connection = self._connection, None
        if connection is not None:
            try:
                connection.close_sync(None)
            except Exception:
                pass


class NearbyClient(core.Client):
    max_file = MAX_FILE

    def __init__(self, device):
        descriptor({key: device[key] for key in ('id', 'name', 'os', 'kind')})
        if not core.local_address(device['host']):
            raise ValueError('Yalnız yerel ağ')
        advertisement({key: device[key] for key in ('id', 'name', 'os', 'kind')}, device['port'], device['pin'])
        self.invite = {key: device[key] for key in ('host', 'port', 'pin')}
        self.bearer = None
        self.pending = None
        self.active_socket = None
        self.response_timeout = TRANSFER_TTL

    def abort(self):
        sock = self.active_socket
        if sock:
            try:
                sock.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass

    def send(self, sender, staged, update=lambda status, current, total: None, cancelled=lambda: False):
        if cancelled():
            raise InterruptedError('Gönderim iptal edildi')
        self.cancelled = cancelled
        self.progress = lambda current, total: update('Gönderiliyor', current, total)
        value = self.request('POST', '/v2/transfers', dict(sender=descriptor(sender), file=staged.metadata))
        ident, token = value.get('id', ''), value.get('token', '')
        if (not re.fullmatch('[a-f0-9]{32}', ident) or not re.fullmatch('[a-f0-9]{64}', token)
                or value.get('status') != 'pending'):
            raise ValueError('Geçersiz aktarım yanıtı')
        self.bearer = token
        path = '/v2/transfers/' + ident
        try:
            deadline = time.monotonic() + REQUEST_TTL
            while True:
                if cancelled():
                    raise InterruptedError('Gönderim iptal edildi')
                if time.monotonic() > deadline:
                    raise TimeoutError('Alıcı iki dakika içinde kabul etmedi')
                state = self.request('GET', path)
                if state.get('id') != ident or state.get('status') not in {'pending', 'approved', *TERMINAL}:
                    raise ValueError('Geçersiz aktarım durumu')
                if state['status'] == 'approved':
                    break
                if state['status'] != 'pending':
                    raise core.Denied(409)
                update('Alıcının kabulü bekleniyor', 0, staged.metadata['bytes'])
                time.sleep(.5)
            result = self.request('PUT', path, source=staged.path)
            if (result.get('status') != 'completed' or result.get('id') != ident
                    or result.get('bytes') != staged.metadata['bytes'] or result.get('sha256') != staged.metadata['sha256']):
                raise ValueError('Alıcı doğrulanmış tamamlanma bildirmedi')
            update('Gönderildi · alıcıya kaydedildi', staged.metadata['bytes'], staged.metadata['bytes'])
            return result
        except Exception:
            try:
                # Cancel must still work after the local cancellation flag is set.
                self.cancelled = lambda: False
                self.request('POST', path + '/cancel')
            except (OSError, ValueError, core.Denied):
                pass
            raise
        finally:
            self.bearer = None


def error_message(error):
    if isinstance(error, core.Denied):
        return {403: 'Alıcı izin vermedi veya bağlantı kimliği değişti.', 409: 'Alıcı reddetti ya da istek iptal edildi.',
                410: 'Görünürlük / aktarım süresi doldu. İki cihazda Köprü’yü yeniden aç.',
                413: 'Dosya veya kuyruk sınırı aşıldı: 4 GiB/dosya, 8 dosya, 8 GiB/kuyruk.',
                429: 'Çok fazla istek var. Bir dakika bekleyip yeniden dene.',
                507: 'Kayıt veya geçici kopya için yeterli boş alan yok.'}.get(error.code, 'Alıcı isteği tamamlayamadı.')
    if isinstance(error, (TimeoutError, InterruptedError)):
        return str(error)
    if isinstance(error, ValueError):
        return str(error)
    return 'Cihaza ulaşılamadı veya dosya okunamadı. Aynı ağ, alıcıdaki görünürlük ve boş alanı kontrol et.'
