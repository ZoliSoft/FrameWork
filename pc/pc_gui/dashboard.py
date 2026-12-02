"""The Dashboard tab: its cards, their readings and the widget menu. Each widget is a quick way in
to its part of FrameWork: what it is doing now, and its everyday switches and choices."""
import time
from PySide6.QtCore import QPoint, QSignalBlocker, QTimer, QUrl, Qt
from PySide6.QtGui import QDesktopServices
from PySide6.QtWidgets import (QAbstractItemView, QApplication, QComboBox, QFileDialog, QFrame, QGridLayout, QLabel,
                               QListWidget, QListWidgetItem, QMenu, QProgressBar, QPushButton, QWidget)
from pathlib import Path
from cooling import fan_percent
from customization import theme_catalog
from . import terminal
from .files import FRAME_HOME, frame_absolute, frame_display
from .common import (DASHBOARD_BREAKS, DASHBOARD_MODULES, DASHBOARD_READINGS, MAX_TRANSFER_FILE, SSH_SHARED,
                     TAB_DASHBOARD)
from .widgets import card, OverviewBoard, ThemedSwitch, controls_widget, pill, row
from .theme import polish_popup

# Widgets whose readings come from the Frame (dashboard_status), and those that are a Frame module's.
LIVE_WIDGETS = ('cooling', 'diagnostics', 'devices', 'files', 'controls', 'capture')
FRAME_WIDGETS = ('apps', 'cooling', 'diagnostics', 'devices', 'customization', 'controls', 'capture')
PERFORMANCE = (('Stock', 'stock'), ('Responsive', 'responsive'), ('Balanced Battery', 'balanced_battery'),
               ('Battery Saver', 'battery_saver'))
MAX_LAUNCHERS = 12


class FileDropList(QListWidget):
    """The Files widget's list of the Frame's newest files; PC files dropped on it go to the Frame."""
    def __init__(self, dropped):
        super().__init__()
        self.dropped = dropped
        self.setAcceptDrops(True)
        self.setDragDropMode(QAbstractItemView.DragDropMode.DropOnly)

    @staticmethod
    def _local(event):
        urls = event.mimeData().urls() if event.mimeData().hasUrls() else []
        return [url.toLocalFile() for url in urls if url.isLocalFile()]

    def dragEnterEvent(self, event):
        if self._local(event):
            event.acceptProposedAction()
        else:
            event.ignore()

    def dragMoveEvent(self, event):
        self.dragEnterEvent(event)

    def dropEvent(self, event):
        paths = self._local(event)
        if paths:
            event.acceptProposedAction()
            self.dropped(paths)


def _size(size):
    for unit in ('B', 'KB', 'MB', 'GB'):
        if size < 1000 or unit == 'GB':
            return f'{size:,.0f} {unit}' if unit == 'B' else f'{size:.1f} {unit}'
        size /= 1000


class DashboardMixin:
    """Part of the PC app's Window (framework_gui.py)."""

    def _save_overview_layout(self):
        board = self.overview_board
        self.card_order['overview'] = [item.card_id for item in board.cards]
        self.card_grid['overview'] = board.grid()
        self.collapsed_cards['overview'] = {item.card_id: item.collapsed for item in board.cards}
        self._save_settings()

    def _save_collapsed(self, section, card):
        self.collapsed_cards.setdefault(section, {})[card.card_id] = card.collapsed
        self._save_settings()

    def _overview(self):
        page, layout = self._scroll_page()
        box, col = card('Connections')
        # One line each, with the same status pills the Frame's Tweaks page uses.
        self.service_label, self.frame_label = pill('off', 'Connecting'), pill('off', 'Connecting')
        self.steam_label, self.steamvr_label = pill(), pill()
        # The Frame's SSH address (Settings → PC App changes it); selectable, to copy.
        self.address_label = QLabel(self.frame_host)
        self.address_label.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
        grid = QGridLayout()
        grid.setHorizontalSpacing(14)
        grid.setVerticalSpacing(9)
        grid.setColumnStretch(2, 1)
        for index, (caption, label) in enumerate((('Address', self.address_label), ('PC service', self.service_label),
                                                  ('Frame', self.frame_label), ('Steam', self.steam_label),
                                                  ('SteamVR', self.steamvr_label))):
            grid.addWidget(QLabel(caption, objectName='muted'), index, 0)
            grid.addWidget(label, index, 1)
        col.addLayout(grid)
        # A shell on the Frame, in this PC's own terminal app, with the app's key: beside Refresh.
        self.terminal_button = self._symbol_button('terminal', 'Open a terminal on the Frame', self.open_frame_terminal,
                                                   octagon=True)
        self.terminal_button.setToolTip('Open Terminal: a terminal on this PC, signed in to the Frame over SSH as the PC App is.')
        self.terminal_label = QLabel('', objectName='muted')
        self.terminal_label.setWordWrap(True)
        self.terminal_label.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
        self.terminal_label.hide()
        col.addWidget(self.terminal_label)
        self.refresh_button = self._symbol_button('refresh', 'Refresh connections', self.refresh_all, octagon=True)
        box.set_header_action(self.terminal_button)
        box.set_header_action(self.refresh_button)
        self.fixed_cards = {'connections': box}

        box, col = card('Desktop Capture')
        box.card_id = 'desktop_capture'
        self.capture_label = QLabel('Checking', objectName='metric')
        self.capture_label.setMinimumHeight(32)
        self.capture_reason = QLabel('', objectName='muted')
        self.capture_reason.setWordWrap(True)
        self.hangs_label = QLabel('Stuck captures: —', objectName='muted')
        self.hangs_label.setWordWrap(True)
        col.addWidget(self.capture_label)
        col.addWidget(self.capture_reason)
        col.addWidget(self.hangs_label)
        self.repair_button = QPushButton('Restart Steam and SteamVR', objectName='danger')
        self.repair_button.setToolTip('Closes Steam and SteamVR, then starts both again. Running PC games may be interrupted.')
        self.repair_button.clicked.connect(self.confirm_repair)
        self.repair_label = QLabel('', objectName='muted')
        self.repair_label.setWordWrap(True)
        col.addWidget(self.repair_label)
        # Prevention first, then recovery. Off until the PC service reports whether it is installed.
        self.protection_switch = ThemedSwitch('Capture Protection', progress=True)
        self.protection_switch.setToolTip('Keeps SteamVR Status from taking focus, which hangs the PC desktop capture.')
        self.protection_switch.setEnabled(False)
        self.protection_switch.toggled.connect(self.set_prevention)
        col.addWidget(self.protection_switch)
        self.auto_repair_switch = ThemedSwitch('Auto-Restart When Stuck', progress=True)
        self.auto_repair_switch.setToolTip('Restarts Steam and SteamVR when desktop capture stays stuck, never while a '
                                           'game is running, at most 3 times a day and 30 minutes apart.')
        self.auto_repair_switch.toggled.connect(self.set_auto_repair)
        col.addWidget(self.auto_repair_switch)
        self.auto_repair_label = QLabel('', objectName='muted')
        self.auto_repair_label.setWordWrap(True)
        self.auto_repair_label.hide()
        col.addWidget(self.auto_repair_label)
        col.addStretch(1)
        repair_row = row(self.repair_button)
        repair_row.addStretch()
        col.addLayout(repair_row)
        box._finished = True  # the stretch above keeps the button on the bottom edge
        self.fixed_cards['desktop_capture'] = box
        # Their readings keep updating while removed, so they are built once and only hidden.
        for name, item in self.fixed_cards.items():
            item.set_header_action(self._remove_widget_button(name))
            item.hide()
        cards = [self._dashboard_card(name) for name in self.dashboard_widgets]
        for item in cards:
            item.collapse_changed = lambda target=item: self._save_collapsed('overview', target)
            item.set_collapsed(bool(self.collapsed_cards.get('overview', {}).get(item.card_id)), save=False)
        self.overview_board = OverviewBoard(cards, self._save_overview_layout,
                                            self.card_grid.get('overview'), default_span=4)
        layout.addWidget(self.overview_board)
        layout.addStretch()
        return page

    def open_frame_terminal(self):
        try:
            terminal.launch(self.frame_host, SSH_SHARED)
        except (RuntimeError, ValueError, OSError) as exc:
            self.terminal_label.setText(str(exc))
            self.terminal_label.show()
            return
        self.terminal_label.hide()

    def _with_card_menu(self, name, box):
        """Right-click on a card: Refresh, Collapse/Expand, Remove from Dashboard."""
        if not getattr(box, 'menu_ready', False):
            box.menu_ready = True
            box.setContextMenuPolicy(Qt.ContextMenuPolicy.CustomContextMenu)
            box.customContextMenuRequested.connect(
                lambda point, kind=name, target=box: self._card_menu(kind, target).exec(target.mapToGlobal(point)))
        return box

    def _card_menu(self, name, box):
        menu = QMenu(box)
        menu.addAction('Refresh', self.refresh_all if name == 'connections' else self.refresh_dashboard_widgets)
        menu.addAction('Expand' if box.collapsed else 'Collapse', box.toggle_collapse)
        menu.addSeparator()
        menu.addAction('Remove from Dashboard', lambda: self.remove_dashboard_widget(name))
        return menu

    def _remove_widget_button(self, name):
        remove = self._symbol_button('close', 'Remove ' + DASHBOARD_MODULES[name][0] + ' from Dashboard',
                                     lambda _checked=False, kind=name: self.remove_dashboard_widget(kind), octagon=True)
        remove.setToolTip('Remove widget from Dashboard')
        return remove

    def _dashboard_card(self, name):
        """A live widget: a headline, its readings, then what can be changed from here. Everything is
        shown and done here: the Dashboard never sends you to another page."""
        if name in self.fixed_cards:
            self.dashboard_widget_cards[name] = self.fixed_cards[name]
            return self._with_card_menu(name, self.fixed_cards[name])
        title, _target = DASHBOARD_MODULES[name]
        box, col = card(title)
        self._with_card_menu(name, box)
        if isinstance(getattr(self, 'colors', None), dict):
            box.set_chevron_color(self.colors['accent'])
        box.card_id = 'widget_' + name
        box.default_units = 5
        box.headline = QLabel('—', objectName='metric')
        box.headline.setMinimumHeight(32)
        col.addWidget(box.headline)
        if name == 'diagnostics':
            box.headline.hide()  # nine readings, each with its meter, say it all
            box.default_units = 9
        box.readings = {}
        grid = QGridLayout()
        grid.setHorizontalSpacing(12)
        grid.setVerticalSpacing(6)
        grid.setColumnStretch(2, 1)
        index = 0
        for key, label, meter in DASHBOARD_READINGS.get(name, ()):
            if key in DASHBOARD_BREAKS.get(name, ()):
                divider = QFrame(objectName='cardDivider')
                divider.setFixedHeight(1)
                grid.addWidget(divider, index, 0, 1, 3)
                index += 1
            caption = QLabel(label, objectName='muted')
            value = QLabel('—', objectName='reading')
            grid.addWidget(caption, index, 0)
            grid.addWidget(value, index, 1)
            bar = None
            if meter:
                bar = QProgressBar(objectName='readingMeter')
                bar.setRange(0, 100)
                bar.setTextVisible(False)
                bar.setFixedHeight(8)
                grid.addWidget(bar, index, 2)
            box.readings[key] = (value, bar)
            index += 1
        col.addLayout(grid)
        box.summary = QLabel('', objectName='muted')
        box.summary.setWordWrap(True)
        box.summary.hide()
        col.addWidget(box.summary)
        buttons, box.switches, box.controls = [], {}, []
        def button(label, callback, tip=''):
            item = QPushButton(label)
            item.setToolTip(tip)
            item.clicked.connect(lambda _checked=False: callback())
            buttons.append(item)
            box.controls.append(item)
            return item
        def switch(key, label, apply, tip=''):
            # Something that is on or off is a switch, as on the Frame. Only a click acts: the
            # readings set its position without sending anything back.
            item = ThemedSwitch(label)
            item.setToolTip(tip)
            item.clicked.connect(lambda checked: apply(checked))
            col.addWidget(item)
            box.switches[key] = item
            box.controls.append(item)
            return item
        def picker(caption, accessible, chosen, row_index, pickers):
            item = polish_popup(QComboBox())
            item.setAccessibleName(accessible)
            item.setMinimumContentsLength(14)
            item.activated.connect(lambda index, target=item: chosen(target, index))
            pickers.addWidget(QLabel(caption, objectName='muted'), row_index, 0)
            pickers.addWidget(item, row_index, 1)
            box.controls.append(item)
            return item
        def picker_grid():
            pickers = QGridLayout()
            pickers.setHorizontalSpacing(12)
            pickers.setVerticalSpacing(8)
            pickers.setColumnStretch(1, 1)
            col.addLayout(pickers)
            return pickers
        rpc = lambda action, arg: self._widget_rpc(action, arg)
        controls_change = lambda path: lambda on: rpc('set_controls', {'changes': [[path, on]]})
        if name == 'clipboard':
            button('To Frame', self.send_clipboard_to_frame, "Send this PC's clipboard text to the Frame")
            button('From Frame', self.receive_clipboard_from_frame, "Copy the Frame's clipboard text to this PC")
        elif name == 'files':
            # A small Transfer: the Frame's newest files to bring over, and PC files to send (or drop).
            box.headline.hide()
            box.default_units = 7
            box.frame_folder = QLabel('Frame Transfer folder', objectName='muted')
            box.frame_folder.setWordWrap(True)
            col.addWidget(box.frame_folder)
            box.frame_files = FileDropList(lambda paths: self._dashboard_send_files(box, paths))
            box.frame_files.setObjectName('dashboardFiles')
            box.frame_files.setAccessibleName("The Frame's newest files")
            box.frame_files.setSelectionMode(QAbstractItemView.SelectionMode.ExtendedSelection)
            box.frame_files.setMinimumHeight(110)
            box.frame_files.setToolTip('Drop files here to send them to the Frame')
            box.frame_files.itemDoubleClicked.connect(lambda _item: self._dashboard_get_files(box))
            box.frame_files.itemSelectionChanged.connect(lambda: box.get_button.setEnabled(
                bool(box.frame_files.selectedItems()) and box.send_button.isEnabled()))
            col.addWidget(box.frame_files, 1)
            box.transfer_note = QLabel('', objectName='muted')
            box.transfer_note.setWordWrap(True)
            box.transfer_note.hide()
            col.addWidget(box.transfer_note)
            box.send_button = button('Send to Frame…', lambda: self._dashboard_send_files(box),
                                     "Pick files on this PC to send to the Frame's Transfer folder")
            box.get_button = button('Get from Frame', lambda: self._dashboard_get_files(box),
                                    "Bring the selected Frame files to this PC's Transfer folder")
            # This PC's own Transfer folder opens with the Frame away too.
            box.set_header_action(self._symbol_button(
                'folder', 'Open PC Folder', lambda: QDesktopServices.openUrl(QUrl.fromLocalFile(str(self.pc_folder))),
                octagon=True))
        elif name == 'compatibility':
            button('Check Conflicts', self.check_conflicts)
        elif name == 'devices':
            switch('bluetooth', 'Bluetooth', lambda on: rpc('set_bluetooth', {'enabled': on}))
        elif name == 'controls':
            switch('aux', 'Use the aux button', controls_change(['aux', 'enabled']))
            switch('knocks', 'Knocks', controls_change(['knocks', 'enabled']), 'Knock a controller on something, twice or three times')
            switch('taps', 'Headset taps', controls_change(['taps', 'enabled']), 'Tap the side of the headset with a finger')
        elif name == 'capture':
            box.record_button = button('Record', lambda: rpc('capture_toggle', {}), 'Start or stop a recording')
            switch('record', 'Recording Capture', lambda on: rpc('set_capture_parts', {'parts': {'record': on}}))
            switch('screenshots', 'Screenshot Capture', lambda on: rpc('set_capture_parts', {'parts': {'screenshots': on}}))
            switch('block_passthrough', 'Block Passthrough while Recording',
                   lambda on: rpc('set_recording', {'changes': {'block_passthrough': on}}))
            switch('to_pc', 'Copy Recordings to PC', lambda on: rpc('set_recording', {'changes': {'to_pc': on}}))
            # While recording, its time counts up between readings.
            box.recording_from = None
            box.clock = QTimer(box)
            box.clock.setInterval(1000)
            box.clock.timeout.connect(lambda: self._show_recording_time(box))
        elif name == 'customization':
            box.headline.hide()  # the picker names the theme
            pickers = picker_grid()
            box.theme_picker = picker('Theme', 'Theme', lambda target, index: self._choose_theme(target, index), 0, pickers)
            switch('takeover', 'Use FrameWork Keyboard', lambda on: rpc('set_keyboard_theme', {'changes': {'takeover': on}}))
            switch('system_wide', 'Apply System-Wide', lambda on: rpc('set_system_theme', {'enabled': on}))
            switch('passthrough_theme', 'Match Tint to Theme', lambda on: rpc('set_theme_tint', {'enabled': on}))
        elif name == 'cooling':
            pickers = picker_grid()
            box.profile_picker = picker('Fan', 'Fan profile', lambda _target, index: self._choose_fan_profile(box, index),
                                        0, pickers)
            box.performance_picker = picker('Performance', 'Performance profile',
                                            lambda target, index: self._choose_performance(target, index), 1, pickers)
            for label, ident in PERFORMANCE:
                box.performance_picker.addItem(label, ident)
        elif name == 'apps':
            # Launchers for the Panel's apps, and each folder as a menu of its own.
            box.launchers = QWidget()
            box.launcher_grid = QGridLayout(box.launchers)
            box.launcher_grid.setContentsMargins(0, 0, 0, 0)
            box.launcher_grid.setSpacing(6)
            box.launcher_keys = None
            col.addWidget(box.launchers)
        col.addStretch(1)
        if name in ('cooling', 'customization', 'apps') or box.switches:
            col.addSpacing(12)  # (clear of the card's resize grip at its corner)
        box.buttons = buttons
        actions = row(*buttons)
        actions.setSpacing(8)
        actions.addStretch()
        col.addLayout(actions)
        box._finished = True  # the stretch above already keeps the actions on the bottom edge
        box.set_header_action(self._remove_widget_button(name))
        self.dashboard_widget_cards[name] = box
        return box

    def _choose_fan_profile(self, box, index):
        selected = box.profile_picker.itemData(index)
        if not isinstance(selected, str):
            return
        if selected.startswith('saved:'):
            self._widget_rpc('use_cooling_profile', {'id': selected[6:]})
        else:
            self._widget_rpc('set_cooling_profile', {'profile': selected})

    def _choose_performance(self, picker, index):
        selected = picker.itemData(index)
        if isinstance(selected, str):
            self._widget_rpc('set_performance_profile', {'profile': selected})

    def _choose_theme(self, picker, index):
        selected = picker.itemData(index)
        if isinstance(selected, str):
            self._widget_rpc('set_theme', {'theme': selected})

    def _launch_app(self, folder_id, key):
        self._widget_rpc('activate_member', {'folder_id': folder_id, 'key': key})

    def _show_recording_time(self, box):
        if box.recording_from is None:
            box.clock.stop()
            return
        seconds = max(0, int(time.monotonic() - box.recording_from))
        hours, minutes = divmod(seconds // 60, 60)
        clock = (f'{hours}:{minutes:02}' if hours else str(minutes)) + f':{seconds % 60:02}'
        box.headline.setText('Recording · ' + clock)

    # ---- Files: the same transfers as Utilities (its queue shows them too), from a smaller place ----

    def _dashboard_files(self, box):
        """The Frame's Transfer folder from the last reading, or None (with a note on the widget)."""
        remote = (self.dashboard_live or {}).get('files') or {}
        folder = remote.get('path')
        folder = frame_absolute(folder) if isinstance(folder, str) else None
        if remote.get('unavailable') or not folder or not isinstance(remote.get('names'), list) or \
                not (folder == FRAME_HOME or folder.startswith(FRAME_HOME + '/')):
            self._dashboard_transfer_note(box, "Wait for the Frame's Transfer folder to load.")
            return None
        return folder, remote

    def _dashboard_transfer_note(self, box, text):
        box.transfer_note.setText(text)
        box.transfer_note.setVisible(bool(text))

    def _dashboard_send_files(self, box, paths=None):
        if paths is None:
            if self._dashboard_files(box) is None:
                return
            paths, _filter = QFileDialog.getOpenFileNames(self, 'Send to Frame', str(self.pc_folder))
        located = self._dashboard_files(box) if paths else None
        if located is None:
            return
        folder, remote = located
        if len(paths) > 20:
            self._dashboard_transfer_note(box, 'Send up to 20 files at a time.')
            return
        sources = {}
        for path in paths:
            source = Path(path)
            try:
                if source.is_symlink() or not source.is_file() or not 0 <= source.stat().st_size <= MAX_TRANSFER_FILE:
                    raise OSError
            except OSError:
                self._dashboard_transfer_note(box, f'{source.name} can’t be sent: send folders from Utilities.')
                return
            if source.name in sources:
                self._dashboard_transfer_note(box, f'Two files are named {source.name}.')
                return
            sources[source.name] = source
        for label, target in self._plan_transfers(list(sources), set(remote['names']), 'the Frame') or ():
            self._queue_transfer({'label': label, 'side': 'Frame', 'local': str(sources[label]),
                                  'remote': folder + '/' + target})

    def _dashboard_get_files(self, box):
        files = [item.data(Qt.ItemDataRole.UserRole) for item in box.frame_files.selectedItems()]
        files = [item for item in files if isinstance(item, dict)]
        if not files:
            self._dashboard_transfer_note(box, 'Select files from the Frame first.')
            return
        located = self._dashboard_files(box)
        if located is None:
            return
        folder, _remote = located
        if len(files) > 20:
            self._dashboard_transfer_note(box, 'Get up to 20 files at a time.')
            return
        try:
            paths = {}
            for file in files:
                name = file.get('name')
                if (not self._file_name_ok(name) or file.get('path') != folder + '/' + name or
                        not isinstance(file.get('size'), int) or not 0 <= file['size'] <= MAX_TRANSFER_FILE):
                    raise ValueError('Frame returned an invalid file path')
                paths[name] = file['path']
            target = Path(self.pc_folder)
            target.mkdir(parents=True, exist_ok=True)
            existing = {entry.name for entry in target.iterdir()}
            for name, output in self._plan_transfers(list(paths), existing, 'this PC') or ():
                self._queue_transfer({'label': name, 'side': 'PC', 'local': str(target / output),
                                      'remote': paths[name]})
        except (OSError, ValueError) as exc:
            self._dashboard_transfer_note(box, str(exc)[:200])

    def _show_transfer_on_dashboard(self, job, text):
        """A transfer's progress, on the Files widget too."""
        box = getattr(self, 'dashboard_widget_cards', {}).get('files')
        if box is None or not hasattr(box, 'transfer_note'):
            return
        self._dashboard_transfer_note(box, job['label'] + (' → Frame: ' if job['side'] == 'Frame' else ' → PC: ') + text)
        if text.startswith('Complete') and job['side'] == 'Frame':
            self.refresh_dashboard_widgets()  # it is one of the newest there now

    def _widget_rpc(self, action, arg):
        """Run a Frame action from a widget, then show the new readings."""
        def done(value):
            if isinstance(value, dict) and 'config' in value:
                self.frame_config = value['config']
            self.message.setText('')
            self.refresh_dashboard_widgets()  # (after any reading already on its way)
        def failed(exc):
            self.message.setText('Frame: ' + str(exc)[:160])
            self._update_dashboard_widgets()  # a switch that was refused goes back
        self._frame_rpc(action, arg, done, failed)

    def show_widget_menu(self):
        menu = polish_popup(QMenu(self))
        for name, (title, _target) in DASHBOARD_MODULES.items():
            present = name in self.dashboard_widgets
            action = menu.addAction(title + ('  ·  on Dashboard' if present else ''))
            action.setEnabled(not present)
            action.triggered.connect(lambda _checked=False, kind=name: self.add_dashboard_widget(kind))
        menu.exec(self.add_widget_button.mapToGlobal(QPoint(0, self.add_widget_button.height())))

    def add_dashboard_widget(self, name):
        if name not in DASHBOARD_MODULES or name in self.dashboard_widgets:
            return
        self.dashboard_widgets.append(name)
        item = self._dashboard_card(name)
        item.collapse_changed = lambda target=item: self._save_collapsed('overview', target)
        self.overview_board.add_card(item)
        self._update_dashboard_widgets()
        self.refresh_dashboard_widgets()
        self._save_overview_layout()

    def remove_dashboard_widget(self, name):
        if name not in self.dashboard_widgets:
            return
        self.dashboard_widgets.remove(name)
        item = self.dashboard_widget_cards.pop(name)
        self.overview_board.remove_card(item)
        item.hide()
        if name not in self.fixed_cards:
            item.deleteLater()
        self._save_overview_layout()

    def _update_dashboard_widgets(self):
        modules = (self.frame_config or {}).get('modules', {})
        live = self.dashboard_live or {}
        online = bool(modules) and getattr(self, '_frame_online', True)
        for name, item in self.dashboard_widget_cards.items():
            if name in self.fixed_cards:
                continue  # Connections and Desktop Capture update with the PC status
            def show(key, text, percent=None, card=item, tip=''):
                value, bar = card.readings[key]
                value.setText(text)
                value.setToolTip(tip)
                if bar is not None:
                    bar.setVisible(percent is not None)
                    if percent is not None:
                        bar.setValue(max(0, min(100, round(percent))))
            def turn(key, on, enabled=True, card=item):
                with QSignalBlocker(card.switches[key]):
                    card.switches[key].setChecked(on is True)
                card.switches[key].setEnabled(enabled)
            def choose(picker, choices, selected):
                with QSignalBlocker(picker):
                    current = [(picker.itemText(i), picker.itemData(i)) for i in range(picker.count())]
                    if current != choices:
                        picker.clear()
                        for label, ident in choices:
                            picker.addItem(label, ident)
                    picker.setCurrentIndex(picker.findData(selected))
            note = ''
            config = modules.get('dock_folders' if name == 'apps' else name, {})
            frame_module = name in FRAME_WIDGETS
            # Capture's own switches turn it on, so it is never "turned off" here.
            module_on = name == 'capture' or (bool(config) and config.get('enabled') is not False)
            if frame_module:
                for control in item.controls:
                    control.setEnabled(online and module_on)
                if not (online and module_on):
                    for key in item.readings:
                        show(key, '—')
                    if name == 'capture':
                        item.recording_from = None  # its clock stops with the readings
            if frame_module and not online:
                headline, note = 'Frame unavailable', 'Readings appear when the Frame is reachable.'
            elif frame_module and not module_on:
                headline, note = 'Disabled', 'This module is turned off in the Modules tab.'
            elif name == 'clipboard':
                text = QApplication.clipboard().text()
                headline = f'{len(text):,} characters' if text else 'Clipboard empty'
                show('preview', (text.strip().splitlines() or [''])[0][:60] or '—')
            elif name == 'files':
                headline = ''
                remote = live.get('files') or {}
                ready = online and bool(remote.get('path')) and not remote.get('unavailable')
                item.send_button.setEnabled(ready)
                item.frame_files.setEnabled(ready)
                item.get_button.setEnabled(ready and bool(item.frame_files.selectedItems()))
                older = bool(remote) and not remote.get('unavailable') and not remote.get('path')
                item.frame_folder.setText(
                    'Frame unavailable' if not online else
                    'Update FrameWork on the Frame to transfer from here' if older else
                    'On the Frame, in ' + frame_display(frame_absolute(remote['path']) or remote['path']) if ready else
                    'Checking the Frame’s Transfer folder')
                newest = [entry for entry in remote.get('newest') or [] if isinstance(entry, dict)] if ready else []
                shown = (ready, [(entry.get('name'), entry.get('path'), entry.get('size')) for entry in newest])
                if shown != getattr(item, 'files_shown', None):
                    item.files_shown = shown
                    chosen = {entry.data(Qt.ItemDataRole.UserRole).get('path') for entry in item.frame_files.selectedItems()}
                    item.frame_files.clear()
                    for entry in newest:
                        size = entry.get('size')
                        row_item = QListWidgetItem(str(entry.get('name', '')) +
                                                   (f'  ·  {_size(size)}' if isinstance(size, int) else ''))
                        row_item.setData(Qt.ItemDataRole.UserRole, entry)
                        item.frame_files.addItem(row_item)
                        row_item.setSelected(entry.get('path') in chosen)
                    if ready and not newest:
                        empty = QListWidgetItem('Nothing here yet: drop files to send them')
                        empty.setFlags(Qt.ItemFlag.NoItemFlags)
                        item.frame_files.addItem(empty)
            elif name == 'compatibility':
                text = self.conflicts_label.text()
                headline = 'No conflicts' if 'none' in text.lower() or 'no conflict' in text.lower() else 'Review'
                note = text
            elif name == 'apps':
                self._update_launchers(item, config)
                apps = len(config.get('root_members', []))
                headline = f"{apps} app" + ('' if apps == 1 else 's')
            elif name == 'cooling':
                data = live.get('cooling', {})
                temp = (data.get('hottest') or {}).get('celsius')
                rpm, pwm, pwm_max = data.get('rpm_estimate'), data.get('pwm'), data.get('pwm_max')
                profile = str(config.get('profile', 'stock'))
                headline = f'{temp:.0f} °C' if isinstance(temp, (int, float)) else 'Checking'
                speed = fan_percent(pwm, pwm_max) if isinstance(pwm, (int, float)) and pwm_max else None
                show('fan', ' · '.join(part for part in (f'{rpm:,} RPM' if isinstance(rpm, int) else '',
                                                         f'{speed}%' if speed is not None else '') if part) or '—',
                     speed)
                show('temperature', f'{temp:.1f} °C' if isinstance(temp, (int, float)) else '—',
                     temp if isinstance(temp, (int, float)) else None)
                saved = [entry for entry in config.get('saved_profiles', [])
                         if isinstance(entry, dict) and isinstance(entry.get('id'), str)]
                active_saved = config.get('active_profile', '') if profile == 'custom' else ''
                ids = [(entry['id'], str(entry.get('name', ''))[:40]) for entry in saved]
                choices = [('Stock', 'stock'), ('Quiet', 'quiet'), ('Balanced', 'balanced'),
                           ('Performance', 'performance'), ('Full', 'full')]
                # As the Cooling module lists them: a custom curve not saved under a name is a
                # choice only while it is the one in use (10-cooling.js).
                if profile == 'custom' and not any(ident == active_saved for ident, _label in ids):
                    choices.append(('Custom', 'custom'))
                choices += [(label or 'Custom', 'saved:' + ident) for ident, label in ids]
                choose(item.profile_picker, choices, 'saved:' + active_saved if active_saved else profile)
                choose(item.performance_picker, list(PERFORMANCE), config.get('performance', 'stock'))
            elif name == 'customization':
                headline = ''
                themes = [(str(theme.get('name') or theme['id'])[:40], theme['id']) for theme in theme_catalog(config)
                          if isinstance(theme, dict) and isinstance(theme.get('id'), str)]
                choose(item.theme_picker, themes, config.get('theme', 'classic'))
                keyboard = config.get('keyboard') if isinstance(config.get('keyboard'), dict) else {}
                turn('takeover', keyboard.get('takeover'))
                turn('system_wide', config.get('system_wide') is True)
                turn('passthrough_theme', config.get('passthrough_theme'))
            elif name == 'capture':
                data = live.get('capture') or {}
                capture = config if isinstance(config, dict) else {}
                parts = {part: capture.get('enabled', True) is not False and capture.get(part, True) is not False
                         for part in ('record', 'screenshots')}
                recording = {'block_passthrough': True, 'to_pc': False,
                             **(capture.get('recording') if isinstance(capture.get('recording'), dict) else {})}
                turn('record', parts['record'])
                turn('screenshots', parts['screenshots'])
                turn('block_passthrough', recording['block_passthrough'], parts['record'])
                turn('to_pc', recording['to_pc'], parts['record'])
                running = data.get('recording') is True
                item.record_button.setText('Stop' if running or data.get('stopping') else 'Record')
                item.record_button.setEnabled(parts['record'] and bool(data) and not data.get('stopping'))
                seconds = data.get('seconds')
                item.recording_from = (time.monotonic() - seconds if running and isinstance(seconds, int) else None)
                last = data.get('last')
                show('last', str(last)[:60] if isinstance(last, str) and last else '—')
                if data.get('error'):
                    note = str(data['error'])[:160]
                if item.recording_from is not None:
                    item.clock.start()
                    self._show_recording_time(item)
                    headline = item.headline.text()
                else:
                    item.clock.stop()
                    headline = ('Stopping…' if data.get('stopping') else 'Ready to record' if parts['record']
                                else 'Screenshots only' if parts['screenshots'] else 'Capture is off')
            elif name == 'diagnostics':
                data = live.get('diagnostics', {})
                number = lambda value: isinstance(value, (int, float)) and not isinstance(value, bool)
                battery = (data.get('battery') or {}).get('percent')
                if not number(battery) and isinstance(self._battery, dict):
                    battery = self._battery.get('percent')
                headline = ''
                show('battery', f'{battery}%' if number(battery) else '—', battery if number(battery) else None)
                for key, field in (('cpu', 'cpu_percent'), ('gpu', 'gpu_percent')):
                    value = data.get(field)
                    show(key, f'{value:.0f}%' if number(value) else '—', value if number(value) else None)
                memory = data.get('memory') or {}
                used, total = memory.get('used_mib'), memory.get('total_mib')
                show('memory', f'{used / 1024:.1f} GiB used' if number(used) and total else '—',
                     100 * used / total if number(used) and total else None,
                     tip=f'{used / 1024:.1f} GiB used of {total / 1024:.1f} GiB' if number(used) and total else '')
                for key, field in (('system_disk', 'system_storage'), ('user_disk', 'storage')):
                    disk = data.get(field) or {}
                    free, size = disk.get('free_gib'), disk.get('total_gib')
                    # The meter fills with free space.
                    show(key, f'{free:.0f} GiB free' if number(free) and free >= 10 else
                         f'{free:.1f} GiB free' if number(free) and size else '—',
                         100 * free / size if number(free) and size else None,
                         tip=f'{free:.1f} GiB free of {size:.0f} GiB' if number(free) and size else '')
                for key, field in (('cpu_temp', 'cpu_temp_c'), ('gpu_temp', 'gpu_temp_c')):
                    value = data.get(field)  # the meter runs to 100 °C
                    show(key, f'{value:.1f} °C' if number(value) else '—', value if number(value) else None)
                fan = data.get('fan_percent')
                show('fan', f'{fan}%' if number(fan) else '—', fan if number(fan) else None)
            elif name == 'devices':
                bt = live.get('devices', {})
                if not bt.get('available'):
                    headline = 'Bluetooth unavailable' if bt else 'Checking'
                else:
                    headline = 'Bluetooth on' if bt.get('enabled') else 'Bluetooth off'
                show('connected', str(bt.get('connected', 0)) if bt.get('available') else '—')
                turn('bluetooth', bt.get('enabled'), bool(bt.get('available')))
            elif name == 'controls':
                data = live.get('controls', {})
                headline, note = controls_widget(data)
                ready = bool(data) and data.get('available') is not False
                turn('aux', data.get('aux'), ready and not data.get('aux_conflict'))
                item.switches['aux'].setToolTip('Frame Aux Shortcuts has the aux button' if data.get('aux_conflict') else '')
                turn('knocks', data.get('knocks'), ready)
                turn('taps', data.get('taps'), ready)
                show('calibrated', f"{len(data.get('calibrated', []))} knock types" if data else '—')
                last = data.get('last') or {}
                show('last', (('' if last.get('ok') else 'Failed: ') + str(last.get('text', ''))[:60]) if last else '—')
            else:
                headline = '—'
            item.headline.setText(headline)
            item.summary.setText(note)
            item.summary.setVisible(bool(note))

    def _update_launchers(self, item, dock):
        """The Apps widget's buttons: the Panel's apps, then its folders as menus. Rebuilt only when they change."""
        def entries(members):
            return [(m['key'], str(m.get('label') or m['key'])) for m in members or []
                    if isinstance(m, dict) and isinstance(m.get('key'), str)]
        apps = entries(dock.get('root_members'))[:MAX_LAUNCHERS]
        folders = [(f['id'], str(f.get('name') or 'Folder'), entries(f.get('members')))
                   for f in dock.get('folders') or [] if isinstance(f, dict) and isinstance(f.get('id'), str)]
        signature = (apps, folders)
        if signature == item.launcher_keys:
            return
        item.launcher_keys = signature
        while item.launcher_grid.count():
            old = item.launcher_grid.takeAt(0).widget()
            if old is not None:
                if old in item.controls:
                    item.controls.remove(old)
                old.deleteLater()
        def add(widget):
            index = item.launcher_grid.count()
            item.launcher_grid.addWidget(widget, index // 2, index % 2)
            item.controls.append(widget)
        def short(text):
            return text if len(text) <= 22 else text[:21] + '…'
        for key, label in apps:
            launcher = QPushButton(short(label))
            launcher.setToolTip('Open ' + label + ' on the Frame')
            launcher.clicked.connect(lambda _checked=False, target=key: self._launch_app('@panel', target))
            add(launcher)
        for folder_id, label, members in folders:
            launcher = QPushButton(short(label))
            launcher.setToolTip(label + ': its apps')
            menu = polish_popup(QMenu(launcher))
            for key, app_label in members:
                menu.addAction(app_label, lambda target=key, folder=folder_id: self._launch_app(folder, target))
            if not members:
                menu.addAction('Empty folder').setEnabled(False)
            launcher.setMenu(menu)
            add(launcher)
        if not apps and not folders:
            empty = QLabel('Add apps to the Panel to open them from here.', objectName='muted')
            empty.setWordWrap(True)
            item.launcher_grid.addWidget(empty, 0, 0, 1, 2)

    def refresh_dashboard_widgets(self):
        if self.dashboard_refreshing:
            # A widget added (or a switch changed) while readings are on their way: read again after.
            self.dashboard_refresh_again = True
            return
        if (not self.isVisible() or self._current_tab() != TAB_DASHBOARD or
                not self.dashboard_widgets or not self.frame_config):
            return
        self.dashboard_refresh_again = False
        requested = [name for name in self.dashboard_widgets if name in LIVE_WIDGETS]
        if not requested:
            self._update_dashboard_widgets()
            return
        self.dashboard_refreshing = True
        def again():
            self.dashboard_refreshing = False
            if getattr(self, 'dashboard_refresh_again', False):
                self.refresh_dashboard_widgets()
        def finished(value):
            if isinstance(value, dict):
                self.dashboard_live = value
            self._update_dashboard_widgets()
            again()
        def failed(error):
            again()
        def older(error):
            # A Frame from before Capture's widget: everything else it can answer.
            if 'capture' in requested and 'Invalid dashboard widgets' in str(error):
                self._frame_rpc('dashboard_status', {'widgets': [n for n in requested if n != 'capture']},
                                finished, failed)
                return True  # nothing to tell: the status line stays as it was
            else:
                failed(error)
        self._frame_rpc('dashboard_status', {'widgets': requested}, finished, older)
