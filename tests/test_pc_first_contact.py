"""The first connection reads a key for confirmation before saving it."""
import subprocess
import sys
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'pc'))
from pc_gui import first_contact  # noqa: E402


class HostKeyTests(unittest.TestCase):
    host = 'steamos@frame'
    where = {'hostname': 'frame.local', 'port': 22}

    def test_windows_reads_the_key_before_authentication(self):
        def probe(args, *, cwd, timeout):
            self.assertEqual(args[0], 'ssh')
            self.assertIn(self.host, args)
            self.assertIn('PreferredAuthentications=none', args)
            self.assertIn('GlobalKnownHostsFile=none', args)
            self.assertIn('UserKnownHostsFile=known_hosts', args)
            (Path(cwd) / 'known_hosts').write_bytes(b'frame.local ssh-ed25519 YWJjZA==\r\n')
            self.probe_dir = Path(cwd)
            return subprocess.CompletedProcess(args, 255, b'', b'Permission denied (publickey).')

        with patch.object(first_contact.hostos, 'WINDOWS', True), patch.object(first_contact, '_run', probe):
            self.assertEqual(first_contact.host_key(self.host, self.where), 'YWJjZA==')
        self.assertFalse(self.probe_dir.exists())

    def test_linux_reads_the_scan_result(self):
        scan = subprocess.CompletedProcess('ssh-keyscan', 0, b'frame.local ssh-ed25519 YWJjZA==\n', b'')
        with patch.object(first_contact.hostos, 'WINDOWS', False), patch.object(first_contact, '_run', return_value=scan) as run:
            self.assertEqual(first_contact.host_key(self.host, self.where), 'YWJjZA==')
        self.assertEqual(run.call_args.args[0], ['ssh-keyscan', '-T', '5', '-t', 'ed25519', '-p', '22', 'frame.local'])

    def test_host_key_failure_reports_the_connection_error(self):
        errors = b'# frame.local:22 SSH-2.0-OpenSSH\nssh: connect to host frame.local port 22: Connection timed out\n'
        failed = subprocess.CompletedProcess('ssh', 255, b'', errors)
        with patch.object(first_contact.hostos, 'WINDOWS', True), patch.object(first_contact, '_run', return_value=failed):
            with self.assertRaisesRegex(first_contact.ContactError, 'SSH identity.*Connection timed out'):
                first_contact.host_key(self.host, self.where)
