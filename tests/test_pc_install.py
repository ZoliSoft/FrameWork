"""The guided PC update stages files before asking for a restart."""
import os
import subprocess
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


class PCInstallTests(unittest.TestCase):
    def test_deferred_update_does_not_restart_running_services(self):
        with tempfile.TemporaryDirectory() as folder:
            base = Path(folder)
            fake_bin = base / 'bin'
            fake_bin.mkdir()
            log = base / 'systemctl.log'
            systemctl = fake_bin / 'systemctl'
            systemctl.write_text('#!/bin/sh\nprintf "%s\\n" "$*" >> "$FRAMEWORK_TEST_SYSTEMCTL_LOG"\n'
                                 'if [ "$*" = "is-active --quiet ufw" ]; then exit 1; fi\n')
            systemctl.chmod(0o755)
            env = os.environ.copy()
            env.update({'HOME': str(base), 'XDG_DATA_HOME': str(base / 'data'),
                        'XDG_CONFIG_HOME': str(base / 'config'),
                        'FRAMEWORK_PC_DEFER_RESTART': '1',
                        'FRAMEWORK_PC_BUILD_SCREENS': '0',
                        'FRAMEWORK_TEST_SYSTEMCTL_LOG': str(log),
                        'PATH': str(fake_bin) + os.pathsep + env.get('PATH', '')})
            completed = subprocess.run(['bash', str(ROOT / 'pc/install-pc.sh')],
                                       cwd=ROOT, env=env, text=True, capture_output=True,
                                       timeout=30, check=False)
            self.assertEqual(completed.returncode, 0, completed.stdout + completed.stderr)
            self.assertIn('Application Restart is required', completed.stdout)
            self.assertNotIn('restart', log.read_text())
            self.assertNotIn('stop', log.read_text())
            self.assertTrue((base / 'data/framework-pc/framework_gui.py').is_file())
            probe = base / 'data/framework-pc/screens_probe.py'
            self.assertEqual(probe.read_bytes(), (ROOT / 'pc/screens_probe.py').read_bytes())
            # The staged probe is independently runnable without connecting to a desktop.
            help_result = subprocess.run(['python3', str(probe), '--help'], env=env,
                                         text=True, capture_output=True, timeout=5)
            self.assertEqual(help_result.returncode, 0, help_result.stderr)
            self.assertIn('--json', help_result.stdout)
            ctl = base / 'data/framework-pc/screensctl.py'
            self.assertEqual(ctl.read_bytes(), (ROOT / 'pc/screensctl.py').read_bytes())
            self.assertEqual((base / 'data/framework-pc/screens_ui.py').read_bytes(),
                             (ROOT / 'pc/screens_ui.py').read_bytes())
            self.assertEqual((base / 'data/framework-pc/screen_docking.py').read_bytes(),
                             (ROOT / 'framework/screen_docking.py').read_bytes())
            self.assertFalse((base / 'config/framework-pc/screens.json').exists())
            self.assertFalse((base / 'data/framework-pc/native/framework_screens').exists())
            # The service runs `python3 -I`, which keeps the script's own folder off sys.path:
            # the staged companion must still import its sibling helpers (2026-11-17 crash loop).
            staged = base / 'data/framework-pc/framework_pc.py'
            loaded = subprocess.run(['python3', '-I', '-c', 'import runpy, sys; '
                                     'runpy.run_path(sys.argv[1], run_name="staged")', str(staged)],
                                    env=env, cwd=base, text=True, capture_output=True, timeout=30)
            self.assertEqual(loaded.returncode, 0, loaded.stderr)
            # The same for the GUI and its pc_gui package.
            gui = base / 'data/framework-pc/framework_gui.py'
            for part in (ROOT / 'pc/pc_gui').glob('*.py'):
                self.assertEqual((base / 'data/framework-pc/pc_gui' / part.name).read_bytes(), part.read_bytes())
            loaded = subprocess.run(['python3', '-I', '-c', 'import runpy, sys; '
                                     'runpy.run_path(sys.argv[1], run_name="staged")', str(gui)],
                                    env=env, cwd=base, text=True, capture_output=True, timeout=30)
            self.assertEqual(loaded.returncode, 0, loaded.stderr)


    def test_a_failed_update_restores_the_installed_version(self):
        with tempfile.TemporaryDirectory() as folder:
            base = Path(folder)
            fake_bin = base / 'bin'
            fake_bin.mkdir()
            systemctl = fake_bin / 'systemctl'
            # daemon-reload fails when asked to: a late step, after every file has been replaced.
            systemctl.write_text('#!/bin/sh\nif [ "$*" = "is-active --quiet ufw" ]; then exit 1; fi\n'
                                 'if [ "$2" = "daemon-reload" ] && [ -e "$FRAMEWORK_TEST_FAIL" ]; then exit 3; fi\n')
            systemctl.chmod(0o755)
            env = os.environ.copy()
            env.update({'HOME': str(base), 'XDG_DATA_HOME': str(base / 'data'),
                        'XDG_CONFIG_HOME': str(base / 'config'), 'FRAMEWORK_PC_DEFER_RESTART': '1',
                        'FRAMEWORK_PC_BUILD_SCREENS': '0', 'FRAMEWORK_TEST_FAIL': str(base / 'fail'),
                        'PATH': str(fake_bin) + os.pathsep + env.get('PATH', '')})
            install = lambda: subprocess.run(['bash', str(ROOT / 'pc/install-pc.sh')], cwd=ROOT, env=env,
                                             text=True, capture_output=True, timeout=30, check=False)
            first = install()
            self.assertEqual(first.returncode, 0, first.stdout + first.stderr)
            dest = base / 'data/framework-pc'
            unit = base / 'config/systemd/user/framework-pc-gui.service'
            launcher = base / 'data/applications/org.framework.PCCompanion.desktop'
            # The version "running now": marked so a restore is recognisable.
            (dest / 'framework_gui.py').write_text('# installed version\n')
            (dest / 'pc_gui/old_part.py').write_text('# a part only the installed version has\n')
            unit.write_text('[Unit]\n# installed unit\n')
            launcher.write_text('[Desktop Entry]\n# installed launcher\n')
            (base / 'fail').touch()
            failed = install()
            self.assertNotEqual(failed.returncode, 0)
            self.assertIn('restoring the version that was installed', failed.stderr)
            self.assertEqual((dest / 'framework_gui.py').read_text(), '# installed version\n')
            self.assertTrue((dest / 'pc_gui/old_part.py').is_file())
            self.assertEqual(unit.read_text(), '[Unit]\n# installed unit\n')
            self.assertEqual(launcher.read_text(), '[Desktop Entry]\n# installed launcher\n')
            # A successful install keeps the version it replaced as framework-pc.previous.
            (base / 'fail').unlink()
            done = install()
            self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
            self.assertEqual((dest / 'framework_gui.py').read_bytes(), (ROOT / 'pc/framework_gui.py').read_bytes())
            self.assertFalse((dest / 'pc_gui/old_part.py').exists())
            self.assertEqual((base / 'data/framework-pc.previous/files/framework_gui.py').read_text(),
                             '# installed version\n')

if __name__ == '__main__':
    unittest.main()
