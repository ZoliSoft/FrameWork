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


if __name__ == '__main__':
    unittest.main()
