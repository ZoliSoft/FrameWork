"""Conflicts, the Frame installation and update checks."""
import json
import re
import sys
import time
from PySide6.QtCore import QProcess, QProcessEnvironment, QTimer
from PySide6.QtWidgets import QDialog, QDialogButtonBox, QTextBrowser, QVBoxLayout
from frame_install import (CHANNELS, GITHUB_REPO, available_updates, latest_release_tag,
                           parse_release_manifest, release_notes, version_tuple)
from .common import HERE
from .install_dialog import FrameInstallDialog


class UpdatesMixin:
    """Part of the PC app's Window (framework_gui.py)."""

    def check_conflicts(self):
        if not self.isVisible():
            return
        self._last_conflict_check = time.monotonic()
        self._frame_rpc('conflicts_status', {}, self._show_conflicts,
                        on_error=lambda _exc: self.conflicts_label.setText('Conflicts: Frame unavailable'))

    def _show_conflicts(self, status):
        issues = status.get('issues', []) if isinstance(status, dict) else []
        if issues:
            lines = [f"• {item.get('name', 'Unknown')}: {item.get('detail', 'Review this conflict')}"
                     for item in issues if isinstance(item, dict)]
            self.conflicts_label.setText('Conflicts detected:\n' + '\n'.join(lines))
        else:
            self.conflicts_label.setText('No conflicts detected')
        self._update_dashboard_widgets()

    def _check_frame_installation(self):
        if not self.isVisible():
            return
        command = ('test -x /home/steamos/.local/share/framework/current/frameworkctl.py '
                   '&& systemctl --user is-active --quiet framework.service && echo installed')
        self._ssh(command, lambda _raw: None, timeout=12000,
                  on_error=lambda _exc: self.message.setText(
                      'Frame unavailable or FrameWork is stopped. Connect the Frame and retry. '
                      'Installation is available in Settings → PC Companion.'))

    def show_installation(self):
        if self.install_dialog and self.install_dialog.isVisible():
            self.install_dialog.raise_()
            self.install_dialog.activateWindow()
            return
        tag = self.latest_release if 'frame' in self.update_targets else None
        self.install_dialog = FrameInstallDialog(self, tag, {'frame'})
        self.install_dialog.finished.connect(lambda _result: setattr(self, 'install_dialog', None))
        self.install_dialog.show()

    def show_updates(self, target):
        """Updates the Frame, the PC companion, or 'both' (the Frame first, the PC's restart last)."""
        targets = {'frame', 'pc'} if target == 'both' else {target}
        if target not in ('frame', 'pc', 'both') or not self.latest_release or not targets <= self.update_targets:
            return
        if self.install_dialog and self.install_dialog.isVisible():
            self.install_dialog.raise_()
            self.install_dialog.activateWindow()
            return
        self.install_dialog = FrameInstallDialog(self, self.latest_release, targets)
        self.install_dialog.finished.connect(lambda _result: setattr(self, 'install_dialog', None))
        self.install_dialog.show()
        # Choosing Update is the go-ahead: the update starts at once and shows each step.
        self.install_dialog.check()

    def check_for_updates(self, manual=False):
        if self.update_process or self.manifest_process:
            if manual:
                self.message.setText('An update check is already running.')
            return
        if manual:
            self.message.setText('Checking Frame and PC companion updates…')
            self.dismissed_update = {'frame': '', 'pc': ''}
            self._save_settings()
        self.latest_release = None
        self.latest_release_versions = None
        self._refresh_update_offer()
        host = self.frame_host
        self._frame_rpc('get_state', {}, lambda state: self._frame_version_checked(state, host, manual),
                        on_error=lambda _exc: self._frame_version_unavailable(host, manual))
        process = QProcess(self)
        self.update_process = process
        environment = QProcessEnvironment.systemEnvironment()
        environment.insert('GIT_TERMINAL_PROMPT', '0')
        process.setProcessEnvironment(environment)
        process.setProgram('git')
        process.setArguments(['ls-remote', '--tags', '--refs', GITHUB_REPO])
        process.finished.connect(lambda code, _status: self._release_checked(process, code, manual))
        process.errorOccurred.connect(lambda _error: self._release_checked(process, -1, manual)
                                      if process.state() == QProcess.ProcessState.NotRunning else None)
        process.start()
        watchdog = QTimer(process)
        watchdog.setSingleShot(True)
        watchdog.timeout.connect(process.kill)
        watchdog.start(10000)

    def _frame_version_checked(self, state, host, manual):
        if host != self.frame_host:
            return
        version = state.get('version') if isinstance(state, dict) else None
        self.frame_version = version if version_tuple(version) else None
        self._refresh_update_offer(manual=manual and self.update_process is None and self.manifest_process is None)

    def _frame_version_unavailable(self, host, manual):
        if host != self.frame_host:
            return
        self.frame_version = None
        self._refresh_update_offer(manual=manual and self.update_process is None and self.manifest_process is None)

    def _release_checked(self, process, code, manual):
        if process is not self.update_process:
            return
        self.update_process = None
        try:
            if code:
                raise ValueError(bytes(process.readAllStandardError()).decode('utf-8', 'replace')[-180:] or 'GitHub is unavailable')
            tag = latest_release_tag(bytes(process.readAllStandardOutput()), self.update_channel)
            self.latest_release = tag
            if tag and version_tuple(tag) >= (1, 0, 19):
                manifest = QProcess(self)
                self.manifest_process = manifest
                environment = QProcessEnvironment.systemEnvironment()
                environment.insert('GIT_TERMINAL_PROMPT', '0')
                manifest.setProcessEnvironment(environment)
                manifest.setProgram(sys.executable)
                manifest.setArguments([str(HERE / 'frame_install.py'), '--release', tag])
                manifest.finished.connect(lambda result, _status: self._manifest_checked(manifest, result, tag, manual))
                manifest.errorOccurred.connect(lambda _error: self._manifest_checked(manifest, -1, tag, manual)
                                               if manifest.state() == QProcess.ProcessState.NotRunning else None)
                manifest.start()
                watchdog = QTimer(manifest)
                watchdog.setSingleShot(True)
                watchdog.timeout.connect(manifest.kill)
                watchdog.start(40000)
            else:
                self._refresh_update_offer(manual=manual)
        except (ValueError, OSError, TypeError) as exc:
            if manual:
                self.message.setText('Could not check GitHub tags: ' + str(exc)[:150])
        finally:
            process.deleteLater()

    def _manifest_checked(self, process, code, tag, manual):
        if process is not self.manifest_process:
            return
        self.manifest_process = None
        try:
            if code:
                raise ValueError(bytes(process.readAllStandardError()).decode('utf-8', 'replace')[-180:] or
                                 'Could not read release details')
            reply = json.loads(bytes(process.readAllStandardOutput()))
            if not isinstance(reply, dict) or not isinstance(reply.get('manifest'), str):
                raise ValueError('Could not read release details')
            self.latest_release_versions = parse_release_manifest(reply['manifest'].encode('utf-8'), tag)
            self.latest_release_notes = reply.get('notes') if isinstance(reply.get('notes'), str) else ''
            self._refresh_update_offer(manual=manual)
        except (ValueError, OSError, TypeError) as exc:
            self.latest_release = None
            self.latest_release_versions = None
            self.latest_release_notes = ''
            self._refresh_update_offer()
            if manual:
                self.message.setText('Could not verify application versions: ' + str(exc)[:150])
        finally:
            process.deleteLater()

    def _refresh_update_offer(self, manual=False):
        tag = self.latest_release
        self.update_targets = (available_updates(tag, self.frame_version, self.pc_version,
                                                 self.latest_release_versions)
                               if not tag or version_tuple(tag) < (1, 0, 19) or self.latest_release_versions
                               else frozenset())
        offered = self.update_targets - {name for name in self.update_targets
                                         if self.dismissed_update.get(name) == tag}
        self.offered_targets = frozenset(offered)
        both = offered == {'frame', 'pc'}
        channel = ' test release' if self.update_channel == 'test' and '-test.' in str(tag) else ''
        for target, (notice, label) in self.update_rows.items():
            label.setText({'frame': 'Frame update ', 'pc': 'PC Companion update ',
                           'both': 'FrameWork '}[target] + str(tag) + channel +
                          (' is available for the Frame and this PC.' if target == 'both' else ' is available from GitHub.'))
            notice.setVisible(both if target == 'both' else target in offered and not both)
        self.update_banner.setVisible(bool(offered))
        # Both out of date: one Update Both (the Frame first, the PC companion's restart last).
        all_targets = self.update_targets == {'frame', 'pc'}
        self.both_update_button.setVisible(all_targets)
        self.frame_update_button.setVisible('frame' in self.update_targets and not all_targets)
        self.pc_update_button.setVisible('pc' in self.update_targets and not all_targets)
        self.notes_button.setVisible(bool(self.update_targets and self.latest_release_notes))
        if manual:
            if self.update_targets:
                names = 'Frame and PC companion' if len(self.update_targets) == 2 else (
                    'Frame' if 'frame' in self.update_targets else 'PC companion')
                self.message.setText(names + ' update ' + tag + ' available. Choose the corresponding Update button.')
            elif self.frame_version is None:
                self.message.setText('No PC update is available. Could not determine the Frame version; check its connection.')
            else:
                self.message.setText('Frame and PC companion are up to date.')

    def _update_installed_target(self, target, tag):
        version = (self.latest_release_versions or {}).get(target, tag) if tag == self.latest_release else tag
        if target == 'frame':
            self.frame_version = version
        elif target == 'pc':
            self.pc_version = version
        self._refresh_update_offer()

    def dismiss_update(self, target):
        if self.latest_release:
            for name in (('frame', 'pc') if target == 'both' else (target,)):
                self.dismissed_update[name] = self.latest_release
            self._save_settings()
        self._refresh_update_offer()

    def update_notes(self):
        """What changed since the oldest of the installs being offered this release."""
        installed = [version for target, version in (('frame', self.frame_version), ('pc', self.pc_version))
                     if target in self.update_targets and version_tuple(version)]
        oldest = min(installed, key=version_tuple) if installed else None
        return release_notes(self.latest_release_notes or '', self.latest_release or '', oldest)

    def show_release_notes(self):
        text = self.update_notes()
        if not text:
            self.message.setText('No release notes were found for ' + str(self.latest_release) + '.')
            return
        dialog = QDialog(self)
        dialog.setWindowTitle("What's new in FrameWork " + str(self.latest_release))
        dialog.resize(680, 560)
        layout = QVBoxLayout(dialog)
        notes = QTextBrowser()
        notes.setOpenExternalLinks(False)
        # Each release's title as a modest heading, not a page title.
        notes.setMarkdown(re.sub(r'^# ', '### ', text, flags=re.MULTILINE))
        layout.addWidget(notes, 1)
        buttons = QDialogButtonBox(QDialogButtonBox.StandardButton.Close)
        buttons.rejected.connect(dialog.reject)
        layout.addWidget(buttons)
        dialog.show()
        self.notes_dialog = dialog

    def set_update_channel(self, channel):
        if channel not in CHANNELS or channel == self.update_channel:
            return
        self.update_channel = channel
        self._save_settings()
        self.check_for_updates(manual=True)
