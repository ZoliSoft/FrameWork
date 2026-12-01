"""The headset keyboard's text for a PC monitor becomes typed text and key presses."""
import sys
import unittest
from pathlib import Path

from framework.desktop_keys import decode

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'pc'))
import framework_pc  # noqa: E402


class DesktopKeysTests(unittest.TestCase):
    def test_plain_text_and_steams_control_characters(self):
        self.assertEqual(decode('hi'), [{'text': 'hi'}])
        self.assertEqual(decode('a\bb\n'), [{'text': 'a'}, {'key': 'Backspace'}, {'text': 'b'}, {'key': 'Enter'}])
        self.assertEqual(decode('\t'), [{'key': 'Tab'}])

    def test_steams_arrow_sequences_are_arrow_keys_not_typed_text(self):
        self.assertEqual(decode('\x1b[D'), [{'key': 'Left'}])
        self.assertEqual(decode('\x1b[A\x1b[B\x1b[C'), [{'key': 'Up'}, {'key': 'Down'}, {'key': 'Right'}])

    def test_function_and_navigation_keys_with_modifiers(self):
        self.assertEqual(decode('\x1bOP'), [{'key': 'F1'}])
        self.assertEqual(decode('\x1b[24~'), [{'key': 'F12'}])
        self.assertEqual(decode('\x1b[1;5P'), [{'key': 'F1', 'mods': ['ctrl']}])
        self.assertEqual(decode('\x1b[3;3~'), [{'key': 'Delete', 'mods': ['alt']}])
        self.assertEqual(decode('\x1b[1;2H'), [{'key': 'Home', 'mods': ['shift']}])
        self.assertEqual(decode('\x1b[6~'), [{'key': 'PageDown'}])
        self.assertEqual(decode('\x1b[Z'), [{'key': 'Tab', 'mods': ['shift']}])

    def test_chords_numpad_and_lone_modifiers(self):
        self.assertEqual(decode('\x1b[99;5u'), [{'key': 'c', 'mods': ['ctrl']}])
        self.assertEqual(decode('\x1b[116;13u'), [{'key': 't', 'mods': ['ctrl', 'super']}])
        self.assertEqual(decode('\x1b[57405u'), [{'key': 'KP_6'}])
        self.assertEqual(decode('\x1b[57361u'), [{'key': 'PrintScreen'}])
        self.assertEqual(decode('\x1b[0;9u'), [{'key': '', 'mods': ['super']}])
        self.assertEqual(decode('\x1b[97u'), [{'text': 'a'}])

    def test_escape_alt_and_ctrl_letters(self):
        self.assertEqual(decode('\x1b'), [{'key': 'Escape'}])
        self.assertEqual(decode('\x1bx'), [{'key': 'x', 'mods': ['alt']}])
        self.assertEqual(decode('\x03'), [{'key': 'c', 'mods': ['ctrl']}])

    def test_every_decoded_request_is_one_the_pc_accepts(self):
        samples = ['hi', '\x1b[D', '\x1bOP', '\x1b[24;15~', '\x1b[99;5u', '\x1b[57414u', '\x1b[0;9u', '\x1b', '\x03',
                   '\x1b[57363u', '\x1b[2~']
        for sample in samples:
            for request in decode(sample):
                self.assertEqual(framework_pc.valid_desktop_key(request), request, sample)

    def test_the_pc_refuses_unknown_keys_and_modifiers(self):
        for bad in ({}, {'key': 'Hyper'}, {'key': 'a', 'mods': ['meta']}, {'text': ''}, {'text': 'a', 'mods': ['ctrl']},
                    {'key': 'a', 'text': 'b'}, {'key': ''}):
            with self.assertRaises(ValueError, msg=bad):
                framework_pc.valid_desktop_key(bad)


if __name__ == '__main__':
    unittest.main()
