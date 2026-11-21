"""The Frame theme on the PC: colours, the icon and state sync."""
import json
import os
import time
import uuid
from PySide6.QtCore import QProcess, QTimer
from PySide6.QtGui import QColor, QPalette
from PySide6.QtWidgets import QApplication
from desktop_utilities import DEFAULT_TRANSFER_FOLDER
from .common import (BACKGROUND_POLL_SECONDS, FRAME_RPC_COMMAND, HERE, ICON, ICON_TEMPLATE, SSH_SHARED,
                     frame_state_serial, parse_frame_status, parse_frame_theme)
from .offline import offline_frame, offline_sync
from .widgets import action_icon, render_icon, themed_svg



def theme_palette(colors, palette):
    """`palette` with the system accent replaced by the theme's. KDE's Breeze style draws keyboard
    focus (a line under a focused tab's name), text selection and links in the desktop's accent
    colour, which no stylesheet rule covers: a purple or blue line under tabs on most desktops."""
    palette = QPalette(palette)
    accent = QColor(colors.get('accent') or '#ff9f43')
    # Dark text on a light accent, white on a dark one.
    on_accent = QColor('#000000' if accent.lightnessF() >= .55 else '#ffffff')
    for group in (QPalette.ColorGroup.Active, QPalette.ColorGroup.Inactive):
        palette.setColor(group, QPalette.ColorRole.Highlight, accent)
        palette.setColor(group, QPalette.ColorRole.HighlightedText, on_accent)
        palette.setColor(group, QPalette.ColorRole.Link, accent)
        palette.setColor(group, QPalette.ColorRole.Accent, accent)
    return palette

class ThemeMixin:
    """Part of the PC app's Window (framework_gui.py)."""

    def _apply_icon(self, colors, persist):
        palette = tuple(colors[key] for key in ('blue', 'accent', 'surface-raised', 'text'))
        if palette == self._icon_palette and (not persist or self._persisted_palette == palette or ICON_TEMPLATE.parent != HERE):
            return
        svg = themed_svg(ICON_TEMPLATE.read_text('utf-8'), colors)
        icon = render_icon(svg)
        self.setWindowIcon(icon)
        QApplication.instance().setWindowIcon(icon)
        self.logo.setPixmap(icon.pixmap(48, 48))
        self._icon_palette = palette
        if persist and ICON_TEMPLATE.parent == HERE and ICON.parent == HERE:
            try:
                if ICON.read_text('utf-8') == svg:
                    self._persisted_palette = palette
                    return
            except FileNotFoundError:
                pass
            temp = ICON.with_name(ICON.name + '.' + uuid.uuid4().hex + '.tmp')
            try:
                temp.write_text(svg, encoding='utf-8')
                os.chmod(temp, 0o644)
                os.replace(temp, ICON)
                self._persisted_palette = palette
            finally:
                temp.unlink(missing_ok=True)

    def apply_theme(self, name, colors, persist_icon=False):
        # Called on every Frame state reply (every few seconds; more on the Bracer view). Restyling
        # repolishes every widget, which cost up to 16% of a core with nothing changing.
        applied = (name, tuple(sorted(colors.items())))
        if applied == getattr(self, '_applied_theme', None):
            if persist_icon:  # the first Frame reply saves the icon even if the palette matched
                try:
                    self._apply_icon(colors, True)
                except (OSError, ValueError) as exc:
                    self.message.setText('Could not update the FrameWork icon: ' + str(exc))
            return
        self._applied_theme = applied
        self.theme_name, self.colors = name, dict(colors)
        c = colors
        if self.frame_view:
            self.frame_view.page().setBackgroundColor(QColor(colors['surface']))
        if self.preview_view:
            self.preview_view.page().setBackgroundColor(QColor(colors['surface']))
        if getattr(self, 'overview_board', None):
            self.overview_board.setProperty('marker_color', colors['selected'])
            self.overview_board.setProperty('marker_edge', colors['focus'])
        app = QApplication.instance()
        if app is not None:
            app.setPalette(theme_palette(colors, app.palette()))
        self.setStyleSheet('''
            QWidget#root, QWidget#framePage, QWidget#scrollPage, QScrollArea {
                background: %(surface)s; color: %(text)s; }
            QWidget { color: %(text)s; font-size: 13px; }
            QLabel#appTitle { font-size: 25px; font-weight: 700; }
            QFrame#gripMark { background: %(inactive)s; border-radius: 3px; }
            QLabel#cardGrip:hover QFrame#gripMark { background: %(accent)s; }
            QFrame#dropMarker { background: %(selected)s; border: 2px solid %(focus)s;
                                border-radius: 7px; }
            QLabel#dropMarkerLabel { color: %(text)s; font-weight: 700; font-size: 11px; }
            QFrame#headerStatus { background: %(surface-raised)s; border: 1px solid %(border)s;
                                  border-radius: 12px; }
            QFrame#navigationShell { background: %(surface)s; border: 1px solid %(border)s;
                                     border-radius: 12px; }
            QFrame#updateBanner { background: %(selected)s; border: 1px solid %(accent)s;
                                  border-radius: 10px; }
            QLabel#updateText { color: %(text)s; font-weight: 700; }
            QLabel#dialogHeading { color: %(text)s; font-size: 18px; font-weight: 700; }
            QDialog, QMessageBox, QInputDialog, QFileDialog { background: %(surface)s; color: %(text)s; }
            QProgressBar { background: %(control)s; color: %(text)s; border: 1px solid %(border)s;
                           border-radius: 8px; min-height: 22px; text-align: center; }
            QProgressBar::chunk { background: %(accent)s; border-radius: 7px; }
            QDialog QLabel, QMessageBox QLabel, QInputDialog QLabel, QFileDialog QLabel,
            QCheckBox { color: %(text)s; }
            QFileDialog QTreeView, QFileDialog QListView, QFileDialog QTableView {
                background: %(control)s; color: %(text)s; alternate-background-color: %(surface-raised)s;
                border: 1px solid %(border)s; selection-background-color: %(selected)s;
                selection-color: %(text)s; }
            QComboBox { background: %(control)s; color: %(text)s;
                border: 1px solid %(border)s; border-radius: 7px; padding: 7px; }
            QComboBox QAbstractItemView { background: %(surface-raised)s;
                color: %(text)s; selection-background-color: %(selected)s; }
            QFileDialog QToolButton { background: %(control)s; color: %(text)s;
                border: 1px solid %(border)s; border-radius: 7px; padding: 5px; }
            QFileDialog QToolButton:hover { background: %(control-hover)s; }
            QFileDialog QSplitter::handle { background: %(border)s; }
            QPlainTextEdit, QTextBrowser { background: %(control)s; color: %(text)s; border: 1px solid %(border)s;
                             border-radius: 8px; padding: 8px; }
            QLabel#filePaneTitle { font-weight: 700; color: %(text)s; }
            QTreeWidget#fileTree, QTreeWidget#transferQueue {
                background: %(control)s; color: %(text)s; border: 1px solid %(border)s;
                border-radius: 8px; alternate-background-color: %(surface-raised)s; }
            QTreeWidget::item:selected { background: %(selected)s; color: %(text)s; }
            QHeaderView::section { background: %(surface-raised)s; color: %(text)s;
                                   border: 0; border-bottom: 1px solid %(border)s; padding: 6px; }
            QLabel#batteryPercent { font-weight: 700; }
            QLabel#metric { font-size: 21px; font-weight: 700; color: %(accent)s; }
            QLabel#reading { font-weight: 600; }
            QProgressBar#readingMeter { border: 0; border-radius: 4px; background: %(control)s;
                min-height: 8px; max-height: 8px; }
            QPushButton#choice { padding: 6px 4px; }
            QProgressBar#readingMeter::chunk { background: %(accent)s; border-radius: 4px; }
            QPushButton[active="true"] { background: %(selected)s; border: 1px solid %(accent)s; }
            QLabel#muted { color: %(inactive)s; }
            QLabel#settingsLabel { color: %(text)s; font-weight: 600; }
            QLabel#conflictsStatus { color: %(text)s; background: %(control)s; border: 1px solid %(border)s;
                                     border-radius: 8px; padding: 10px 12px; }
            QFrame#card { background: %(surface-raised)s; border: 1px solid %(border)s; border-radius: 12px; }
            QLabel#cardHeading { color: %(text)s; font-size: 16px; font-weight: 700; }
            QFrame#cardDivider { background: %(border)s; border: 0; }
            QPushButton { background: %(control)s; color: %(text)s; border: 1px solid %(border)s;
                          border-radius: 8px; padding: 9px 15px; font-weight: 600; }
            QPushButton:hover { background: %(control-hover)s; }
            QPushButton:disabled { color: %(inactive)s; }
            QPushButton#danger { border-color: %(accent)s; }
            QPushButton#symbolAction { padding: 0; }
            QPushButton#cardChevron { padding: 0; border: 0; background: transparent;
                                      font-size: 24px; color: %(accent)s; }
            QPushButton#cardChevron:hover { background: %(control-hover)s; }
            QPushButton#transferArrow { font-size: 22px; font-weight: 700; color: %(accent)s;
                                        padding: 0; border-color: %(accent)s; }
            QPushButton:focus, QLineEdit:focus, QDoubleSpinBox:focus { border: 2px solid %(focus)s; }
            QLineEdit, QDoubleSpinBox { background: %(control)s; border: 1px solid %(border)s;
                        border-radius: 7px; padding: 7px; }
            QTabWidget::pane { background: %(surface)s; border: 0; }
            QTabBar::tab { background: transparent; color: %(inactive)s; padding: 9px 22px;
                           margin-right: 4px; margin-bottom: 6px; border: 1px solid transparent;
                           border-radius: 9px; font-size: 14px; font-weight: 650; }
            QTabBar::tab:selected { color: %(text)s; background: %(selected)s; border: 1px solid %(accent-soft)s;
                                    border-bottom: 3px solid %(accent)s; }
            QTabBar::tab:hover:!selected { color: %(text)s; background: %(surface-raised)s; }
            QWidget#settingsGroup, QWidget#groupBlock { background: transparent; }
            QLabel#groupTitle { color: %(inactive)s; font-size: 11px; font-weight: 750; letter-spacing: 1px; }
            QLabel#groupAside { color: %(inactive)s; font-size: 12px; }
            QFrame#groupBody { background: %(surface-raised)s; border: 1px solid %(border)s; border-radius: 12px; }
            QFrame#groupLine { background: %(control)s; border: 0; margin: 0 1px; }
            QWidget#settingRow { background: transparent; }
            QLabel#rowLabel { color: %(text)s; font-size: 14px; font-weight: 650; }
            QLabel#rowHint { color: %(inactive)s; font-size: 12px; }
            QLabel#folderPath { color: %(text)s; font-size: 12px; }
            QLabel#pill { background: %(surface)s; border: 1px solid %(border)s; border-radius: 11px;
                          padding: 3px 11px; font-size: 12px; }
            QPushButton#primary { background: %(selected)s; border-color: %(accent)s; }
            QPushButton#cardRemove { padding: 0; font-size: 18px; font-weight: 400; color: %(inactive)s; }
            QPushButton#cardRemove:hover { color: %(text)s; }
            QScrollBar:vertical { background: %(surface)s; width: 10px; }
            QScrollBar::handle:vertical { background: %(scroll-thumb)s; border-radius: 5px; }
            QScrollBar:horizontal { background: %(surface)s; height: 10px; }
            QScrollBar::handle:horizontal { background: %(scroll-thumb)s; border-radius: 5px; }
            QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; border: 0; }
            QScrollBar::add-page, QScrollBar::sub-page { background: none; }
            QMenu { background: %(surface-raised)s; border: 1px solid %(border)s; }
            QMenu::item:selected { background: %(selected)s; }
            QMenu::item:disabled { color: %(inactive)s; background: transparent; font-style: italic; }
        ''' % c)
        QApplication.instance().setStyleSheet(self.styleSheet())
        self.overview_board.setProperty('marker_color', colors['selected'])
        self.overview_board.setProperty('marker_edge', colors['focus'])
        for item in self.overview_board.cards:
            item.resize_handle.update()
        for button, kind in self._symbol_buttons:
            button.setIcon(action_icon(kind, colors['accent'] if kind == 'refresh' else colors['text']))
        self.power_mark.set_state(*self.power_mark.state, colors)
        try:
            self._apply_icon(colors, persist_icon)
        except (OSError, ValueError) as exc:
            self.message.setText('Could not update the FrameWork icon: ' + str(exc))
        self._set_frame_status(self.connection_label.text() == 'Connected', self._battery)
        self._update_dashboard_widgets()

    def _theme_from_state(self, state):
        try:
            name, colors = parse_frame_theme(json.dumps(state['config']).encode())
            self.apply_theme(name, colors, persist_icon=True)
            custom = state['config']['modules']['customization']
            folders_changed = False
            for kind, field in (('transfer', 'transfer_folder'), ('logs', 'logs_folder'),
                                ('boot_videos', 'movie_folder'), ('splash_images', 'splash_folder')):
                value = custom.get(field)
                if isinstance(value, str) and self._valid_frame_folder(value):
                    folders_changed |= self.frame_content_folders[kind] != value
                    self.frame_content_folders[kind] = value
                    edit = self.content_folder_edits['frame'][kind]
                    if not edit.hasFocus():
                        edit.setText(value)
            if not self.frame_folder_edit.hasFocus() and not self._frame_folder_pending:
                self.frame_folder_edit.setText(custom.get(
                    'transfer_folder', DEFAULT_TRANSFER_FOLDER))
            self._sync_pc_folder(state['config'])
            if folders_changed:
                self._save_settings()
            self._update_dashboard_widgets()
            if self.isVisible() and time.monotonic() - self._last_conflict_check > 60:
                self.check_conflicts()
        except (ValueError, KeyError, TypeError):
            pass

    def refresh_theme(self):
        if self.theme_process and self.theme_process.state() != QProcess.ProcessState.NotRunning:
            return
        # In the tray nothing is on screen to keep fresh; check far less often.
        now = time.monotonic()
        if not self.isVisible() and now - getattr(self, '_theme_polled', -1e9) < BACKGROUND_POLL_SECONDS:
            return
        self._theme_polled = now
        process = QProcess(self)
        self.theme_process = process
        process.setProgram('ssh')
        process.setArguments([*SSH_SHARED, '-o', 'BatchMode=yes', '-o', 'StrictHostKeyChecking=yes',
                              '-o', 'ConnectTimeout=3', '-o', 'ConnectionAttempts=1',
                              self.frame_host, FRAME_RPC_COMMAND])
        host = self.frame_host
        process.started.connect(lambda: (process.write(b'{"id":1,"action":"desktop_status","arg":{}}\n'),
                                          process.closeWriteChannel()))
        process.finished.connect(lambda code, _status: self._theme_finished(process, code, host))
        process.errorOccurred.connect(lambda _error: self._theme_finished(process, -1, host)
                                      if process.state() == QProcess.ProcessState.NotRunning else None)
        process.start()
        watchdog = QTimer(process)
        watchdog.setSingleShot(True)
        watchdog.timeout.connect(process.kill)
        watchdog.start(5000)

    def _theme_finished(self, process, code, host):
        if self.theme_process is not process:
            return
        changed_host = host != self.frame_host
        try:
            if changed_host:
                return
            if code != 0:
                raise RuntimeError('Frame connection or control service unavailable')
            raw = bytes(process.readAllStandardOutput())
            config, name, colors, battery, version = parse_frame_status(raw)
            self._frame_state_changed(frame_state_serial(raw))
            first = self.frame_config is None
            self.frame_config = config
            self.frame_version = version
            self._refresh_update_offer()
            self.apply_theme(name, colors, persist_icon=True)
            self._set_frame_status(True, battery)
            if not self.frame_folder_edit.hasFocus() and not self._frame_folder_pending:
                self.frame_folder_edit.setText(self._frame_transfer_folder())
            self._sync_pc_folder(self.frame_config)
            if first:
                # The widgets' readings need the Frame's settings: fetch them as soon as they
                # arrive, not at the next 15-second refresh.
                self.refresh_dashboard_widgets()
        except (ValueError, KeyError, TypeError, RuntimeError) as exc:
            self.frame_version = None
            self._refresh_update_offer()
            self._set_frame_status(False)
            self._frame_state_changed(None, online=False)
        finally:
            process.deleteLater()
            if self.theme_process is process:
                self.theme_process = None
            if changed_host:
                QTimer.singleShot(0, self.refresh_theme)

    def _frame_state_changed(self, serial, online=True):
        """Keeps the embedded Frame Controls page in step with the headset: a changed state
        serial (or the Frame answering again) refreshes it; going quiet marks it offline."""
        was_online = getattr(self, '_frame_online', None)
        self._frame_online = online
        if online and getattr(self, '_pairing_checked', None) != self.frame_host:
            self._refresh_pairing()
        # Panel and Bracer changes made while the Frame was away go to it now.
        if online and offline_frame(self).has_pending(self.frame_host):
            offline_sync(self).start()
        if not self.frame_view or not self._frame_view_ready:
            self._frame_serial = serial if online else None
            return
        if was_online is not None and was_online != online:
            self.frame_view.page().runJavaScript('window.FrameWorkUI?.connection?.(' + json.dumps(online) + ')')
            if self.preview_view:
                self.preview_view.page().runJavaScript('window.FrameWorkUI?.connection?.(' + json.dumps(online) + ')')
        if not online:
            return
        previous = getattr(self, '_frame_serial', None)
        self._frame_serial = serial
        if (was_online is False or (serial is not None and previous is not None and serial != previous) or
                not getattr(self.frame_bridge, '_state_loaded', True)) and self.frame_bridge:
            self.frame_bridge.refresh()
