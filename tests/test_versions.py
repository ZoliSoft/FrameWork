"""Every copy of the release version agrees, and tools/bump_version.py moves them all."""
import re
import shutil
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import bump_version  # noqa: E402
from framework import __version__  # noqa: E402


class VersionTests(unittest.TestCase):
    def test_every_copy_matches_the_service_version(self):
        found = bump_version.versions()
        wrong = {f'{path} ({pattern})': version for (path, pattern), version in found.items() if version != __version__}
        self.assertEqual(wrong, {}, f'run tools/bump_version.py {__version__}')
        self.assertEqual(len(bump_version.MODULES), len(list((ROOT / 'modules').glob('*/manifest.json'))))

    def test_bump_moves_every_copy_and_nothing_else(self):
        with tempfile.TemporaryDirectory() as root:
            copy = Path(root)
            files = sorted({path for path, _ in [*bump_version.PLACES, bump_version.DEV_LINE]})
            for path in files:
                (copy / path).parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(ROOT / path, copy / path)
            with patch.object(bump_version, 'ROOT', copy):
                self.assertEqual(bump_version.bump('9.8.7'), files)
                self.assertEqual(set(bump_version.versions().values()), {'9.8.7'})
                with self.assertRaises(ValueError):
                    bump_version.bump('9.8')
                bump_version.bump('9.8.8-beta.2')
                self.assertEqual(set(bump_version.versions().values()), {'9.8.8-beta.2'})
                readme = (copy / 'docs/README.md').read_text('utf-8')
                self.assertIn('**Main/Stable** · v9.8.7\n', readme, 'a beta leaves the stable line alone')
                self.assertIn('**Dev** · v9.8.8-beta.2\n', readme)
                bump_version.bump('9.8.8-RC.1')
                self.assertEqual(set(bump_version.versions().values()), {'9.8.8-RC.1'})
                bump_version.bump('9.8.7')
            branches = re.compile(r'^(\*\*(?:Main/Stable|Dev)\*\* · v).*$', re.MULTILINE)
            for path in files:
                # Putting the old version back where the bump wrote restores the file exactly (the
                # README's two branch lines aside: each names its own branch's version).
                after = (copy / path).read_text('utf-8').replace('9.8.7', __version__)
                before = (ROOT / path).read_text('utf-8')
                if path == 'docs/README.md':
                    after, before = branches.sub(r'\1', after), branches.sub(r'\1', before)
                self.assertEqual(after, before, path + ': only the version changes')


if __name__ == '__main__':
    unittest.main()
