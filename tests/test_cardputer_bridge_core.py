"""Compile the exact firmware C core on host; no ESP32/Wi-Fi claims."""
import ctypes as C
import hashlib
import json
from pathlib import Path
import random
import subprocess
import sys
import tempfile
import unittest
from support import ROOT
sys.path.insert(0,str(ROOT/'system/usr/lib/oguzdows'))
import bridge_nearby as near

class Identity(C.Structure):
    _fields_=[('id',C.c_char*33),('name',C.c_char*161),('os',C.c_char*193),('kind',C.c_char*10)]
class Peer(C.Structure):
    _fields_=[('device',Identity),('ip',C.c_ubyte*4),('port',C.c_uint16),('pin',C.c_char*65),('seen',C.c_uint64),('used',C.c_bool)]
class Transfer(C.Structure):
    _fields_=[('sender',Identity),('name',C.c_char*96),('sha256',C.c_char*65),('id',C.c_char*33),('bytes',C.c_uint32),('progress',C.c_uint32),('deadline',C.c_uint64),('state',C.c_int)]
class Sink(C.Structure):
    _fields_=[('file',C.c_void_p),('hash',C.c_void_p),('hash_ready',C.c_bool),('directory',C.c_char*240),('partial',C.c_char*256),('final',C.c_char*352)]
class Model(C.Structure):
    _fields_=[('own_id',C.c_char*33),('peers',Peer*8),('transfer',Transfer)]
def identity(kind='pc',index=1):
    return Identity(f'{index:032x}'.encode(),'Çalışma odası'.encode(),'OğuzDows 2.3'.encode(),kind.encode())
def descriptor(d):return {k:getattr(d,k).decode() for k in ('id','name','os','kind')}

class BridgeCoreTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp=tempfile.TemporaryDirectory();cls.addClassCleanup(cls.tmp.cleanup)
        # SDK provides pinned cJSON; normal CI installs libcjson-dev instead.
        vendor=ROOT.parent/'esp-idf/components/json/cJSON'
        args=['cc','-std=c11','-shared','-fPIC','-Wall','-Wextra','-Werror','-O2','-I'+str(ROOT/'cardputer/main/include')]
        if (vendor/'cJSON.c').exists():args+=['-I'+str(vendor),str(vendor/'cJSON.c')]
        else:args+=['-I/usr/include/cjson','-lcjson']
        library=Path(cls.tmp.name)/'bridge.so'
        args += [str(ROOT/'cardputer/main/oguz_bridge.c'),str(ROOT/'cardputer/main/oguz_bridge_sink.c'),'-lcrypto','-lm','-o',str(library)]
        # Libraries must follow the referencing object for --as-needed toolchains.
        if '-lcjson' in args:args.remove('-lcjson');args.append('-lcjson')
        subprocess.run(args,check=True)
        cls.lib=C.CDLL(str(library));l=cls.lib
        l.oguz_bridge_init.argtypes=[C.POINTER(Model),C.c_char_p]
        l.oguz_bridge_ingest.argtypes=[C.POINTER(Model),C.c_void_p,C.c_size_t,C.POINTER(C.c_ubyte),C.c_uint64];l.oguz_bridge_ingest.restype=C.c_bool
        l.oguz_bridge_expire.argtypes=[C.POINTER(Model),C.c_uint64]
        l.oguz_bridge_advertisement.argtypes=[C.c_void_p,C.c_size_t,C.POINTER(Identity),C.c_uint16,C.c_char_p,C.c_bool]
        l.oguz_bridge_offer.argtypes=[C.POINTER(Model),C.POINTER(Identity),C.c_char_p,C.c_uint64,C.c_char_p,C.c_char_p,C.c_uint64];l.oguz_bridge_offer.restype=C.c_bool
        l.oguz_bridge_approve.argtypes=[C.POINTER(Model),C.c_bool,C.c_uint64];l.oguz_bridge_approve.restype=C.c_bool
        l.oguz_bridge_progress.argtypes=[C.POINTER(Model),C.c_size_t,C.c_uint64];l.oguz_bridge_progress.restype=C.c_bool
        l.oguz_bridge_finish.argtypes=[C.POINTER(Model),C.c_char_p,C.c_uint64];l.oguz_bridge_finish.restype=C.c_bool
        l.oguz_bridge_cancel.argtypes=[C.POINTER(Model)]
        l.oguz_bridge_filename_valid.argtypes=[C.c_char_p];l.oguz_bridge_filename_valid.restype=C.c_bool
        l.oguz_bridge_sink_begin.argtypes=[C.POINTER(Sink),C.POINTER(Model),C.c_char_p,C.c_uint64,C.c_uint64];l.oguz_bridge_sink_begin.restype=C.c_bool
        l.oguz_bridge_sink_write.argtypes=[C.POINTER(Sink),C.POINTER(Model),C.c_void_p,C.c_size_t,C.c_uint64];l.oguz_bridge_sink_write.restype=C.c_bool
        l.oguz_bridge_sink_commit.argtypes=[C.POINTER(Sink),C.POINTER(Model),C.c_uint64];l.oguz_bridge_sink_commit.restype=C.c_bool
        l.oguz_bridge_sink_abort.argtypes=[C.POINTER(Sink),C.POINTER(Model)]
    def setUp(self):
        self.model=Model();self.lib.oguz_bridge_init(C.byref(self.model),b'f'*32)
    def ingest(self,raw,ip=(192,168,1,7),now=1000):
        return self.lib.oguz_bridge_ingest(C.byref(self.model),raw,len(raw),(C.c_ubyte*4)(*ip),now)
    def beacon(self,d=None,**kwargs):
        value=json.loads(near.advertisement(descriptor(d or identity()),14977,'a'*64));value.update(kwargs)
        return json.dumps(value,ensure_ascii=False,separators=(',',':')).encode()
    def offer(self,size=4,name=b'not.txt',now=1000):
        return self.lib.oguz_bridge_offer(C.byref(self.model),C.byref(identity()),name,size,b'a'*64,b'b'*32,now)
    def test_python_announcements_read_by_firmware_for_all_types(self):
        for i,kind in enumerate(('pc','pi','android','cardputer'),1):
            self.assertTrue(self.ingest(self.beacon(identity(kind,i))))
            self.assertEqual(self.model.peers[i-1].device.kind,kind.encode())
    def test_firmware_announcements_read_by_python(self):
        for kind in ('pc','pi','android','cardputer'):
            out=C.create_string_buffer(1201)
            n=self.lib.oguz_bridge_advertisement(out,len(out),C.byref(identity(kind)),14977,b'a'*64,False)
            self.assertGreater(n,0)
            result=near.parse_advertisement(out.raw[:n],'192.168.1.7')
            self.assertEqual(result['kind'],kind)
    def test_capacity_and_expiry(self):
        for i in range(1,9):self.assertTrue(self.ingest(self.beacon(identity(index=i))))
        self.assertFalse(self.ingest(self.beacon(identity(index=9))))
        self.lib.oguz_bridge_expire(C.byref(self.model),13001)
        self.assertFalse(any(p.used for p in self.model.peers))
        self.assertTrue(self.ingest(self.beacon(identity(index=9)),now=14000))
    def test_retarget_pin_port_and_bye(self):
        raw=self.beacon();self.assertTrue(self.ingest(raw))
        for changed in [self.beacon(pin='b'*64),self.beacon(port=16000)]:self.assertFalse(self.ingest(changed))
        self.assertFalse(self.ingest(raw,ip=(10,0,0,2)))
        self.assertTrue(self.ingest(self.beacon(kind='bye')))
        self.assertFalse(self.model.peers[0].used)
    def test_strict_json_and_private_address(self):
        good=self.beacon()
        invalid=[good+b'junk',good+b'\x00',good.replace(b'"protocol":2',b'"protocol":2.0'),
                 good.replace(b'"protocol":2',b'"protocol":true'),
                 good.replace(b'"protocol":2',b'"protocol":2,"protocol":2'),
                 good.replace(b'"oguzkopru"',b'"oguzkopru\\u0000evil"'),
                 b'{"x":'+b'['*500+b'0'+b']'*500+b'}',b'x'*1201]
        for raw in invalid:
            with self.subTest(raw=raw[:50]):self.assertFalse(self.ingest(raw))
        for ip in [(8,8,8,8),(224,0,0,1),(127,0,0,1),(0,0,0,0)]:self.assertFalse(self.ingest(good,ip))
    def test_untrusted_labels_and_filenames(self):
        for name in [b'../file',b'a/b',b'a\\b',b'a:b',b'.hidden',b'a\n',b'a\x7f',b'bad.',b'bad ',b'\xc0\xaf',b'a'*96,'a\u202eb'.encode()]:
            self.assertFalse(self.lib.oguz_bridge_filename_valid(name),name)
        self.assertTrue(self.lib.oguz_bridge_filename_valid('Türkçe not.txt'.encode()))
    def test_single_offer_and_limits(self):
        self.assertFalse(self.offer(16*1024*1024+1))
        self.assertFalse(self.offer(2**32+4))
        self.assertTrue(self.offer(16*1024*1024))
        self.assertFalse(self.offer())
        self.assertFalse(self.lib.oguz_bridge_progress(C.byref(self.model),1,1001))
    def test_consent_hash_and_overflow(self):
        self.assertTrue(self.offer());self.assertTrue(self.lib.oguz_bridge_approve(C.byref(self.model),True,1001))
        self.assertTrue(self.lib.oguz_bridge_progress(C.byref(self.model),4,1002))
        self.assertFalse(self.lib.oguz_bridge_finish(C.byref(self.model),b'c'*64,1003))
        self.assertEqual(self.model.transfer.state,8)
        self.assertTrue(self.offer());self.lib.oguz_bridge_approve(C.byref(self.model),True,1001)
        self.assertFalse(self.lib.oguz_bridge_progress(C.byref(self.model),5,1002))
        self.assertEqual(self.model.transfer.progress,0)
    def test_rejection_expiry_cancellation_and_zero_file(self):
        self.offer();self.lib.oguz_bridge_approve(C.byref(self.model),False,1001)
        self.assertFalse(self.lib.oguz_bridge_progress(C.byref(self.model),1,1002))
        self.offer(now=2000);self.lib.oguz_bridge_expire(C.byref(self.model),122000)
        self.assertEqual(self.model.transfer.state,7)
        self.assertFalse(self.lib.oguz_bridge_approve(C.byref(self.model),True,122000))
        self.offer(now=123000);self.lib.oguz_bridge_cancel(C.byref(self.model))
        self.assertEqual(self.model.transfer.state,6)
        self.assertTrue(self.offer(0));self.lib.oguz_bridge_approve(C.byref(self.model),True,1001)
        self.assertTrue(self.lib.oguz_bridge_finish(C.byref(self.model),b'a'*64,1002))
    def test_model_ram_is_bounded(self):self.assertLess(C.sizeof(Model),6000)
    def test_malformed_input_smoke_corpus(self):
        rng=random.Random(23)
        for _ in range(4000):
            raw=bytes(rng.randrange(256) for _ in range(rng.randrange(1,1201)))
            self.assertFalse(self.ingest(raw))

    def sink_setup(self,raw=b'hello',approve=True):
        self.disk=tempfile.TemporaryDirectory();self.addCleanup(self.disk.cleanup)
        self.inbox=Path(self.disk.name)/'inbox';self.inbox.mkdir()
        self.sink=Sink();self.payload=raw
        self.assertTrue(self.lib.oguz_bridge_offer(C.byref(self.model),C.byref(identity()),'Türkçe.txt'.encode(),len(raw),hashlib.sha256(raw).hexdigest().encode(),b'b'*32,1000))
        if approve:self.lib.oguz_bridge_approve(C.byref(self.model),True,1001)
        self.addCleanup(self.lib.oguz_bridge_sink_abort,C.byref(self.sink),C.byref(self.model))
    def sink_begin(self,root=None,free=32*1024*1024):
        return self.lib.oguz_bridge_sink_begin(C.byref(self.sink),C.byref(self.model),str(root or self.inbox).encode(),free,1002)
    def sink_write(self,raw,now=1003):
        return self.lib.oguz_bridge_sink_write(C.byref(self.sink),C.byref(self.model),raw,len(raw),now)
    def sink_commit(self):return self.lib.oguz_bridge_sink_commit(C.byref(self.sink),C.byref(self.model),1004)
    def test_sink_no_disk_allocation_before_consent(self):
        self.sink_setup(approve=False);self.assertFalse(self.sink_begin())
        self.assertEqual(list(self.inbox.iterdir()),[])
    def test_sink_insufficient_space_and_preexisting_directory_refused(self):
        self.sink_setup();self.assertFalse(self.sink_begin(free=100))
        (self.inbox/('b'*32)).mkdir();self.assertFalse(self.sink_begin())
    def test_sink_symlink_root_and_transfer_directory_refused(self):
        self.sink_setup();link=self.inbox.parent/'link';link.symlink_to(self.inbox,target_is_directory=True)
        self.assertFalse(self.sink_begin(root=link))
        (self.inbox/('b'*32)).symlink_to(self.inbox.parent,target_is_directory=True)
        self.assertFalse(self.sink_begin())
    def test_sink_streams_and_publishes_only_after_sha(self):
        self.sink_setup(b'abc'*5000);self.assertTrue(self.sink_begin())
        directory=self.inbox/('b'*32)
        for offset in range(0,len(self.payload),4096):
            self.assertTrue(self.sink_write(self.payload[offset:offset+4096]))
            self.assertFalse((directory/'Türkçe.txt').exists())
        self.assertTrue(self.sink_commit());self.assertEqual((directory/'Türkçe.txt').read_bytes(),self.payload)
        self.assertFalse((directory/'.part').exists())
    def test_sink_hash_failure_removes_partial_and_directory(self):
        self.sink_setup();self.assertTrue(self.sink_begin());self.assertTrue(self.sink_write(b'wrong'))
        self.assertFalse(self.sink_commit());self.assertEqual(list(self.inbox.iterdir()),[])
    def test_sink_truncation_and_oversize_chunk_clean_up(self):
        self.sink_setup();self.assertTrue(self.sink_begin());self.assertTrue(self.sink_write(b'he'))
        self.assertFalse(self.sink_commit());self.assertEqual(list(self.inbox.iterdir()),[])
    def test_sink_cancellation_cleans_up_and_blocks_more_bytes(self):
        self.sink_setup();self.assertTrue(self.sink_begin());self.sink_write(b'he')
        self.lib.oguz_bridge_sink_abort(C.byref(self.sink),C.byref(self.model))
        self.assertFalse(self.sink_write(b'llo'));self.assertEqual(list(self.inbox.iterdir()),[])
    def test_sink_expiry_cleans_up_on_next_write(self):
        self.sink_setup();self.assertTrue(self.sink_begin())
        self.assertFalse(self.sink_write(b'hello',1801001));self.assertEqual(list(self.inbox.iterdir()),[])
    def test_sink_empty_file_commits(self):
        self.sink_setup(b'');self.assertTrue(self.sink_begin());self.assertTrue(self.sink_commit())
        self.assertEqual((self.inbox/('b'*32)/'Türkçe.txt').read_bytes(),b'')
    def test_sink_never_overwrites_existing_final(self):
        self.sink_setup();self.assertTrue(self.sink_begin());self.assertTrue(self.sink_write(self.payload))
        final=Path(self.sink.final.decode());final.write_bytes(b'preexisting')
        self.assertFalse(self.sink_commit());self.assertEqual(final.read_bytes(),b'preexisting')
