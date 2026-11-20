"""Exact-build patching and rollback without changing an installed SteamVR."""
import importlib.util
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('pool_patch', ROOT / 'tools/steamvr_descriptor_pool.py')
pool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pool)


class PatchTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.binary = Path(self.temp.name) / 'vrcompositor'
        fixture = bytearray(pool.EDITS[-1][0] + 5)
        changed = bytearray(fixture)
        for offset, before, after in pool.EDITS:
            fixture[offset:offset + len(before)] = before
            changed[offset:offset + len(after)] = after
        self.original, self.changed = bytes(fixture), bytes(changed)
        self.binary.write_bytes(self.original)
        self.binary.chmod(0o755)
        self.enterContext(patch.object(pool, 'ORIGINAL_SHA256', pool.digest(self.original)))
        self.enterContext(patch.object(pool, 'PATCHED_SHA256', pool.digest(self.changed)))
        self.enterContext(patch.object(pool, 'runtime_running', return_value=[]))

    def test_check_apply_idempotence_backup_and_exact_restore(self):
        self.assertFalse(pool.change(self.binary, 'check')['changed'])
        self.assertEqual(len(list(self.binary.parent.iterdir())), 1)
        with self.binary.open('rb') as old_inode:
            self.assertTrue(pool.change(self.binary, 'apply')['changed'])
            self.assertEqual(old_inode.read(), self.original)
        self.assertEqual(self.binary.read_bytes(), self.changed)
        self.assertEqual(self.binary.stat().st_mode & 0o777, 0o755)
        backup = self.binary.with_name('vrcompositor.framework-descriptors.original')
        self.assertEqual(backup.read_bytes(), self.original)
        self.assertFalse(pool.change(self.binary, 'apply')['changed'])
        self.assertEqual(pool.change(self.binary, 'check')['descriptor_capacity'], 10000)
        self.assertTrue(pool.change(self.binary, 'restore')['changed'])
        self.assertEqual(self.binary.read_bytes(), self.original)
        self.assertEqual(backup.read_bytes(), self.original)

    def test_unknown_binary_running_runtime_and_corrupt_backup_fail_closed(self):
        self.binary.write_bytes(self.original + b'updated by Steam')
        with self.assertRaisesRegex(ValueError, 'Unsupported'):
            pool.change(self.binary, 'apply')
        self.binary.write_bytes(self.original)
        with patch.object(pool, 'runtime_running', return_value=['123:vrserver']):
            with self.assertRaisesRegex(ValueError, 'Quit SteamVR'):
                pool.change(self.binary, 'apply')
        self.assertEqual(list(self.binary.parent.iterdir()), [self.binary])
        backup = self.binary.with_name('vrcompositor.framework-descriptors.original')
        backup.write_bytes(b'wrong backup')
        with self.assertRaisesRegex(ValueError, 'backup does not match'):
            pool.change(self.binary, 'apply')
        self.assertEqual(self.binary.read_bytes(), self.original)
        backup.unlink()
        backup.symlink_to(self.binary)
        with self.assertRaisesRegex(ValueError, 'regular file'):
            pool.change(self.binary, 'apply')

    def test_runtime_start_during_staging_leaves_binary_intact(self):
        with patch.object(pool, 'runtime_running', side_effect=[[], ['123:vrcompositor']]):
            with self.assertRaisesRegex(ValueError, 'Quit SteamVR'):
                pool.change(self.binary, 'apply')
        self.assertEqual(self.binary.read_bytes(), self.original)
        self.assertEqual([p.name for p in self.binary.parent.glob('vrcompositor.framework-*')],
                         ['vrcompositor.framework-descriptors.original'])

    def test_running_runtime_prevents_even_the_backup_write(self):
        with patch.object(pool, 'runtime_running', return_value=['123:vrserver']):
            with self.assertRaisesRegex(ValueError, 'Quit SteamVR normally'):
                pool.change(self.binary, 'apply')
        self.assertEqual(self.binary.read_bytes(), self.original)
        self.assertEqual([p.name for p in self.binary.parent.iterdir()], ['vrcompositor'])


class SupportedBuildTests(unittest.TestCase):
    def test_real_supported_binary_produces_the_published_patched_hash(self):
        binary = Path.home() / '.local/share/Steam/steamapps/common/SteamVR/bin/linux64/vrcompositor'
        if not binary.is_file():
            self.skipTest('supported SteamVR build is not installed')
        original = binary.read_bytes()
        if pool.digest(original) == pool.PATCHED_SHA256:
            for offset, before, after in reversed(pool.EDITS):
                original = original[:offset] + before + original[offset + len(after):]
        if pool.digest(original) != pool.ORIGINAL_SHA256:
            self.skipTest('a different SteamVR build is installed')
        changed = pool.patched(original)
        self.assertEqual(pool.digest(changed), pool.PATCHED_SHA256)
        self.assertEqual(len(changed), len(original))
        changed_offsets = {i for i, (left, right) in enumerate(zip(original, changed)) if left != right}
        allowed_offsets = {offset + i for offset, before, _after in pool.EDITS for i in range(len(before))}
        self.assertLessEqual(changed_offsets, allowed_offsets)


if __name__ == '__main__':
    unittest.main()
