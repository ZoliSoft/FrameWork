"""The Windows Monitors helper against a fake OpenVR runtime, on a real Windows desktop (CI).

    python tests/windows/screens_smoke.py NATIVE_DIR

NATIVE_DIR holds framework_screens.exe as tools/build_windows.py builds it (--screens). A copy runs
with tests/windows/screens_fake_openvr.cpp in place of openvr_api.dll, so nothing reaches SteamVR.
It checks the helper starts only for SteamVR, answers screensctl over its named pipe, duplicates
the desktop into shareable Direct3D 11 textures, offers the display's resolutions, and quits
the way SteamVR asks (acknowledged, then shut down), and that --detach-virtual runs.
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / 'pc'), str(ROOT / 'tools')]
import build_windows  # noqa: E402

HEADER = ROOT / 'pc/native/openvr/openvr.h'
SLOTS = (('systemTable', 'IVRSystem', 'PollNextEvent', 'poll'),
         ('systemTable', 'IVRSystem', 'AcknowledgeQuit_Exiting', 'ack'),
         ('systemTable', 'IVRSystem', 'GetFloatTrackedDeviceProperty', 'refresh'),
         ('systemTable', 'IVRSystem', 'GetDeviceToAbsoluteTrackingPose', 'devicePoses'),
         ('systemTable', 'IVRSystem', 'GetRawZeroPoseToStandingAbsoluteTrackingPose', 'rawZero'),
         ('systemTable', 'IVRSystem', 'GetUint64TrackedDeviceProperty', 'universe'),
         ('systemTable', 'IVRSystem', 'GetDXGIOutputInfo', 'outputInfo'),
         ('overlayTable', 'IVROverlay', 'CreateOverlay', 'create'),
         ('overlayTable', 'IVROverlay', 'DestroyOverlay', 'destroy'),
         ('overlayTable', 'IVROverlay', 'ShowOverlay', 'show'),
         ('overlayTable', 'IVROverlay', 'HideOverlay', 'hide'),
         ('overlayTable', 'IVROverlay', 'IsOverlayVisible', 'isVisible'),
         ('overlayTable', 'IVROverlay', 'SetOverlayRaw', 'raw'),
         ('overlayTable', 'IVROverlay', 'SetOverlayTexture', 'texture'),
         ('settingsTable', 'IVRSettings', 'GetBool', 'getSetting'),
         ('settingsTable', 'IVRSettings', 'SetBool', 'setSetting'),
         ('settingsTable', 'IVRSettings', 'GetFloat', 'getFloat'))


def say(text):
    print('screens_smoke: ' + text, flush=True)


def slot(header, interface, method):
    """A method's vtable slot: its place among the interface's virtual methods (none overloaded)."""
    text = header.split('class ' + interface, 1)[1].split('static const char', 1)[0]
    text = re.sub(r'/\*.*?\*/|//[^\n]*', '', text, flags=re.S)
    return re.findall(r'virtual\s+[^;]+?\b(\w+)\s*\(', text).index(method)


def build_fake(target, work):
    header = HEADER.read_text('utf-8')
    setup = '\n'.join(f'  {table}[{slot(header, interface, method)}] = reinterpret_cast<void *>({function});'
                      for table, interface, method, function in SLOTS)
    source = Path(work) / 'fake_openvr.cpp'
    source.write_text((ROOT / 'tests/windows/screens_fake_openvr.cpp').read_text('utf-8').replace('  SETUP', setup), 'utf-8')
    env = build_windows.msvc_environment()
    subprocess.run([build_windows.msvc_tool(env, 'cl'), '/nologo', '/std:c++17', '/EHsc', '/O1', '/MD', '/LD', '/utf-8',
                    '/DNOMINMAX', '/DWIN32_LEAN_AND_MEAN', '/I' + str(HEADER.parent), str(source), '/Fe' + str(target),
                    '/link', 'user32.lib'], check=True, cwd=work, env=env)


def wait(what, check, timeout, process=None):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        value = check()
        if value:
            return value
        if process and process.poll() is not None:
            raise SystemExit(f'screens_smoke: the helper exited ({process.returncode}) waiting for {what}')
        time.sleep(0.2)
    raise SystemExit(f'screens_smoke: timed out waiting for {what}')


def main(native):
    native = Path(native).resolve()
    with tempfile.TemporaryDirectory(prefix='framework-screens-smoke-') as folder:
        base = Path(folder)
        helper_dir = base / 'native'
        shutil.copytree(native, helper_dir)
        shutil.copyfile(ROOT / 'native/framework.svg', base / 'framework-template.svg')  # as the app folder has it
        build_fake(helper_dir / 'openvr_api.dll', base)
        log, quit_file = base / 'vr.log', base / 'quit'
        os.environ.update({'XDG_CONFIG_HOME': str(base / 'config'), 'FRAMEWORK_TEST_VR_LOG': str(log),
                           'FRAMEWORK_TEST_VR_QUIT': str(quit_file)})
        import screensctl
        lines = lambda: log.read_text().splitlines() if log.exists() else []  # noqa: E731
        exe = helper_dir / 'framework_screens.exe'

        screensctl.configure('enable')
        say('saved settings: ' + json.dumps(screensctl.read_config()))
        # Enabled, but started by anything but SteamVR: it never connects to OpenVR.
        done = subprocess.run([str(exe)], capture_output=True, text=True, timeout=20)
        say(f'manual launch: exit {done.returncode}')
        if done.returncode != 2 or 'init' in lines():
            raise SystemExit('screens_smoke: a manual launch connected to OpenVR')
        process = subprocess.Popen([str(exe), '--steamvr'], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        try:
            report = wait('the control pipe', lambda: (lambda r: r if r.get('connected') else None)(screensctl.status()),
                          30, process)
            say('connected: ' + json.dumps({key: report.get(key) for key in ('platform', 'capture', 'helper_revision',
                                                                         'phase', 'error')}))
            assert report['platform'] == 'windows' and report['capture'] == 'dxgi-duplication', report

            def capturing():
                current = screensctl.status()
                screens = current.get('screens', [])
                return current if screens and all(s.get('phase') == 'capturing' and s.get('frame_ready') for s in screens) \
                    else None
            try:
                report = wait('desktop duplication', capturing, 40, process)
            finally:
                last = screensctl.status()
                say('monitors: ' + json.dumps([{key: s.get(key) for key in (
                    'id', 'kind', 'phase', 'error', 'width', 'height', 'texture', 'display_name', 'source_fps')}
                    for s in last.get('screens', [])]))
                say('capture sources: ' + json.dumps(last.get('capture_sources')))
            for screen in report['screens']:
                assert screen['texture'] == 'd3d11' and screen['kind'] == 'physical', screen
            assert report['input']['desktop_control'] and report['input']['desktop_keyboard'], report['input']
            textures = wait('an overlay texture', lambda: [line for line in lines() if line.startswith('texture-')], 20,
                            process)
            say('textures: ' + ', '.join(textures))
            first = report['screens'][0]
            size = f"{first['width']}x{first['height']}"
            if not any(line.endswith('-' + size) for line in textures):
                raise SystemExit(f'screens_smoke: no {size} texture for {first["id"]}')
            shown = screensctl.resolution_status(screensctl.status())['screens'][0]
            say(f"resolutions of {first['id']}: {[m['id'] for m in shown['resolution_modes']]}, now {shown['resolution_current']}")
            assert shown['resolution_current'] in [m['id'] for m in shown['resolution_modes']], shown
            pid = report['pid']
            screensctl.configure('pause')
            wait('pause', lambda: not screensctl.status().get('wanted'), 10, process)
            screensctl.configure('resume')
            wait('resume', capturing, 20, process)
            assert screensctl.status()['pid'] == pid, 'paused and resumed in the same process'

            # SteamVR quits: the helper acknowledges, releases its overlays and shuts OpenVR down.
            quit_file.touch()
            process.wait(timeout=15)
        finally:
            if process.poll() is None:
                process.kill()
            out, err = process.communicate(timeout=10)
            say(f'helper exit {process.returncode}; stderr: {err.strip()[-2000:]}')
        events = lines()
        say('fake runtime log: ' + ', '.join(line for line in events if not line.startswith('texture-')))
        if 'floor-reflections-disabled' not in events:
            raise SystemExit('screens_smoke: SteamVR floor reflections were not turned off before sharing')
        if process.returncode != 0 or events.count('init') != 1 or events[-1] != 'shutdown' or 'ack' not in events \
                or events.index('quit') > events.index('ack'):
            raise SystemExit('screens_smoke: the helper did not quit the way SteamVR asks')
        done = subprocess.run([str(exe), '--detach-virtual'], capture_output=True, text=True, timeout=30)
        if done.returncode != 0:
            raise SystemExit(f'screens_smoke: --detach-virtual failed ({done.returncode}): {done.stderr}')
    say('passed')
    return 0


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    sys.exit(main(sys.argv[1]))
