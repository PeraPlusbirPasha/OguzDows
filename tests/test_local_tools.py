"""Safety contracts for the local .deb installer and removable-image writer."""
import contextlib
import io
import os
import stat
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock, patch

from support import ROOT, load

core = load('local_tools_test', 'system/usr/lib/oguzdows/local_tools.py')
package_helper = load('package_helper_test', 'system/usr/local/sbin/oguzdows-package-helper')
image_helper = load('image_helper_test', 'system/usr/local/sbin/oguzdows-image-helper')


def completed(command, code=0, stdout='', stderr=''):
    import subprocess
    return subprocess.CompletedProcess(command, code, stdout, stderr)


class LocalFileTests(unittest.TestCase):
    def test_regular_source_rejects_links_special_files_empty_files_and_unknown_images(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            image = root / 'safe.img'; image.write_bytes(b'raw image')
            self.assertEqual(core.image_file(str(image))['size'], 9)
            empty = root / 'empty.img'; empty.touch()
            link = root / 'link.img'; link.symlink_to(image)
            fifo = root / 'stream.img'; os.mkfifo(fifo)
            for path in (empty, link, fifo, root / 'not-supported.zip'):
                with self.subTest(path=path), self.assertRaises(core.LocalToolError):
                    core.image_file(str(path))
            with self.assertRaises(core.LocalToolError):
                core.regular_file('relative.img')

    def test_dependency_parser_keeps_alternatives_and_version_groups_bounded(self):
        expression = 'libc6 (>= 2.36), foo | bar (<< 3), ${misc:Depends}'
        self.assertEqual(core.split_dependencies(expression), ['libc6 (>= 2.36)', 'foo | bar (<< 3)', '${misc:Depends}'])
        self.assertEqual(core.dependency_alternatives('foo | bar (<< 3)'), [
            {'name': 'foo', 'operator': None, 'version': None},
            {'name': 'bar', 'operator': '<<', 'version': '3'}])
        def execute(command):
            if command[0].endswith('dpkg-query') and command[-1] == 'foo':
                return completed(command, stdout='ii \t1.0')
            if command[0].endswith('dpkg-query'):
                return completed(command, 1)
            return completed(command)
        result = core.dependency_summary('foo | bar, missing (>= 1)', execute)
        self.assertEqual((result['installed'], result['missing']), (1, 1))
        self.assertEqual(result['rows'][0]['state'], 'installed')


class RemovableTargetTests(unittest.TestCase):
    def inventory(self):
        return '''{"blockdevices":[
          {"name":"nvme0n1","path":"/dev/nvme0n1","type":"disk","rm":false,"ro":false,"hotplug":false,"tran":"nvme","size":100000,"model":"internal","serial":"x","mountpoints":[null],"children":[
            {"name":"nvme0n1p1","path":"/dev/nvme0n1p1","type":"part","rm":false,"ro":false,"hotplug":false,"tran":"","size":90000,"model":"","serial":"","mountpoints":["/"]}]},
          {"name":"sda","path":"/dev/sda","type":"disk","rm":true,"ro":false,"hotplug":true,"tran":"usb","size":640000,"model":"Oğuz USB","serial":"abc","mountpoints":[null],"children":[
            {"name":"sda1","path":"/dev/sda1","type":"part","rm":true,"ro":false,"hotplug":true,"tran":"usb","size":639000,"model":"","serial":"","mountpoints":["/media/oguz"]}]},
          {"name":"mmcblk0","path":"/dev/mmcblk0","type":"disk","rm":true,"ro":false,"hotplug":false,"tran":"mmc","size":640000,"model":"internal-card","serial":"","mountpoints":[null]},
          {"name":"sdb","path":"/dev/sdb","type":"disk","rm":true,"ro":false,"hotplug":true,"tran":"usb","size":640000,"model":"bad","serial":"","mountpoints":[null],"children":[
            {"name":"sdb1","path":"/dev/sdb1","type":"part","rm":true,"ro":false,"hotplug":true,"tran":"usb","size":639000,"model":"","serial":"","mountpoints":["/boot"]}]}
        ]}'''

    def test_only_removable_usb_non_system_disks_are_returned(self):
        targets = core.removable_targets(self.inventory())
        self.assertEqual([row['path'] for row in targets], ['/dev/sda'])
        self.assertEqual(targets[0]['mounted'], ['/media/oguz'])
        self.assertIn('Oğuz USB', targets[0]['label'])
        for unsafe in ('/dev/nvme0n1', '/dev/sdb', '/dev/mmcblk0', '/dev/sda1', '/dev/sda;rm'):
            with self.subTest(unsafe=unsafe), self.assertRaises(core.LocalToolError):
                core.target_for_path(unsafe, lambda _command: completed([], stdout=self.inventory()))

    def test_root_helper_refuses_invalid_operation_before_device_or_source_access(self):
        for uid, args in ((1000, ['write', '/tmp/a.img', '/dev/sda', '1']),
                          (0, ['write', '/tmp/a.img', '/dev/sda', 'bad']),
                          (0, ['erase', '/tmp/a.img', '/dev/sda', '1'])):
            with self.subTest(uid=uid, args=args), patch.object(image_helper.os, 'geteuid', return_value=uid), \
                    patch('sys.argv', ['helper', *args]), contextlib.redirect_stdout(io.StringIO()) as output:
                self.assertEqual(image_helper.main(), 2)
                event = core.parse_event(output.getvalue().strip())
                self.assertFalse(event['ok'])


class PrivilegeAndSurfaceTests(unittest.TestCase):
    def test_package_helper_is_allowlisted_and_no_invalid_invocation_reaches_apt(self):
        for uid, args in ((1000, ['install', '/tmp/a.deb']), (0, ['install']), (0, ['shell', '/tmp/a.deb'])):
            with self.subTest(uid=uid, args=args), patch.object(package_helper.os, 'geteuid', return_value=uid), \
                    patch.object(package_helper, 'copy_to_private') as copy, patch('sys.argv', ['helper', *args]), \
                    contextlib.redirect_stdout(io.StringIO()) as output:
                self.assertEqual(package_helper.main(), 2)
                copy.assert_not_called()
                event = core.parse_event(output.getvalue().strip())
                self.assertFalse(event['ok'])

    def test_frontends_policies_launchers_and_sealing_are_separate_and_explicit(self):
        package = (ROOT / 'system/usr/lib/oguzdows/package_installer.py').read_text()
        flasher = (ROOT / 'system/usr/lib/oguzdows/image_flasher.py').read_text()
        self.assertIn("[*HELPER, 'install', self.path]", package)
        self.assertIn("[*HELPER, 'write', self.image, target['path'], verify]", flasher)
        self.assertIn('Yazdıktan sonra USB’yi okuyarak doğrula', flasher)
        self.assertIn('hedef adı onaylanmadı', flasher)
        self.assertIn('application/vnd.debian.binary-package', (ROOT / 'system/usr/share/applications/oguzdows-package.desktop').read_text())
        flasher_entry = (ROOT / 'system/usr/share/applications/oguzdows-flasher.desktop').read_text()
        self.assertIn('application/x-raw-disk-image', flasher_entry); self.assertNotIn('application/octet-stream', flasher_entry)
        defaults = (ROOT / 'system/etc/xdg/mimeapps.list').read_text()
        self.assertIn('application/vnd.debian.binary-package=oguzdows-package.desktop;', defaults)
        self.assertIn('application/x-cd-image=oguzdows-flasher.desktop;', defaults)
        seal = (ROOT / 'system/usr/lib/oguzdows/seal-app-store.sh').read_text()
        for helper, policy in (('oguzdows-package-helper', 'org.oguzdows.package-install.policy'),
                               ('oguzdows-image-helper', 'org.oguzdows.image-flasher.policy')):
            self.assertIn(helper, seal); self.assertIn(policy, seal)
            self.assertTrue((ROOT / 'system/usr/local/sbin' / helper).stat().st_mode & stat.S_IXUSR)
        self.assertNotIn('oguzdows-package-helper', (ROOT / 'system/usr/local/sbin/oguzdows-maintenance').read_text())
        self.assertNotIn('oguzdows-image-helper', (ROOT / 'system/usr/local/sbin/oguzdows-maintenance').read_text())


if __name__ == '__main__':
    unittest.main()
