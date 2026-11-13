#!/usr/bin/env python3
"""FrameWork's Linux desktop window and tray, backed by the existing PC service."""
import argparse
import hashlib
import io
import itertools
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import uuid
import zipfile
from datetime import datetime
from pathlib import Path
from urllib.parse import unquote, urlparse

from PySide6.QtCore import QByteArray, QEvent, QObject, QPoint, QPointF, QProcess, QProcessEnvironment, QRectF, QSize, QSignalBlocker, Qt, QTimer, QUrl, Slot
from PySide6.QtGui import QAction, QColor, QCloseEvent, QDesktopServices, QIcon, QPainter, QPainterPath, QPen, QPixmap
from PySide6.QtNetwork import QLocalServer, QLocalSocket, QNetworkAccessManager, QNetworkReply, QNetworkRequest
from PySide6.QtWebChannel import QWebChannel
from PySide6.QtWebEngineWidgets import QWebEngineView
from PySide6.QtSvg import QSvgRenderer
from PySide6.QtWidgets import (QAbstractScrollArea, QApplication, QCheckBox, QFileDialog, QFrame, QGraphicsDropShadowEffect, QGraphicsOpacityEffect, QGridLayout,
                               QHBoxLayout, QInputDialog, QLabel, QLineEdit, QDialog, QPlainTextEdit,
                               QMainWindow, QMenu, QMessageBox,
                               QProgressBar, QPushButton, QScrollArea, QSizePolicy, QSystemTrayIcon, QTabWidget,
                               QTreeWidget, QTreeWidgetItem, QVBoxLayout, QWidget)

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE if (HERE / 'customization.py').exists() else HERE.parent / 'framework'))
from customization import CLASSIC_COLORS, THEMES, theme_colors  # noqa: E402
from desktop_utilities import (CONTENT_SUBFOLDERS, DEFAULT_CONTENT_ROOT, DEFAULT_TRANSFER_FOLDER, content_folders,
                               browser_directory, create_directory, delete_entries)  # noqa: E402
from frame_install import (GITHUB_REPO, SOURCE_VERSION, available_updates, install_archive_name,
                           installation_script, latest_release_tag, parse_release_manifest,
                           preflight_script, version_tuple)  # noqa: E402

STATE_DIR = Path(os.environ.get('XDG_CONFIG_HOME', str(Path.home() / '.config'))) / 'framework-pc'
TOKEN_FILE = STATE_DIR / 'token'
GUI_FILE = STATE_DIR / 'gui.json'
ICON = HERE / 'framework.svg' if (HERE / 'framework.svg').exists() else HERE.parent / 'native/framework.svg'
ICON_TEMPLATE = HERE / 'framework-template.svg' if (HERE / 'framework-template.svg').exists() else HERE.parent / 'native/framework.svg'
HOST = re.compile(r'^[A-Za-z_][A-Za-z0-9_.-]*@[A-Za-z0-9][A-Za-z0-9_.-]{0,126}$')
DEFAULT_HOST = 'steamos@frame'
FRAME_RPC_COMMAND = '/usr/bin/python3 /home/steamos/.local/share/framework/current/frameworkctl.py rpc'
FRAME_UTILITY_COMMAND = '/usr/bin/python3 /home/steamos/.local/share/framework/current/frameworkctl.py utility --kind '
MAX_TRANSFER_FILE = 2 * 1024 * 1024 * 1024
PORT = 47621
INSTALL_BUNDLE = HERE / 'frame-install.tar.gz'
def ssh_shared_options():
    """Reuse one SSH connection to the Frame for every request.

    The app asks the Frame for its state every few seconds. A new connection each time meant
    a multicast name lookup (LLMNR/mDNS) on every network link, including the Steam Frame
    Wireless Adapter's, and a full key exchange on the headset. A shared connection sends
    neither: requests travel as channels of one idle TCP connection.
    """
    cache = Path.home() / '.cache/framework-pc'
    try:
        cache.mkdir(mode=0o700, parents=True, exist_ok=True)
        os.chmod(cache, 0o700)
    except OSError:
        return []
    return ['-o', 'ControlMaster=auto', '-o', 'ControlPath=' + str(cache / 'ssh-%C'),
            '-o', 'ControlPersist=900', '-o', 'ServerAliveInterval=30']


SSH_SHARED = ssh_shared_options()
# Seconds between Frame state checks while the window is hidden in the tray.
BACKGROUND_POLL_SECONDS = 30
# This app's settings files that a backup holds (never the pairing token).
PC_BACKUP_FILES = ('gui.json', 'steam_args.json')
SPLASH_NAME = re.compile(r'[A-Za-z0-9][A-Za-z0-9._-]{0,120}\.[Pp][Nn][Gg]')
# Labelled readings per widget: (key, caption, has a meter).
DASHBOARD_READINGS = {
    'apps': (('folders', 'Folders', False), ('hidden', 'Ignored apps', False)),
    'cooling': (('profile', 'Profile', False), ('temperature', 'Hottest sensor', True), ('fan', 'Fan', True)),
    'diagnostics': (('cpu', 'CPU', True), ('memory', 'Memory', True), ('storage', 'Storage', True)),
    'devices': (('connected', 'Connected devices', False),),
    'customization': (('videos', 'Boot videos', False), ('splash', 'Splash images', False)),
    'tweaks': (('protection', 'Capture Protection', False),),
    'clipboard': (('preview', 'PC clipboard', False),),
    'files': (('pc', 'This PC', False), ('frame', 'Frame', False)),
    'frame_connection': (('host', 'Address', False), ('battery', 'Battery', True)),
}
DASHBOARD_MODULES = {'apps': ('Apps', 'home'), 'cooling': ('Cooling', 'cooling'),
                     'diagnostics': ('Diagnostics', 'diagnostics'), 'devices': ('Devices', 'devices'),
                     'customization': ('Customization', 'customization'), 'tweaks': ('Tweaks', 'tweaks'),
                     'clipboard': ('Clipboard', 'utilities'), 'files': ('Files', 'utilities'),
                     'compatibility': ('Compatibility', 'settings'),
                     'frame_connection': ('Frame Connection', 'settings')}


def read_settings(path=GUI_FILE):
    try:
        data = json.loads(Path(path).read_text('utf-8'))
    except (OSError, ValueError):
        data = {}
    host = data.get('frame_host', DEFAULT_HOST) if isinstance(data, dict) else DEFAULT_HOST
    default_root = str(Path.home() / DEFAULT_CONTENT_ROOT[2:])
    pc_root = data.get('pc_content_root', default_root) if isinstance(data, dict) else default_root
    pc_root = pc_root if isinstance(pc_root, str) and Path(pc_root).is_absolute() and len(pc_root) <= 480 else default_root
    frame_root = data.get('frame_content_root', DEFAULT_CONTENT_ROOT) if isinstance(data, dict) else DEFAULT_CONTENT_ROOT
    frame_root = frame_root if (isinstance(frame_root, str) and frame_root.startswith('~/') and len(frame_root) <= 480 and
                                all(part not in ('', '.', '..') for part in frame_root[2:].split('/'))) else DEFAULT_CONTENT_ROOT
    folder = data.get('pc_folder', str(Path(pc_root) / 'Transfer')) if isinstance(data, dict) else ''
    folder = folder if isinstance(folder, str) and Path(folder).is_absolute() and len(folder) <= 512 else str(Path(pc_root) / 'Transfer')
    order = data.get('card_order', {}) if isinstance(data, dict) else {}
    order = order if isinstance(order, dict) else {}
    sizes = data.get('card_sizes', {}) if isinstance(data, dict) else {}
    sizes = sizes if isinstance(sizes, dict) else {}
    rows = data.get('card_rows', {}) if isinstance(data, dict) else {}
    rows = {section: value for section, value in rows.items()
            if section in ('overview', 'utilities', 'settings') and isinstance(value, list)} if isinstance(rows, dict) else {}
    grid = data.get('card_grid', {}) if isinstance(data, dict) else {}
    grid = {section: {name: rect for name, rect in cards.items() if isinstance(name, str)}
            for section, cards in grid.items()
            if section in ('overview', 'utilities', 'settings') and isinstance(cards, dict)} if isinstance(grid, dict) else {}
    collapsed = data.get('collapsed_cards', {}) if isinstance(data, dict) else {}
    collapsed = {section: values for section, values in collapsed.items()
                 if section in ('overview', 'utilities', 'settings') and isinstance(values, dict)} if isinstance(collapsed, dict) else {}
    dashboard_widgets = data.get('dashboard_widgets', []) if isinstance(data, dict) else []
    dashboard_widgets = [name for name in dashboard_widgets if isinstance(name, str) and name in DASHBOARD_MODULES] if isinstance(dashboard_widgets, list) else []
    dashboard_widgets = list(dict.fromkeys(dashboard_widgets))
    pc_folders = content_folders(pc_root)
    frame_folders = content_folders(frame_root)
    folder = pc_folders['transfer']
    dismissed = data.get('dismissed_update', {}) if isinstance(data, dict) else {}
    if isinstance(dismissed, str):
        dismissed = {'frame': dismissed, 'pc': dismissed}
    if not isinstance(dismissed, dict):
        dismissed = {}
    dismissed = {name: dismissed.get(name, '') if isinstance(dismissed.get(name), str) else ''
                 for name in ('frame', 'pc')}
    return {'frame_host': host if isinstance(host, str) and HOST.fullmatch(host) else DEFAULT_HOST,
            'pc_folder': folder, 'pc_content_root': pc_root, 'frame_content_root': frame_root,
            'pc_content_folders': pc_folders, 'frame_content_folders': frame_folders,
            'card_order': order, 'card_sizes': sizes, 'card_rows': rows, 'card_grid': grid,
            'collapsed_cards': collapsed,
            'dashboard_widgets': dashboard_widgets,
            'dismissed_update': dismissed}


def parse_frame_theme(raw):
    """Accept only a bounded, valid palette from FrameWork's saved Frame configuration."""
    if len(raw) > 128 * 1024:
        raise ValueError('Frame configuration is too large')
    config = json.loads(raw)
    conf = config['modules']['customization']
    theme_id = conf['theme']
    if theme_id in THEMES:
        name = THEMES[theme_id]['name']
    else:
        profile = next((item for item in conf.get('profiles', []) if item.get('id') == theme_id), None)
        if not profile or not isinstance(profile.get('name'), str):
            raise ValueError('Unknown Frame theme')
        name = profile['name'][:40]
    colors = {**CLASSIC_COLORS, **theme_colors(conf)}
    if not all(isinstance(v, str) and re.fullmatch(r'#[0-9a-fA-F]{6}', v) for v in colors.values()):
        raise ValueError('Invalid Frame theme colors')
    return name, colors


def parse_frame_status(raw):
    """Validate the live desktop status reply before showing theme and battery."""
    if len(raw) > 4 * 1024 * 1024:
        raise ValueError('Frame response is too large')
    reply = json.loads(raw)
    if not isinstance(reply, dict) or reply.get('ok') is not True:
        raise ValueError(str(reply.get('error', 'Invalid Frame response'))[:150]
                         if isinstance(reply, dict) else 'Invalid Frame response')
    value = reply.get('value')
    if not isinstance(value, dict) or not isinstance(value.get('config'), dict):
        raise ValueError('Frame status has no configuration')
    name, colors = parse_frame_theme(json.dumps(value['config']).encode())
    battery = value.get('battery')
    if not isinstance(battery, dict):
        raise ValueError('Frame status has no battery reading')
    percent = battery.get('percent')
    if percent is not None and (isinstance(percent, bool) or not isinstance(percent, int) or not 0 <= percent <= 100):
        raise ValueError('Invalid Frame battery reading')
    if not isinstance(battery.get('charging'), bool) or not isinstance(battery.get('plugged'), bool):
        raise ValueError('Invalid Frame power state')
    version = value.get('version')
    return value['config'], name, colors, battery, version if version_tuple(version) else None


def frame_state_serial(raw):
    """The Frame's state-change counter from a desktop status reply (newer services), or None."""
    try:
        serial = json.loads(raw).get('value', {}).get('state_serial')
    except (ValueError, AttributeError):
        return None
    return serial if isinstance(serial, int) and not isinstance(serial, bool) else None


def themed_svg(template, colors):
    """Recolor the FrameWork mark with the same validated palette as the UI."""
    for key in ('blue', 'accent', 'surface-raised', 'text'):
        if not isinstance(colors.get(key), str) or not re.fullmatch(r'#[0-9a-fA-F]{6}', colors[key]):
            raise ValueError('Invalid icon palette')
    replacements = {'#30b9ff': colors['blue'], '#9d66ff': colors['accent'],
                    '#17283b': colors['surface-raised'], '#dfcaff': colors['text']}
    svg = template
    for old, new in replacements.items():
        if old not in svg:
            raise ValueError('Unexpected icon template')
        svg = svg.replace(old, new)
    return svg


def render_icon(svg):
    renderer = QSvgRenderer(QByteArray(svg.encode('utf-8')))
    if not renderer.isValid():
        raise ValueError('Could not render FrameWork icon')
    icon = QIcon()
    for size in (16, 22, 32, 48, 64, 128, 256):
        pixmap = QPixmap(size, size)
        pixmap.fill(Qt.GlobalColor.transparent)
        painter = QPainter(pixmap)
        renderer.render(painter)
        painter.end()
        icon.addPixmap(pixmap)
    return icon


ACTION_PATHS = {
    'refresh': '<path d="M26 14a11 11 0 1 0 1 8"/><path d="M26 5v9h-9"/>',
    'up': '<path d="M16 25V7M8 15l8-8 8 8"/>',
    'folder_add': '<path d="M3 10V7a2 2 0 0 1 2-2h7l3 4h12a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/>'
                  '<path d="M16 14v9m-4.5-4.5h9"/>',
    'trash': '<path d="M7 9h18M11 9V6h10v3m-12 0 1 17h12l1-17M14 14v8m4-8v8"/>',
    'search': '<circle cx="14" cy="14" r="8"/><path d="m20 20 7 7"/>',
}


def action_icon(name, color):
    if name not in ACTION_PATHS or not re.fullmatch(r'#[0-9a-fA-F]{6}', color):
        raise ValueError('Invalid action icon')
    svg = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 32 32" fill="none" '
           f'stroke="{color}" stroke-width="2.4" stroke-linecap="round" stroke-linejoin="round">'
           + ACTION_PATHS[name] + '</svg>')
    renderer = QSvgRenderer(QByteArray(svg.encode('utf-8')))
    pixmap = QPixmap(32, 32)
    pixmap.fill(Qt.GlobalColor.transparent)
    painter = QPainter(pixmap)
    renderer.render(painter)
    painter.end()
    return QIcon(pixmap)


def battery_fill_levels(percent):
    return tuple(max(0.0, min(1.0, ((percent or 0) - index * 25) / 25)) for index in range(4))


class SegmentedBattery(QWidget):
    """Four slanted 25% sections, with partial fill for the exact charge level."""
    def __init__(self):
        super().__init__()
        self.setFixedSize(58, 16)
        self.percent = None
        self.colors = dict(CLASSIC_COLORS)

    def set_reading(self, percent, colors):
        self.percent = percent
        self.colors = colors
        self.update()

    def paintEvent(self, _event):
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)
        color = self.colors['blue'] if self.percent is not None and self.percent <= 20 else self.colors['accent']
        levels = battery_fill_levels(self.percent)
        for index in range(4):
            x = index * 14
            shape = QPainterPath()
            shape.moveTo(QPointF(x + 4, 1))
            shape.lineTo(QPointF(x + 13, 1))
            shape.lineTo(QPointF(x + 9, 15))
            shape.lineTo(QPointF(x, 15))
            shape.closeSubpath()
            painter.fillPath(shape, QColor(self.colors['control']))
            amount = levels[index]
            if amount:
                painter.save()
                painter.setClipPath(shape)
                painter.fillRect(QRectF(x, 0, 14 * amount, 16), QColor(color))
                painter.restore()
            painter.setPen(QPen(QColor(self.colors['border']), 1))
            painter.drawPath(shape)
        painter.end()


class ThemedSwitch(QCheckBox):
    """Keyboard-accessible on/off slider matching the Frame controls."""
    def __init__(self, label):
        super().__init__(label)
        self.setCursor(Qt.CursorShape.PointingHandCursor)
        self.setMinimumHeight(32)

    def sizeHint(self):
        return QSize(64 + self.fontMetrics().horizontalAdvance(self.text()) + 8, 32)

    def paintEvent(self, _event):
        colors = getattr(self.window(), 'colors', CLASSIC_COLORS)
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)
        track = QColor(colors['accent'] if self.isChecked() else colors['inactive'])
        if not self.isEnabled():
            track.setAlphaF(.55)
        painter.setPen(Qt.PenStyle.NoPen)
        painter.setBrush(track)
        painter.drawRoundedRect(QRectF(0, 1, 52, 30), 15, 15)
        painter.setBrush(QColor('#ffffff'))
        painter.drawEllipse(QRectF(25 if self.isChecked() else 3, 4, 24, 24))
        if self.hasFocus():
            painter.setBrush(Qt.BrushStyle.NoBrush)
            painter.setPen(QPen(QColor(colors['focus']), 2))
            painter.drawRoundedRect(QRectF(1, 2, 50, 28), 14, 14)
        painter.setPen(QColor(colors['text'] if self.isEnabled() else colors['inactive']))
        painter.drawText(QRectF(64, 0, max(0, self.width() - 64), 32),
                         Qt.AlignmentFlag.AlignLeft | Qt.AlignmentFlag.AlignVCenter, self.text())
        painter.end()


def vr_link_state(vr, streaming):
    """Which VR Link settings can change now, and the note to show.

    Like the headset's Tweaks page, the settings always show as configured but change only
    while the Frame is streaming from this PC. streaming is True, False, or None (Frame unknown).
    """
    values = vr.get('values') if isinstance(vr, dict) else None
    if not isinstance(values, dict):
        reason = vr.get('reason') if isinstance(vr, dict) else None
        return {}, False, str(reason or 'Start SteamVR to edit these settings.')
    if streaming is True:
        return values, True, 'Streaming to the Frame. Changes apply to the running PC SteamVR.'
    if streaming is False:
        return values, False, 'Not streaming. Showing your current settings; start streaming to the Frame to change them.'
    return values, False, 'Checking whether the Frame is streaming. Settings can change only while it is.'


class ResizeGrip(QWidget):
    """The two diagonal corner strokes used by the Frame panel."""
    def __init__(self):
        super().__init__(objectName='resizeGrip')
        self.setFixedSize(27, 27)
        self.setCursor(Qt.CursorShape.SizeFDiagCursor)
        self.setToolTip('Drag to resize this card')
        self.setAttribute(Qt.WidgetAttribute.WA_Hover)
        self.active = False

    def paintEvent(self, _event):
        colors = getattr(self.window(), 'colors', CLASSIC_COLORS)
        color = QColor(colors['accent'] if self.underMouse() or self.active else colors['inactive'])
        color.setAlphaF(1.0 if self.underMouse() or self.active else .55)
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)
        painter.setPen(QPen(color, 2.5, Qt.PenStyle.SolidLine, Qt.PenCapStyle.RoundCap))
        painter.drawLine(5, 22, 22, 5)
        painter.drawLine(14, 22, 22, 14)

    def enterEvent(self, event):
        self.update()
        super().enterEvent(event)

    def leaveEvent(self, event):
        self.update()
        super().leaveEvent(event)


GRID_COLUMNS, GRID_ROW, GRID_GAP = 12, 40, 16
GRID_PITCH = GRID_ROW + GRID_GAP
GRID_MIN_WIDTH, GRID_MIN_HEIGHT, GRID_COLLAPSED = 3, 3, 2


def grid_overlap(a, b):
    return a[0] < b[0] + b[2] and b[0] < a[0] + a[2] and a[1] < b[1] + b[3] and b[1] < a[1] + a[3]


def settle_grid(rects, moved=None):
    """Resolve a card grid: cards under `moved` step down, then every card rises into free space."""
    rects = {key: list(value) for key, value in rects.items()}
    if moved in rects:
        stack, guard = [moved], 0
        while stack and guard < 2000:
            current = stack.pop()
            for key in sorted(rects, key=lambda name: (rects[name][1], rects[name][0])):
                guard += 1
                if key not in (current, moved) and grid_overlap(rects[key], rects[current]):
                    rects[key][1] = rects[current][1] + rects[current][3]
                    stack.append(key)
    placed = []
    for key in sorted(rects, key=lambda name: (rects[name][1], name != moved, rects[name][0])):
        rect = rects[key]
        while rect[1] > 0 and not any(grid_overlap([rect[0], rect[1] - 1, rect[2], rect[3]], other) for other in placed):
            rect[1] -= 1
        while any(grid_overlap(rect, other) for other in placed):
            rect[1] += 1
        placed.append(rect)
    return rects


class MovableCard(QFrame):
    def __init__(self, title, subtitle=''):
        super().__init__(objectName='card')
        self.title = title
        self.card_id = re.sub(r'[^a-z0-9]+', '_', title.lower()).strip('_')
        self.overview_board = None
        self.dragging = False
        self.press_offset = None
        self.resize_origin = None
        self.collapse_changed = None
        self.collapsed = False
        self.default_units = None
        self._finished = False
        column = QVBoxLayout(self)
        column.setContentsMargins(20, 20, 20, 18)
        column.setSpacing(11)
        # The move grip sits on the card's top edge, like the Frame panel's.
        self.handle = QLabel(self, objectName='cardGrip')
        self.handle.setFixedSize(90, 16)
        self.handle.setAlignment(Qt.AlignmentFlag.AlignCenter)
        grip_row = QHBoxLayout(self.handle)
        grip_row.setContentsMargins(0, 0, 0, 0)
        self.grip_mark = QFrame(objectName='gripMark')
        self.grip_mark.setFixedSize(48, 6)
        self.grip_mark.setAttribute(Qt.WidgetAttribute.WA_TransparentForMouseEvents)
        grip_row.addWidget(self.grip_mark, alignment=Qt.AlignmentFlag.AlignCenter)
        self.handle.setCursor(Qt.CursorShape.OpenHandCursor)
        self.handle.setFocusPolicy(Qt.FocusPolicy.StrongFocus)
        self.handle.setToolTip('Drag to move this card. The outlined box shows where it will land.')
        self.handle.installEventFilter(self)
        header_row = QHBoxLayout()
        header_row.setSpacing(7)
        self.chevron = QPushButton('⌄', objectName='cardChevron')
        self.chevron.setFixedSize(27, 27)
        self.chevron.setToolTip('Collapse card')
        self.chevron.setAccessibleName('Collapse ' + title)
        self.chevron.clicked.connect(self.toggle_collapse)
        header_row.addWidget(self.chevron)
        heading = QLabel(title, objectName='cardHeading')
        heading.setWordWrap(False)
        heading.setToolTip(title)
        heading.setMinimumWidth(40)
        heading.setSizePolicy(QSizePolicy.Policy.Ignored, QSizePolicy.Policy.Fixed)
        self.heading = heading
        heading.setAlignment(Qt.AlignmentFlag.AlignLeft | Qt.AlignmentFlag.AlignVCenter)
        header_row.addWidget(heading, 1)
        actions = QWidget()
        self.header = QHBoxLayout(actions)
        self.header.setContentsMargins(0, 0, 0, 0)
        self.header.setSpacing(7)
        header_row.addWidget(actions, 0, Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter)
        column.addLayout(header_row)
        self.divider = QFrame(objectName='cardDivider')
        self.divider.setFixedHeight(1)
        column.addWidget(self.divider)
        self.body = QWidget(objectName='cardBody')
        body_column = QVBoxLayout(self.body)
        body_column.setContentsMargins(0, 0, 0, 0)
        body_column.setSpacing(11)
        column.addWidget(self.body, 1)
        if subtitle:
            detail = QLabel(subtitle, objectName='muted')
            detail.setWordWrap(True)
            body_column.addWidget(detail)
        self.column = body_column
        self.resize_handle = ResizeGrip()
        self.resize_handle.setParent(self)
        self.resize_handle.installEventFilter(self)
        self.handle.raise_()
        self.resize_handle.raise_()

    def finish(self):
        """Keep content at the top of a tall card unless it holds a list that should grow."""
        if self._finished:
            return
        self._finished = True
        if not self.body.findChildren(QAbstractScrollArea):
            self.column.addStretch(1)

    def min_units(self):
        """Rows needed to show the whole card without clipping its content."""
        return max(GRID_MIN_HEIGHT, min(40, -(-(self.minimumSizeHint().height() + GRID_GAP) // GRID_PITCH)))

    def natural_units(self):
        return max(self.default_units or 0, self.min_units(),
                   min(20, -(-(self.sizeHint().height() + GRID_GAP) // GRID_PITCH)))

    def set_collapsed(self, collapsed, save=True):
        self.collapsed = bool(collapsed)
        self.body.setVisible(not self.collapsed)
        self.divider.setVisible(not self.collapsed)
        self.chevron.setText('›' if self.collapsed else '⌄')
        self.chevron.setToolTip(('Expand' if self.collapsed else 'Collapse') + ' card')
        self.chevron.setAccessibleName(('Expand ' if self.collapsed else 'Collapse ') + self.title)
        self.resize_handle.setVisible(not self.collapsed)
        if self.overview_board:
            self.overview_board.reflow()
        if save and self.collapse_changed:
            self.collapse_changed()

    def toggle_collapse(self):
        self.set_collapsed(not self.collapsed)

    def set_header_action(self, button):
        self.header.addWidget(button)

    def resizeEvent(self, event):
        super().resizeEvent(event)
        self.handle.move((self.width() - self.handle.width()) // 2, 3)
        self.handle.raise_()
        self.heading.setText(self.heading.fontMetrics().elidedText(
            self.title, Qt.TextElideMode.ElideRight, max(40, self.heading.width())))
        self.resize_handle.move(self.width() - 29, self.height() - 29)
        self.resize_handle.raise_()

    def eventFilter(self, watched, event):
        board = self.overview_board
        if watched is self.resize_handle and board:
            if event.type() == QEvent.Type.MouseButtonPress and event.button() == Qt.MouseButton.LeftButton:
                self.resize_origin = (event.globalPosition().toPoint(), self.width(), self.height())
                self.resize_handle.active = True
                self.resize_handle.update()
                self.resize_handle.grabMouse()
                return True
            if event.type() == QEvent.Type.MouseMove and self.resize_origin:
                origin, width, height = self.resize_origin
                delta = event.globalPosition().toPoint() - origin
                board.resize_preview(self, width + delta.x(), height + delta.y())
                return True
            if event.type() == QEvent.Type.MouseButtonRelease and self.resize_origin:
                self.resize_origin = None
                self.resize_handle.active = False
                self.resize_handle.update()
                self.resize_handle.releaseMouse()
                board.commit(self)
                return True
        if watched is self.handle and board:
            if (event.type() == QEvent.Type.KeyPress and
                    event.modifiers() & Qt.KeyboardModifier.AltModifier and
                    event.key() in (Qt.Key.Key_Up, Qt.Key.Key_Down)):
                board.move_by(self, -1 if event.key() == Qt.Key.Key_Up else 1)
                return True
            if event.type() == QEvent.Type.MouseButtonPress and event.button() == Qt.MouseButton.LeftButton:
                self.dragging = True
                self.press_offset = self.mapFromGlobal(event.globalPosition().toPoint())
                self.handle.setCursor(Qt.CursorShape.ClosedHandCursor)
                self.handle.grabMouse()
                return True
            if event.type() == QEvent.Type.MouseMove and self.dragging:
                board.drag_preview(self, event.globalPosition().toPoint(), self.press_offset)
                return True
            if event.type() == QEvent.Type.MouseButtonRelease and self.dragging:
                self.dragging = False
                self.handle.setCursor(Qt.CursorShape.OpenHandCursor)
                self.handle.releaseMouse()
                board.commit(self)
                return True
        return super().eventFilter(watched, event)


def card(title, subtitle=''):
    box = MovableCard(title, subtitle)
    return box, box.column


class OverviewBoard(QWidget):
    """Cards on a twelve-column grid. A moved or resized card snaps to the grid, pushes the
    cards it lands on downward, and an outlined box shows where it will come to rest."""
    def __init__(self, cards, changed, saved=None, default_span=6):
        super().__init__()
        self.cards = []
        self.changed = changed
        self.default_span = max(GRID_MIN_WIDTH, min(GRID_COLUMNS, default_span))
        self.rects = {}
        self.pending = None
        self.floating = None
        self._laying_out = False
        self.setSizePolicy(QSizePolicy.Policy.Expanding, QSizePolicy.Policy.Fixed)
        self.marker = QLabel('', self, objectName='dropMarkerLabel')
        self.marker.setAttribute(Qt.WidgetAttribute.WA_TransparentForMouseEvents)
        self.marker.hide()
        saved = saved if isinstance(saved, dict) else {}
        for item in cards:
            self.add_card(item, saved.get(item.card_id), reflow=False)
        self.rects = settle_grid(self.rects)
        self._sort_cards()
        self.reflow()

    @staticmethod
    def valid_rect(value):
        if (not isinstance(value, (list, tuple)) or len(value) != 4 or
                any(type(number) is not int for number in value)):
            return None
        x, y, w, h = value
        if not (0 <= x < GRID_COLUMNS and 0 <= y <= 2000 and GRID_MIN_WIDTH <= w <= GRID_COLUMNS and
                x + w <= GRID_COLUMNS and GRID_MIN_HEIGHT <= h <= 40):
            return None
        return [x, y, w, h]

    def _free_spot(self, w, h):
        for y in range(0, 4000):
            for x in range(0, GRID_COLUMNS - w + 1):
                if not any(grid_overlap([x, y, w, h], other) for other in self.rects.values()):
                    return [x, y, w, h]
        return [0, 0, w, h]

    def add_card(self, item, rect=None, reflow=True):
        item.overview_board = self
        item.setParent(self)
        item.finish()
        rect = self.valid_rect(rect)
        if rect is None or any(grid_overlap(rect, other) for other in self.rects.values()):
            rect = self._free_spot(self.default_span, item.natural_units())
        self.cards.append(item)
        self.rects[item] = rect
        item.show()
        if reflow:
            self.rects = settle_grid(self.rects)
            self._sort_cards()
            self.reflow()

    def remove_card(self, item):
        if item in self.cards:
            self.cards.remove(item)
            self.rects.pop(item, None)
            self.rects = settle_grid(self.rects)
            self.reflow()

    def grid(self):
        return {item.card_id: list(self.rects[item]) for item in self.cards}

    def _sort_cards(self):
        self.cards.sort(key=lambda item: (self.rects[item][1], self.rects[item][0]))

    def _narrow(self):
        return self.width() < 640

    def _shown(self, rects):
        """Grid rectangles as displayed: collapsed cards are short, narrow windows stack."""
        shown = {item: [rect[0], rect[1], rect[2], GRID_COLLAPSED if item.collapsed else rect[3]]
                 for item, rect in rects.items()}
        if self._narrow():
            y = 0
            for item in sorted(shown, key=lambda card: (shown[card][1], shown[card][0])):
                shown[item] = [0, y, GRID_COLUMNS, shown[item][3]]
                y += shown[item][3]
            return shown
        return settle_grid(shown) if any(item.collapsed for item in shown) else shown

    def _pixels(self, rect):
        unit = (max(320, self.width()) + GRID_GAP) / GRID_COLUMNS
        left = round(rect[0] * unit)
        return (left, rect[1] * GRID_PITCH, round((rect[0] + rect[2]) * unit) - GRID_GAP - left,
                rect[3] * GRID_PITCH - GRID_GAP)

    def reflow(self):
        if self._laying_out:
            return
        self._laying_out = True
        if self.pending is None:
            # Fonts and themes can change after a layout was saved; never clip a card's content.
            short = [item for item in self.cards if not item.collapsed and self.rects[item][3] < item.min_units()]
            for item in short:
                self.rects[item][3] = item.min_units()
            if short:
                self.rects = settle_grid(self.rects)
        shown = self._shown(self.pending or self.rects)
        bottom = 0
        for item, rect in shown.items():
            bottom = max(bottom, rect[1] + rect[3])
            if item is not self.floating:
                item.setGeometry(*self._pixels(rect))
        total = max(0, bottom * GRID_PITCH - GRID_GAP)
        if self.floating is not None:
            total = max(total, self.floating.geometry().bottom() + 1)
        if self.height() != total:
            self.setFixedHeight(total)
        self._laying_out = False
        self.updateGeometry()

    def resizeEvent(self, event):
        super().resizeEvent(event)
        self.reflow()

    def _show_marker(self, item):
        rect = self._shown(self.pending)[item]
        fill = QColor(self.property('marker_color') or '#34506d')
        fill.setAlpha(150)
        self.marker.setStyleSheet('background: ' + fill.name(QColor.NameFormat.HexArgb) +
                                  '; border: 2px dashed ' + (self.property('marker_edge') or '#9ad5ff') +
                                  '; border-radius: 12px;')
        self.marker.setGeometry(*self._pixels(rect))
        self.marker.show()
        self.marker.raise_()
        item.raise_()

    def drag_preview(self, item, global_position, offset):
        if item not in self.rects or self._narrow():
            return
        corner = self.mapFromGlobal(global_position) - offset
        unit = (max(320, self.width()) + GRID_GAP) / GRID_COLUMNS
        _x, _y, w, h = self.rects[item]
        x = max(0, min(GRID_COLUMNS - w, round(corner.x() / unit)))
        y = max(0, round(corner.y() / GRID_PITCH))
        proposed = dict(self.rects)
        proposed[item] = [x, y, w, h]
        self.pending = settle_grid(proposed, item)
        self.floating = item
        item.move(max(0, min(self.width() - item.width(), corner.x())), max(0, corner.y()))
        self.reflow()
        self._show_marker(item)

    def resize_preview(self, item, width, height):
        if item not in self.rects:
            return
        unit = (max(320, self.width()) + GRID_GAP) / GRID_COLUMNS
        x, y, w, h = self.rects[item]
        if not self._narrow():
            w = max(GRID_MIN_WIDTH, min(GRID_COLUMNS - x, round((width + GRID_GAP) / unit)))
        h = max(item.min_units(), min(40, round((height + GRID_GAP) / GRID_PITCH)))
        proposed = dict(self.rects)
        proposed[item] = [x, y, w, h]
        self.pending = settle_grid(proposed, item)
        self.reflow()

    def commit(self, _item=None):
        self.marker.hide()
        self.floating = None
        if self.pending is not None:
            changed = self.pending != self.rects
            self.rects, self.pending = self.pending, None
            self._sort_cards()
            self.reflow()
            if changed:
                self.changed()
        else:
            self.reflow()

    def move_by(self, item, delta):
        """Keyboard move: swap places with the card before or after this one."""
        self._sort_cards()
        index = self.cards.index(item)
        target = index + delta
        if not 0 <= target < len(self.cards):
            return
        other = self.rects[self.cards[target]]
        proposed = dict(self.rects)
        proposed[item] = [min(other[0], GRID_COLUMNS - self.rects[item][2]),
                          other[1] if delta < 0 else other[1] + other[3]] + self.rects[item][2:]
        self.pending = settle_grid(proposed, item)
        self.commit(item)


def row(*widgets):
    line = QHBoxLayout()
    line.setSpacing(12)
    for widget in widgets:
        line.addWidget(widget)
    return line


class FrameBridge(QObject):
    """Carry the existing headset UI's validated actions through SSH to the live daemon."""
    def __init__(self, window, view):
        super().__init__(view)
        self.window, self.view = window, view
        self.pending = set()

    @Slot(str)
    def request(self, raw):
        try:
            request = json.loads(raw)
            ident = request['id']
            if not isinstance(ident, int) or ident < 1 or len(raw) > 65536:
                raise ValueError('Invalid Frame request')
            if request.get('action') == 'menu_state':
                self._deliver(ident, {'ok': True, 'value': {'open': True}})
                return
            if request.get('action') == 'exit_framework':
                self._deliver(ident, {'ok': False, 'error': 'Use the Frame to exit its service'})
                return
            self._run(request, ident)
        except (ValueError, KeyError, TypeError) as exc:
            self.window.message.setText('Frame request: ' + str(exc)[:150])

    def _run(self, request, ident):
        process = QProcess(self)
        self.pending.add(process)
        process.setProgram('ssh')
        process.setArguments([*SSH_SHARED, '-o', 'BatchMode=yes', '-o', 'StrictHostKeyChecking=yes',
                              '-o', 'ConnectTimeout=3', '-o', 'ConnectionAttempts=1',
                              self.window.frame_host, FRAME_RPC_COMMAND])
        process.started.connect(lambda: (process.write((json.dumps(request) + '\n').encode()),
                                          process.closeWriteChannel()))
        process.finished.connect(lambda code, _status: self._finished(process, ident, code,
                                                                     request.get('action'), request))
        process.errorOccurred.connect(lambda _error: self._failed(process, ident))
        process.start()
        timeout = 190000 if request.get('action') == 'download_startup_movie' else 20000
        watchdog = QTimer(process)
        watchdog.setSingleShot(True)
        watchdog.timeout.connect(process.kill)
        watchdog.start(timeout)

    def _failed(self, process, ident):
        if process in self.pending and process.state() == QProcess.ProcessState.NotRunning:
            self.pending.remove(process)
            self._deliver(ident, {'ok': False, 'error': 'Could not start SSH to the Frame'})
            process.deleteLater()

    def _finished(self, process, ident, code, action=None, request=None):
        if process not in self.pending:
            return
        self.pending.remove(process)
        try:
            if code != 0:
                raise RuntimeError('Frame connection unavailable or control service is not installed')
            raw = bytes(process.readAllStandardOutput())
            if len(raw) > 4 * 1024 * 1024:
                raise ValueError('Frame response is too large')
            reply = json.loads(raw)
            if not isinstance(reply, dict) or not isinstance(reply.get('ok'), bool):
                raise ValueError('Invalid Frame response')
        except (ValueError, RuntimeError) as exc:
            reply = {'ok': False, 'error': str(exc)}
        process.deleteLater()
        self._deliver(ident, reply)
        if action == 'set_desktop_fix' and reply.get('ok'):
            self.window.refresh_status()

    def _local_splash(self):
        """PNG files in this PC's Splash_Images folder that are safe to offer to the Frame."""
        folder = Path(self.window.pc_content_folders['splash_images'])
        found = {}
        try:
            for path in itertools.islice(folder.iterdir(), 300):
                if (SPLASH_NAME.fullmatch(path.name) and path.is_file() and not path.is_symlink() and
                        0 < path.stat().st_size <= 20 * 1024 * 1024):
                    found[path.name] = path
        except OSError:
            pass
        return dict(sorted(found.items())[:40])

    @Slot(str, str)
    def importSplash(self, folder, present_json):
        """Copies this PC's splash PNGs that the Frame does not have yet, when the user asks."""
        def done(result):
            self.view.page().runJavaScript('window.FrameWorkDesktopSplashImported&&FrameWorkDesktopSplashImported(' +
                                           json.dumps(result) + ')')
        try:
            present = json.loads(present_json)
            if not isinstance(present, list) or not all(isinstance(name, str) for name in present):
                raise ValueError
        except (ValueError, TypeError):
            done({'error': 'Invalid splash image list'})
            return
        if not isinstance(folder, str) or not Window._valid_frame_folder(folder):
            done({'error': 'The Frame splash folder is not valid'})
            return
        local = self._local_splash()
        missing = [path for name, path in local.items() if name not in set(present)][:20]
        if not missing:
            done({'copied': 0, 'skipped': len(local)})
            return
        process = QProcess(self)
        self.pending.add(process)
        process.setProgram('scp')
        process.setArguments([*SSH_SHARED, '-o', 'BatchMode=yes', '-o', 'StrictHostKeyChecking=yes', '-o', 'ConnectTimeout=3',
                              *[str(path) for path in missing], self.window.frame_host + ':' + folder[2:] + '/'])
        def copied(code, _status):
            if process in self.pending:
                self.pending.remove(process)
                if code == 0:
                    done({'copied': len(missing), 'skipped': len(local) - len(missing)})
                else:
                    error = bytes(process.readAllStandardError()).decode('utf-8', 'replace').strip().splitlines()
                    done({'error': 'Could not copy to the Frame' + (': ' + error[-1][:160] if error else '.')})
            process.deleteLater()
        process.finished.connect(copied)
        process.start()
        watchdog = QTimer(process)
        watchdog.setSingleShot(True)
        watchdog.timeout.connect(process.kill)
        watchdog.start(120000)

    @Slot(str, str, int, int)
    def splashPreview(self, key, path, size, modified):
        """A copy of one Frame splash image to show here, cached by path, size and time."""
        def ready(url, error=''):
            self.view.page().runJavaScript('window.FrameWorkDesktopSplashReady&&FrameWorkDesktopSplashReady(' +
                                           ','.join(json.dumps(item) for item in (key, url, error)) + ')')
        if (not isinstance(key, str) or len(key) > 40 or not isinstance(path, str) or not path.startswith('/home/') or
                not path.lower().endswith('.png') or '..' in Path(path).parts or len(path) > 600 or
                not 0 < size <= 20 * 1024 * 1024):
            ready('', 'This Frame image cannot be previewed here.')
            return
        cache = Path.home() / '.cache/framework-pc/splash'
        cache.mkdir(mode=0o700, parents=True, exist_ok=True)
        target = cache / (hashlib.sha256(f'{path}|{size}|{modified}'.encode()).hexdigest()[:24] + '.png')
        if target.is_file() and target.stat().st_size == size:
            ready(QUrl.fromLocalFile(str(target)).toString())
            return
        part = target.with_suffix('.part')
        process = QProcess(self)
        process.setProgram('scp')
        process.setArguments([*SSH_SHARED, '-o', 'BatchMode=yes', '-o', 'StrictHostKeyChecking=yes',
                              '-o', 'ConnectTimeout=3', self.window.frame_host + ':' + path, str(part)])
        def copied(code, _status):
            try:
                if code != 0 or not part.is_file() or part.stat().st_size != size:
                    raise RuntimeError('Could not copy the image from the Frame.')
                if QPixmap(str(part)).isNull():
                    raise RuntimeError('The Frame image is not a readable PNG.')
                part.replace(target)
                ready(QUrl.fromLocalFile(str(target)).toString())
            except (OSError, RuntimeError) as exc:
                part.unlink(missing_ok=True)
                ready('', str(exc))
            finally:
                process.deleteLater()
        process.finished.connect(copied)
        process.start()
        watchdog = QTimer(process)
        watchdog.setSingleShot(True)
        watchdog.timeout.connect(process.kill)
        watchdog.start(60000)

    def _deliver(self, ident, reply):
        script = ('window.FrameWorkUI&&FrameWorkUI.receive(' + str(ident) + ',' +
                  json.dumps(reply, ensure_ascii=True) + ')')
        self.view.page().runJavaScript(script)
        if reply.get('ok') and isinstance(reply.get('value'), dict) and 'config' in reply['value']:
            self.window.frame_config = reply['value']['config']
            if ident == 2147483647:
                self.view.page().runJavaScript('window.FrameWorkUI&&FrameWorkUI.receiveState(' +
                                               json.dumps(reply['value'], ensure_ascii=True) + ')')
            self.window._set_frame_status(True, self.window._battery)
            self.window._theme_from_state(reply['value'])

    def refresh(self):
        self._run({'id': 2147483647, 'action': 'get_state', 'arg': {}}, 2147483647)

    def stop(self):
        for process in tuple(self.pending):
            process.blockSignals(True)
            process.kill()
            process.waitForFinished(500)
        self.pending.clear()

    @Slot(str, str, int)
    def preview(self, movie_id, file_url, size=0):
        if not isinstance(movie_id, str) or len(movie_id) > 200 or not isinstance(file_url, str):
            self._preview_ready(str(movie_id)[:200], '', 'Invalid preview source.')
            return
        if file_url.startswith('https://'):
            self._preview_ready(movie_id, file_url, '')
            return
        parsed = urlparse(file_url)
        path = unquote(parsed.path)
        allowed = (
            '/home/steamos/.local/share/Steam/config/uioverrides/movies/',
            '/home/steamos/.local/share/Steam/config/communityitemscache/startupmovies/',
            '/home/steamos/.local/share/Steam/steamui/movies/',
        )
        if (parsed.scheme != 'file' or parsed.netloc or not path.endswith('.webm') or
                not any(path.startswith(root) for root in allowed) or '..' in Path(path).parts):
            self._preview_ready(movie_id, '', 'This Frame video cannot be previewed here.')
            return
        cache = Path.home() / '.cache/framework-pc/previews'
        cache.mkdir(mode=0o700, parents=True, exist_ok=True)
        # A known size names the copy, so a changed file is copied again; without one, a copy is
        # trusted for an hour.
        size = size if isinstance(size, int) and 0 < size <= 80 * 1024 * 1024 else 0
        target = cache / (hashlib.sha256(f'{path}|{size}'.encode()).hexdigest()[:24] + '.webm')
        if target.is_file() and target.stat().st_size > 0 and (
                target.stat().st_size == size if size else time.time() - target.stat().st_mtime < 3600):
            self._preview_ready(movie_id, QUrl.fromLocalFile(str(target)).toString(), '')
            return
        part = target.with_suffix('.part')
        process = QProcess(self)
        process.setProgram('scp')
        process.setArguments([*SSH_SHARED, '-o', 'BatchMode=yes', '-o', 'StrictHostKeyChecking=yes',
                              '-o', 'ConnectTimeout=3', self.window.frame_host + ':' + path, str(part)])
        process.finished.connect(lambda code, _status: self._preview_copied(process, code, movie_id, part, target, size))
        process.start()
        watchdog = QTimer(process)
        watchdog.setSingleShot(True)
        watchdog.timeout.connect(process.kill)
        watchdog.start(120000)

    def _preview_copied(self, process, code, movie_id, part, target, size=0):
        try:
            if code != 0 or not part.is_file() or not 0 < part.stat().st_size <= 80 * 1024 * 1024 or \
                    (size and part.stat().st_size != size):
                raise RuntimeError('Could not copy the Frame video for preview.')
            part.replace(target)
            self._preview_ready(movie_id, QUrl.fromLocalFile(str(target)).toString(), '')
        except (OSError, RuntimeError) as exc:
            part.unlink(missing_ok=True)
            self._preview_ready(movie_id, '', str(exc))
        finally:
            process.deleteLater()

    def _preview_ready(self, movie_id, url, error):
        self.view.page().runJavaScript('window.FrameWorkDesktopPreviewReady&&FrameWorkDesktopPreviewReady(' +
                                       ','.join(json.dumps(item) for item in (movie_id, url, error)) + ')')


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
        STATE_DIR.mkdir(mode=0o700, parents=True, exist_ok=True)
        if self.workdir:
            shutil.rmtree(self.workdir, ignore_errors=True)
        self.workdir = Path(tempfile.mkdtemp(prefix='framework-update-', dir=STATE_DIR))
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
        if not (STATE_DIR / 'pairing.json').is_file():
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
                          '-o', 'ConnectTimeout=5', str(STATE_DIR / 'pairing.json'),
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


class Window(QMainWindow):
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
        self.boards = {}
        self.collapsed_cards = settings['collapsed_cards']
        self.dashboard_widgets = settings['dashboard_widgets']
        self.dashboard_widget_cards = {}
        self.dashboard_live = {}
        self.dashboard_refreshing = False
        self._pending_frame_page = None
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
        self.battery_bar = SegmentedBattery()
        self.battery_label = QLabel('—', objectName='batteryPercent')
        self.battery_label.setMinimumWidth(40)
        self.battery_label.setAlignment(Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter)
        self.battery_label.setSizePolicy(QSizePolicy.Policy.Fixed, QSizePolicy.Policy.Fixed)
        status_row.addWidget(self.connection_dot)
        status_row.addWidget(self.connection_label)
        status_row.addSpacing(13)
        status_row.addWidget(self.battery_bar)
        status_row.addWidget(self.battery_label)
        header.addWidget(status)
        outer.addLayout(header)

        self.update_banner = QWidget()
        banner_layout = QVBoxLayout(self.update_banner)
        banner_layout.setContentsMargins(0, 0, 0, 0)
        banner_layout.setSpacing(6)
        self.update_rows = {}
        for target, label in (('frame', 'Frame'), ('pc', 'PC Companion')):
            notice = QFrame(objectName='updateBanner')
            banner_row = QHBoxLayout(notice)
            notice_text = QLabel('', objectName='updateText')
            banner_row.addWidget(notice_text, 1)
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
        outer.addWidget(navigation_shell, 1)
        self.tabs.addTab(self._overview(), 'Dashboard')
        self.tabs.addTab(self._utilities(), 'Utilities')
        self.tabs.addTab(self._frame_panel(), 'Frame Controls')
        self.tabs.addTab(self._settings(), 'Settings')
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

    def _enable_card_reorder(self, layout, section):
        cards = [layout.itemAt(i).widget() for i in range(layout.count())]
        cards = [item for item in cards if isinstance(item, MovableCard)]
        for item in cards:
            item.collapse_changed = lambda place=section, target=item: self._save_collapsed(place, target)
            item.set_collapsed(bool(self.collapsed_cards.get(section, {}).get(item.card_id)), save=False)
            layout.removeWidget(item)
        board = OverviewBoard(cards, lambda place=section: self._save_board_layout(place),
                              self.card_grid.get(section), default_span=GRID_COLUMNS)
        self.boards[section] = board
        layout.insertWidget(0, board)

    def _save_board_layout(self, section):
        board = self.overview_board if section == 'overview' else self.boards[section]
        self.card_order[section] = [item.card_id for item in board.cards]
        self.card_grid[section] = board.grid()
        self.collapsed_cards[section] = {item.card_id: item.collapsed for item in board.cards}
        self._save_settings()

    def _save_collapsed(self, section, card):
        self.collapsed_cards.setdefault(section, {})[card.card_id] = card.collapsed
        self._save_settings()

    def _save_overview_layout(self):
        self._save_board_layout('overview')

    def _save_settings(self):
        if getattr(self, '_settings_restored', False):
            return
        STATE_DIR.mkdir(mode=0o700, parents=True, exist_ok=True)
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
                                    'dismissed_update': self.dismissed_update}) + '\n', encoding='utf-8')
        os.chmod(temp, 0o600)
        os.replace(temp, GUI_FILE)

    def _overview(self):
        page, layout = self._scroll_page()
        box, col = card('Connections')
        self.service_label = QLabel('PC service: connecting')
        self.frame_label = QLabel('Frame: connecting')
        self.steam_label = QLabel('Steam: checking')
        self.steamvr_label = QLabel('SteamVR: checking')
        for label in (self.service_label, self.frame_label, self.steam_label, self.steamvr_label):
            col.addWidget(label)
        self.refresh_button = self._symbol_button('refresh', 'Refresh connections', self.refresh_all)
        box.set_header_action(self.refresh_button)
        connection_card = box

        box, col = card('Desktop capture')
        self.capture_label = QLabel('Checking capture state', objectName='metric')
        self.capture_label.setMinimumHeight(32)
        self.capture_reason = QLabel('', objectName='muted')
        self.capture_reason.setWordWrap(True)
        self.hangs_label = QLabel('Detected failures: —', objectName='muted')
        col.addWidget(self.capture_label)
        col.addWidget(self.capture_reason)
        col.addWidget(self.hangs_label)
        self.repair_button = QPushButton('Restart', objectName='danger')
        self.repair_button.setToolTip('Closes Steam and SteamVR, then starts both again. Running PC games may be interrupted.')
        self.repair_button.clicked.connect(self.confirm_repair)
        box.set_header_action(self.repair_button)
        self.repair_label = QLabel('', objectName='muted')
        self.repair_label.setWordWrap(True)
        col.addWidget(self.repair_label)
        capture_card = box
        cards = [connection_card, capture_card]
        for name in self.dashboard_widgets:
            cards.append(self._dashboard_card(name))
        for item in cards:
            item.collapse_changed = lambda target=item: self._save_collapsed('overview', target)
            item.set_collapsed(bool(self.collapsed_cards.get('overview', {}).get(item.card_id)), save=False)
        self.overview_board = OverviewBoard(cards, self._save_overview_layout,
                                            self.card_grid.get('overview'), default_span=4)
        layout.addWidget(self.overview_board)
        layout.addStretch()
        return page

    def _dashboard_card(self, name):
        """A live widget: one headline reading, labelled readings with meters, then its actions."""
        title, target = DASHBOARD_MODULES[name]
        box, col = card(title)
        box.card_id = 'widget_' + name
        box.default_units = 5
        box.headline = QLabel('—', objectName='metric')
        box.headline.setMinimumHeight(32)
        col.addWidget(box.headline)
        box.readings = {}
        grid = QGridLayout()
        grid.setHorizontalSpacing(12)
        grid.setVerticalSpacing(6)
        grid.setColumnStretch(2, 1)
        for index, (key, label, meter) in enumerate(DASHBOARD_READINGS.get(name, ())):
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
        box.toggle = None
        if name == 'clipboard':
            button('Send to Frame', self.send_clipboard_to_frame)
            button('Get from Frame', self.receive_clipboard_from_frame)
        elif name == 'files':
            button('Open Files', lambda: self.open_frame_module('utilities'))
            button('Open PC Folder', lambda: QDesktopServices.openUrl(QUrl.fromLocalFile(self.pc_folder)))
        elif name == 'compatibility':
            button('Check Conflicts', self.check_conflicts)
        elif name == 'frame_connection':
            button('Refresh', self.refresh_all)
            button('Open Settings', lambda: self.open_frame_module('settings'))
        elif name == 'devices':
            box.toggle = button('Turn Bluetooth On', lambda: self._widget_rpc(
                'set_bluetooth', {'enabled': not self.dashboard_live.get('devices', {}).get('enabled')}))
            button('Open Devices', lambda: self.open_frame_module(target))
        elif name == 'cooling':
            for profile, label in (('stock', 'Stock'), ('quiet', 'Quiet'), ('balanced', 'Balanced'),
                                   ('performance', 'Performance')):
                button(label, lambda chosen=profile: self._widget_rpc('set_cooling_profile', {'profile': chosen}),
                       'Use the ' + label + ' Cooling profile').setProperty('profile', profile)
            button('Open Cooling', lambda: self.open_frame_module(target))
        elif name == 'tweaks':
            box.toggle = button('Turn Protection On', lambda: self.set_prevention(
                not (self.status or {}).get('prevention', {}).get('installed')),
                'Capture Protection keeps the PC desktop capture from hanging')
            button('Open Tweaks', lambda: self.open_frame_module(target))
        else:
            button('Open ' + title, lambda: self.open_frame_module(target))
        box.buttons = buttons
        choices = [item for item in buttons if item.property('profile')]
        if choices:
            # Profile choices share one full-width line; other actions sit below it.
            box.default_units = 6
            picker = row(*choices)
            picker.setSpacing(6)
            for item in choices:
                item.setObjectName('choice')
            col.addLayout(picker)
        actions = row(*[item for item in buttons if item not in choices])
        actions.setSpacing(8)
        actions.addStretch()
        col.addLayout(actions)
        box._finished = True  # the stretch above already keeps the actions on the bottom edge
        remove = QPushButton('×', objectName='cardRemove')
        remove.setFixedSize(30, 30)
        remove.setToolTip('Remove widget from Dashboard')
        remove.clicked.connect(lambda _checked=False, kind=name: self.remove_dashboard_widget(kind))
        box.set_header_action(remove)
        self.dashboard_widget_cards[name] = box
        return box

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
        menu = QMenu(self)
        for name, (title, _target) in DASHBOARD_MODULES.items():
            action = menu.addAction(title)
            action.setEnabled(name not in self.dashboard_widgets)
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
        item.deleteLater()
        self._save_overview_layout()

    def _update_dashboard_widgets(self):
        modules = (self.frame_config or {}).get('modules', {})
        live = self.dashboard_live
        for name, item in self.dashboard_widget_cards.items():
            def show(key, text, percent=None, card=item):
                value, bar = card.readings[key]
                value.setText(text)
                if bar is not None:
                    bar.setVisible(percent is not None)
                    if percent is not None:
                        bar.setValue(max(0, min(100, round(percent))))
            note = ''
            config = modules.get('dock_folders' if name == 'apps' else name, {})
            frame_module = name in ('apps', 'cooling', 'diagnostics', 'devices', 'customization', 'tweaks')
            if frame_module and not config:
                headline, note = 'Frame unavailable', 'Readings appear when the Frame is reachable.'
            elif frame_module and config.get('enabled') is False:
                headline, note = 'Disabled', 'This module is turned off in Frame Controls → Settings.'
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
            elif name == 'frame_connection':
                headline = self.connection_label.text()
                show('host', self.frame_host)
                battery = self._battery.get('percent') if isinstance(self._battery, dict) else None
                show('battery', f'{battery}%' if battery is not None else 'Unavailable', battery)
            elif name == 'apps':
                headline = f"{len(config.get('root_members', []))} apps"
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
                for control in item.buttons:
                    if control.property('profile'):
                        control.setProperty('active', control.property('profile') == profile)
                        control.style().unpolish(control)
                        control.style().polish(control)
            elif name == 'customization':
                data = live.get('customization', {})
                headline = self.theme_name.replace('_', ' ').title()
                show('videos', str(data.get('boot_videos', '—')))
                show('splash', str(data.get('splash_images', '—')))
            elif name == 'diagnostics':
                data = live.get('diagnostics', {})
                battery = self._battery.get('percent') if isinstance(self._battery, dict) else None
                cpu, memory, storage = data.get('cpu_percent'), data.get('memory', {}), data.get('storage', {})
                headline = f'{battery}% battery' if battery is not None else 'Battery unavailable'
                show('cpu', f'{cpu:.0f}%' if isinstance(cpu, (int, float)) else '—', cpu if isinstance(cpu, (int, float)) else None)
                used, total = memory.get('used_mib'), memory.get('total_mib')
                show('memory', f'{used / 1024:.1f} / {total / 1024:.1f} GiB' if used is not None and total else '—',
                     100 * used / total if used is not None and total else None)
                free, size = storage.get('free_gib'), storage.get('total_gib')
                show('storage', f'{free:.0f} GiB free' if isinstance(free, (int, float)) else '—',
                     100 * (size - free) / size if isinstance(free, (int, float)) and size else None)
            elif name == 'devices':
                bt = live.get('devices', {})
                if not bt.get('available'):
                    headline = 'Bluetooth unavailable' if bt else 'Checking'
                else:
                    headline = 'Bluetooth on' if bt.get('enabled') else 'Bluetooth off'
                show('connected', str(bt.get('connected', 0)) if bt.get('available') else '—')
                if item.toggle:
                    item.toggle.setEnabled(bool(bt.get('available')))
                    item.toggle.setText('Turn Bluetooth Off' if bt.get('enabled') else 'Turn Bluetooth On')
            elif name == 'tweaks':
                capture = (self.status or {}).get('capture', {})
                protection = (self.status or {}).get('prevention', {}).get('installed')
                headline = str(capture.get('state', 'Checking')).replace('_', ' ').title()
                show('protection', 'On' if protection else 'Off' if protection is False else 'Checking')
                if item.toggle:
                    item.toggle.setEnabled(protection is not None)
                    item.toggle.setText('Turn Protection Off' if protection else 'Turn Protection On')
            else:
                headline = '—'
            item.headline.setText(headline)
            item.summary.setText(note)
            item.summary.setVisible(bool(note))

    def refresh_dashboard_widgets(self):
        if (self.dashboard_refreshing or not self.isVisible() or self.tabs.currentIndex() != 0 or
                not self.dashboard_widgets or not self.frame_config):
            return
        requested = [name for name in self.dashboard_widgets if name in ('cooling', 'diagnostics', 'devices', 'files', 'customization')]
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

    def open_frame_module(self, page):
        if page not in {target for _title, target in DASHBOARD_MODULES.values()}:
            return
        if page in ('utilities', 'settings'):
            self.tabs.setCurrentIndex(1 if page == 'utilities' else 3)
            return
        self._pending_frame_page = page
        self.tabs.setCurrentIndex(2)
        self.open_frame_controls()
        if self._frame_view_ready:
            self.frame_view.page().runJavaScript('window.FrameWorkUI?.openPage(' + json.dumps(page) + ')')
            self._pending_frame_page = None

    def _utilities(self):
        page, layout = self._scroll_page()
        box, col = card('Clipboard')
        send = QPushButton('Send PC clipboard to Frame')
        send.clicked.connect(self.send_clipboard_to_frame)
        receive = QPushButton('Send Frame clipboard to PC')
        receive.clicked.connect(self.receive_clipboard_from_frame)
        clipboard_actions = row(send, receive)
        clipboard_actions.addStretch()
        col.addLayout(clipboard_actions)
        layout.addWidget(box)

        box, col = card('Files')
        paths = QHBoxLayout()
        paths.setSpacing(14)
        for side in ('pc', 'frame'):
            pane = QVBoxLayout()
            pane.setSpacing(7)
            pane.addWidget(QLabel('This PC' if side == 'pc' else 'Frame', objectName='filePaneTitle'))
            folder_edit = QLineEdit(self.pc_folder if side == 'pc' else DEFAULT_TRANSFER_FOLDER)
            folder_edit.setPlaceholderText('/home/you/Files' if side == 'pc' else DEFAULT_TRANSFER_FOLDER)
            folder_edit.setAccessibleName(('PC' if side == 'pc' else 'Frame') + ' transfer folder')
            folder_edit.returnPressed.connect(self.go_pc_folder if side == 'pc' else self.save_frame_folder)
            setattr(self, side + '_folder_edit', folder_edit)
            folder_controls = QHBoxLayout()
            up = self._symbol_button('up', 'Up one folder',
                                     lambda _checked=False, target=side: self._file_up(target))
            folder_controls.addWidget(up)
            folder_controls.addWidget(folder_edit, 1)
            if side == 'pc':
                browse = self._symbol_button('search', 'Browse PC folders', self.browse_pc_folder)
                folder_controls.addWidget(browse)
            apply_folder = QPushButton('Go')
            apply_folder.setToolTip('Use this folder for transfers')
            apply_folder.clicked.connect(self.go_pc_folder if side == 'pc' else self.save_frame_folder)
            folder_controls.addWidget(apply_folder)
            pane.addLayout(folder_controls)
            location = QLabel('', objectName='muted')
            location.setWordWrap(False)
            location.setMinimumWidth(0)
            location.setMaximumHeight(38)
            location.hide()
            setattr(self, side + '_file_location', location)
            controls = QHBoxLayout()
            refresh = self._symbol_button('refresh', 'Refresh files',
                                          lambda _checked=False, target=side: self._refresh_files(target))
            create = self._symbol_button('folder_add', 'New folder',
                                         lambda _checked=False, target=side: self._new_file_folder(target))
            remove = self._symbol_button('trash', 'Delete selected files',
                                         lambda _checked=False, target=side: self._delete_file_items(target))
            controls.addWidget(refresh)
            controls.addWidget(create)
            controls.addWidget(remove)
            controls.addWidget(location, 1)
            controls.addStretch(0)
            pane.addLayout(controls)
            listing = QTreeWidget(objectName='fileTree')
            listing.setHeaderLabels(['Name', 'Size', 'Type'])
            listing.setSelectionMode(QTreeWidget.SelectionMode.ExtendedSelection)
            listing.setMinimumHeight(250)
            listing.setColumnWidth(0, 190)
            listing.setColumnWidth(1, 80)
            listing.itemDoubleClicked.connect(lambda item, _column, target=side: self._file_open(target, item))
            setattr(self, side + '_file_tree', listing)
            pane.addWidget(listing)
            paths.addLayout(pane, 1)
            if side == 'pc':
                arrows = QVBoxLayout()
                arrows.setSpacing(10)
                arrows.addStretch()
                to_frame = QPushButton('→', objectName='transferArrow')
                to_frame.setFixedSize(46, 46)
                to_frame.setToolTip('Send selected PC files to the current Frame folder')
                to_frame.setAccessibleName('Send selected files to Frame')
                to_frame.clicked.connect(self._send_selected_to_frame)
                to_pc = QPushButton('←', objectName='transferArrow')
                to_pc.setFixedSize(46, 46)
                to_pc.setToolTip('Send selected Frame files to the current PC folder')
                to_pc.setAccessibleName('Send selected files to PC')
                to_pc.clicked.connect(self._send_selected_to_pc)
                arrows.addWidget(to_frame)
                arrows.addWidget(to_pc)
                arrows.addStretch()
                paths.addLayout(arrows)
        col.addLayout(paths)
        self.transfer_queue = QTreeWidget(objectName='transferQueue')
        self.transfer_queue.setHeaderLabels(['Transfer', 'Destination', 'Status'])
        self.transfer_queue.setMaximumHeight(140)
        self.transfer_queue.setColumnWidth(0, 230)
        self.transfer_queue.setColumnWidth(1, 130)
        self.transfer_queue.hide()
        col.addWidget(self.transfer_queue)
        layout.addWidget(box)

        box, col = card('Diagnostics')
        pull = QPushButton('Pull diagnostic logs')
        pull.clicked.connect(self.pull_diagnostics)
        open_logs = QPushButton('Open Log Folder')
        open_logs.clicked.connect(self.open_log_folder)
        actions = row(pull, open_logs)
        actions.addStretch()
        col.addLayout(actions)
        layout.addWidget(box)
        layout.addStretch()
        self._enable_card_reorder(layout, 'utilities')
        return page

    def _frame_panel(self):
        page = QWidget(objectName='framePage')
        layout = QVBoxLayout(page)
        self.frame_page_layout = layout
        layout.setContentsMargins(0, 0, 0, 0)
        self.frame_view = None
        self.frame_bridge = None
        self.frame_surface = QWidget(objectName='frameSurface')
        self.frame_surface.setMinimumHeight(360)
        surface_layout = QVBoxLayout(self.frame_surface)
        self.frame_placeholder = QLabel('Select this tab to configure the Frame.', objectName='muted')
        self.frame_placeholder.setAlignment(Qt.AlignmentFlag.AlignCenter)
        surface_layout.addWidget(self.frame_placeholder, 1)
        layout.addWidget(self.frame_surface, 1)
        return page

    def eventFilter(self, watched, event):
        if watched is self.tabs and event.type() == QEvent.Type.Resize and self.frame_view:
            QTimer.singleShot(0, self._position_frame_view)
        return super().eventFilter(watched, event)

    def _position_frame_view(self):
        if self.frame_view:
            if self.tabs.currentIndex() == 2:
                point = self.frame_surface.mapTo(self.tabs, QPoint(0, 0))
                self.frame_view.move(point)
                self.frame_view.resize(self.frame_surface.size())
            else:
                # Keep Chromium mapped but outside the pane until its tab is open.
                # Hidden tab geometry can be stale after a window resize.
                self.frame_view.setGeometry(0, 0, 1, 1)

    def _tab_changed(self, index):
        self.frame_refresh_button.setVisible(index == 2)
        self.add_widget_button.setVisible(index == 0)
        if index == 0 and self.isVisible():
            self.refresh_dashboard_widgets()
        if index == 1 and self.isVisible():
            self._refresh_pc_files()
            self._refresh_frame_files()
        if index == 2 and self.isVisible():
            # Keep page activation outside currentChanged; the view is normally preloaded.
            QTimer.singleShot(0, lambda: self.open_frame_controls() if self.tabs.currentIndex() == 2 else None)
        elif self.frame_view:
            self.frame_view.lower()
            self._position_frame_view()

    def _create_frame_view(self):
        if self.frame_view:
            return
        self.frame_placeholder.setText('Loading Frame controls…')
        # A sibling of the tab pages stays mapped behind them. WebEngine's first
        # visible native surface no longer forces a Wayland top-level remap.
        self.frame_view = QWebEngineView(self.tabs)
        self.frame_view.page().setBackgroundColor(QColor(self.colors['surface']))
        self.frame_channel = QWebChannel(self.frame_view.page())
        self.frame_bridge = FrameBridge(self, self.frame_view)
        self.frame_channel.registerObject('frameBridge', self.frame_bridge)
        self.frame_view.page().setWebChannel(self.frame_channel)
        script = HERE / 'main_ui.js' if (HERE / 'main_ui.js').exists() else HERE.parent / 'modules/dock_folders/main_ui.js'
        html = (HERE / 'frame_panel.html').read_text('utf-8').replace('__FRAMEWORK_SCRIPT__',
                                                                  QUrl.fromLocalFile(str(script)).toString())
        self._position_frame_view()
        self.frame_view.show()
        self.frame_view.lower()
        view = self.frame_view
        view.loadFinished.connect(lambda ok: self._frame_view_loaded(view, ok))
        view.setHtml(html, QUrl.fromLocalFile(str(HERE / 'frame_panel.html')))

    def _frame_view_loaded(self, view, ok):
        if view is not self.frame_view:
            return
        self._frame_view_ready = ok
        if ok:
            self.frame_placeholder.hide()
            if self._pending_frame_page:
                page = self._pending_frame_page
                self._pending_frame_page = None
                QTimer.singleShot(500, lambda: view.page().runJavaScript(
                    'window.FrameWorkUI?.openPage(' + json.dumps(page) + ')') if view is self.frame_view else None)
        else:
            self.frame_placeholder.setText('Frame controls could not load. Select Refresh to try again.')
        if self._waiting_to_show:
            self._waiting_to_show = False
            # Realize the WebEngine surface in its tab before the top-level
            # Wayland window is mapped. First activation otherwise remaps it.
            if ok:
                selected = self.tabs.currentIndex()
                self.tabs.setCurrentIndex(2)
                QApplication.processEvents()
                self.tabs.setCurrentIndex(selected)
            QTimer.singleShot(100, self._show_window)

    def _dispose_frame_view(self):
        if not self.frame_view:
            return
        self.frame_bridge.stop()
        self.frame_view.page().runJavaScript('window.FrameWorkUI?.dispose?.()')
        self.frame_view.deleteLater()
        self.frame_view = None
        self.frame_bridge = None
        self._frame_view_ready = False
        self.frame_placeholder.setText('Select this tab to configure the Frame.')
        self.frame_placeholder.show()

    def open_frame_controls(self):
        created = not self.frame_view
        self._create_frame_view()
        self._position_frame_view()
        self.frame_view.raise_()
        # Back on the tab: anything changed in the headset meanwhile is shown at once.
        if not created and self._frame_view_ready and self.frame_bridge:
            self.frame_bridge.refresh()
        self.frame_view.page().runJavaScript("if(window.FrameWorkUI&&document.getElementById('framework-main')?.style.display==='none')FrameWorkUI.toggleMenu()")

    def refresh_frame(self):
        self._create_frame_view()
        if not self._frame_view_ready:
            self.frame_view.reload()
        self.frame_bridge.refresh()

    def _settings(self):
        page, layout = self._scroll_page()
        box, col = card('Frame Connection')
        self.host_edit = QLineEdit(self.frame_host)
        self.host_edit.setPlaceholderText('steamos@frame')
        self.host_edit.setMaximumWidth(340)
        self.host_edit.setAccessibleName('Frame address')
        save = QPushButton('Save Frame address')
        save.clicked.connect(self.save_host)
        save.setSizePolicy(QSizePolicy.Policy.Fixed, QSizePolicy.Policy.Fixed)
        address_row = row(self.host_edit, save)
        address_row.addStretch()
        col.addLayout(address_row)
        install = QPushButton('Install FrameWork')
        install.clicked.connect(self.show_installation)
        install.setSizePolicy(QSizePolicy.Policy.Fixed, QSizePolicy.Policy.Fixed)
        check_updates = QPushButton('Check for updates')
        check_updates.clicked.connect(lambda: self.check_for_updates(manual=True))
        check_updates.setSizePolicy(QSizePolicy.Policy.Fixed, QSizePolicy.Policy.Fixed)
        actions = row(install, check_updates)
        self.frame_update_button = QPushButton('Update Frame')
        self.frame_update_button.clicked.connect(lambda: self.show_updates('frame'))
        self.frame_update_button.hide()
        actions.addWidget(self.frame_update_button)
        self.pc_update_button = QPushButton('Update PC Companion')
        self.pc_update_button.clicked.connect(lambda: self.show_updates('pc'))
        self.pc_update_button.hide()
        actions.addWidget(self.pc_update_button)
        actions.addStretch()
        col.addLayout(actions)
        layout.addWidget(box)

        box, col = card('Directories')
        box.card_id = 'content_folders'
        self.content_folder_edits = {'pc': {}, 'frame': {}}
        for side, heading, folders in (('pc', 'This PC', self.pc_content_folders),
                                       ('frame', 'Frame', self.frame_content_folders)):
            col.addWidget(QLabel(heading, objectName='settingsLabel'))
            folder_grid = QGridLayout()
            folder_grid.setHorizontalSpacing(12)
            folder_grid.setVerticalSpacing(8)
            folder_grid.setColumnStretch(1, 1)
            root = QLineEdit(self.pc_content_root if side == 'pc' else self.frame_content_root)
            root.setAccessibleName(heading + ' root folder')
            root.returnPressed.connect(self.save_content_folders)
            self.content_folder_edits[side]['root'] = root
            folder_grid.addWidget(QLabel('Root'), 0, 0)
            folder_grid.addWidget(root, 0, 1)
            for number, (kind, label) in enumerate((('transfer', 'Transfer'), ('logs', 'Logs'),
                                                     ('boot_videos', 'Boot Videos'),
                                                     ('splash_images', 'Splash Images')), 1):
                edit = QLineEdit(folders[kind])
                edit.setAccessibleName(heading + ' ' + label + ' folder')
                edit.setReadOnly(True)
                self.content_folder_edits[side][kind] = edit
                folder_grid.addWidget(QLabel(label), number, 0)
                folder_grid.addWidget(edit, number, 1)
            root.textChanged.connect(lambda value, target=side: self._update_content_folder_fields(target, value))
            col.addLayout(folder_grid)
        apply_folders = QPushButton('Apply Folders')
        apply_folders.setSizePolicy(QSizePolicy.Policy.Fixed, QSizePolicy.Policy.Fixed)
        apply_folders.clicked.connect(self.save_content_folders)
        col.addWidget(apply_folders, alignment=Qt.AlignmentFlag.AlignLeft)
        layout.addWidget(box)

        box, col = card('Backup')
        note = QLabel('Saves the Frame app and PC Companion settings in one file under Backups in the '
                      'PC root directory. Pairing tokens are not included.', objectName='muted')
        note.setWordWrap(True)
        col.addWidget(note)
        save_backup = QPushButton('Back Up Configuration')
        save_backup.clicked.connect(self.backup_configuration)
        restore_backup = QPushButton('Restore Backup…')
        restore_backup.clicked.connect(self.restore_configuration)
        for button in (save_backup, restore_backup):
            button.setSizePolicy(QSizePolicy.Policy.Fixed, QSizePolicy.Policy.Fixed)
        backup_row = row(save_backup, restore_backup)
        backup_row.addStretch()
        col.addLayout(backup_row)
        layout.addWidget(box)

        box, col = card('Compatibility')
        conflicts = QPushButton('Check Conflicts')
        conflicts.clicked.connect(self.check_conflicts)
        conflicts.setSizePolicy(QSizePolicy.Policy.Fixed, QSizePolicy.Policy.Fixed)
        box.set_header_action(conflicts)
        self.conflicts_label = QLabel('Checking for conflicts…', objectName='conflictsStatus')
        self.conflicts_label.setWordWrap(True)
        self.conflicts_label.setMinimumHeight(52)
        self.conflicts_label.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
        col.addWidget(self.conflicts_label)
        layout.addWidget(box)

        layout.addStretch()
        self._enable_card_reorder(layout, 'settings')
        return page

    def backup_configuration(self):
        """One zip with the Frame's settings (when reachable) and this app's settings."""
        def write(frame_bundle):
            try:
                folder = Path(self.pc_content_root) / 'Backups'
                folder.mkdir(mode=0o700, parents=True, exist_ok=True)
                target = folder / datetime.now().strftime('FrameWork-backup-%Y%m%d-%H%M%S.zip')
                temp = target.with_suffix('.zip.tmp')
                with zipfile.ZipFile(temp, 'w', zipfile.ZIP_DEFLATED) as archive:
                    archive.writestr('manifest.json', json.dumps({
                        'kind': 'framework-backup', 'schema': 1, 'created': datetime.now().isoformat(timespec='seconds'),
                        'frame': frame_bundle is not None}))
                    if frame_bundle is not None:
                        archive.writestr('frame.json', json.dumps(frame_bundle))
                    for name in PC_BACKUP_FILES:
                        path = STATE_DIR / name
                        if path.is_file() and not path.is_symlink() and path.stat().st_size <= 512 * 1024:
                            archive.write(path, 'pc/' + name)
                os.chmod(temp, 0o600)
                os.replace(temp, target)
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
        if not chosen:
            return
        try:
            with zipfile.ZipFile(chosen) as archive:
                names = set(archive.namelist())
                if 'manifest.json' not in names or sum(item.file_size for item in archive.infolist()) > 8 * 1024 * 1024:
                    raise ValueError('This is not a FrameWork backup')
                manifest = json.loads(archive.read('manifest.json'))
                if not isinstance(manifest, dict) or manifest.get('kind') != 'framework-backup':
                    raise ValueError('This is not a FrameWork backup')
                frame_bundle = json.loads(archive.read('frame.json')) if 'frame.json' in names else None
                pc_files = {}
                for name in PC_BACKUP_FILES:
                    if 'pc/' + name in names:
                        value = json.loads(archive.read('pc/' + name))
                        if not isinstance(value, (dict, list)):
                            raise ValueError('The backup holds an invalid ' + name)
                        pc_files[name] = value
        except (OSError, ValueError, KeyError, zipfile.BadZipFile) as exc:
            self.message.setText('Could not read the backup: ' + str(exc)[:160])
            return
        parts = (['PC Companion settings'] if pc_files else []) + (['Frame settings'] if frame_bundle else [])
        if not parts:
            self.message.setText('The backup holds no settings.')
            return
        answer = QMessageBox.question(self, 'Restore Backup', 'Replace the current ' + ' and '.join(parts) +
                                      ' with this backup?\n\n' + Path(chosen).name)
        if answer != QMessageBox.StandardButton.Yes:
            return
        try:
            STATE_DIR.mkdir(mode=0o700, parents=True, exist_ok=True)
            for name, value in pc_files.items():
                temp = STATE_DIR / (name + '.' + uuid.uuid4().hex + '.tmp')
                temp.write_text(json.dumps(value) + '\n', encoding='utf-8')
                os.chmod(temp, 0o600)
                os.replace(temp, STATE_DIR / name)
        except OSError as exc:
            self.message.setText('Could not restore PC settings: ' + str(exc)[:160])
            return
        # Keep the restored file: this window must not write its own layout over it on exit.
        self._settings_restored = bool(pc_files)
        done = 'PC settings restored. Restart FrameWork PC to apply them.' if pc_files else ''
        if not frame_bundle:
            self.message.setText(done)
            return
        def restored(value):
            if isinstance(value, dict) and 'config' in value:
                self.frame_config = value['config']
                self._theme_from_state(value)
            self.message.setText((done + ' ' if done else '') + 'Frame settings restored.')
        self._frame_rpc('backup_restore', {'bundle': frame_bundle, 'confirm': True}, restored,
                        lambda exc: self.message.setText((done + ' ' if done else '') +
                                                         'Frame settings were not restored: ' + str(exc)[:140]))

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
        menu.addAction('Quit tray', QApplication.instance().quit)
        tray.setContextMenu(menu)
        tray.activated.connect(lambda reason: self.open_window() if reason in
                               (QSystemTrayIcon.ActivationReason.Trigger,
                                QSystemTrayIcon.ActivationReason.DoubleClick) else None)
        tray.setToolTip('FrameWork PC companion')
        tray.show()
        self.tray = tray

    def closeEvent(self, event: QCloseEvent):
        if self.tray and self.tray.isVisible():
            browser_open = self.frame_view is not None
            self._dispose_frame_view()
            self.hide()
            event.ignore()
            if browser_open and os.environ.get('INVOCATION_ID'):
                # Qt WebEngine keeps its browser process resident after deleting a view.
                # The user service restarts the lightweight tray after this window closes.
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
        if self.tabs.currentIndex() == 2:
            self.open_frame_controls()
        self.raise_()
        self.activateWindow()
        if not self._startup_install_checked:
            self._startup_install_checked = True
            QTimer.singleShot(1000, self._check_frame_installation)
        QTimer.singleShot(2000, self.check_for_updates)
        QTimer.singleShot(1800, self.check_conflicts)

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
                  on_error=lambda _exc: self.show_installation())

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
        if target not in ('frame', 'pc') or not self.latest_release or target not in self.update_targets:
            return
        if self.install_dialog and self.install_dialog.isVisible():
            self.install_dialog.raise_()
            self.install_dialog.activateWindow()
            return
        self.install_dialog = FrameInstallDialog(self, self.latest_release, {target})
        self.install_dialog.finished.connect(lambda _result: setattr(self, 'install_dialog', None))
        self.install_dialog.show()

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
            tag = latest_release_tag(bytes(process.readAllStandardOutput()))
            self.latest_release = tag
            if tag and version_tuple(tag) >= (1, 0, 19):
                manifest = QProcess(self)
                self.manifest_process = manifest
                environment = QProcessEnvironment.systemEnvironment()
                environment.insert('GIT_TERMINAL_PROMPT', '0')
                manifest.setProcessEnvironment(environment)
                manifest.setProgram(sys.executable)
                manifest.setArguments([str(HERE / 'frame_install.py'), '--manifest', tag])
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
            self.latest_release_versions = parse_release_manifest(bytes(process.readAllStandardOutput()), tag)
            self._refresh_update_offer(manual=manual)
        except (ValueError, OSError, TypeError) as exc:
            self.latest_release = None
            self.latest_release_versions = None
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
        for target, (notice, label) in self.update_rows.items():
            label.setText(('Frame' if target == 'frame' else 'PC Companion') +
                          ' update ' + str(tag) + ' is available from GitHub.')
            notice.setVisible(target in offered)
        self.update_banner.setVisible(bool(offered))
        self.frame_update_button.setVisible('frame' in self.update_targets)
        self.pc_update_button.setVisible('pc' in self.update_targets)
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
            self.dismissed_update[target] = self.latest_release
            self._save_settings()
        self._refresh_update_offer()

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
        for process in tuple(self.utility_processes):
            process.blockSignals(True)
            process.kill()
            process.waitForFinished(500)

    def _apply_icon(self, colors, persist):
        palette = tuple(colors[key] for key in ('blue', 'accent', 'surface-raised', 'text'))
        if palette == self._icon_palette and (not persist or self._persisted_palette == palette or ICON_TEMPLATE.parent != HERE):
            return
        svg = themed_svg(ICON_TEMPLATE.read_text('utf-8'), colors)
        icon = render_icon(svg)
        self.setWindowIcon(icon)
        QApplication.instance().setWindowIcon(icon)
        self.logo.setPixmap(icon.pixmap(48, 48))
        if self.tray:
            self.tray.setIcon(icon)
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
        self.theme_name, self.colors = name, dict(colors)
        c = colors
        if self.frame_view:
            self.frame_view.page().setBackgroundColor(QColor(colors['surface']))
        for board in [getattr(self, 'overview_board', None), *self.boards.values()]:
            if board:
                board.setProperty('marker_color', colors['selected'])
                board.setProperty('marker_edge', colors['focus'])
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
            QFileDialog QComboBox { background: %(control)s; color: %(text)s;
                border: 1px solid %(border)s; border-radius: 7px; padding: 7px; }
            QFileDialog QComboBox QAbstractItemView { background: %(surface-raised)s;
                color: %(text)s; selection-background-color: %(selected)s; }
            QFileDialog QToolButton { background: %(control)s; color: %(text)s;
                border: 1px solid %(border)s; border-radius: 7px; padding: 5px; }
            QFileDialog QToolButton:hover { background: %(control-hover)s; }
            QFileDialog QSplitter::handle { background: %(border)s; }
            QPlainTextEdit { background: %(control)s; color: %(text)s; border: 1px solid %(border)s;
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
            QPushButton:focus, QLineEdit:focus { border: 2px solid %(focus)s; }
            QLineEdit { background: %(control)s; border: 1px solid %(border)s;
                        border-radius: 7px; padding: 7px; }
            QTabWidget::pane { background: %(surface)s; border: 0; }
            QTabBar::tab { background: %(surface-raised)s; color: %(inactive)s; padding: 9px 20px;
                           margin-right: 6px; margin-bottom: 5px; border: 1px solid %(border)s;
                           border-radius: 10px; }
            QTabBar::tab:selected { color: %(text)s; background: %(control)s; border: 1px solid %(accent)s; }
            QTabBar::tab:hover { color: %(text)s; border-color: %(focus)s; }
            QScrollBar:vertical { background: %(surface)s; width: 10px; }
            QScrollBar::handle:vertical { background: %(scroll-thumb)s; border-radius: 5px; }
            QScrollBar:horizontal { background: %(surface)s; height: 10px; }
            QScrollBar::handle:horizontal { background: %(scroll-thumb)s; border-radius: 5px; }
            QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; border: 0; }
            QScrollBar::add-page, QScrollBar::sub-page { background: none; }
            QMenu { background: %(surface-raised)s; border: 1px solid %(border)s; }
            QMenu::item:selected { background: %(selected)s; }
        ''' % c)
        QApplication.instance().setStyleSheet(self.styleSheet())
        self.overview_board.setProperty('marker_color', colors['selected'])
        self.overview_board.setProperty('marker_edge', colors['focus'])
        for board in [self.overview_board, *self.boards.values()]:
            for item in board.cards:
                item.resize_handle.update()
        for button, kind in self._symbol_buttons:
            button.setIcon(action_icon(kind, colors['accent'] if kind == 'refresh' else colors['text']))
        if self.refresh_tray_action:
            self.refresh_tray_action.setIcon(action_icon('refresh', colors['accent']))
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

    def _ssh(self, command, callback, data=b'', timeout=30000, on_error=None):
        process = QProcess(self)
        self.utility_processes.add(process)
        process.setProgram('ssh')
        process.setArguments([*SSH_SHARED, '-o', 'BatchMode=yes', '-o', 'StrictHostKeyChecking=yes',
                              '-o', 'ConnectTimeout=3', '-o', 'ConnectionAttempts=1',
                              self.frame_host, command])
        if data:
            process.started.connect(lambda: (process.write(data), process.closeWriteChannel()))
        else:
            process.started.connect(process.closeWriteChannel)
        process.finished.connect(lambda code, _status: self._ssh_finished(process, code, callback, on_error))
        process.errorOccurred.connect(lambda _error: self._ssh_finished(process, -1, callback, on_error)
                                      if process.state() == QProcess.ProcessState.NotRunning else None)
        process.start()
        watchdog = QTimer(process)
        watchdog.setSingleShot(True)
        watchdog.timeout.connect(process.kill)
        watchdog.start(timeout)

    def _ssh_finished(self, process, code, callback, on_error=None):
        if process not in self.utility_processes:
            return
        self.utility_processes.discard(process)
        output = bytes(process.readAllStandardOutput())
        error = bytes(process.readAllStandardError()).decode('utf-8', errors='replace')[-500:]
        try:
            if code != 0:
                raise RuntimeError(error.strip() or 'Frame connection failed')
            if len(output) > 10 * 1024 * 1024:
                raise ValueError('Frame response is too large')
            callback(output)
        except (OSError, ValueError, RuntimeError, KeyError, IndexError,
                zipfile.BadZipFile, subprocess.TimeoutExpired) as exc:
            self.message.setText(str(exc)[:250])
            if on_error:
                on_error(exc)
        finally:
            process.deleteLater()

    def _frame_rpc(self, action, arg, callback=None, on_error=None):
        request = {'id': 1, 'action': action, 'arg': arg}
        def done(raw):
            reply = json.loads(raw)
            if not reply.get('ok'):
                raise RuntimeError(str(reply.get('error', 'Frame rejected the change')))
            if callback:
                callback(reply.get('value'))
        self._ssh(FRAME_RPC_COMMAND, done, (json.dumps(request) + '\n').encode(), on_error=on_error)

    def send_clipboard_to_frame(self):
        data = QApplication.clipboard().text().encode('utf-8')
        if not data:
            self.message.setText('The PC text clipboard is empty.')
            return
        if len(data) > 256 * 1024:
            self.message.setText('Clipboard text must be 256 KB or less.')
            return
        self.message.setText('Sending clipboard to Frame…')
        self._ssh(FRAME_UTILITY_COMMAND + 'clipboard-set',
                  lambda raw: self.message.setText(raw.decode('utf-8', errors='replace').strip()), data)

    def receive_clipboard_from_frame(self):
        self.message.setText('Reading Frame clipboard…')
        def done(raw):
            if len(raw) > 256 * 1024:
                raise ValueError('Frame clipboard text is too large')
            QApplication.clipboard().setText(raw.decode('utf-8'))
            self.message.setText('Frame clipboard copied to PC.')
        self._ssh(FRAME_UTILITY_COMMAND + 'clipboard-get', done)

    def browse_pc_folder(self):
        dialog = QFileDialog(self, 'Choose PC transfer folder', self.pc_folder)
        dialog.setOption(QFileDialog.Option.DontUseNativeDialog, True)
        dialog.setOption(QFileDialog.Option.ShowDirsOnly, True)
        dialog.setFileMode(QFileDialog.FileMode.Directory)
        dialog.setStyleSheet(self.styleSheet())
        if dialog.exec() == QDialog.DialogCode.Accepted and dialog.selectedFiles():
            self.pc_folder_edit.setText(dialog.selectedFiles()[0])
            self.go_pc_folder()

    def go_pc_folder(self):
        path = Path(self.pc_folder_edit.text().strip()).expanduser()
        root = Path(self.pc_browser_root)
        if not path.is_absolute() or '..' in path.parts or len(str(path)) > 512 or path.is_symlink():
            self.message.setText('Choose an absolute PC folder without .. or a symbolic link.')
            return
        if path.resolve().is_relative_to(root.resolve()):
            if not path.is_dir():
                self.message.setText('PC folder is unavailable.')
                return
            relative = path.relative_to(root)
            self.pc_relative = '' if relative == Path('.') else relative.as_posix()
            self._refresh_pc_files()
            return
        self.save_pc_folder()

    def _pc_content_path(self, kind):
        return Path(self.pc_content_folders[kind]).expanduser()

    def open_log_folder(self):
        folder = self._pc_content_path('logs')
        try:
            folder.mkdir(mode=0o700, parents=True, exist_ok=True)
            if not QDesktopServices.openUrl(QUrl.fromLocalFile(str(folder))):
                raise OSError('No file manager could open the folder')
        except OSError as exc:
            self.message.setText('Could not open log folder: ' + str(exc)[:180])

    def save_content_folders(self):
        pc_root = Path(self.content_folder_edits['pc']['root'].text().strip()).expanduser()
        frame_root = self.content_folder_edits['frame']['root'].text().strip().rstrip('/')
        if (not pc_root.is_absolute() or pc_root == Path('/') or '..' in pc_root.parts or
                len(str(pc_root)) > 480 or pc_root.is_symlink()):
            self.message.setText('Choose an absolute PC root without .. or a symbolic link.')
            return
        if not self._valid_frame_folder(frame_root) or len(frame_root) > 480:
            self.message.setText('Use a Frame root under home, starting with ~/ and without ..')
            return
        pc_folders = content_folders(str(pc_root))
        frame_folders = content_folders(frame_root)
        try:
            for folder in pc_folders.values():
                Path(folder).mkdir(mode=0o700, parents=True, exist_ok=True)
        except OSError as exc:
            self.message.setText('Could not create PC content folders: ' + str(exc)[:180])
            return
        self.message.setText('Updating content folders on the Frame…')
        frame_transfer = frame_folders['transfer']
        pc_transfer = pc_folders['transfer']
        self._pc_folder_pending = pc_transfer
        self._frame_folder_pending = frame_transfer

        def finished(state):
            self.pc_content_root = str(pc_root)
            self.frame_content_root = frame_root
            self.pc_content_folders = pc_folders
            self.frame_content_folders = frame_folders
            self.pc_folder = pc_transfer
            self.frame_config = state['config']
            self._pc_folder_pending = None
            self._frame_folder_pending = None
            self.pc_folder_edit.setText(pc_transfer)
            self.frame_folder_edit.setText(frame_transfer)
            self.pc_browser_root = str(Path(pc_transfer).parent)
            self.pc_relative = Path(pc_transfer).name
            self.frame_relative = ''
            self._save_settings()
            self._refresh_pc_files()
            self._refresh_frame_files()
            self.message.setText('Content folders saved on both devices.')
        def failed(_exc):
            self._pc_folder_pending = None
            self._frame_folder_pending = None
        self._frame_rpc('set_content_folders', {'frame_root': frame_root,
                                                'pc_transfer_folder': pc_transfer}, finished, failed)

    def _update_content_folder_fields(self, side, root):
        folders = content_folders(root.strip())
        for kind, field in self.content_folder_edits[side].items():
            if kind != 'root':
                field.setText(folders[kind])

    def save_pc_folder(self):
        path = Path(self.pc_folder_edit.text().strip()).expanduser()
        if not path.is_absolute() or len(str(path)) > 512 or path.is_symlink():
            self.message.setText('Choose an absolute PC folder without a symbolic link.')
            return
        try:
            path.mkdir(mode=0o700, parents=True, exist_ok=True)
            self.pc_folder = str(path)
            self.pc_content_folders['transfer'] = self.pc_folder
            self.content_folder_edits['pc']['transfer'].setText(self.pc_folder)
            self.pc_browser_root = str(path.parent)
            self.pc_relative = path.name
            self._save_settings()
            self._refresh_pc_files()
            self.message.setText('PC transfer folder saved.')
            self._pc_folder_pending = self.pc_folder
            def synced(state):
                self._pc_folder_pending = None
                self.frame_config = state['config']
                self.message.setText('PC transfer folder saved on both devices.')
            self._frame_rpc('set_pc_transfer_folder', {'path': self.pc_folder},
                            synced, on_error=lambda _exc: setattr(self, '_pc_folder_pending', None))
        except OSError as exc:
            self.message.setText('Could not create PC folder: ' + str(exc))

    def _sync_pc_folder(self, config):
        if self._pc_folder_pending:
            return
        raw = config.get('modules', {}).get('customization', {}).get('pc_transfer_folder')
        if not isinstance(raw, str) or len(raw) > 512 or not (raw.startswith('~/') or raw.startswith('/')):
            return
        path = Path(raw).expanduser()
        if not path.is_absolute() or path.is_symlink() or '..' in path.parts:
            return
        if str(path) != self.pc_folder:
            self.pc_folder = str(path)
            self.pc_content_folders['transfer'] = self.pc_folder
            if not self.content_folder_edits['pc']['transfer'].hasFocus():
                self.content_folder_edits['pc']['transfer'].setText(self.pc_folder)
            self.pc_browser_root = str(path.parent)
            self.pc_relative = path.name
            if not self.pc_folder_edit.hasFocus():
                self.pc_folder_edit.setText(self.pc_folder)
            self._save_settings()
            self._refresh_pc_files()

    def save_frame_folder(self):
        folder = self.frame_folder_edit.text().strip()
        if folder.startswith('/home/steamos/'):
            folder = '~/' + folder.removeprefix('/home/steamos/')
        if not self._valid_frame_folder(folder):
            self.message.setText('Use a Frame folder under home, starting with ~/ and without ..')
            return
        self.frame_folder_edit.setText(folder)
        self._frame_folder_pending = folder
        def done(state):
            self._frame_folder_pending = None
            self.frame_config = state['config']
            self.frame_relative = ''
            self._refresh_frame_files()
            self.message.setText('Frame transfer folder saved.')
        self._frame_rpc('set_transfer_folder', {'path': folder}, done,
                        on_error=lambda _exc: setattr(self, '_frame_folder_pending', None))

    @staticmethod
    def _valid_frame_folder(folder):
        return (isinstance(folder, str) and folder.startswith('~/') and len(folder) <= 512 and
                all(part not in ('', '.', '..') for part in folder[2:].split('/')))

    def _frame_transfer_folder(self):
        conf = (self.frame_config or {}).get('modules', {}).get('customization', {})
        folder = conf.get('transfer_folder', DEFAULT_TRANSFER_FOLDER)
        if not self._valid_frame_folder(folder):
            raise ValueError('Frame transfer folder is invalid')
        return folder

    @staticmethod
    def _file_name_ok(name):
        return (isinstance(name, str) and 0 < len(name) <= 255 and name not in ('.', '..') and
                '/' not in name and '\\' not in name and
                not any(ord(char) < 32 or ord(char) == 127 for char in name))

    def _file_directory(self, side):
        root = Path(self.pc_browser_root)
        relative = self.pc_relative if side == 'pc' else self.frame_relative
        directory = root.joinpath(*relative.split('/')) if relative else root
        if side == 'pc' and (directory.is_symlink() or not directory.resolve().is_relative_to(root.resolve())):
            raise ValueError('PC transfer folder must stay inside its configured root')
        return directory

    def _refresh_files(self, side):
        self._refresh_pc_files() if side == 'pc' else self._refresh_frame_files()

    def _fill_file_tree(self, tree, directories, files):
        tree.clear()
        for directory in directories:
            name = directory.get('name') if isinstance(directory, dict) else None
            if self._file_name_ok(name):
                item = QTreeWidgetItem([name, '—', 'Folder'])
                item.setData(0, Qt.ItemDataRole.UserRole, {'kind': 'directory', 'name': name})
                tree.addTopLevelItem(item)
        for file in files:
            name = file.get('name') if isinstance(file, dict) else None
            size = file.get('size') if isinstance(file, dict) else None
            if self._file_name_ok(name) and isinstance(size, int) and not isinstance(size, bool) and 0 <= size <= MAX_TRANSFER_FILE:
                item = QTreeWidgetItem([name, f'{size / 1048576:.1f} MB' if size >= 1048576 else f'{size:,} B', 'File'])
                item.setData(0, Qt.ItemDataRole.UserRole, {'kind': 'file', 'name': name,
                                                           'path': file.get('path'), 'size': size})
                tree.addTopLevelItem(item)

    def _refresh_pc_files(self):
        try:
            directory = self._file_directory('pc')
            directory.mkdir(mode=0o700, parents=True, exist_ok=True)
            directories, files = [], []
            for path in sorted(directory.iterdir(), key=lambda entry: entry.name.casefold()):
                if len(directories) + len(files) >= 300:
                    break
                if path.is_symlink() or not self._file_name_ok(path.name):
                    continue
                if path.is_dir():
                    directories.append({'name': path.name})
                elif path.is_file():
                    size = path.stat().st_size
                    if size <= MAX_TRANSFER_FILE:
                        files.append({'name': path.name, 'path': str(path), 'size': size})
            self._fill_file_tree(self.pc_file_tree, directories, files)
            if not self.pc_folder_edit.hasFocus():
                self.pc_folder_edit.setText(str(directory))
            self.pc_file_location.hide()
        except (OSError, ValueError) as exc:
            self.pc_file_tree.clear()
            self.pc_file_location.setText('PC folder unavailable')
            self.pc_file_location.show()
            self.message.setText(str(exc)[:200])

    def _refresh_frame_files(self):
        relative = self.frame_relative
        self.frame_file_location.setText('Loading…')
        self.frame_file_location.show()
        self.frame_file_tree.clear()
        self.frame_listing = None
        def failed(_exc):
            if relative == self.frame_relative:
                self.frame_file_location.setText('Frame folder unavailable')
        self._frame_rpc('list_transfer_files', {'relative': relative}, self._fill_frame_listing, failed)

    def _fill_frame_listing(self, listing):
        if not isinstance(listing, dict) or listing.get('relative') != self.frame_relative:
            return
        self.frame_listing = listing
        self._fill_file_tree(self.frame_file_tree, listing.get('directories', []), listing.get('files', []))
        self.frame_file_location.setText(str(listing.get('folder', '')) +
                                         ('/' + self.frame_relative if self.frame_relative else '') if self.frame_relative else '')
        self.frame_file_location.setVisible(bool(self.frame_relative))

    def _file_open(self, side, item):
        data = item.data(0, Qt.ItemDataRole.UserRole)
        if not isinstance(data, dict) or data.get('kind') != 'directory' or not self._file_name_ok(data.get('name')):
            return
        field = side + '_relative'
        current = getattr(self, field)
        setattr(self, field, current + '/' + data['name'] if current else data['name'])
        self._refresh_files(side)

    def _file_up(self, side):
        field = side + '_relative'
        current = getattr(self, field)
        setattr(self, field, current.rpartition('/')[0])
        self._refresh_files(side)

    def _new_file_folder(self, side):
        name, accepted = QInputDialog.getText(self, 'New folder',
                                               'Folder name on ' + ('this PC' if side == 'pc' else 'the Frame') + ':')
        if not accepted or not name.strip():
            return
        name = name.strip()
        if not self._file_name_ok(name):
            self.message.setText('Use a folder name without slashes or control characters.')
            return
        relative = getattr(self, side + '_relative')
        if side == 'pc':
            try:
                create_directory(Path(self.pc_browser_root), relative, name)
                self._refresh_pc_files()
                self.message.setText('Created PC folder ' + name + '.')
            except (OSError, ValueError) as exc:
                self.message.setText(str(exc)[:200])
        else:
            self._frame_rpc('create_transfer_directory', {'relative': relative, 'name': name},
                            lambda listing: (self._fill_frame_listing(listing),
                                             self.message.setText('Created Frame folder ' + name + '.')))

    def _delete_file_items(self, side):
        entries = [item.data(0, Qt.ItemDataRole.UserRole)
                   for item in getattr(self, side + '_file_tree').selectedItems()]
        names = [item.get('name') for item in entries if isinstance(item, dict)]
        if not names or len(names) > 20 or not all(self._file_name_ok(name) for name in names):
            self.message.setText('Select 1–20 files or folders to delete.')
            return
        device = 'this PC' if side == 'pc' else 'the Frame'
        answer = QMessageBox.question(self, 'Delete selected items?',
                                      f'Delete {len(names)} selected item(s) from {device}? '
                                      'Folders and their contents will be permanently deleted.',
                                      QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No,
                                      QMessageBox.StandardButton.No)
        if answer != QMessageBox.StandardButton.Yes:
            return
        relative = getattr(self, side + '_relative')
        if side == 'pc':
            try:
                delete_entries(Path(self.pc_browser_root), relative, names)
                self._refresh_pc_files()
                self.message.setText(f'Deleted {len(names)} item(s) from this PC.')
            except (OSError, ValueError) as exc:
                self.message.setText(str(exc)[:200])
        else:
            self._frame_rpc('delete_transfer_entries', {'relative': relative, 'names': names},
                            lambda listing: (self._fill_frame_listing(listing),
                                             self.message.setText(f'Deleted {len(names)} item(s) from the Frame.')))

    def _selected_files(self, side):
        items = getattr(self, side + '_file_tree').selectedItems()
        files = [item.data(0, Qt.ItemDataRole.UserRole) for item in items]
        files = [item for item in files if isinstance(item, dict) and item.get('kind') == 'file']
        if not files:
            self.message.setText('Select one or more files to transfer.')
            return []
        if len(files) > 20:
            self.message.setText('Select up to 20 files at a time.')
            return []
        return files

    def _transfer_row(self, name, destination):
        row = QTreeWidgetItem([name, destination, 'Queued'])
        self.transfer_queue.addTopLevelItem(row)
        self.transfer_queue.show()
        return row

    def _send_selected_to_frame(self):
        files = self._selected_files('pc')
        if not files:
            return
        try:
            folder = self._frame_transfer_folder()
            root = self._file_directory('pc').resolve()
            remote = '/home/steamos/' + folder[2:] + ('/' + self.frame_relative if self.frame_relative else '')
            existing = {item['name'] for item in (self.frame_listing or {}).get('files', [])}
            for file in files:
                source = Path(file['path'])
                if (source.is_symlink() or not source.is_file() or source.parent.resolve() != root or
                        not 0 <= source.stat().st_size <= MAX_TRANSFER_FILE):
                    raise ValueError('Selected PC file is unavailable')
                name = source.name
                target_name = name if name not in existing else source.stem + '_' + uuid.uuid4().hex[:8] + source.suffix
                existing.add(target_name)
                self._scp(str(source), self.frame_host + ':' + remote + '/' + target_name,
                          name, 'Frame', self._transfer_row(name, 'Frame'))
        except (OSError, ValueError) as exc:
            self.message.setText(str(exc)[:200])

    def _send_selected_to_pc(self):
        files = self._selected_files('frame')
        if not files:
            return
        try:
            folder = self._frame_transfer_folder()
            remote = '/home/steamos/' + folder[2:] + ('/' + self.frame_relative if self.frame_relative else '')
            target = self._file_directory('pc')
            target.mkdir(mode=0o700, parents=True, exist_ok=True)
            for file in files:
                name = file['name']
                if (not self._file_name_ok(name) or file.get('path') != remote + '/' + name or
                        not isinstance(file.get('size'), int) or not 0 <= file['size'] <= MAX_TRANSFER_FILE):
                    raise ValueError('Frame returned an invalid file path')
                output = target / name
                if output.exists():
                    output = target / (Path(name).stem + '_' + uuid.uuid4().hex[:8] + Path(name).suffix)
                self._scp(self.frame_host + ':' + file['path'], str(output), name, 'PC',
                          self._transfer_row(name, 'PC'))
        except (OSError, ValueError) as exc:
            self.message.setText(str(exc)[:200])

    def _scp(self, source, destination, label, side, queue_item=None):
        process = QProcess(self)
        self.utility_processes.add(process)
        process.setProgram('scp')
        process.setArguments([*SSH_SHARED, '-o', 'BatchMode=yes', '-o', 'StrictHostKeyChecking=yes',
                              '-o', 'ConnectTimeout=3', '-o', 'ConnectionAttempts=1',
                              source, destination])
        process.finished.connect(lambda code, _status: self._transfer_finished(process, code, label, side, queue_item))
        process.errorOccurred.connect(lambda _error: self._transfer_finished(process, -1, label, side, queue_item)
                                      if process.state() == QProcess.ProcessState.NotRunning else None)
        process.start()
        if queue_item:
            queue_item.setText(2, 'Transferring')
        watchdog = QTimer(process)
        watchdog.setSingleShot(True)
        watchdog.timeout.connect(process.kill)
        watchdog.start(10 * 60 * 1000)
        self.message.setText('Transferring ' + label + ' to ' + side + '…')

    def _transfer_finished(self, process, code, label, side, queue_item=None):
        if process not in self.utility_processes:
            return
        self.utility_processes.discard(process)
        if code == 0:
            self.message.setText('Sent ' + label + ' to ' + side + '.')
            if queue_item:
                queue_item.setText(2, 'Complete')
            self._refresh_files('frame' if side == 'Frame' else 'pc')
        else:
            self.message.setText('Could not transfer ' + label + ': ' +
                                 bytes(process.readAllStandardError()).decode('utf-8', errors='replace')[-250:])
            if queue_item:
                queue_item.setText(2, 'Failed')
        process.deleteLater()

    def pull_diagnostics(self):
        self.message.setText('Collecting Frame diagnostic logs…')
        def done(raw):
            if not zipfile.is_zipfile(io.BytesIO(raw)):
                raise ValueError('Frame returned an invalid diagnostic archive')
            folder = self._pc_content_path('logs')
            folder.mkdir(mode=0o700, parents=True, exist_ok=True)
            target = folder / ('FrameWork_Diagnostics_' + datetime.now().strftime('%Y%m%d_%H%M%S') + '.zip')
            with zipfile.ZipFile(io.BytesIO(raw)) as source, zipfile.ZipFile(target, 'w', zipfile.ZIP_DEFLATED) as out:
                for name in source.namelist():
                    if name in ('manifest.json', 'framework.service.log', 'framey.service.log', 'steam-console-tail.log'):
                        out.writestr('Frame/' + name, source.read(name))
                for unit in ('framework-pc.service', 'framework-pc-gui.service'):
                    result = subprocess.run(['journalctl', '--user', '-u', unit, '-n', '1200', '--no-pager'],
                                            capture_output=True, timeout=10, check=False)
                    out.writestr('PC/' + unit + '.log', result.stdout[-2 * 1024 * 1024:])
            os.chmod(target, 0o600)
            self.message.setText('Diagnostic logs saved to ' + str(target))
        self._ssh(FRAME_UTILITY_COMMAND + 'diagnostics', done, timeout=60000)

    def _request(self, method, path, payload=None, callback=None):
        try:
            token = TOKEN_FILE.read_text('utf-8').strip()
            if len(token) < 20:
                raise ValueError('Invalid pairing token')
        except (OSError, ValueError):
            self._service_error('PC companion is not installed or paired')
            self.request_busy = False
            return
        request = QNetworkRequest(QUrl(f'http://127.0.0.1:{PORT}{path}'))
        request.setRawHeader(b'Authorization', ('Bearer ' + token).encode())
        request.setHeader(QNetworkRequest.KnownHeaders.ContentTypeHeader, 'application/json')
        request.setTransferTimeout(5000)
        if method == 'GET':
            reply = self.network.get(request)
        else:
            reply = self.network.post(request, json.dumps(payload).encode())
        reply.finished.connect(lambda: self._reply(reply, callback))

    def _reply(self, reply, callback):
        try:
            if reply.error() != QNetworkReply.NetworkError.NoError:
                raise RuntimeError(reply.errorString())
            data = json.loads(bytes(reply.readAll()))
            if not isinstance(data, dict) or data.get('error'):
                raise RuntimeError(data.get('error', 'Invalid companion response'))
            if callback:
                callback(data)
        except (ValueError, RuntimeError) as exc:
            self._service_error(str(exc))
            self.request_busy = False
        finally:
            reply.deleteLater()

    def _service_error(self, reason):
        self.service_label.setText('PC service: unavailable')
        self.message.setText('PC service: ' + reason[:150])
        self.repair_button.setEnabled(False)
        if self.tray:
            self.tray_status.setText('FrameWork PC: service unavailable')
            self.tray.setToolTip('FrameWork PC companion · service unavailable')

    def refresh_status(self):
        if self.request_busy:
            return
        self._request('GET', '/status', callback=self.show_status)

    def show_status(self, data):
        self.status = data
        service_version = data.get('version')
        if version_tuple(service_version):
            self.pc_version = min((SOURCE_VERSION, service_version), key=version_tuple)
            self._refresh_update_offer()
        self.service_label.setText('PC service: connected · v' + str(data.get('version', '?')))
        self.steam_label.setText('Steam: ' + ('running' if data.get('steam', {}).get('running') else 'not running'))
        self.steamvr_label.setText('SteamVR: ' + ('running' if data.get('steamvr', {}).get('running') else 'not running'))
        capture = data.get('capture', {})
        state = capture.get('state', 'unknown')
        names = {'idle': 'Idle', 'starting': 'Connecting', 'streaming': 'Streaming', 'stuck': 'Needs recovery'}
        self.capture_label.setText(names.get(state, 'Unknown'))
        reason = str(capture.get('reason') or ('Desktop capture is stuck.' if state == 'stuck' else ''))
        self.capture_reason.setText(reason)
        self.capture_reason.setVisible(bool(reason))
        self.hangs_label.setText('Detected failures: ' + str(capture.get('hangs_detected', 0)))
        repair = data.get('repair', {})
        repair_message = str(repair.get('message') or '')
        self.repair_label.setText(repair_message)
        self.repair_label.setVisible(bool(repair_message))
        self.repair_button.setEnabled(repair.get('state') != 'running')
        label = 'Capture needs recovery' if state == 'stuck' else ('Desktop streaming' if state == 'streaming' else 'Ready')
        if self.tray:
            self.tray_status.setText('FrameWork PC: ' + label)
            self.tray.setToolTip('FrameWork PC companion · ' + label)
        self._update_dashboard_widgets()

    def _post(self, path, payload):
        if self.request_busy:
            return
        self.request_busy = True
        self._request('POST', path, payload,
                      self._prevention_done if path == '/prevention' else self._post_done)

    def _post_done(self, data):
        self.request_busy = False
        self.show_status(data)

    def _prevention_done(self, data):
        self._post_done(data)
        if self.frame_view and self.tabs.currentIndex() == 2:
            self.frame_view.page().runJavaScript('window.FrameWorkUI?.refreshTweaks?.()')

    def confirm_repair(self):
        answer = QMessageBox.question(self, 'Restart Steam and SteamVR?',
                                      'FrameWork will close and restart Steam and SteamVR on this PC. '
                                      'Running Steam games and streams may be interrupted. Continue?',
                                      QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No,
                                      QMessageBox.StandardButton.No)
        if answer == QMessageBox.StandardButton.Yes:
            self._post('/repair', {'confirm': True})

    def set_prevention(self, enabled):
        self._post('/prevention', {'enabled': enabled})

    def _set_frame_status(self, connected, battery=None):
        self._battery = battery if connected else None
        if not connected:
            self.frame_listing = None
            self.frame_file_tree.clear()
            self.frame_file_location.setText('Frame unavailable')
        self.connection_label.setText('Connected' if connected else 'Disconnected')
        self.connection_label.setToolTip(('FrameWork is responding on ' if connected else
                                          'FrameWork is not responding on ') + self.frame_host)
        self.connection_dot.setStyleSheet('color: ' +
                                          (self.colors['accent'] if connected else self.colors['inactive']) + ';')
        percent = battery.get('percent') if isinstance(battery, dict) else None
        self.battery_bar.set_reading(percent if isinstance(percent, int) and not isinstance(percent, bool) else None,
                                     self.colors)
        battery_color = self.colors['blue'] if percent is not None and percent <= 20 and not battery.get('charging') else self.colors['accent']
        self.battery_label.setStyleSheet('color: ' + battery_color + ';')
        if percent is None:
            self.battery_label.setText('—')
            self.battery_label.setToolTip('Frame battery reading unavailable' if connected else 'Connect to see Frame battery')
        else:
            self.battery_label.setText(f'{percent}%')
            self.battery_label.setToolTip('Frame battery: ' + str(battery.get('state', '')))
        self.battery_bar.setToolTip(self.battery_label.toolTip())
        self.frame_label.setText('Frame: ' + ('connected' if connected else 'unavailable') + ' · ' + self.frame_host)
        self._update_dashboard_widgets()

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
            self.frame_config = config
            self.frame_version = version
            self._refresh_update_offer()
            self.apply_theme(name, colors, persist_icon=True)
            self._set_frame_status(True, battery)
            if not self.frame_folder_edit.hasFocus() and not self._frame_folder_pending:
                self.frame_folder_edit.setText(self._frame_transfer_folder())
            self._sync_pc_folder(self.frame_config)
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
        if not self.frame_view or not self._frame_view_ready:
            self._frame_serial = serial if online else None
            return
        if was_online is not None and was_online != online:
            self.frame_view.page().runJavaScript('window.FrameWorkUI?.connection?.(' + json.dumps(online) + ')')
        if not online:
            return
        previous = getattr(self, '_frame_serial', None)
        self._frame_serial = serial
        if (was_online is False or (serial is not None and previous is not None and serial != previous)) and self.frame_bridge:
            self.frame_bridge.refresh()

    def save_host(self):
        host = self.host_edit.text().strip()
        if not HOST.fullmatch(host):
            self.message.setText('Enter an SSH address such as steamos@frame.')
            return
        self.frame_host = host
        self.frame_version = None
        self._refresh_update_offer()
        self._set_frame_status(False)
        self._save_settings()
        self.frame_config = None
        self.message.setText('Frame address saved.')
        self.refresh_theme()
        if self.frame_bridge:
            self.frame_bridge.refresh()

    def refresh_all(self):
        self.refresh_status()
        self.refresh_theme()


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
        existing = QLocalSocket()
        existing.connectToServer(socket_name)
        if existing.waitForConnected(500):
            existing.write(b'show')
            existing.flush()
            existing.waitForBytesWritten(500)
            return 0
        QLocalServer.removeServer(socket_name)
        if not server.listen(socket_name):
            raise RuntimeError('Cannot start the FrameWork GUI socket')
    window = Window(tray_start=args.tray)
    server.newConnection.connect(lambda: _activate(server, window))
    return app.exec()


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
