"""FrameWork PC: the desktop app and tray (window, tabs, tray icon). Its parts are in pc_gui/."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pc_gui  # noqa: E402,F401  (sets the import path for the Frame's shared modules)
import argparse
import json
import os
import shutil
import subprocess
import time
import uuid
from PySide6.QtCore import QEvent, QSize, QTimer, Qt
from PySide6.QtGui import QAction, QCloseEvent, QIcon
from PySide6.QtNetwork import QLocalServer, QLocalSocket, QNetworkAccessManager
from PySide6.QtWidgets import (QApplication, QFrame, QHBoxLayout, QLabel, QMainWindow, QMenu, QPushButton,
                               QScrollArea, QSizePolicy, QSplitter, QSystemTrayIcon, QTabWidget, QVBoxLayout,
                               QWidget)
from customization import CLASSIC_COLORS
from frame_install import SOURCE_VERSION
from pc_gui import common  # noqa: E402
from pc_gui.common import (SHARED_PAGE_TABS, TAB_DASHBOARD, TAB_FRAME, TAB_SETTINGS, TAB_TWEAKS,  # noqa: E402
                           TAB_UTILITIES, take_reopen)
from pc_gui.common import (BACKGROUND_POLL_SECONDS, DASHBOARD_DEFAULTS, DASHBOARD_MODULES,
                           DASHBOARD_READINGS, DASHBOARD_VERSION, DEFAULT_HOST, FRAME_RPC_COMMAND,
                           FRAME_UTILITY_COMMAND, GUI_FILE, HERE, HOST, ICON, ICON_TEMPLATE, INCIDENT_FILE,
                           INSTALL_BUNDLE, MAX_TRANSFER_FILE, PARTIAL_DIR, PC_BACKUP_FILES, PC_LOG_LINE,
                           PORT, SPLASH_NAME, SSH_SHARED, STATE_DIR, STREAM_BWLIMIT, TOKEN_FILE,
                           TRANSFER_PROGRESS, TRANSFER_STALL_MS, auto_repair_summary, frame_state_serial,
                           free_name, pairing_summary, parse_frame_status, parse_frame_theme, pc_timeline,
                           read_backup, read_settings, replace_pc_files, rsync_arguments, ssh_shared_options,
                           streaming_from_this_pc, transfer_progress, write_backup)  # noqa: F401
from pc_gui.widgets import (ACTION_PATHS, FRAME_GLYPHS, GRID_COLLAPSED, GRID_COLUMNS, GRID_GAP,
                            GRID_MIN_HEIGHT, GRID_MIN_WIDTH, GRID_PITCH, GRID_ROW, MovableCard,
                            OverviewBoard, PowerMark, ResizeGrip, STATE_COLORS, SegmentedBattery,
                            SettingsGroup, ThemedSwitch, action_icon, battery_fill_levels, card,
                            controls_widget, frame_glyph, grid_overlap, pill, render_icon, row, set_color,
                            set_pill, setting_row, settle_grid, themed_svg)  # noqa: F401
from pc_gui.bridge import FrameBridge  # noqa: F401
from pc_gui.install_dialog import FrameInstallDialog  # noqa: F401
from pc_gui.dashboard import DashboardMixin
from pc_gui.files import FilesMixin
from pc_gui.frame_view import FrameViewMixin
from pc_gui.companion import CompanionMixin
from pc_gui.updates import UpdatesMixin
from pc_gui.theme import ThemeMixin
from pc_gui.service import ServiceMixin


class Window(DashboardMixin, FilesMixin, FrameViewMixin, CompanionMixin, UpdatesMixin, ThemeMixin, ServiceMixin, QMainWindow):
    def __init__(self, tray_start=False, start_polling=True):
        super().__init__()
        self.setWindowTitle('FrameWork · PC companion')
        self.setWindowIcon(QIcon(str(ICON)))
        self.resize(1080, 780)
        self.setMinimumSize(780, 580)
        self.colors = dict(CLASSIC_COLORS)
        self.theme_name = 'Classic'
        settings = read_settings()
        self.frame_host = settings['frame_host']
        self.pc_folder = settings['pc_folder']
        self.pc_content_root = settings['pc_content_root']
        self.frame_content_root = settings['frame_content_root']
        self.pc_content_folders = settings['pc_content_folders']
        self.frame_content_folders = settings['frame_content_folders']
        self.card_order = settings['card_order']
        self.card_sizes = settings['card_sizes']
        self.card_rows = settings['card_rows']
        self.card_grid = settings['card_grid']
        self.collapsed_cards = settings['collapsed_cards']
        self.dashboard_widgets = settings['dashboard_widgets']
        self.close_to_tray = settings['close_to_tray']
        self.update_channel = settings['update_channel']
        self.latest_release_notes = ''
        self.dashboard_widget_cards = {}
        self.dashboard_live = {}
        self.dashboard_refreshing = False
        self.dismissed_update = settings['dismissed_update']
        if not isinstance(self.dismissed_update, dict):
            self.dismissed_update = {'frame': '', 'pc': ''}
        self.latest_release = None
        self.latest_release_versions = None
        self.update_targets = frozenset()
        self.offered_targets = frozenset()
        self.frame_version = None
        self.pc_version = SOURCE_VERSION
        self.update_process = None
        self.manifest_process = None
        self.install_dialog = None
        self._startup_install_checked = False
        self._last_conflict_check = 0
        self.network = QNetworkAccessManager(self)
        self.request_busy = False
        self.theme_process = None
        self._icon_palette = None
        self._persisted_palette = None
        self.status = None
        self.frame_config = None
        self._battery = None
        self._symbol_buttons = []
        self.refresh_tray_action = None
        self._frame_view_ready = False
        self._waiting_to_show = False
        self.utility_processes = set()
        self.pc_browser_root = str(Path(self.pc_folder).parent)
        self.pc_relative = Path(self.pc_folder).name
        self.frame_relative = ''
        self._pc_folder_pending = None
        self._frame_folder_pending = None
        self.frame_listing = None
        self._build()
        self._refresh_pc_files()
        self._build_tray()
        self.apply_theme('Classic', self.colors)
        self.status_timer = QTimer(self)
        self.status_timer.timeout.connect(self.refresh_status)
        self.status_timer.start(5000)
        self.dashboard_timer = QTimer(self)
        self.dashboard_timer.timeout.connect(self.refresh_dashboard_widgets)
        self.dashboard_timer.start(15000)
        self.theme_timer = QTimer(self)
        self.theme_timer.timeout.connect(self.refresh_theme)
        self.theme_timer.start(5000)
        if start_polling:
            self.refresh_status()
        self.refresh_theme()
        if not tray_start or not self.tray:
            self.open_window()
        QApplication.instance().aboutToQuit.connect(self._shutdown)

    def _build(self):
        root = QWidget(objectName='root')
        self.setCentralWidget(root)
        outer = QVBoxLayout(root)
        outer.setContentsMargins(26, 22, 26, 20)
        outer.setSpacing(20)
        header = QHBoxLayout()
        self.logo = QLabel()
        self.logo.setPixmap(QIcon(str(ICON)).pixmap(48, 48))
        header.addWidget(self.logo)
        heading = QVBoxLayout()
        heading.setContentsMargins(0, 0, 0, 0)
        heading.setSpacing(0)
        title = QLabel('FrameWork', objectName='appTitle')
        heading.addWidget(title)
        heading.addWidget(QLabel('PC Companion', objectName='muted'))
        header.addLayout(heading)
        header.addStretch()
        status = QFrame(objectName='headerStatus')
        status.setSizePolicy(QSizePolicy.Policy.Fixed, QSizePolicy.Policy.Fixed)
        status_row = QHBoxLayout(status)
        status_row.setContentsMargins(14, 7, 14, 7)
        status_row.setSpacing(4)
        self.connection_dot = QLabel('●', objectName='connectionDot')
        self.connection_dot.setFixedWidth(12)
        self.connection_label = QLabel('Disconnected')
        self.connection_label.setSizePolicy(QSizePolicy.Policy.Fixed, QSizePolicy.Policy.Fixed)
        self.connection_label.setToolTip('Checking FrameWork on the Frame')
        self.power_mark = PowerMark()
        self.battery_bar = SegmentedBattery()
        self.battery_label = QLabel('—', objectName='batteryPercent')
        self.battery_label.setMinimumWidth(40)
        self.battery_label.setAlignment(Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter)
        self.battery_label.setSizePolicy(QSizePolicy.Policy.Fixed, QSizePolicy.Policy.Fixed)
        status_row.addWidget(self.connection_dot)
        status_row.addWidget(self.connection_label)
        status_row.addSpacing(13)
        status_row.addWidget(self.power_mark)
        status_row.addSpacing(3)
        status_row.addWidget(self.battery_bar)
        status_row.addWidget(self.battery_label)
        header.addWidget(status)
        outer.addLayout(header)

        self.update_banner = QWidget()
        banner_layout = QVBoxLayout(self.update_banner)
        banner_layout.setContentsMargins(0, 0, 0, 0)
        banner_layout.setSpacing(6)
        self.update_rows = {}
        for target, label in (('both', 'Both'), ('frame', 'Frame'), ('pc', 'PC Companion')):
            notice = QFrame(objectName='updateBanner')
            banner_row = QHBoxLayout(notice)
            notice_text = QLabel('', objectName='updateText')
            banner_row.addWidget(notice_text, 1)
            notes = QPushButton("What's New")
            notes.clicked.connect(self.show_release_notes)
            banner_row.addWidget(notes)
            update = QPushButton('Update ' + label)
            update.clicked.connect(lambda _checked=False, name=target: self.show_updates(name))
            banner_row.addWidget(update)
            dismiss = QPushButton('Dismiss')
            dismiss.clicked.connect(lambda _checked=False, name=target: self.dismiss_update(name))
            banner_row.addWidget(dismiss)
            banner_layout.addWidget(notice)
            notice.hide()
            self.update_rows[target] = (notice, notice_text)
        self.update_banner.hide()
        outer.addWidget(self.update_banner)

        self.tabs = QTabWidget()
        self.tabs.setObjectName('navigation')
        self.tabs.installEventFilter(self)
        navigation_shell = QFrame(objectName='navigationShell')
        shell_layout = QVBoxLayout(navigation_shell)
        shell_layout.setContentsMargins(8, 8, 8, 8)
        shell_layout.addWidget(self.tabs, 1)
        self.workspace_splitter = QSplitter(Qt.Orientation.Horizontal)
        self.workspace_splitter.setChildrenCollapsible(False)
        self.workspace_splitter.addWidget(navigation_shell)
        self.preview_area = QFrame(objectName='navigationShell')
        preview_layout = QVBoxLayout(self.preview_area)
        self.preview_title = QLabel('VR Preview', objectName='cardHeading')
        preview_layout.addWidget(self.preview_title)
        self.preview_surface = QWidget()
        self.preview_surface.setMinimumSize(360, 360)
        preview_layout.addWidget(self.preview_surface, 1)
        self.preview_view = None
        self.preview_bridge = None
        self.workspace_splitter.addWidget(self.preview_area)
        self.workspace_splitter.setStretchFactor(0, 3)
        self.workspace_splitter.setStretchFactor(1, 2)
        self.workspace_splitter.setSizes([720, 480])
        self.preview_area.hide()
        outer.addWidget(self.workspace_splitter, 1)
        self.workspace_splitter.splitterMoved.connect(lambda *_args: self._position_frame_view())
        self.tweaks_surface = QWidget()
        for index, page, name in ((TAB_DASHBOARD, self._overview(), 'Dashboard'),
                                  (TAB_UTILITIES, self._utilities(), 'Utilities'),
                                  (TAB_FRAME, self._frame_panel(), 'Frame Controls'),
                                  (TAB_SETTINGS, self._settings(), 'Settings'),
                                  (TAB_TWEAKS, self.tweaks_surface, 'Tweaks')):
            if self.tabs.addTab(page, name) != index:
                raise RuntimeError(f'Tab {name} is not at TAB index {index}')
        navigation_actions = QWidget()
        action_row = QHBoxLayout(navigation_actions)
        action_row.setContentsMargins(0, 0, 4, 0)
        action_row.setSpacing(8)
        self.add_widget_button = QPushButton('Add Widget')
        self.add_widget_button.setSizePolicy(QSizePolicy.Policy.Fixed, QSizePolicy.Policy.Fixed)
        self.add_widget_button.clicked.connect(self.show_widget_menu)
        action_row.addWidget(self.add_widget_button)
        self.frame_refresh_button = self._symbol_button('refresh', 'Refresh Frame Controls', self.refresh_frame)
        action_row.addWidget(self.frame_refresh_button)
        self.tabs.setCornerWidget(navigation_actions, Qt.Corner.TopRightCorner)
        self.frame_refresh_button.hide()
        self.tabs.currentChanged.connect(self._tab_changed)
        self.message = QLabel('', objectName='muted')
        self.message.setWordWrap(True)
        outer.addWidget(self.message)

    def _symbol_button(self, kind, label, callback):
        button = QPushButton(objectName='symbolAction')
        button.setFixedSize(38, 38)
        button.setIconSize(QSize(22, 22))
        button.setIcon(action_icon(kind, self.colors['accent'] if kind == 'refresh' else self.colors['text']))
        button.setToolTip(label)
        button.setAccessibleName(label)
        button.clicked.connect(callback)
        self._symbol_buttons.append((button, kind))
        return button

    def _scroll_page(self):
        scroll = QScrollArea()
        scroll.setWidgetResizable(True)
        scroll.setFrameShape(QFrame.Shape.NoFrame)
        page = QWidget(objectName='scrollPage')
        layout = QVBoxLayout(page)
        layout.setContentsMargins(10, 18, 10, 12)
        layout.setSpacing(16)
        scroll.setWidget(page)
        return scroll, layout

    def _save_settings(self):
        if getattr(self, '_settings_restored', False):
            return
        common.STATE_DIR.mkdir(mode=0o700, parents=True, exist_ok=True)
        temp = GUI_FILE.with_name(GUI_FILE.name + '.' + uuid.uuid4().hex + '.tmp')
        temp.write_text(json.dumps({'frame_host': self.frame_host, 'pc_folder': self.pc_folder,
                                    'pc_content_root': self.pc_content_root,
                                    'frame_content_root': self.frame_content_root,
                                    'pc_content_folders': self.pc_content_folders,
                                    'frame_content_folders': self.frame_content_folders,
                                    'card_order': self.card_order, 'card_sizes': self.card_sizes,
                                    'card_rows': self.card_rows, 'card_grid': self.card_grid,
                                    'collapsed_cards': self.collapsed_cards,
                                    'dashboard_widgets': self.dashboard_widgets,
                                    'dashboard_version': DASHBOARD_VERSION,
                                    'close_to_tray': self.close_to_tray,
                                    'update_channel': self.update_channel,
                                    'dismissed_update': self.dismissed_update}) + '\n', encoding='utf-8')
        os.chmod(temp, 0o600)
        os.replace(temp, GUI_FILE)

    def eventFilter(self, watched, event):
        if watched is self.tabs and event.type() == QEvent.Type.Resize and self.frame_view:
            QTimer.singleShot(0, self._position_frame_view)
        return super().eventFilter(watched, event)

    def resizeEvent(self, event):
        super().resizeEvent(event)
        if hasattr(self, 'frame_view'):
            QTimer.singleShot(0, self._position_frame_view)

    def _tab_changed(self, index):
        self.frame_refresh_button.setVisible(index in SHARED_PAGE_TABS)
        self.add_widget_button.setVisible(index == TAB_DASHBOARD)
        if index == TAB_DASHBOARD and self.isVisible():
            self.refresh_dashboard_widgets()
        if index == TAB_UTILITIES and self.isVisible():
            self._refresh_pc_files()
            self._refresh_frame_files()
        QTimer.singleShot(0, self._activate_shared_page)

    def _build_tray(self):
        self.tray = None
        if not QSystemTrayIcon.isSystemTrayAvailable():
            return
        tray = QSystemTrayIcon(QIcon(str(ICON)), self)
        menu = QMenu()
        self.tray_status = QAction('FrameWork PC: connecting', self)
        self.tray_status.setEnabled(False)
        menu.addAction(self.tray_status)
        menu.addSeparator()
        menu.addAction('Open FrameWork', self.open_window)
        self.refresh_tray_action = menu.addAction('Refresh', self.refresh_all)
        menu.addAction('Restart Steam + SteamVR', self.confirm_repair)
        menu.addSeparator()
        menu.addAction('Quit FrameWork PC', QApplication.instance().quit)
        tray.setContextMenu(menu)
        tray.activated.connect(lambda reason: self.open_window() if reason in
                               (QSystemTrayIcon.ActivationReason.Trigger,
                                QSystemTrayIcon.ActivationReason.DoubleClick) else None)
        tray.setToolTip('FrameWork PC companion')
        tray.show()
        self.tray = tray

    def closeEvent(self, event: QCloseEvent):
        # Settings → PC Companion → Keep Running in the Tray: closing hides the window (the tray stays),
        # or with it off quits FrameWork PC (the companion service keeps running either way).
        if self.close_to_tray and self.tray and self.tray.isVisible():
            browser_open = self.frame_view is not None
            self._dispose_frame_view()
            self.hide()
            event.ignore()
            if browser_open and os.environ.get('FRAMEWORK_PC_TRAY_SERVICE') == '1':
                # Qt WebEngine keeps its browser process resident after deleting a view.
                # framework-pc-gui.service restarts the lightweight tray after this window closes
                # (exit status 42: an expected restart). Only that service may do this: KDE runs a
                # menu-launched app in a systemd unit of its own too, which would not restart it.
                QApplication.instance().exit(42)
        else:
            event.accept()
            QApplication.instance().quit()

    def open_window(self):
        if not self.isVisible() and not self._frame_view_ready:
            # Chromium recreates a visible Wayland parent when its view first loads.
            # Prepare it while hidden, then show the already-rendered window once.
            self._waiting_to_show = True
            self._create_frame_view()
            return
        self._show_window()

    def _show_window(self):
        self.show()
        self.refresh_theme()
        if self.tabs.currentIndex() == TAB_FRAME:
            self.open_frame_controls()
        self.raise_()
        self.activateWindow()
        if not self._startup_install_checked:
            self._startup_install_checked = True
            QTimer.singleShot(1000, self._check_frame_installation)
        QTimer.singleShot(2000, self.check_for_updates)
        QTimer.singleShot(1800, self.check_conflicts)

    def _shutdown(self):
        self.status_timer.stop()
        self.theme_timer.stop()
        self.dashboard_timer.stop()
        for name in ('theme_process',):
            process = getattr(self, name)
            if process:
                process.blockSignals(True)
                process.kill()
                process.waitForFinished(1000)
                setattr(self, name, None)
        if self.update_process:
            self.update_process.blockSignals(True)
            self.update_process.kill()
            self.update_process = None
        if self.manifest_process:
            self.manifest_process.blockSignals(True)
            self.manifest_process.kill()
            self.manifest_process = None
        if self.frame_bridge:
            self.frame_bridge.stop()
        if self.preview_bridge:
            self.preview_bridge.stop()
        for process in tuple(self.utility_processes):
            process.blockSignals(True)
            process.kill()
            process.waitForFinished(500)


def main(argv=None):
    parser = argparse.ArgumentParser(description='FrameWork PC companion GUI and tray')
    parser.add_argument('--tray', action='store_true', help='start hidden in the system tray')
    args = parser.parse_args(argv)
    # The embedded Frame Controls page is a local file. Keep Chromium from probing the
    # network on its own (device discovery multicast, background requests).
    os.environ.setdefault('QTWEBENGINE_CHROMIUM_FLAGS',
                          '--disable-features=MediaRouter,DialMediaRouteProvider --disable-background-networking')
    app = QApplication(sys.argv[:1])
    app.setApplicationName('FrameWork PC')
    app.setDesktopFileName('org.framework.PCCompanion')
    app.setQuitOnLastWindowClosed(False)
    app.setWindowIcon(QIcon(str(ICON)))
    server = QLocalServer(app)
    socket_name = f'framework-pc-gui-{os.getuid()}'
    if not server.listen(socket_name):
        if show_running(socket_name):
            return 0
        QLocalServer.removeServer(socket_name)
        if not server.listen(socket_name):
            raise RuntimeError('Cannot start the FrameWork GUI socket')
    if not args.tray and os.environ.get('FRAMEWORK_PC_TRAY_SERVICE') != '1':
        # Opened from the app menu with nothing running: start the tray service with its window
        # open, so closing the window leaves FrameWork PC in the tray as usual.
        server.close()
        if start_tray_service(socket_name):
            return 0
        QLocalServer.removeServer(socket_name)
        if not server.listen(socket_name):
            raise RuntimeError('Cannot start the FrameWork GUI socket')
    # After a PC companion update the restarted service starts in the tray; the updater asks for
    # the window to come back.
    reopened = take_reopen()
    window = Window(tray_start=args.tray and not reopened)
    if reopened:
        window.message.setText(f'FrameWork PC {SOURCE_VERSION} is installed and running.')
    server.newConnection.connect(lambda: _activate(server, window))
    return app.exec()


def show_running(socket_name, wait_ms=500):
    """Asks the running FrameWork PC to show its window; False if none answers."""
    existing = QLocalSocket()
    existing.connectToServer(socket_name)
    if not existing.waitForConnected(wait_ms):
        return False
    existing.write(b'show')
    existing.flush()
    existing.waitForBytesWritten(500)
    return True


def start_tray_service(socket_name, seconds=15):
    """Starts framework-pc-gui.service and shows its window; False if it is not installed or
    does not answer, and this process opens the window itself."""
    unit = Path.home() / '.config/systemd/user/framework-pc-gui.service'
    if not unit.is_file() or not shutil.which('systemctl'):
        return False
    try:
        if subprocess.run(['systemctl', '--user', 'start', 'framework-pc-gui.service'],
                          capture_output=True, timeout=20, check=False).returncode:
            return False
    except (OSError, subprocess.TimeoutExpired):
        return False
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        if show_running(socket_name, 250):
            return True
        time.sleep(0.25)
    return False


def _activate(server, window):
    while server.hasPendingConnections():
        client = server.nextPendingConnection()
        def received(socket=client):
            message = bytes(socket.readAll())
            if message == b'quit':
                QApplication.instance().quit()
            else:
                window.open_window()
            socket.disconnectFromServer()
        if client.bytesAvailable():
            received()
        else:
            client.readyRead.connect(received)


if __name__ == '__main__':
    sys.exit(main())
