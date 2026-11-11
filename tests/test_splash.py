import struct
import tempfile
import unittest
from pathlib import Path

from framework import splash


def png_header(width=2048, height=2048, color=6):
    return (b'\x89PNG\r\n\x1a\n' + struct.pack('>I', 13) + b'IHDR' +
            struct.pack('>IIBBBBB', width, height, 8, color, 0, 0, 0) + b'\0\0\0\0')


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
