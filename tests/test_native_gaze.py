"""The Visor's gaze helper (native/framework_gaze.cpp): it builds, and the part of IVRInput_011 it
declares by hand (the Frame's SDK headers are older) matches OpenVR's own, call for call."""
import os
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HEADERS = Path(os.environ.get('FRAMEWORK_OPENVR_HEADERS', '/tmp/framework-openvr-sdk'))
SOURCE = ROOT / 'native/framework_gaze.cpp'


def methods(text):
    return [re.search(r'(\w+)\s*\(', m).group(1) for m in re.findall(r'virtual\s+(.+?)=\s*0;', text, re.S)]


class GazeHelperSourceTest(unittest.TestCase):
    def test_manifest(self):
        import json
        manifest = json.loads((ROOT / 'native/gaze/actions.json').read_text())
        self.assertEqual([a['type'] for a in manifest['actions']], ['eyetracking'], 'eye tracking only: no buttons')
        for binding in manifest['default_bindings']:
            bound = json.loads((ROOT / 'native/gaze' / binding['binding_url']).read_text())
            self.assertEqual(bound['controller_type'], binding['controller_type'])
            self.assertEqual(set(bound['bindings']['/actions/visor']), {'eyetracking'})
            # Where the Frame's driver puts its eye tracking (as "/eyetracking" on the headset);
            # OpenXR's /user/eyes_ext/input/gaze_ext binds nothing (seen on the Frame, 2026-11-22).
            self.assertEqual([b['path'] for b in bound['bindings']['/actions/visor']['eyetracking']],
                             ['/user/head/eyetracking'])

    def test_resting_keeps_the_connection(self):
        # A client leaving SteamVR wakes the headset from standby: stopping the helper whenever the
        # headset rested woke it again within a second, every few seconds (seen on the Frame,
        # 2026-11-22). Resting, it is told to rest and stays connected; it stops only when not wanted.
        overlay = (ROOT / 'native/frame_overlay.cpp').read_text()
        sync = overlay[overlay.index('const auto syncGaze'):]
        sync = sync[:sync.index('\n  };')]
        resting = sync[sync.index('if (gazeResting)'):]
        resting = resting[:resting.index('return;')]
        self.assertIn('gaze.write("rest\\n")', resting)
        self.assertNotIn('closeWriteChannel', resting)
        self.assertNotIn('kill', resting)
        self.assertIn('gaze.write("wake\\n")', sync)
        helper = SOURCE.read_text()
        loop = helper[helper.index('for (;;)'):]
        self.assertIn('line == "rest"', loop)
        # Resting, it reads nothing (no input update) and checks in once a second.
        self.assertLess(loop.index('if (resting)'), loop.index('UpdateActionState'))
        self.assertIn('resting ? 1000 : 33', loop)

    def test_visor_panel_takes_the_thumbstick(self):
        # The Visor's Panel and Command Bar scroll with the thumbstick while the laser is on them:
        # SteamVR sends scroll events only to overlays that ask, and the page turns them into wheels.
        visor = (ROOT / 'native/overlay/visor.hpp').read_text()
        ask = visor[visor.index('for (vr::VROverlayHandle_t h : {panelView, barSurface})'):]
        self.assertIn('VROverlayFlags_SendVRSmoothScrollEvents, true', ask[:ask.index('\n    }')])
        overlay = (ROOT / 'native/frame_overlay.cpp').read_text()
        page = overlay[overlay.index('if(visor.draggingNow())visor.released(visor.panelBody);'):]
        self.assertIn('case vr::VREvent_ScrollSmooth: wheel+=', page[:600])

    @unittest.skipUnless((HEADERS / 'openvr.h').is_file(), 'OpenVR headers not found')
    def test_interface_matches_openvr(self):
        header = (HEADERS / 'openvr.h').read_text()
        self.assertIn('"IVRInput_011"', header, 'these headers are the ones with eye tracking')
        start = header.index('class IVRInput\n') if 'class IVRInput\n' in header else header.index('class IVRInput\r\n')
        theirs = methods(header[start:header.index('};', start)])
        source = SOURCE.read_text()
        start = source.index('class IVRInput011')
        ours = methods(source[start:source.index('};', start)])
        self.assertEqual(ours[-1], 'GetEyeTrackingDataRelativeToNow')
        self.assertEqual(ours, theirs[:len(ours)], 'the same calls in the same order')

    @unittest.skipUnless((HEADERS / 'openvr.h').is_file(), 'OpenVR headers not found')
    def test_builds_and_data_matches(self):
        with tempfile.TemporaryDirectory(prefix='framework-gaze-') as work:
            check = Path(work) / 'check.cpp'
            check.write_text('#define main framework_gaze_main\n#include "%s"\n#undef main\n'
                             'static_assert(sizeof(EyeTrackingData) == sizeof(vr::VREyeTrackingData_t), "size");\n'
                             'static_assert(offsetof(EyeTrackingData, vGazeTarget) == '
                             'offsetof(vr::VREyeTrackingData_t, vGazeTarget), "layout");\n'
                             'int main() { return 0; }\n' % SOURCE)
            subprocess.run(['g++', '-std=c++17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function',
                            '-I' + str(HEADERS), '-fsyntax-only', str(check)], check=True)
            # Built as install.sh builds it (-O2), its calls stay calls: an interface the compiler
            # thinks nothing implements (one in an anonymous namespace) becomes a pure-virtual abort.
            built = Path(work) / 'gaze.o'
            subprocess.run(['g++', '-std=c++17', '-O2', '-Wall', '-Wextra', '-Werror', '-I' + str(HEADERS), '-c',
                            str(SOURCE), '-o', str(built)], check=True)
            symbols = subprocess.run(['nm', str(built)], capture_output=True, text=True, check=True).stdout
            self.assertNotIn('__cxa_pure_virtual', symbols)


if __name__ == '__main__':
    unittest.main()
