"""Deployment metadata/private-directory checks; not crash/collision tests."""
from pathlib import Path
import tempfile
import unittest

from runtime_guard import actual_mount, check_runtime, parse_mountinfo, validate_mount


class MountPolicy(unittest.TestCase):
    def setUp(self):
        self.entry = {'mount_id': 50, 'device': '253:20', 'mountpoint': '/approved',
                      'source': 'test-source', 'fstype': 'ext4',
                      'vfs_options': ['rw', 'nosuid'], 'fs_options': ['rw']}

    def validate(self, entry):
        validate_mount(entry, '/approved', 'test-source', 'ext4')

    def test_approved_writable_non_sync(self):
        self.validate(self.entry)

    def test_filesystem_sync_rejected(self):
        self.entry['fs_options'].append('sync')
        with self.assertRaises(ValueError): self.validate(self.entry)

    def test_vfs_sync_rejected(self):
        self.entry['vfs_options'].append('sync')
        with self.assertRaises(ValueError): self.validate(self.entry)

    def test_dirsync_rejected(self):
        self.entry['fs_options'].append('dirsync')
        with self.assertRaises(ValueError): self.validate(self.entry)

    def test_readonly_rejected(self):
        self.entry['vfs_options'] = ['ro']
        with self.assertRaises(ValueError): self.validate(self.entry)

    def test_wrong_mountpoint_rejected(self):
        self.entry['mountpoint'] = '/underlying'
        with self.assertRaises(ValueError): self.validate(self.entry)

    def test_wrong_source_rejected(self):
        self.entry['source'] = 'other-source'
        with self.assertRaises(ValueError): self.validate(self.entry)

    def test_wrong_fstype_rejected(self):
        self.entry['fstype'] = 'tmpfs'
        with self.assertRaises(ValueError): self.validate(self.entry)

    def test_mountinfo_escapes_and_optional_fields(self):
        record = parse_mountinfo('50 1 253:20 / /path\\040with\\040space rw,nosuid shared:7 - ext4 /dev/dm-1 rw,sync\n')[50]
        self.assertEqual(record['mountpoint'], '/path with space')
        self.assertIn('sync', record['fs_options'])
        self.assertEqual(record['source'], '/dev/dm-1')


class PrivateDirectory(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='guard-')
        self.addCleanup(self.temp.cleanup)
        self.base = Path(self.temp.name)
        self.root = self.base / 'runtime'
        entry = actual_mount(self.base)
        self.args = (entry['mountpoint'], entry['source'], entry['fstype'])

    def test_readonly_preflight_then_private_creation_and_data_preservation(self):
        self.assertFalse(check_runtime(self.root, *self.args)['exists'])
        self.assertFalse(self.root.exists())
        check_runtime(self.root, *self.args, create=True)
        self.assertEqual(self.root.stat().st_mode & 0o777, 0o700)
        marker = self.root / 'retain'
        marker.write_bytes(b'leave this alone')
        check_runtime(self.root, *self.args, create=True)
        self.assertEqual(marker.read_bytes(), b'leave this alone')

    def test_symlink_rejected_without_touching_target(self):
        self.root.symlink_to(self.base, target_is_directory=True)
        with self.assertRaises(ValueError): check_runtime(self.root, *self.args, create=True)
        self.assertTrue(self.root.is_symlink())

    def test_non_private_directory_refused_not_chmodded(self):
        self.root.mkdir(mode=0o700)
        self.root.chmod(0o755)
        with self.assertRaises(ValueError): check_runtime(self.root, *self.args, create=True)
        self.assertEqual(self.root.stat().st_mode & 0o777, 0o755)

    def test_mount_root_itself_is_never_a_runtime(self):
        with self.assertRaises(ValueError): check_runtime(self.args[0], *self.args, create=True)

    def test_missing_parent_not_created(self):
        with self.assertRaises(ValueError): check_runtime(self.base/'absent'/'runtime', *self.args, create=True)
        self.assertFalse((self.base/'absent').exists())


if __name__ == '__main__':
    unittest.main(verbosity=2)
