"""Protocol 2, real UDP/TLS fixtures. Not physical Wi-Fi/PC/Pi/Android acceptance."""
import io
import json
import os
from pathlib import Path
import shutil
import socket
import ssl
import sys
import tempfile
import threading
import time
import unittest
from unittest.mock import patch

from support import ROOT
sys.path.insert(0, str(ROOT / 'system/usr/lib/oguzdows'))
import bridge_core as core
import bridge_nearby as near


def device(name='İstanbul Pi', kind='pi'):
    return dict(id=os.urandom(16).hex(), name=name, os='OğuzDows 2.2 · Raspberry Pi arm64 · Bookworm', kind=kind)


def metadata(raw=b'hello', name='İmece.txt'):
    return dict(name=name, bytes=len(raw), sha256=core.digest(raw))


class DiscoveryRulesTests(unittest.TestCase):
    def setUp(self):
        self.now = 100.0
        self.own, self.other = device(), device('Çalışma bilgisayarı', 'pc')
        self.directory = near.Directory(self.own['id'], lambda: self.now)
        self.raw = near.advertisement(self.other, 12345, 'a' * 64)

    def test_own_device_ignored_other_name_os_and_source_address_retained(self):
        self.assertTrue(self.directory.ingest(self.raw, '192.168.1.12'))
        item, = self.directory.snapshot()
        self.assertEqual(item['name'], self.other['name'])
        self.assertEqual(item['os'], self.other['os'])
        self.assertEqual(item['host'], '192.168.1.12')
        self.assertNotIn('secret', self.raw.decode())
        self.assertFalse(self.directory.ingest(near.advertisement(self.own, 12346, 'b'*64), '192.168.1.1'))

    def test_expiry_and_goodbye_remove_stale_devices(self):
        self.directory.ingest(self.raw, '10.0.0.1')
        self.now += near.STALE + .1
        self.assertEqual(self.directory.snapshot(), [])
        self.directory.ingest(self.raw, '10.0.0.1')
        self.directory.ingest(near.advertisement(self.other, 12345, 'a'*64, 'bye'), '10.0.0.1')
        self.assertEqual(self.directory.snapshot(), [])

    def test_live_device_cannot_silently_change_address_or_pin(self):
        self.directory.ingest(self.raw, '10.0.0.1')
        self.assertFalse(self.directory.ingest(self.raw, '10.0.0.2'))
        self.assertFalse(self.directory.ingest(near.advertisement(self.other, 12345, 'b'*64), '10.0.0.1'))
        self.assertEqual(self.directory.snapshot()[0]['pin'], 'a'*64)
        self.directory.ingest(near.advertisement(self.other, 12345, 'b'*64, 'bye'), '10.0.0.1')
        self.assertEqual(len(self.directory.snapshot()), 1)

    def test_strict_version_fields_utf8_size_numeric_source_and_duplicate_keys(self):
        original = json.loads(self.raw)
        values = [dict(original, protocol=1), dict(original, protocol=True), dict(original, host='8.8.8.8'),
                  dict(original, pin='http://evil'), dict(original, port=True), dict(original, port=80)]
        for value in values:
            with self.subTest(value=value), self.assertRaises((ValueError, TypeError)):
                near.parse_advertisement(json.dumps(value).encode(), '10.0.0.1')
        for raw in (b'x'*1201, b'\xff', b'{"service":"x","service":"oguzkopru"}'):
            with self.assertRaises((ValueError, UnicodeError)): near.parse_advertisement(raw, '10.0.0.1')
        for host in ('8.8.8.8', 'host.local', '::1', '0.0.0.0', '224.0.0.1'):
            with self.assertRaises(ValueError): near.parse_advertisement(self.raw, host)

    def test_directory_bound_and_untrusted_labels_are_not_markup_or_controls(self):
        self.assertEqual(near.text('<b>not markup</b>'), '<b>not markup</b>')
        for name in ('x\nadmin', '\u202ehidden', '', 'x'*81, None):
            with self.assertRaises(ValueError): near.text(name)
        for i in range(near.MAX_DEVICES + 5):
            self.directory.ingest(near.advertisement(device(str(i)), 12345, 'a'*64), '10.0.0.1')
        self.assertEqual(len(self.directory.snapshot()), near.MAX_DEVICES)

    def test_multicast_is_actual_udp_and_devices_disappear_on_stop(self):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as free:
            free.bind(('', 0)); port = free.getsockname()[1]
        first = near.Discovery(self.own, 12345, 'a'*64, discovery_port=port, addresses=[('127.0.0.1', '127.255.255.255')]).start()
        self.addCleanup(first.close)
        second = near.Discovery(self.other, 12346, 'b'*64, discovery_port=port, addresses=[('127.0.0.1', '127.255.255.255')]).start()
        self.addCleanup(second.close)
        deadline = time.monotonic() + 7
        while time.monotonic() < deadline:
            first.announce(); second.announce()
            if first.directory.snapshot() and second.directory.snapshot(): break
            time.sleep(.1)
        self.assertEqual(first.directory.snapshot()[0]['name'], self.other['name'])
        self.assertEqual(second.directory.snapshot()[0]['name'], self.own['name'])
        second.close()
        deadline = time.monotonic() + 2
        while first.directory.snapshot() and time.monotonic() < deadline: time.sleep(.05)
        self.assertEqual(first.directory.snapshot(), [])


class NearbySessionTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.now = 100.0
        self.session = near.NearbySession(device(), Path(self.tmp.name)/'Downloads', lambda: self.now)
        self.addCleanup(self.session.close)

    def offer(self, raw=b'hello', name='İmece.txt', sender=None):
        return self.session.offer(dict(sender=sender or device('Telefon', 'android'), file=metadata(raw, name)))

    def route(self, method, request, raw=b''):
        return self.session.route(method, '/v2/transfers/'+request['id'],
                                  {'content-length':str(len(raw)), 'authorization':'Bearer '+request['token']}, io.BytesIO(raw))

    def test_no_pairing_password_or_file_bytes_before_single_recipient_accept(self):
        request = self.offer()
        self.assertEqual(request['status'], 'pending')
        with self.assertRaises(core.Denied): self.route('PUT', request, b'hello')
        self.assertFalse(self.session.destination.exists())
        self.session.approve(request['id'], True)
        self.assertEqual(json.loads(self.route('PUT', request, b'hello')[2])['status'], 'completed')
        self.assertEqual((self.session.destination/'İmece.txt').read_bytes(), b'hello')
        with self.assertRaises(core.Denied): self.route('PUT', request, b'hello')
        self.assertEqual(list(self.session.destination.glob('.oguzkopru-*')), [])

    def test_reject_and_expiry_allocate_no_file_and_release_budget(self):
        request = self.offer()
        self.session.approve(request['id'], False)
        self.assertEqual(json.loads(self.route('GET', request)[2])['status'], 'rejected')
        with self.assertRaises(core.Denied): self.route('PUT', request, b'hello')
        request = self.offer()
        self.now += 121
        self.assertEqual(json.loads(self.route('GET', request)[2])['status'], 'expired')
        self.assertFalse(self.session.destination.exists())
        self.assertEqual(len([r for r in self.session.snapshot() if r['status'] not in near.TERMINAL]), 0)

    def test_capability_is_transfer_scoped_and_cannot_read_others_or_get_files(self):
        first, second = self.offer(), self.offer()
        with self.assertRaises(core.Denied): self.route('GET', dict(id=first['id'], token=second['token']))
        for path in ('/v1/state', '/v1/pair', '/v2/files/anything', '/v2/shell', '/v2/sms', '/v2/frame'):
            with self.assertRaises(core.Denied): self.session.route('GET', path, {}, io.BytesIO())
        self.assertNotIn('capability_hash', json.dumps(self.session.snapshot()))
        self.assertNotIn(first['token'], json.dumps(self.session.snapshot()))

    def test_hash_failure_truncation_and_cancel_delete_partial_never_publish(self):
        for raw in (b'wrong', b'he'):
            request = self.offer(); self.session.approve(request['id'], True)
            headers = {'content-length':'5', 'authorization':'Bearer '+request['token']}
            with self.assertRaises(ValueError):
                self.session.route('PUT', '/v2/transfers/'+request['id'], headers, io.BytesIO(raw))
            self.assertEqual(self.session.transfers[request['id']]['status'], 'failed')
        request = self.offer(); self.session.approve(request['id'], True)
        self.session.cancel(request['id'])
        with self.assertRaises(core.Denied): self.route('PUT', request, b'hello')
        self.assertEqual(list(self.session.destination.iterdir()), [])

    def test_cancel_mid_stream_never_exposes_a_final_file(self):
        payload = b'x'*70000; request = self.offer(payload); self.session.approve(request['id'], True)
        outer = self
        class CancelStream(io.BytesIO):
            def read(self, n=-1):
                chunk = super().read(n)
                outer.session.cancel(request['id'])
                return chunk
        headers = {'content-length':str(len(payload)), 'authorization':'Bearer '+request['token']}
        with self.assertRaises(core.Denied):
            self.session.route('PUT', '/v2/transfers/'+request['id'], headers, CancelStream(payload))
        self.assertEqual(list(self.session.destination.iterdir()), [])

    def test_save_is_automatic_collision_safe_symlink_safe_and_survives_close(self):
        self.session.destination.mkdir()
        original = self.session.destination/'İmece.txt'; original.write_bytes(b'original')
        symlink = self.session.destination/'İmece (1).txt'; symlink.symlink_to(original)
        request = self.offer(); self.session.approve(request['id'], True); self.route('PUT', request, b'hello')
        final = self.session.destination/'İmece (2).txt'
        self.assertEqual(final.read_bytes(), b'hello')
        self.assertEqual(original.read_bytes(), b'original')
        self.session.close()
        self.assertEqual(final.read_bytes(), b'hello')
        self.assertFalse(self.session.root.exists())

    def test_disk_reservations_limits_rejected_history_and_zero_file(self):
        for _ in range(near.MAX_ITEMS): self.offer()
        with self.assertRaises(core.Denied): self.offer()
        for row in self.session.snapshot(): self.session.approve(row['id'], False)
        request = self.offer(b'', 'empty.txt')
        with patch.object(near.shutil, 'disk_usage', return_value=shutil._ntuple_diskusage(1, 1, 0)):
            with self.assertRaises(core.Denied) as caught: self.session.approve(request['id'], True)
            self.assertEqual(caught.exception.code, 507)
        self.session.approve(request['id'], True); self.route('PUT', request, b'')
        self.assertEqual((self.session.destination/'empty.txt').read_bytes(), b'')
        for size in (-1, True, near.MAX_FILE+1):
            with self.assertRaises(ValueError): near.file_metadata(dict(name='x', bytes=size, sha256='0'*64))
        for name in ('../x', 'a/b', '\u202e.txt', 'ğ'*101):
            with self.assertRaises(ValueError): near.file_metadata(dict(name=name, bytes=0, sha256='0'*64))

    def test_aggregate_eight_gib_budget_is_reserved_before_any_write(self):
        offer = dict(sender=device(), file=dict(name='selected.iso', bytes=near.MAX_FILE, sha256='a'*64))
        first = self.session.offer(offer); second = self.session.offer(offer)
        with self.assertRaises(core.Denied) as caught: self.offer()
        self.assertEqual(caught.exception.code, 413)
        self.assertFalse(self.session.destination.exists())
        self.session.approve(first['id'], False); self.session.approve(second['id'], False)
        self.assertEqual(self.offer()['status'], 'pending')

    def test_request_rate_and_history_are_bounded(self):
        for i in range(80):
            self.now += 4
            request = self.offer(); self.session.approve(request['id'], False)
        self.assertLessEqual(len(self.session.snapshot()), 32)
        for _ in range(20):
            try:
                request = self.offer(); self.session.approve(request['id'], False)
            except core.Denied:
                pass
        with self.assertRaises(core.Denied) as caught: self.offer()
        self.assertEqual(caught.exception.code, 429)

    def test_close_deletes_accepted_temporary_files_but_not_preexisting_downloads(self):
        request = self.offer(); self.session.approve(request['id'], True)
        original = self.session.destination/'personal.txt'; original.write_bytes(b'personal')
        self.session.close()
        self.assertEqual(list(self.session.destination.iterdir()), [original])
        with self.assertRaises(core.Denied): self.route('GET', request)


    def route_path(self, method, path, token='', data=None, raw=b''):
        payload = json.dumps(data).encode() if data is not None else raw
        headers = {'content-length': str(len(payload)), 'authorization': 'Bearer ' + token}
        code, mime, body = self.session.route(method, path, headers, io.BytesIO(payload))
        return json.loads(body)

    def test_notification_validation_gate_and_notify_args(self):
        event = dict(app='Firefox', title='İndirme bitti', body='Dosya hazır', ts=1717000000)
        self.assertTrue(self.session.publish_notification(event))
        self.assertFalse(self.session.publish_notification(event))  # yinelenen bastırılır
        self.now += 3
        other = dict(event, title='Sayfa yüklendi')
        self.assertTrue(self.session.publish_notification(other))
        for bad in (dict(event, extra=1), dict(event, ts=True), dict(event, ts=-1),
                    dict(event, app=''), dict(event, title='kötü\x01başlık'),
                    dict(event, body='x' * 481), dict(event, app='x' * 65)):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                self.session.publish_notification(bad)
        parsed = near.notify_args_to_event(('Firefox', 0, 'icon', 'Başlık', 'Gövde', [], {}, 0), ts=42)
        self.assertEqual(parsed, dict(app='Firefox', title='Başlık', body='Gövde', ts=42))
        with self.assertRaises(ValueError):
            near.notify_args_to_event(('Firefox', 0))

    def test_notification_subscription_needs_approval_and_only_sees_later_events(self):
        self.assertTrue(self.session.publish_notification(
            dict(app='Önce', title='onay öncesi kayıt', body='', ts=1)))
        phone = device('Telefon', 'android')
        created = self.route_path('POST', '/v2/notifications/subscribe', data=dict(device=phone))
        self.assertEqual(created['status'], 'pending')
        token = created['token']
        self.assertEqual(self.route_path('GET', '/v2/notifications/subscribe/' + created['id'], token)['status'], 'pending')
        with self.assertRaises(core.Denied):
            self.route_path('POST', '/v2/notifications/poll', token, dict(since=0))
        self.assertTrue(self.session.publish_notification(
            dict(app='Arada', title='onay beklerken', body='', ts=2)))
        self.session.approve_notification_subscription(created['id'], True)
        self.assertTrue(self.session.publish_notification(
            dict(app='Sonra', title='onay sonrası', body='gövde', ts=3)))
        polled = self.route_path('POST', '/v2/notifications/poll', token, dict(since=0))
        self.assertEqual([row['title'] for row in polled['notifications']], ['onay sonrası'])
        seq = polled['notifications'][0]['seq']
        self.assertEqual(self.route_path('POST', '/v2/notifications/poll', token, dict(since=seq))['notifications'], [])
        with self.assertRaises(core.Denied):
            self.route_path('POST', '/v2/notifications/poll', '0' * 64, dict(since=0))
        snapshot = json.dumps(self.session.notification_subscriptions())
        self.assertNotIn(token, snapshot)
        self.assertNotIn('capability_hash', snapshot)
        self.assertEqual(self.route_path('POST', '/v2/notifications/unsubscribe', token)['status'], 'cancelled')
        with self.assertRaises(core.Denied):
            self.route_path('POST', '/v2/notifications/poll', token, dict(since=0))

    def test_notification_subscription_rejection_and_expiry(self):
        phone = device('Telefon', 'android')
        created = self.route_path('POST', '/v2/notifications/subscribe', data=dict(device=phone))
        self.session.approve_notification_subscription(created['id'], False)
        self.assertEqual(self.route_path('GET', '/v2/notifications/subscribe/' + created['id'],
                                         created['token'])['status'], 'rejected')
        created = self.route_path('POST', '/v2/notifications/subscribe', data=dict(device=phone))
        self.now += near.REQUEST_TTL + 1
        self.assertEqual(self.route_path('GET', '/v2/notifications/subscribe/' + created['id'],
                                         created['token'])['status'], 'expired')
        with self.assertRaises(core.Denied) as caught:
            self.session.approve_notification_subscription(created['id'], True)
        self.assertEqual(caught.exception.code, 410)


@unittest.skipUnless(shutil.which('openssl'), 'OpenSSL required for real TLS')
class NearbyTlsTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(); self.addCleanup(self.tmp.cleanup)
        self.directory = Path(self.tmp.name)
        self.receiver = device('Salon Pi')
        self.session = near.NearbySession(self.receiver, self.directory/'received')
        self.server = core.Server(self.session, host='127.0.0.1').start(); self.addCleanup(self.server.close)
        self.target = dict(self.receiver, host='127.0.0.1', port=self.server.port, pin=self.server.pin)

    def test_real_tls_one_accept_automatic_upload_and_permanent_hash(self):
        source = self.directory/'source.txt'; source.write_bytes(b'real protocol2 TLS\x00\xff')
        result, errors, progress = [], [], []
        with near.StagedFile(source) as staged:
            def send():
                try: result.append(near.NearbyClient(self.target).send(device('Telefon', 'android'), staged,
                                        lambda status,current,total: progress.append(status)))
                except Exception as error: errors.append(error)
            thread = threading.Thread(target=send); thread.start()
            deadline = time.monotonic()+5
            while not self.session.snapshot() and time.monotonic()<deadline: time.sleep(.01)
            item, = self.session.snapshot()
            self.assertEqual(item['status'], 'pending')
            self.assertFalse(self.session.destination.exists())
            self.session.approve(item['id'], True)
            thread.join(8)
            self.assertFalse(thread.is_alive())
            self.assertEqual(errors, [])
            self.assertEqual(result[0]['sha256'], core.digest(source.read_bytes()))
            self.assertEqual((self.session.destination/source.name).read_bytes(), source.read_bytes())
            self.assertIn('Gönderiliyor', progress)
        self.assertFalse(staged.root.exists())

    def test_wrong_tls_fingerprint_sends_no_metadata(self):
        target = dict(self.target, pin='0'*64)
        source = self.directory/'source'; source.write_bytes(b'x')
        with near.StagedFile(source) as staged, self.assertRaises(ssl.SSLError):
            near.NearbyClient(target).send(device(), staged)
        self.assertEqual(self.session.snapshot(), [])

    def test_stage_rejects_symlink_directory_fifo_and_free_space_failure(self):
        source = self.directory/'source'; source.write_bytes(b'original')
        link = self.directory/'link'; link.symlink_to(source)
        fifo = self.directory/'fifo'; os.mkfifo(fifo)
        for path in (link, fifo, self.directory):
            with self.assertRaises((ValueError, OSError)): near.StagedFile(path)
        with patch.object(near.shutil, 'disk_usage', return_value=shutil._ntuple_diskusage(1, 1, 0)):
            with self.assertRaises(core.Denied): near.StagedFile(source)
        with near.StagedFile(source) as staged:
            source.write_bytes(b'changed')
            self.assertEqual(staged.path.read_bytes(), b'original')

    def test_selected_snapshot_size_race_and_mid_copy_cancellation_clean_up(self):
        source = self.directory/'large-snapshot'; source.write_bytes(b'x'*200000)
        self.assertEqual(near.selected_size(source), 200000)
        with self.assertRaises(ValueError): near.StagedFile(source, expected_size=200001)
        staging = self.directory/'cancelled-stage'; staging.mkdir()
        calls = []
        def cancelled():
            calls.append(True)
            return len(calls) >= 2
        with patch.object(near.tempfile, 'mkdtemp', return_value=str(staging)), self.assertRaises(InterruptedError):
            near.StagedFile(source, cancelled=cancelled)
        self.assertFalse(staging.exists())

    def test_cancellation_interrupts_a_blocked_real_tls_poll(self):
        source = self.directory/'cancel-file'; source.write_bytes(b'cancel actual TLS wait')
        blocked, release, cancelled = threading.Event(), threading.Event(), threading.Event()
        original = self.session.route
        def route(method, path, headers, body):
            if method == 'GET':
                blocked.set(); release.wait(5)
            return original(method, path, headers, body)
        self.session.route = route
        errors = []
        client = near.NearbyClient(self.target)
        with near.StagedFile(source) as staged:
            def send():
                try: client.send(device(), staged, cancelled=cancelled.is_set)
                except Exception as error: errors.append(error)
            thread = threading.Thread(target=send); thread.start()
            try:
                self.assertTrue(blocked.wait(5))
                cancelled.set(); client.abort(); thread.join(3)
                self.assertFalse(thread.is_alive(), 'cancel must not wait for the 30-minute receipt deadline')
                self.assertTrue(errors)
                self.assertEqual(self.session.snapshot()[0]['status'], 'cancelled')
                self.assertFalse(self.session.destination.exists())
            finally:
                release.set(); thread.join(5)

    def test_large_file_limit_is_streamed_not_the_legacy_128_mib_gate(self):
        self.assertEqual(self.session.max_file, 4*1024**3)
        self.assertEqual(near.NearbyClient(self.target).max_file, 4*1024**3)
        self.assertEqual(core.MAX_FILE, 128*1024**2, 'legacy protocol bounds remain unchanged')
        self.assertEqual(near.file_metadata(dict(name='image.iso', bytes=2*1024**3, sha256='a'*64))['bytes'], 2*1024**3)


if __name__ == '__main__':
    unittest.main()
