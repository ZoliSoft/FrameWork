"""The Dashboard tab: its cards, their readings and the widget menu."""
import itertools
from PySide6.QtCore import QPoint, QSignalBlocker, QUrl, Qt
from PySide6.QtGui import QDesktopServices
from PySide6.QtWidgets import QApplication, QComboBox, QFrame, QGridLayout, QLabel, QMenu, QProgressBar, QPushButton
from pathlib import Path
from . import terminal
from .common import DASHBOARD_BREAKS, DASHBOARD_MODULES, DASHBOARD_READINGS, SSH_SHARED, TAB_DASHBOARD
from .widgets import card, OverviewBoard, ThemedSwitch, controls_widget, pill, row
from .theme import polish_popup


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
        """A live widget: one headline reading, labelled readings with meters, then its actions.
        Everything is shown and done here: the Dashboard never sends you to another page."""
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
        col.addStretch(1)
        buttons = []
        def button(label, callback, tip=''):
            item = QPushButton(label)
            item.setToolTip(tip)
            item.clicked.connect(lambda _checked=False: callback())
            buttons.append(item)
            return item
        def switch(label, apply, tip=''):
            # Something that is on or off is a switch, as on the Frame. Only a click acts: the
            # readings set its position without sending anything back.
            item = ThemedSwitch(label)
            item.setToolTip(tip)
            item.clicked.connect(lambda checked: apply(checked))
            buttons.append(item)
            return item
        box.toggle = None
        if name == 'clipboard':
            button('To Frame', self.send_clipboard_to_frame, "Send this PC's clipboard text to the Frame")
            button('From Frame', self.receive_clipboard_from_frame, "Copy the Frame's clipboard text to this PC")
        elif name == 'files':
            button('Open PC Folder', lambda: QDesktopServices.openUrl(QUrl.fromLocalFile(self.pc_folder)))
        elif name == 'compatibility':
            button('Check Conflicts', self.check_conflicts)
        elif name == 'devices':
            box.toggle = switch('Bluetooth', lambda on: self._widget_rpc('set_bluetooth', {'enabled': on}))
        elif name == 'controls':
            box.toggle = switch('Knocks', lambda on: self._widget_rpc('set_controls', {'changes': [
                [['knocks', 'enabled'], on]]}), 'Knocks on the headset or a surface')
        elif name == 'cooling':
            box.profile_picker = polish_popup(QComboBox())
            box.profile_picker.setAccessibleName('Fan profile')
            box.profile_picker.setMinimumContentsLength(16)
            box.profile_picker.activated.connect(lambda index: self._choose_fan_profile(box, index))
            col.addWidget(box.profile_picker)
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

    def _widget_rpc(self, action, arg):
        """Run a Frame action from a widget, then show the new readings."""
        def done(value):
            if isinstance(value, dict) and 'config' in value:
                self.frame_config = value['config']
            self.message.setText('')
            self.dashboard_refreshing = False
            self.refresh_dashboard_widgets()
        self._frame_rpc(action, arg, done, lambda exc: self.message.setText('Frame: ' + str(exc)[:160]))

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
        live = self.dashboard_live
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
            note = ''
            config = modules.get('dock_folders' if name == 'apps' else name, {})
            frame_module = name in ('apps', 'cooling', 'diagnostics', 'devices', 'customization', 'controls')
            if frame_module:
                available = bool(config) and config.get('enabled') is not False and getattr(self, '_frame_online', True)
                for control in item.buttons + ([item.profile_picker] if name == 'cooling' else []):
                    control.setEnabled(available)
                if not available:
                    for key in item.readings:
                        show(key, '—')
            if frame_module and (not config or not getattr(self, '_frame_online', True)):
                headline, note = 'Frame unavailable', 'Readings appear when the Frame is reachable.'
            elif frame_module and config.get('enabled') is False:
                headline, note = 'Disabled', 'This module is turned off in Systems → Panel → Modules.'
            elif name == 'clipboard':
                text = QApplication.clipboard().text()
                headline = f'{len(text):,} characters' if text else 'Clipboard empty'
                show('preview', (text.strip().splitlines() or [''])[0][:60] or '—')
            elif name == 'files':
                try:
                    local = sum(1 for _ in itertools.islice(Path(self.pc_folder).iterdir(), 300))
                except (OSError, ValueError):
                    local = None
                remote = live.get('files', {})
                ready = bool(remote) and not remote.get('unavailable')
                headline = 'Transfer'
                show('pc', f'{local} items' if local is not None else 'Unavailable')
                show('frame', f"{remote.get('files', 0)} files · {remote.get('folders', 0)} folders" if ready else 'Checking')
            elif name == 'compatibility':
                text = self.conflicts_label.text()
                headline = 'No conflicts' if 'none' in text.lower() or 'no conflict' in text.lower() else 'Review'
                note = text
            elif name == 'apps':
                apps = len(config.get('root_members', []))
                headline = f"{apps} app" + ('' if apps == 1 else 's')
                show('folders', str(len(config.get('folders', []))))
                show('hidden', str(len(config.get('ignored_apps', []))))
            elif name == 'cooling':
                data = live.get('cooling', {})
                temp = (data.get('hottest') or {}).get('celsius')
                rpm, pwm, pwm_max = data.get('rpm_estimate'), data.get('pwm'), data.get('pwm_max')
                profile = str(config.get('profile', 'stock'))
                headline = f'{temp:.0f} °C' if isinstance(temp, (int, float)) else 'Checking'
                show('profile', profile.replace('_', ' ').title())
                show('fan', f'{rpm:,} RPM' if isinstance(rpm, int) else '—',
                     100 * pwm / pwm_max if isinstance(pwm, (int, float)) and pwm_max else None)
                show('temperature', f'{temp:.1f} °C' if isinstance(temp, (int, float)) else '—',
                     temp if isinstance(temp, (int, float)) else None)
                saved = [entry for entry in config.get('saved_profiles', [])
                         if isinstance(entry, dict) and isinstance(entry.get('id'), str)]
                active_saved = config.get('active_profile', '') if profile == 'custom' else ''
                ids = [(entry['id'], str(entry.get('name', ''))[:40]) for entry in saved]
                selected = 'saved:' + active_saved if active_saved else profile
                choices = [('Stock', 'stock'), ('Quiet', 'quiet'), ('Balanced', 'balanced'),
                           ('Performance', 'performance'), ('Full', 'full')]
                # As the Cooling module lists them: a custom curve not saved under a name is a
                # choice only while it is the one in use (10-cooling.js).
                if profile == 'custom' and not any(ident == active_saved for ident, _label in ids):
                    choices.append(('Custom', 'custom'))
                choices += [(label or 'Custom', 'saved:' + ident) for ident, label in ids]
                with QSignalBlocker(item.profile_picker):
                    current = [(item.profile_picker.itemText(i), item.profile_picker.itemData(i))
                               for i in range(item.profile_picker.count())]
                    if current != choices:
                        item.profile_picker.clear()
                        for label, ident in choices:
                            item.profile_picker.addItem(label, ident)
                    item.profile_picker.setCurrentIndex(item.profile_picker.findData(selected))
                saved_name = next((label for ident, label in ids if ident == active_saved), '')
                if saved_name or profile == 'custom':
                    show('profile', saved_name or 'Custom')
            elif name == 'customization':
                data = live.get('customization', {})
                headline = self.theme_name.replace('_', ' ').title()
                show('videos', str(data.get('boot_videos', '—')))
                show('splash', str(data.get('splash_images', '—')))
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
                if item.toggle:
                    item.toggle.setEnabled(bool(bt.get('available')))
                    with QSignalBlocker(item.toggle):
                        item.toggle.setChecked(bt.get('enabled') is True)
            elif name == 'controls':
                data = live.get('controls', {})
                headline, note = controls_widget(data)
                show('aux', 'Frame Aux Shortcuts has it' if data.get('aux_conflict') else
                     'On' if data.get('aux') else 'Off' if data else '—')
                show('calibrated', f"{len(data.get('calibrated', []))} knock types" if data else '—')
                last = data.get('last') or {}
                show('last', (('' if last.get('ok') else 'Failed: ') + str(last.get('text', ''))[:60]) if last else '—')
                if item.toggle:
                    item.toggle.setEnabled(bool(data))
                    with QSignalBlocker(item.toggle):
                        item.toggle.setChecked(data.get('knocks') is True)
            else:
                headline = '—'
            item.headline.setText(headline)
            item.summary.setText(note)
            item.summary.setVisible(bool(note))

    def refresh_dashboard_widgets(self):
        if (self.dashboard_refreshing or not self.isVisible() or self._current_tab() != TAB_DASHBOARD or
                not self.dashboard_widgets or not self.frame_config):
            return
        requested = [name for name in self.dashboard_widgets
                     if name in ('cooling', 'diagnostics', 'devices', 'files', 'customization', 'controls')]
        if not requested:
            self._update_dashboard_widgets()
            return
        self.dashboard_refreshing = True
        def finished(value):
            self.dashboard_refreshing = False
            if isinstance(value, dict):
                self.dashboard_live = value
            self._update_dashboard_widgets()
        def failed(_error):
            self.dashboard_refreshing = False
        self._frame_rpc('dashboard_status', {'widgets': requested}, finished, failed)
