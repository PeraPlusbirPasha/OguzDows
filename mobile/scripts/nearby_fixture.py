"""QEMU/ADB test wire for protocol 2. Public endpoint metadata only, never a pairing secret.

Both implementations hash actual two-way persisted fixture bytes independently.
This is NOT physical Wi-Fi discovery/interoperability evidence.
"""
from pathlib import Path
import sys
import tempfile

from bridge_fixture import wait_for
from acceptance import NEARBY_PAYLOADS

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'system/usr/lib/oguzdows'))
import bridge_core as core
import bridge_nearby as near

PACKAGE = 'org.oguzdows.mobile'
FOLDER = f'/sdcard/Android/data/{PACKAGE}/files'
MARKERS = ('nearby-native.json', 'nearby-desktop.json', 'nearby-python-verified', 'nearby-complete')


def clean(adb):
    for name in MARKERS:
        adb('shell', 'rm', '-f', FOLDER+'/'+name, check=False)


def exercise(adb, process):
    if adb('shell', 'getprop', 'ro.kernel.qemu').strip() != '1':
        raise RuntimeError('Nearby fixture refuses non-QEMU targets')
    forwarded = server = None
    def wait(label, condition, timeout=60):
        return wait_for(process, label, condition, timeout)
    try:
        def endpoint():
            raw = adb('shell', 'cat', FOLDER+'/nearby-native.json', check=False).strip()
            try:
                return near.parse_advertisement(raw.encode(), '127.0.0.1')
            except ValueError:
                return None
        native = wait('native public endpoint metadata', endpoint, 90)
        forwarded = int(adb('forward', 'tcp:0', 'tcp:'+str(native['port'])).strip())
        native['port'] = forwarded
        sender = dict(id=core.secrets.token_hex(16), name='CI Çalışma PC', os='OğuzDows 2.1 · PC test peer', kind='pc')
        with tempfile.TemporaryDirectory(prefix='oguzkopru2-ci-') as temporary:
            folder = Path(temporary)
            source = folder/'nearby-python-to-native.txt'; source.write_bytes(NEARBY_PAYLOADS[source.name])
            with near.StagedFile(source) as staged:
                receipt = near.NearbyClient(native).send(sender, staged)
            if receipt['sha256'] != core.digest(source.read_bytes()):
                raise RuntimeError('Native did not confirm actual Python file hash')
            session = near.NearbySession(sender, folder/'received')
            server = core.Server(session).start()
            announcement = folder/'endpoint-public.json'
            announcement.write_bytes(near.advertisement(sender, server.port, server.pin))
            adb('push', str(announcement), FOLDER+'/nearby-desktop.json')
            def pending():
                return next((row for row in session.snapshot() if row['status']=='pending'), None)
            request = wait('native offers a selected file without pairing', pending)
            if request['name'] != 'nearby-native-to-python.txt':
                raise RuntimeError('Unexpected selected native fixture file')
            session.approve(request['id'], True)
            wait('Python permanently saves actual native bytes', lambda: any(row['status']=='completed' for row in session.snapshot()))
            saved = session.destination/request['name']
            if saved.read_bytes() != NEARBY_PAYLOADS[saved.name]:
                raise RuntimeError('Native-to-Python actual bytes differ')
            hashes = {source.name:core.digest(source.read_bytes()), saved.name:core.digest(saved.read_bytes())}
            server.close(); server = None
            if saved.read_bytes() != NEARBY_PAYLOADS[saved.name]:
                raise RuntimeError('Permanent file did not survive receiver stop')
            adb('shell', 'touch', FOLDER+'/nearby-python-verified')
            wait('native independent persistent hashes', lambda: adb('shell','cat',FOLDER+'/nearby-complete',check=False).strip()=='protocol2 bidirectional persistent hashes verified')
            return dict(protocol=2, python_to_native=True, native_to_python=True, one_recipient_accept=True,
                        automatic_upload_and_persistent_save=True, pinned_tls=True, sha256_verified=True,
                        files_verified=2, file_sha256=hashes, physical_devices=False,
                        transport='QEMU virtual Ethernet + adb forward; public endpoint fixture, not Wi-Fi discovery')
    finally:
        if server:
            server.close()
        if forwarded is not None:
            adb('forward', '--remove', 'tcp:'+str(forwarded), check=False)
        clean(adb)
