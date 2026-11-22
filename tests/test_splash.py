import struct
import tempfile
import unittest
import zlib
from pathlib import Path

from framework import splash


def png_header(width=2048, height=2048, color=6):
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    channels = 3 if color == 2 else 4
    scanline = b'\0' + b'\0' * (width * channels)
    return (b'\x89PNG\r\n\x1a\n' +
            chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, color, 0, 0, 0)) +
            chunk(b'IDAT', zlib.compress(scanline * height)) + chunk(b'IEND', b''))


class SplashTest(unittest.TestCase):
    def test_folder_images_and_safe_restore(self):
        with tempfile.TemporaryDirectory() as directory:
            home = Path(directory)
            images = home / 'Documents/FrameWork/Splash_Images'
            images.mkdir(parents=True)
            chosen = images / 'moon.png'
            chosen.write_bytes(png_header())
            (images / 'wrong.png').write_bytes(png_header(1024, 1024))
            self.assertEqual([item['name'] for item in splash.image_list(home=home)], ['Moon'])
            # A name's own capitals are kept.
            (images / 'FrameWork_HEV-Logo.png').write_bytes(png_header())
            self.assertEqual([item['name'] for item in splash.image_list(home=home)], ['FrameWork HEV Logo', 'Moon'])
            (images / 'FrameWork_HEV-Logo.png').unlink()
            with self.assertRaises(ValueError):
                splash.set_image('logo', str(images / 'wrong.png'), home=home)
            with self.assertRaises(ValueError):
                splash.set_image('logo', str(home / 'other.png'), home=home)
            target = home / '.config/steamos/boot-images/logo.png'
            target.parent.mkdir(parents=True)
            target.write_bytes(b'old user logo')
            result = splash.set_image('logo', str(chosen), home=home)
            self.assertTrue(result['slots']['logo']['managed'])
            self.assertEqual(target.read_bytes(), chosen.read_bytes())
            splash.restore_image('logo', home=home)
            self.assertEqual(target.read_bytes(), b'old user logo')

    def test_external_change_is_preserved(self):
        with tempfile.TemporaryDirectory() as directory:
            home = Path(directory)
            images = home / 'Documents/FrameWork/Splash_Images'
            images.mkdir(parents=True)
            chosen = images / 'image.png'
            chosen.write_bytes(png_header())
            splash.set_image('background', str(chosen), home=home)
            target = home / '.config/steamos/boot-images/bg.png'
            target.write_bytes(b'external change')
            with self.assertRaises(ValueError):
                splash.restore_image('background', home=home)
            with self.assertRaises(ValueError):
                splash.set_image('background', str(chosen), home=home)
            self.assertEqual(target.read_bytes(), b'external change')

    def test_new_images_appear_without_reboot_and_corrupt_files_are_excluded(self):
        with tempfile.TemporaryDirectory() as directory:
            home = Path(directory)
            folder = home / 'Documents/FrameWork/Splash_Images'
            folder.mkdir(parents=True)
            self.assertEqual(splash.status(home=home)['images'], [])
            (folder / 'new.png').write_bytes(png_header())
            (folder / 'truncated.png').write_bytes(png_header()[:33])
            (folder / 'bad-crc.png').write_bytes(png_header()[:-1] + b'X')
            self.assertEqual([item['name'] for item in splash.status(home=home)['images']], ['New'])
            result = splash.set_image('background', str(folder / 'new.png'), home=home)
            self.assertTrue(result['slots']['background']['managed'])
            splash.restore_image('background', home=home)
