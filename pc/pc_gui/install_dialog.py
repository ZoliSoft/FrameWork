"""FrameInstallDialog: installing or updating FrameWork on the Frame from the PC."""
import shutil
import subprocess
import tempfile
import uuid
from PySide6.QtCore import QProcess, QProcessEnvironment, QTimer
from PySide6.QtWidgets import (QApplication, QCheckBox, QDialog, QHBoxLayout, QLabel, QPlainTextEdit,
                               QProgressBar, QPushButton, QVBoxLayout)
from pathlib import Path
from frame_install import (GITHUB_REPO, install_archive_name, installation_script, latest_release_tag,
                           preflight_script)
from . import common
from .common import INSTALL_BUNDLE, SSH_SHARED


class FrameInstallDialog(QDialog):
    """Guided, nonblocking install from the desktop's packaged Frame source."""
    def __init__(self, window, update_tag=None, targets=None):
        super().__init__(window)
        self.window = window
        self.update_tag = update_tag
        self.release_tag = update_tag
        self.targets = set(targets or ('frame',))
        if len(self.targets) != 1 or not self.targets <= {'frame', 'pc'}:
            raise ValueError('Choose one application to update')
        self.frame_target = 'frame' in self.targets
        self.pc_target = 'pc' in self.targets
        self.archive = install_archive_name(uuid.uuid4().hex)
        self.bundle = INSTALL_BUNDLE
        self.archive_uploaded = False
        self.workdir = None
        self.process = None
        self._last_process_output = b''
        self.install_phase = 'readiness'
        self.frame_installed = False
        self.ready = False
        self.setWindowTitle('FrameWork update' if update_tag else 'Install FrameWork on the Frame')
        self.setMinimumSize(620, 475)
        layout = QVBoxLayout(self)
        layout.setContentsMargins(22, 20, 22, 20)
        heading = QLabel('Update FrameWork' if update_tag else 'Frame installation', objectName='dialogHeading')
        layout.addWidget(heading)
        if self.frame_target:
            guidance_text = 'This release updates the Frame. Before installing: enable Developer Mode on the Frame; set the steamos user password, enable SSH, and authorize this PC’s SSH key. Keep the Frame desktop session and Steam dashboard open. The readiness check verifies SSH, the user session, required build files, and Steam UI access.'
        else:
            guidance_text = 'This release updates the PC companion. Download it, then install the PC update. The desktop window and tray will restart.'
        guidance = QLabel(guidance_text)
        guidance.setWordWrap(True)
        layout.addWidget(guidance)
        self.developer_mode = QCheckBox('Developer Mode is enabled on the Frame')
        self.developer_mode.toggled.connect(self._update_buttons)
        if self.frame_target:
            layout.addWidget(self.developer_mode)
        self.state = QLabel('Run the readiness check before installing.' if self.frame_target else
                            'Download the PC update to continue.', objectName='muted')
        self.state.setWordWrap(True)
        layout.addWidget(self.state)
        self.progress = QProgressBar()
        self.progress.setRange(0, 6 if self.frame_target else 3)
        self.progress.setValue(0)
        self.progress.setFormat('Step %v of %m')
        self.progress.setAccessibleName('Update progress')
        layout.addWidget(self.progress)
        self.log = QPlainTextEdit()
        self.log.setReadOnly(True)
        layout.addWidget(self.log, 1)
        buttons = QHBoxLayout()
        self.check_button = QPushButton('Check readiness' if self.frame_target else 'Download update')
        self.check_button.clicked.connect(self.check)
        buttons.addWidget(self.check_button)
        self.install_button = QPushButton('Install on Frame' if not update_tag else 'Update Frame')
        self.install_button.clicked.connect(self.install)
        self.install_button.setEnabled(False)
        if self.frame_target:
            buttons.addWidget(self.install_button)
        self.pc_update_button = QPushButton('Update PC companion')
        self.pc_update_button.clicked.connect(self.update_pc)
        self.pc_update_button.setVisible(False)
        buttons.addWidget(self.pc_update_button)
        self.restart_button = QPushButton('Restart Application')
        self.restart_button.clicked.connect(self.restart_application)
        self.restart_button.hide()
        buttons.addWidget(self.restart_button)
        buttons.addStretch()
        close = QPushButton('Close')
        close.clicked.connect(self.reject)
        buttons.addWidget(close)
        layout.addLayout(buttons)

    def _update_buttons(self):
        self.install_button.setEnabled(self.frame_target and self.ready and
                                       self.developer_mode.isChecked() and not self.process)

    def _run(self, program, args, callback, data=None, timeout=120000, env_vars=None):
        self.check_button.setEnabled(False)
        self.install_button.setEnabled(False)
        self.pc_update_button.setEnabled(False)
        process = QProcess(self)
        self.process = process
        process.setProgram(program)
        process.setArguments(args)
        if program == 'git' or env_vars:
            environment = QProcessEnvironment.systemEnvironment()
            if program == 'git':
                environment.insert('GIT_TERMINAL_PROMPT', '0')
            for key, value in (env_vars or {}).items():
                environment.insert(key, value)
            process.setProcessEnvironment(environment)
        if data is not None:
            process.started.connect(lambda: (process.write(data.encode('utf-8')), process.closeWriteChannel()))
        process.finished.connect(lambda code, _status: self._finished(process, code, callback))
        process.errorOccurred.connect(lambda _error: self._finished(process, -1, callback)
                                      if process.state() == QProcess.ProcessState.NotRunning else None)
        process.start()
        watchdog = QTimer(process)
        watchdog.setSingleShot(True)
        watchdog.timeout.connect(process.kill)
        watchdog.start(timeout)

    def _finished(self, process, code, callback):
        if process is not self.process:
            return
        self.process = None
        self._last_process_output = bytes(process.readAllStandardOutput())
        out = self._last_process_output.decode('utf-8', 'replace')
        err = bytes(process.readAllStandardError()).decode('utf-8', 'replace')
        message = (err if process.program() == 'git' and process.arguments()[:1] == ['ls-remote']
                   else out + '\n' + err).strip()
        if message:
            self.log.appendPlainText(message[-6000:])
        process.deleteLater()
        if code:
            self.ready = False
            if self.install_phase == 'pairing':
                self.state.setText('FrameWork installed, but PC pairing failed. Check SSH and retry pairing.')
                self.check_button.setText('Retry pairing')
            elif process.program() == 'git':
                self.state.setText('GitHub download failed. Check the connection and try again.')
            else:
                self.state.setText('Check failed. Resolve the issue above and check again. SSH must accept this PC’s key without a password prompt.')
            self.check_button.setEnabled(True)
            self._update_buttons()
            return
        callback()

    def _ssh(self, script, callback, timeout=120000):
        self._run('ssh', [*SSH_SHARED, '-o', 'BatchMode=yes', '-o', 'StrictHostKeyChecking=yes',
                          '-o', 'ConnectTimeout=5', self.window.frame_host, 'bash', '-s'],
                  callback, data=script, timeout=timeout)

    def check(self):
        if self.frame_installed:
            self._pair_companion()
            return
        self.ready = False
        self.progress.setValue(0)
        self.install_phase = 'readiness'
        self.log.clear()
        if not self.update_tag:
            self.release_tag = None
        if not self.frame_target:
            self.state.setText('Downloading the selected release…')
            self._prepare_bundle()
            return
        self.state.setText('Checking the Frame connection…')
        self.progress.setValue(1)
        self._ssh("set -e; test \"$(id -un)\" = steamos; test -S \"/run/user/$(id -u)/bus\"; echo 'SSH and Frame user session ready.'\n",
                  self._prepare_bundle, timeout=15000)

    def _prepare_bundle(self):
        if self.release_tag:
            self._clone_release()
            return
        self.state.setText('Finding the latest GitHub release…')
        self._run('git', ['ls-remote', '--tags', '--refs', GITHUB_REPO],
                  self._install_tag_checked, timeout=15000)

    def _install_tag_checked(self):
        try:
            tag = latest_release_tag(self._last_process_output)
        except ValueError as exc:
            self.state.setText(str(exc))
            self.check_button.setEnabled(True)
            return
        if not tag:
            self.state.setText('No numbered FrameWork release was found on GitHub.')
            self.check_button.setEnabled(True)
            return
        self.release_tag = tag
        self._clone_release()

    def _clone_release(self):
        common.STATE_DIR.mkdir(mode=0o700, parents=True, exist_ok=True)
        if self.workdir:
            shutil.rmtree(self.workdir, ignore_errors=True)
        self.workdir = Path(tempfile.mkdtemp(prefix='framework-update-', dir=common.STATE_DIR))
        self.state.setText('Downloading GitHub release ' + self.release_tag + '…')
        self.progress.setValue(2 if self.frame_target else 1)
        self._run('git', ['clone', '--quiet', '--depth', '1', '--branch', self.release_tag,
                          '--single-branch', GITHUB_REPO, str(self.workdir / 'source')],
                  self._pack_update if self.frame_target else self._pc_ready, timeout=120000)

    def _pack_update(self):
        self.bundle = self.workdir / 'frame-install.tar.gz'
        self.state.setText('Packaging the verified release source…')
        self.progress.setValue(3)
        self._run('tar', ['-czf', str(self.bundle), '-C', str(self.workdir / 'source'),
                          'framework', 'modules', 'native', 'tools', 'frameworkd.py', 'frameworkctl.py', 'install.sh'],
                  self._copy_bundle)

    def _copy_bundle(self):
        self.archive_uploaded = True
        self.state.setText('Copying FrameWork to the Frame…')
        self.progress.setValue(3)
        self._run('scp', ['-q', *SSH_SHARED, '-o', 'BatchMode=yes', '-o', 'StrictHostKeyChecking=yes',
                          '-o', 'ConnectTimeout=5', str(self.bundle),
                          self.window.frame_host + ':' + self.archive], self._remote_preflight)

    def _remote_preflight(self):
        self.state.setText('Checking Steam access and Frame dependencies…')
        self.progress.setValue(4)
        self._ssh(preflight_script(self.archive), self._ready)

    def _ready(self):
        self.ready = True
        self.state.setText('Frame readiness passed. Review the results, then install.')
        self.progress.setValue(4)
        self.check_button.setEnabled(True)
        self._update_buttons()

    def _pc_ready(self):
        self.state.setText('PC companion update downloaded. Select Update PC companion to install it.')
        self.progress.setValue(1)
        self.check_button.setEnabled(True)
        self.pc_update_button.setVisible(True)
        self.pc_update_button.setEnabled(True)

    def install(self):
        if not (self.ready and self.developer_mode.isChecked()):
            return
        self.state.setText('Installing FrameWork on the Frame…')
        self.progress.setValue(5)
        self.install_phase = 'install'
        self.ready = False
        self._ssh(installation_script(self.archive), self._installed, timeout=300000)

    def _installed(self):
        self.archive_uploaded = False
        self.frame_installed = True
        self.window.refresh_theme()
        self.window.refresh_status()
        if self.release_tag:
            self.window.latest_release = self.release_tag
            self.window._update_installed_target('frame', self.release_tag)
        self._pair_companion()

    def _pair_companion(self):
        if not (common.STATE_DIR / 'pairing.json').is_file():
            self.state.setText('FrameWork installed, but PC pairing data is missing. Reinstall the PC companion.')
            self.check_button.setEnabled(True)
            return
        self.install_phase = 'pairing'
        self.state.setText('FrameWork installed. Pairing the PC companion…')
        self.progress.setValue(5)
        self._run('ssh', [*SSH_SHARED, '-o', 'BatchMode=yes', '-o', 'StrictHostKeyChecking=yes',
                          '-o', 'ConnectTimeout=5', self.window.frame_host,
                          'install -d -m 700 ~/.config/framework'], self._upload_pairing)

    def _upload_pairing(self):
        self._run('scp', ['-q', *SSH_SHARED, '-o', 'BatchMode=yes', '-o', 'StrictHostKeyChecking=yes',
                          '-o', 'ConnectTimeout=5', str(common.STATE_DIR / 'pairing.json'),
                          self.window.frame_host + ':.config/framework/pc_companion.json'],
                  self._secure_pairing)

    def _secure_pairing(self):
        self._run('ssh', [*SSH_SHARED, '-o', 'BatchMode=yes', '-o', 'StrictHostKeyChecking=yes',
                          '-o', 'ConnectTimeout=5', self.window.frame_host,
                          'chmod 600 ~/.config/framework/pc_companion.json'], self._paired)

    def _paired(self):
        self.frame_installed = False
        self.check_button.setText('Check readiness')
        self.state.setText('FrameWork installed and PC companion paired.')
        self.progress.setValue(6)
        self.check_button.setEnabled(True)
        if self.update_tag:
            self.state.setText('FrameWork updated on the Frame. Reopen its panel to use this release.')

    def update_pc(self):
        source = self.workdir / 'source' if self.workdir else None
        if not source or not (source / 'pc/install-pc.sh').is_file():
            self.state.setText('The GitHub release source is unavailable. Run the readiness check again.')
            return
        self.state.setText('Installing PC companion files…')
        self.progress.setValue(2)
        self.pc_update_button.setEnabled(False)
        self._run('bash', [str(source / 'pc/install-pc.sh')], self._pc_installed,
                  timeout=120000, env_vars={'FRAMEWORK_PC_DEFER_RESTART': '1'})

    def _pc_installed(self):
        self.progress.setValue(3)
        if self.workdir:
            shutil.rmtree(self.workdir, ignore_errors=True)
            self.workdir = None
        self.state.setText('Application Restart is required to apply the PC companion update.')
        self.restart_button.show()
        self.restart_button.setEnabled(True)
        self.check_button.setEnabled(False)

    def restart_application(self):
        self.restart_button.setEnabled(False)
        try:
            unit = 'framework-pc-update-restart-' + uuid.uuid4().hex[:12]
            result = subprocess.run(['systemd-run', '--user', '--collect', '--on-active=2s',
                                     '--unit=' + unit, '/usr/bin/systemctl', '--user', 'restart',
                                     'framework-pc.service', 'framework-pc-gui.service'],
                                    capture_output=True, text=True, timeout=8, check=False)
            if result.returncode:
                raise RuntimeError(result.stderr.strip() or 'Could not schedule the restart')
        except (OSError, RuntimeError, subprocess.TimeoutExpired) as exc:
            self.restart_button.setEnabled(True)
            self.state.setText('Could not restart FrameWork: ' + str(exc)[:180])
            return
        self.state.setText('Restarting FrameWork PC Companion…')
        QApplication.instance().quit()

    def reject(self):
        if self.process:
            self.process.kill()
            self.process = None
        if self.workdir:
            shutil.rmtree(self.workdir, ignore_errors=True)
            self.workdir = None
        if self.archive_uploaded:
            QProcess.startDetached('ssh', [*SSH_SHARED, '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=5',
                                           self.window.frame_host, 'rm', '-f', self.archive])
            self.archive_uploaded = False
        super().reject()
