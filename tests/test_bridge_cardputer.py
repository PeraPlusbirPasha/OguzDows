"""Host protocol interoperability, NOT ESP32 firmware/hardware acceptance."""
import json
import sys
import unittest
from pathlib import Path
from support import ROOT
sys.path.insert(0, str(ROOT/'system/usr/lib/oguzdows'))
import bridge_nearby as near
from test_bridge_nearby import device, NearbyTlsTests

class CardputerDiscoveryTests(unittest.TestCase):
    def test_all_twelve_cross_type_directions(self):
        kinds=('pc','pi','android','cardputer')
        for receiver in kinds:
            for sender in kinds:
                if receiver==sender:continue
                with self.subTest(receiver=receiver,sender=sender):
                    directory=near.Directory(device(kind=receiver)['id'])
                    peer=device('Cihaz '+sender,sender)
                    self.assertTrue(directory.ingest(near.advertisement(peer,14977,'a'*64),'192.168.1.7'))
                    self.assertEqual(directory.snapshot()[0]['kind'],sender)
                    self.assertEqual(directory.snapshot()[0]['host'],'192.168.1.7')
    def test_unknown_type_still_rejected(self):
        raw=json.loads(near.advertisement(device(kind='cardputer'),14977,'a'*64))
        raw['device']['kind']='arbitrary-device'
        with self.assertRaises(ValueError):near.parse_advertisement(json.dumps(raw).encode(),'192.168.1.7')
    def test_spoofed_address_still_rejected(self):
        raw=json.loads(near.advertisement(device(kind='cardputer'),14977,'a'*64));raw['host']='10.0.0.66'
        with self.assertRaises(ValueError):near.parse_advertisement(json.dumps(raw).encode(),'192.168.1.7')
    def test_no_protocol_downgrade_for_cardputer(self):
        raw=json.loads(near.advertisement(device(kind='cardputer'),14977,'a'*64));raw['protocol']=1
        with self.assertRaises(ValueError):near.parse_advertisement(json.dumps(raw).encode(),'192.168.1.7')

class CardputerReceiverHostFixture(NearbyTlsTests):
    """Real TCP/TLS using Python receiver labeled Cardputer, not ESP32 implementation."""
    def setUp(self):
        super().setUp()
        self.receiver['kind']='cardputer';self.receiver['name']='Cardputer ADV host fixture'
        self.target.update(kind='cardputer',name=self.receiver['name'])

    def test_large_file_limit_is_streamed_not_the_legacy_128_mib_gate(self):
        # This host fixture cannot assert ESP32 RAM. Only target-aware client
        # preflight; desktop/Pi still retain their original 4 GiB limit.
        from types import SimpleNamespace
        from unittest.mock import patch
        client=near.NearbyClient(self.target)
        self.assertEqual(client.max_file,16*1024**2)
        staged=SimpleNamespace(metadata={'bytes':16*1024**2+1})
        with patch.object(client,'request') as request:
            with self.assertRaises(ValueError):client.send(device(),staged)
            request.assert_not_called()
