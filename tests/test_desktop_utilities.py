"""Desktop transfer folders stay bounded and diagnostic archives omit credentials."""
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from framework.config import default, validate
from framework.desktop_utilities import (DEFAULT_TRANSFER_FOLDER, browser_directory, create_directory,
                                         delete_entries, list_files, list_path, transfer_folder, validate_pc_folder,
                                         writable_path)


class DesktopUtilitiesTests(unittest.TestCase):
    def test_files_pane_browses_anywhere_and_writes_only_under_home(self):
        with tempfile.TemporaryDirectory() as home, tempfile.TemporaryDirectory() as elsewhere:
            with patch('pathlib.Path.home', return_value=Path(home)):
                (Path(home) / 'Documents').mkdir()
                (Path(elsewhere) / 'notes.txt').write_text('hi')
                shown = list_path('~/Documents')
                self.assertEqual((shown['path'], shown['writable']), (str((Path(home) / 'Documents').resolve()), True))
                outside = list_path(elsewhere)
                self.assertEqual(([f['name'] for f in outside['files']], outside['writable']), (['notes.txt'], False))
                self.assertEqual(Path(list_path('~')['path']), Path(home).resolve())
                for raw in ('Documents', '~/../x', '/nope/missing', '', 'a\nb'):
                    with self.subTest(raw=raw), self.assertRaises(ValueError):
                        list_path(raw)
                self.assertEqual(writable_path('~/Documents'), (Path(home) / 'Documents').resolve())
                with self.assertRaises(ValueError):
                    writable_path(elsewhere)

    def test_transfer_folder_and_file_list(self):
        with tempfile.TemporaryDirectory() as home:
            with patch('pathlib.Path.home', return_value=Path(home)):
                folder = transfer_folder(DEFAULT_TRANSFER_FOLDER, create=True)
                (folder / 'clip.zip').write_bytes(b'zip')
                (folder / 'boot.webm').write_bytes(b'webm')
                (folder / 'empty').touch()
                (folder / 'external').symlink_to('/etc/passwd')
                names = {item['name'] for item in list_files(DEFAULT_TRANSFER_FOLDER)['files']}
                self.assertEqual(names, {'clip.zip', 'boot.webm', 'empty'})
                (folder / 'subfolder').mkdir()
                (folder / 'subfolder' / 'inside.txt').write_text('hello')
                (folder / 'external-dir').symlink_to(Path(home))
                self.assertEqual(list_files(DEFAULT_TRANSFER_FOLDER)['directories'], [{'name': 'subfolder'}])
                self.assertEqual([item['name'] for item in list_files(DEFAULT_TRANSFER_FOLDER, 'subfolder')['files']],
                                 ['inside.txt'])
                for relative in ('../escape', '/etc', 'subfolder/../escape', 'external-dir'):
                    with self.subTest(relative=relative), self.assertRaises(ValueError):
                        list_files(DEFAULT_TRANSFER_FOLDER, relative)
                with self.assertRaises(ValueError):
                    transfer_folder('~/Documents/../escape', create=True)
                with self.assertRaises(ValueError):
                    transfer_folder('/tmp/escape', create=True)

    def test_transfer_folder_is_validated_in_frame_layout(self):
        config = default()
        validate(config)
        config['modules']['customization']['transfer_folder'] = '~/Documents/Transfers'
        validate(config)
        config['modules']['customization']['transfer_folder'] = '~/../etc'
        with self.assertRaises(ValueError):
            validate(config)

    def test_pc_folder_can_be_set_on_either_device(self):
        self.assertEqual(validate_pc_folder('/mnt/Data/FrameWork_Transfer'), '/mnt/Data/FrameWork_Transfer')
        self.assertEqual(validate_pc_folder('~/Documents/FrameWork_Transfer'), '~/Documents/FrameWork_Transfer')
        for path in ('relative/path', '/tmp/../etc', '~/bad//folder'):
            with self.subTest(path=path), self.assertRaises(ValueError):
                validate_pc_folder(path)
        config = default()
        config['modules']['customization']['pc_transfer_folder'] = '/mnt/Data/FrameWork_Transfer'
        validate(config)

    def test_browser_create_and_confirmed_delete_targets_stay_in_root(self):
        with tempfile.TemporaryDirectory() as home:
            root = Path(home) / 'transfer'
            root.mkdir()
            create_directory(root, '', 'new folder')
            (root / 'new folder' / 'sample.zip').write_bytes(b'zip')
            outside = Path(home) / 'outside.txt'
            outside.write_text('keep')
            (root / 'new folder' / 'outside-link').symlink_to(outside)
            self.assertEqual(browser_directory(root, 'new folder'), root / 'new folder')
            with self.assertRaises(ValueError):
                create_directory(root, '', '../outside')
            with self.assertRaises(ValueError):
                delete_entries(root, '', ['../outside'])
            (root / 'link').symlink_to(Path(home))
            with self.assertRaises(ValueError):
                delete_entries(root, '', ['link'])
            delete_entries(root, '', ['new folder'])
            self.assertFalse((root / 'new folder').exists())
            self.assertEqual(outside.read_text(), 'keep')


if __name__ == '__main__':
    unittest.main()
