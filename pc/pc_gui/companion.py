"""Settings → PC Companion: pairing, startup, monitors, folders, and backups."""
import sys
import hostos
import screensctl
from PySide6.QtCore import QSignalBlocker, Qt
from PySide6.QtWidgets import (QComboBox, QFileDialog, QGridLayout, QHBoxLayout, QLabel, QLineEdit,
                               QMessageBox, QPushButton, QTabWidget, QVBoxLayout, QWidget)
from pathlib import Path
from . import common
from .common import SETTINGS_FRAMEWORK, SETTINGS_PC, pairing_summary, read_backup, write_backup
from .widgets import SettingsGroup, ThemedSwitch, row, setting_row


class CompanionMixin:
    """Part of the PC app's Window (framework_gui.py)."""

    def _set_close_to_tray(self, on):
        self.close_to_tray = bool(on)
        self._save_settings()

    def _refresh_login_start(self):
        enabled = hostos.pc_gui_login_enabled()
        with QSignalBlocker(self.start_on_login_switch):
            self.start_on_login_switch.setChecked(enabled is True)
        self.start_on_login_switch.setEnabled(enabled is not None)

    def _set_start_on_login(self, enabled):
        switch = self.start_on_login_switch
        switch.begin_change(enabled)

        def done(_output):
            switch.finish_change(enabled)
            self.login_start_note.setText('Start the app when you sign in to this PC.')

        def failed(_error):
            switch.finish_change(not enabled)
            self._refresh_login_start()
            self.login_start_note.setText('Could not change startup.' + ('' if hostos.WINDOWS else
                                          ' Check that the desktop user service is available.'))
            return True

        if hostos.WINDOWS:
            try:
                hostos.set_login_start(enabled)
            except (OSError, RuntimeError):
                failed(None)
            else:
                done('')
            return
        self._run_utility('systemctl', ['--user', 'enable' if enabled else 'disable', hostos.PC_GUI_UNIT],
                          done, timeout=5000, on_error=failed)

    def _set_start_minimized(self, enabled):
        self.start_minimized = enabled
        self._save_settings()

    def _refresh_monitor_autostart(self):
        installed = (common.HERE / 'native/framework_screens').is_file()
        try:
            enabled = installed and screensctl.autostart_enabled(common.HERE, screensctl.steam_config())
        except (OSError, ValueError):
            enabled = False
            self.monitor_autostart_note.setText('Could not read SteamVR’s Monitors startup setting.')
        else:
            self.monitor_autostart_note.setText('Launch Monitors with SteamVR. Close SteamVR before changing this.'
                                               if installed else 'Install the Monitors helper to use this setting.')
        with QSignalBlocker(self.monitor_autostart_switch):
            self.monitor_autostart_switch.setChecked(enabled)
        self.monitor_autostart_switch.setEnabled(installed)

    def _set_monitor_autostart(self, enabled):
        switch = self.monitor_autostart_switch
        switch.begin_change(enabled)

        def done(_output):
            switch.finish_change(enabled)
            self._refresh_monitor_autostart()

        def failed(error):
            switch.finish_change(not enabled)
            self._refresh_monitor_autostart()
            self.monitor_autostart_note.setText(str(error)[:250])
            return True

        self._run_utility(sys.executable, ['-I', str(common.HERE / 'screensctl.py'),
                                         'autostart', 'on' if enabled else 'off'],
                          done, timeout=15000, on_error=failed, failure='Could not save the SteamVR startup setting.')

    def _settings(self):
        self.settings_tabs = QTabWidget()
        self.settings_surface = QWidget()
        if (self.settings_tabs.addTab(self.settings_surface, 'FrameWork') != SETTINGS_FRAMEWORK or
                self.settings_tabs.addTab(self._pc_settings(), 'PC Companion') != SETTINGS_PC):
            raise RuntimeError('Settings tabs are out of order')
        self.settings_tabs.currentChanged.connect(lambda _index: self._activate_shared_page())
        return self.settings_tabs

    def _settings_column(self):
        """A scroll page whose content is a centred column, like the Frame's settings pages."""
        page, outer = self._scroll_page()
        line = QHBoxLayout()
        column = QWidget()
        column.setMaximumWidth(880)
        layout = QVBoxLayout(column)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(20)
        line.addStretch(1)
        line.addWidget(column, 100)
        line.addStretch(1)
        outer.addLayout(line)
        outer.addStretch()
        return page, layout

    def _pc_settings(self):
        page, layout = self._settings_column()
        group = SettingsGroup('Frame Connection')
        self.host_edit = QLineEdit(self.frame_host)
        self.host_edit.setPlaceholderText('steamos@frame')
        self.host_edit.setFixedWidth(240)
        self.host_edit.setAccessibleName('Frame address')
        save = QPushButton('Save')
        save.setToolTip('Save the Frame address')
        save.setAccessibleName('Save Frame address')
        save.clicked.connect(self.save_host)
        connect = QPushButton('Connect…')
        connect.setToolTip('Find a Frame and connect this PC to it')
        connect.clicked.connect(self.show_connect)
        group.add(setting_row('Frame Address', 'The SSH address this PC reaches the Frame at.', self.host_edit, save, connect))
        renew = QPushButton('Pair Again')
        renew.setToolTip('Make a new pairing token and certificate; the old pairing stops working')
        renew.clicked.connect(self.renew_pairing)
        self.pairing_label = QLabel(pairing_summary(), objectName='rowHint')
        self.pairing_label.setWordWrap(True)
        group.add(setting_row('Pairing', self.pairing_label, renew))
        layout.addWidget(group)

        group = SettingsGroup('This App')
        if not hostos.WINDOWS or hostos.login_start_available():
            self.start_on_login_switch = ThemedSwitch('', progress=True)
            self.start_on_login_switch.setAccessibleName('Start on Login')
            self.start_on_login_switch.toggled.connect(self._set_start_on_login)
            self.login_start_note = QLabel('Start the app when you sign in to this PC.', objectName='rowHint')
            self.login_start_note.setWordWrap(True)
            group.add(setting_row('Start on Login', self.login_start_note, self.start_on_login_switch))
            self._refresh_login_start()
            self.start_minimized_switch = ThemedSwitch('')
            self.start_minimized_switch.setAccessibleName('Start Minimized')
            self.start_minimized_switch.setChecked(self.start_minimized)
            self.start_minimized_switch.toggled.connect(self._set_start_minimized)
            group.add(setting_row('Start Minimized', 'Start in the tray at login, or minimize the window if there is no tray.',
                                  self.start_minimized_switch))
        self.close_to_tray_switch = ThemedSwitch('')  # the row already names it
        self.close_to_tray_switch.setAccessibleName('Keep running in the tray')
        self.close_to_tray_switch.setChecked(self.close_to_tray)
        self.close_to_tray_switch.toggled.connect(self._set_close_to_tray)
        group.add(setting_row('Keep Running in the Tray',
                              'Closing the window leaves FrameWork PC in the system tray. Off: closing the window '
                              'quits it (the PC companion service keeps running).', self.close_to_tray_switch))
        layout.addWidget(group)

        group = SettingsGroup('Folders', 'Applied to both devices')
        self.content_folder_edits = {'pc': {}, 'frame': {}}
        for side, heading, folders in (('pc', 'This PC', self.pc_content_folders),
                                       ('frame', 'Frame', self.frame_content_folders)):
            root = QLineEdit(self.pc_content_root if side == 'pc' else self.frame_content_root)
            root.setAccessibleName(heading + ' root folder')
            root.setMinimumWidth(340)
            root.returnPressed.connect(self.save_content_folders)
            self.content_folder_edits[side]['root'] = root
            group.add(setting_row(heading + ' Root', 'Transfer, Logs, Boot Videos, Splash Images and Screenshots are kept inside it.'
                                  if side == 'pc' else 'On the Frame, under its home folder (~/).', root))
            # Where each kind of content goes, read from the root (the transfer folder can differ).
            grid = QGridLayout()
            grid.setHorizontalSpacing(14)
            grid.setVerticalSpacing(4)
            grid.setColumnStretch(1, 1)
            for number, (kind, label) in enumerate((('transfer', 'Transfer'), ('logs', 'Logs'),
                                                     ('boot_videos', 'Boot Videos'),
                                                     ('splash_images', 'Splash Images'),
                                                     ('screenshots', 'Screenshots'))):
                path = QLabel(folders[kind], objectName='folderPath')
                path.setAccessibleName(heading + ' ' + label + ' folder')
                path.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
                self.content_folder_edits[side][kind] = path
                grid.addWidget(QLabel(label, objectName='rowHint'), number, 0)
                grid.addWidget(path, number, 1)
            grid.setContentsMargins(16, 0, 16, 12)
            group.rows.addLayout(grid)
            root.textChanged.connect(lambda value, target=side: self._update_content_folder_fields(target, value))
        apply_folders = QPushButton('Apply Folders')
        apply_folders.clicked.connect(self.save_content_folders)
        actions = row(apply_folders)
        actions.addStretch()
        group.add_block(actions)
        layout.addWidget(group)

        group = SettingsGroup('Backup')
        save_backup = QPushButton('Back Up Configuration')
        save_backup.setObjectName('primary')
        save_backup.clicked.connect(self.backup_configuration)
        restore_backup = QPushButton('Restore Backup…')
        restore_backup.clicked.connect(self.restore_configuration)
        group.add(setting_row('Configuration', 'The Frame app and PC Companion settings in one file under Backups in '
                              'the PC root. Pairing tokens are not included.', save_backup, restore_backup))
        layout.addWidget(group)

        group = SettingsGroup('Compatibility')
        conflicts = QPushButton('Check Conflicts')
        conflicts.clicked.connect(self.check_conflicts)
        # Other Frame tools that would fight FrameWork over the dashboard or the fan.
        self.conflicts_label = QLabel('Checking for conflicts…', objectName='rowHint')
        self.conflicts_label.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
        group.add(setting_row('Conflicting Tools', self.conflicts_label, conflicts))
        layout.addWidget(group)
        return page

    def _monitor_settings(self):
        page, layout = self._settings_column()
        group = SettingsGroup('Monitors')
        if not hostos.WINDOWS:
            self.monitor_autostart_switch = ThemedSwitch('', progress=True)
            self.monitor_autostart_switch.setAccessibleName('Start Monitors with SteamVR')
            self.monitor_autostart_switch.toggled.connect(self._set_monitor_autostart)
            self.monitor_autostart_note = QLabel(objectName='rowHint')
            self.monitor_autostart_note.setWordWrap(True)
            group.add(setting_row('Start Monitors with SteamVR', self.monitor_autostart_note, self.monitor_autostart_switch))
            self._refresh_monitor_autostart()
        self.monitor_service_switch = ThemedSwitch('', progress=True)  # the row already names it
        self._monitor_service_revision = 0
        self.monitor_service_switch.setAccessibleName('PC Capture Service')
        self.monitor_service_switch.setEnabled(False)
        self.monitor_service_switch.toggled.connect(self._set_monitor_service)
        self.monitor_service_note = QLabel('Checking PC capture service…', objectName='rowHint')
        self.monitor_service_note.setWordWrap(True)
        group.add(setting_row('PC Capture Service', self.monitor_service_note, self.monitor_service_switch))
        self.monitor_rate_state = None
        self.monitor_rate_target = QComboBox()
        self.monitor_rate_target.setAccessibleName('Monitor for frame rate')
        self.monitor_rate_target.currentIndexChanged.connect(self._monitor_rate_selected)
        self.monitor_rate_picker = QComboBox()
        self.monitor_rate_picker.setAccessibleName('Monitor frame rate')
        for value in (0, 15, 30, 45, 60, 72, 90, 120, 144):
            self.monitor_rate_picker.addItem('Use default' if value == 0 else str(value) + ' FPS', value)
        self.monitor_rate_picker.setEnabled(False)
        self.monitor_rate_picker.activated.connect(self._set_monitor_rate)
        self.monitor_rate_note = QLabel('', objectName='rowHint')
        self.monitor_rate_note.setWordWrap(True)
        group.add(setting_row('Monitor', 'Choose a monitor or the default for monitors without their own cap.', self.monitor_rate_target))
        self.monitor_primary_button = QPushButton('Use as Primary')
        self.monitor_primary_button.clicked.connect(self._set_primary_monitor)
        group.add(setting_row('Frame Rate', self.monitor_rate_note, self.monitor_rate_picker, self.monitor_primary_button))
        self.monitor_secondary_limit = QComboBox()
        self.monitor_secondary_limit.setAccessibleName('Secondary monitor FPS limit')
        for fps in (15, 30, 45, 60):
            self.monitor_secondary_limit.addItem(str(fps) + ' FPS', fps)
        self.monitor_secondary_limit.setEnabled(False)
        self.monitor_secondary_limit.activated.connect(self._set_secondary_limit)
        # Its hint: the shared budget and the measured connection, kept up to date.
        self.monitor_secondary_note = QLabel('Most for each monitor after the primary.', objectName='rowHint')
        self.monitor_secondary_note.setWordWrap(True)
        group.add(setting_row('Secondary Limit', self.monitor_secondary_note, self.monitor_secondary_limit))
        layout.addWidget(group)
        return page

    def _show_monitor_rates(self, data):
        previous = self.monitor_rate_target.currentData()
        self.monitor_rate_state = data
        settings = data.get('settings', {})
        with QSignalBlocker(self.monitor_rate_target):
            self.monitor_rate_target.clear()
            for monitor in settings.get('screens', []):
                self.monitor_rate_target.addItem(monitor.get('source_id') or monitor['id'], monitor['id'])
            self.monitor_rate_target.addItem('Default frame rate', None)
            found = self.monitor_rate_target.findData(previous) if previous else 0
            self.monitor_rate_target.setCurrentIndex(max(0, found))
        with QSignalBlocker(self.monitor_secondary_limit):
            self.monitor_secondary_limit.setCurrentIndex(self.monitor_secondary_limit.findData(settings.get('secondary_fps', 30)))
        live = data.get('status', {})
        self.monitor_secondary_limit.setEnabled(not live.get('connected') or bool(live.get('features', {}).get('monitor_budget')))
        self._monitor_rate_selected()

    def _set_secondary_limit(self, index):
        value = self.monitor_secondary_limit.itemData(index)
        self._request('POST', '/screens/control', {'action': 'budget', 'settings': {'secondary_fps': value}}, self._show_monitor_rates)

    def _monitor_rate_selected(self, _index=0):
        if not self.monitor_rate_state:
            return
        identity = self.monitor_rate_target.currentData()
        settings = self.monitor_rate_state.get('settings', {})
        live = self.monitor_rate_state.get('status', {})
        saved = next((m for m in settings.get('screens', []) if m['id'] == identity), {})
        value = saved.get('fps', 0) if identity else settings.get('fps', 30)
        with QSignalBlocker(self.monitor_rate_picker):
            self.monitor_rate_picker.setCurrentIndex(self.monitor_rate_picker.findData(value))
        compatible = not live.get('connected') or live.get('features', {}).get('per_monitor_fps')
        self.monitor_rate_picker.setEnabled(bool(compatible))
        report = next((m for m in live.get('screens', []) if m['id'] == identity), {})
        # One short line: what this monitor is capped at and running at (the headset and Steam
        # streaming can lower what is shown).
        if not compatible:
            note = 'Restart SteamVR to load per-monitor frame rates.'
        elif report:
            rates = [f"Cap {report.get('fps_cap', '—')} FPS", f"source {report.get('source_fps') or 'pending'}"]
            if isinstance(report.get('observed_upload_fps'), (int, float)):
                rates.append(f"sending {report['observed_upload_fps']:.1f}")
            note = ' · '.join(rates)
        else:
            note = 'This monitor only.' if identity else 'For monitors without their own cap.'
        primary = settings.get('primary_screen') or next((m['id'] for m in settings.get('screens', [])), None)
        self.monitor_primary_button.setEnabled(bool(identity) and identity != primary and bool(compatible))
        budget = live.get('rate_budget', {})
        transport = budget.get('transport') or self.monitor_rate_state.get('budget', {})
        shared = [f"Now {budget.get('secondary_fps_cap', 15)} FPS", f"{budget.get('pixel_budget_mpps', 800)} MP/s shared"]
        shared.append(f"{transport['measured_mbps']} Mbit/s measured" if transport.get('measured') else 'connection not measured yet')
        self.monitor_rate_note.setText(note)
        self.monitor_secondary_note.setText(' · '.join(shared))

    def _set_primary_monitor(self):
        identity = self.monitor_rate_target.currentData()
        if identity:
            self._request('POST', '/screens/control', {'action': 'primary', 'screen': identity}, self._show_monitor_rates)

    def _set_monitor_rate(self, index):
        identity = self.monitor_rate_target.currentData()
        fps = self.monitor_rate_picker.itemData(index)
        if fps == 0 and identity is None:
            self._monitor_rate_selected()
            return
        self.monitor_rate_picker.setEnabled(False)
        payload = {'action': 'set', 'settings': {'fps': fps}}
        if identity:
            payload['screen'] = identity
        self._request('POST', '/screens/control', payload, self._show_monitor_rates)

    def _set_monitor_service(self, enabled):
        switch = self.monitor_service_switch
        self._monitor_service_revision += 1
        switch.begin_change(enabled)

        def done(data, error):
            if error:
                switch.finish_change(not enabled)
                self.monitor_service_note.setText(error)
            else:
                switch.finish_change(data.get('enabled') is True)
                self._show_monitor_service(data)

        self.companion('POST', '/screens/service', {'enabled': enabled}, done)

    def _refresh_monitor_service(self):
        if self.monitor_service_switch.change_pending:
            return
        revision = self._monitor_service_revision

        def done(data, error):
            if revision != self._monitor_service_revision:
                return
            if error:
                self.monitor_service_note.setText(error)
            else:
                self._show_monitor_service(data)

        self.companion('GET', '/screens/service', None, done)

    def _show_monitor_service(self, data):
        with QSignalBlocker(self.monitor_service_switch):
            self.monitor_service_switch.setChecked(data.get('enabled') is True)
        self.monitor_service_switch.setEnabled(True)
        self.monitor_service_note.setText(data.get('error') or data.get('note', ''))

    def backup_configuration(self):
        """One zip with the Frame's settings (when reachable) and this app's settings."""
        def write(frame_bundle):
            try:
                target = write_backup(Path(self.pc_content_root) / 'Backups', frame_bundle)
                self.message.setText('Backup saved: ' + str(target) +
                                     ('' if frame_bundle is not None else ' (PC settings only; the Frame was unreachable)'))
            except OSError as exc:
                self.message.setText('Could not save the backup: ' + str(exc)[:160])
        self._save_settings()
        self.message.setText('Collecting settings…')
        self._frame_rpc('backup_export', {}, lambda value: write(value if isinstance(value, dict) else None),
                        lambda _exc: write(None))

    def restore_configuration(self):
        start = Path(self.pc_content_root) / 'Backups'
        chosen, _filter = QFileDialog.getOpenFileName(self, 'Restore FrameWork Backup',
                                                      str(start if start.is_dir() else Path.home()),
                                                      'FrameWork backups (FrameWork-backup-*.zip)')
        if chosen:
            self._restore_from(chosen)

    def _ask(self, title, text):
        return QMessageBox.question(self, title, text) == QMessageBox.StandardButton.Yes

    def _restore_from(self, chosen):
        """Restores a backup in steps that can be undone: the current settings of both devices are
        saved first (a "before-restore" backup), the Frame is restored, and only then the PC's files.
        If the PC's files can't be written, the Frame gets its earlier settings back."""
        try:
            frame_bundle, pc_files = read_backup(chosen)
        except (OSError, ValueError) as exc:
            self.message.setText('Could not read the backup: ' + str(exc)[:160])
            return
        parts = (['PC Companion settings'] if pc_files else []) + (['Frame settings'] if frame_bundle else [])
        if not parts:
            self.message.setText('The backup holds no settings.')
            return
        if not self._ask('Restore Backup', 'Replace the current ' + ' and '.join(parts) + ' with this backup?\n\n' +
                         Path(chosen).name + '\n\nThe current settings are saved to Backups first.'):
            return
        self._save_settings()
        restart = ' Restart FrameWork PC to apply the PC settings.' if pc_files else ''

        def apply_pc():
            if not pc_files:
                return None
            try:
                common.replace_pc_files(pc_files)
            except OSError as exc:
                return exc
            # Keep the restored file: this window must not write its own layout over it on exit.
            self._settings_restored = True
            return None

        def saved_first(current_frame):
            try:
                saved = write_backup(Path(self.pc_content_root) / 'Backups', current_frame, '-before-restore')
            except OSError as exc:
                self.message.setText('Nothing was restored: the current settings could not be saved first: ' +
                                     str(exc)[:140])
                return
            kept = ' The settings replaced are in ' + saved.name + '.'
            if not frame_bundle:
                failed = apply_pc()
                self.message.setText('Could not restore PC settings: ' + str(failed)[:140] if failed else
                                     'PC settings restored.' + restart + kept)
                return

            def frame_restored(value):
                if isinstance(value, dict) and 'config' in value:
                    self.frame_config = value['config']
                    self._theme_from_state(value)
                failed = apply_pc()
                if failed is None:
                    self.message.setText('Frame settings restored.' + (' PC settings restored.' if pc_files else '') +
                                         restart + kept)
                    return
                note = 'Could not write the PC settings (' + str(failed)[:100] + ')'
                if current_frame is None:
                    self.message.setText(note + '; the Frame settings were restored.' + kept)
                    return
                def put_back(value):
                    if isinstance(value, dict) and 'config' in value:
                        self.frame_config = value['config']
                        self._theme_from_state(value)
                    self.message.setText(note + ', so the Frame settings were put back. Nothing changed.')
                self._frame_rpc('backup_restore', {'bundle': current_frame, 'confirm': True}, put_back,
                                lambda exc: self.message.setText(note + ', and putting the Frame settings back failed: ' +
                                                                 str(exc)[:80] + '.' + kept))

            def frame_failed(exc):
                reason = str(exc)[:120]
                if pc_files and self._ask('Restore Backup', 'The Frame settings could not be restored (' + reason +
                                          ').\n\nRestore the PC Companion settings only?'):
                    failed = apply_pc()
                    self.message.setText('Could not restore PC settings: ' + str(failed)[:140] if failed else
                                         'PC settings restored; the Frame settings were not.' + restart + kept)
                else:
                    self.message.setText('Nothing was restored: the Frame settings could not be restored (' +
                                         reason + ').')

            self._frame_rpc('backup_restore', {'bundle': frame_bundle, 'confirm': True}, frame_restored, frame_failed)

        self.message.setText('Saving the current settings first…')
        self._frame_rpc('backup_export', {}, lambda value: saved_first(value if isinstance(value, dict) else None),
                        lambda _exc: saved_first(None))
