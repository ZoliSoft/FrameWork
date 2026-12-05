"""Controls' native side: the gesture detectors (built and run on the host) and the helper's
promises about the aux button."""
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HELPER = (ROOT / 'native' / 'framework_input.cpp').read_text()


@unittest.skipUnless(shutil.which('g++'), 'needs g++')
class GestureDetectorTest(unittest.TestCase):
    def test_detectors_and_recordings(self):
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / 'gesture_test'
            subprocess.run(['g++', '-std=c++17', '-O2', '-Wall', '-Werror', str(ROOT / 'tests' / 'gesture_test.cpp'),
                            '-o', str(binary)], check=True, capture_output=True)
            result = subprocess.run([str(binary), str(ROOT / 'tests' / 'data' / 'knocks')],
                                    capture_output=True, text=True, timeout=120)
        self.assertEqual(result.returncode, 0, result.stdout[-3000:])
        self.assertIn('all passed', result.stdout)


class AuxButtonPromiseTest(unittest.TestCase):
    def test_never_grabs_the_device(self):
        # Volume-up shares gpio-keys: grabbing it would take volume away from SteamVR.
        self.assertNotIn('EVIOCGRAB', HELPER)

    def test_every_exit_gives_the_button_back(self):
        self.assertIn('std::atexit(restoreKeymap)', HELPER)
        self.assertRegex(HELPER, r'SA_RESETHAND \| SA_NODEFER')
        for signal in ('SIGSEGV', 'SIGABRT', 'SIGBUS'):
            self.assertIn(signal, HELPER)
        main = HELPER[HELPER.index('int main('):]
        self.assertIn('helper.aux.own(false);', main)
        self.assertIn('restoreKeymap();', main)
        self.assertIn('--restore-aux', main)

    def test_restoring_never_takes_the_button_from_frame_aux_shortcuts(self):
        restore = HELPER[HELPER.index('int restoreOnly()'):]
        self.assertTrue(restore.split('\n', 2)[1].strip().startswith('if (otherAuxApp())'))
        update = HELPER[HELPER.index('void updateAux()'):]
        self.assertIn('conflict) return;', update.split('\n', 2)[1])
        self.assertIn('gOwned &&', HELPER[HELPER.index('void restoreKeymap()'):][:200])
        # Seen on the Frame (2026-11-15): exiting while Frame Aux Shortcuts ran gave its mapping
        # back to SteamVR. Giving back is only for a mapping FrameWork owns.
        own = HELPER[HELPER.index('bool own(bool want)'):HELPER.index('bool pressOriginal(')]
        self.assertLess(own.index('if (!want && !gOwned) return true;'), own.index('swapKeycode'))

    def test_protocol_has_its_own_descriptor(self):
        self.assertIn('gOut = ::fdopen(protocol', HELPER)
        # Plain prints only in --restore-aux, which runs without the protocol.
        start, end = HELPER.index('int restoreOnly()'), HELPER.index('int main(')
        self.assertNotRegex(HELPER[:start] + HELPER[end:], r'(?<![a-z])printf\(')

    def test_poses_are_read_only_while_worn_and_wanted(self):
        loop = HELPER[HELPER.index('void loop() {'):HELPER.index('class Helper {')]
        self.assertIn('((knocks && controllers > 0) || taps || fast) && worn', loop)
        self.assertIn('vr::k_EDeviceActivityLevel_UserInteraction_Timeout', loop)
        self.assertIn('vr::TrackingUniverseRawAndUncalibrated', loop)
        self.assertIn('!poses[index[k]].bPoseIsValid', loop)
        # Raw poses, and standing ones only when a controller's raw pose comes back empty.
        self.assertEqual(len(re.findall(r'GetDeviceToAbsoluteTrackingPose', loop)), 2)
        self.assertIn('if (empty) {', loop)


if __name__ == '__main__':
    unittest.main()
