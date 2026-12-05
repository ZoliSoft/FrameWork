"""The PC app's own widgets and small UI helpers, drawn in the Frame's theme."""
import re
from math import ceil
from PySide6.QtCore import QByteArray, QEvent, QPointF, QRectF, QSignalBlocker, QSize, Qt, QTimer, Signal
from PySide6.QtGui import QColor, QIcon, QPainter, QPainterPath, QPen, QPixmap
from PySide6.QtSvg import QSvgRenderer
from PySide6.QtWidgets import (QAbstractScrollArea, QCheckBox, QFrame, QHBoxLayout, QLabel, QPushButton,
                               QSizePolicy, QStackedWidget, QTabBar, QVBoxLayout, QWidget)
from customization import CLASSIC_COLORS
from .common import DASHBOARD_GRID_PITCH


ICON_COLOURS = ('blue', 'accent', 'surface-raised', 'text', 'surface')


def themed_svg(template, colors):
    """Recolor the FrameWork mark with the same validated palette as the UI."""
    for key in ICON_COLOURS:
        if not isinstance(colors.get(key), str) or not re.fullmatch(r'#[0-9a-fA-F]{6}', colors[key]):
            raise ValueError('Invalid icon palette')
    replacements = {'#30b9ff': colors['blue'], '#9d66ff': colors['accent'],
                    '#17283b': colors['surface-raised'], '#dfcaff': colors['text'],
                    '#101c2b': colors['surface']}
    # The icon's role colours (framework/app_icon.py): whichever of them the icon uses.
    if '<svg' not in template:
        raise ValueError('Unexpected icon template')
    return re.sub('|'.join(replacements), lambda match: replacements[match[0].lower()], template, flags=re.IGNORECASE)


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
    'home': '<path d="M4 15 16 5l12 10M8 12v14h6v-7h4v7h6V12"/>',
    'folder_add': '<path d="M3 10V7a2 2 0 0 1 2-2h7l3 4h12a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/>'
                  '<path d="M16 14v9m-4.5-4.5h9"/>',
    'trash': '<path d="M7 9h18M11 9V6h10v3m-12 0 1 17h12l1-17M14 14v8m4-8v8"/>',
    'search': '<circle cx="14" cy="14" r="8"/><path d="m20 20 7 7"/>',
    # Chevrons centred on the box's middle, so they sit centred in their buttons whichever way they point.
    'chevron_down': '<path d="M9.5 12.75 16 19.25l6.5-6.5"/>',
    'chevron_right': '<path d="M12.75 9.5 19.25 16l-6.5 6.5"/>',
    'chevron_left': '<path d="M19.25 9.5 12.75 16l6.5 6.5"/>',
    # The shared UI's lock and unlock (ui/03-widgets.js, drawn in 64 units), at the same size here.
    'lock': '<g transform="translate(-9.6 -8.6) scale(.8)"><path d="M24 29V24a8 8 0 0 1 16 0v5 M22 29h20v17H22z M32 36v5"/></g>',
    'unlock': '<g transform="translate(-9.6 -8.6) scale(.8)"><path d="M24 29V24a8 8 0 0 1 15-4 M22 29h20v17H22z M32 36v5"/></g>',
}


# Symbol buttons drawn in the theme's accent; the rest in its text colour.
ACCENT_ICONS = ('refresh', 'lock', 'chevron_left', 'chevron_right')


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


def controls_widget(data):
    """(headline, note) for the Controls widget from the Frame's dashboard reading."""
    if not data:
        return 'Checking', ''
    if not data.get('available'):
        return 'Not installed', 'Update FrameWork on the Frame to add Controls.'
    if not data.get('running'):
        return 'Waiting for SteamVR', 'Controls starts with SteamVR on the Frame.'
    return 'Running', ''


def battery_fill_levels(percent):
    return tuple(max(0.0, min(1.0, ((percent or 0) - index * 25) / 25)) for index in range(4))


# The app's symbol buttons: 38 px with a 22 px symbol (Window._symbol_button).
SYMBOL_BUTTON_SIZE, SYMBOL_ICON_SIZE = 38, 22
# The shared UI's octagon symbol buttons (ui/03-widgets.js glyph() and iconAction(), 01-styles.js
# .fw-symbol-button): a 44 px button with its 39 px drawing, in the glyphs' 64 units.
OCTAGON_BUTTON_SIZE, OCTAGON_ART_SIZE = 44, 39
OCTAGON_FRAME = 'M20 3H44L61 20V44L44 61H20L3 44V20Z'
OCTAGON_GLYPHS = {
    'refresh': 'M45 26a14 14 0 1 0 1 10 M46 15v11H35',
    'close': 'M23 23l18 18 M41 23L23 41',
    'save': 'M18 17h22l7 7v23H18z M25 17v9h13v-9 M25 47V37h14v10',
    'terminal': 'M20 22l11 10-11 10 M34 42h11',  # a prompt: >_
    'folder': 'M18 23h11l4 4h13v15H18Z',
    # The Dashboard's Clipboard and Files cards (Utilities has no rail icon of its own).
    'clipboard': 'M26 17h12v6H26z M23 20h-4v27h26V20h-4',
    'transfer': 'M18 26h27 M38 19l7 7-7 7 M46 40H19 M26 33l-7 7 7 7',
}
# A module icon file's role colours (framework/icon_artwork.py ROLE_COLOURS), in the theme's.
ARTWORK_ROLES = {'#30b9ff': 'blue', '#9d66ff': 'accent', '#17283b': 'surface', '#dfcaff': 'accent',
                 '#101c2b': 'surface-raised'}


def octagon_svg(kind, colors, face, edge=None):
    """The shared UI's octagon glyph: the frame and the symbol in the theme's blue-to-accent shade."""
    values = [colors['blue'], colors['accent'], face, edge or 'url(#shade)']
    if kind not in OCTAGON_GLYPHS or not all(re.fullmatch(r'#[0-9a-fA-F]{6}', value) for value in values[:3]):
        raise ValueError('Invalid octagon glyph')
    blue, accent, face, edge = values
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64"><defs>'
            '<linearGradient id="shade" x1="0%" y1="0%" x2="100%" y2="100%">'
            f'<stop offset="0%" stop-color="{blue}"/><stop offset="100%" stop-color="{accent}"/></linearGradient></defs>'
            f'<path d="{OCTAGON_FRAME}" fill="{face}" stroke="{edge}" stroke-width="3"/>'
            f'<path d="{OCTAGON_GLYPHS[kind]}" fill="none" stroke="url(#shade)" stroke-width="4" '
            'stroke-linecap="round" stroke-linejoin="round"/></svg>')


def module_icon_svgs(source, colors):
    """A module's rail icon as the shared UI draws it (ui/03-widgets.js glyph()): (the octagon frame,
    the artwork drawn over it). `source` is a module icon file (modules/dock_folders/icons) or
    '@kind' for an OCTAGON_GLYPHS drawing."""
    if source.startswith('@'):
        return octagon_svg(source[1:], colors, colors['surface']), None
    frame = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64"><defs>'
             '<linearGradient id="shade" x1="0%" y1="0%" x2="100%" y2="100%">'
             f'<stop offset="0%" stop-color="{colors["blue"]}"/><stop offset="100%" stop-color="{colors["accent"]}"/>'
             f'</linearGradient></defs><path d="{OCTAGON_FRAME}" fill="{colors["surface"]}" stroke="url(#shade)" '
             'stroke-width="3"/></svg>')
    with open(source, encoding='utf-8') as handle:
        art = handle.read(200_000)
    art = re.sub('|'.join(ARTWORK_ROLES), lambda match: colors[ARTWORK_ROLES[match[0].lower()]], art,
                 flags=re.IGNORECASE)
    return frame, art


class ModuleIcon(QWidget):
    """A Dashboard card's module icon, left of its title. set_colors on a theme change."""
    SIZE = 30

    def __init__(self, source, colors):
        super().__init__()
        self.source = source
        self.setFixedSize(self.SIZE, self.SIZE)
        self.setAttribute(Qt.WidgetAttribute.WA_TransparentForMouseEvents)
        self.renderers = []
        self.set_colors(colors)

    def set_colors(self, colors):
        try:
            self.renderers = [QSvgRenderer(QByteArray(svg.encode('utf-8')))
                              for svg in module_icon_svgs(self.source, colors) if svg]
        except (OSError, ValueError, KeyError):
            self.renderers = []  # no icon rather than no card
        self.update()

    def paintEvent(self, _event):
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)
        for renderer in self.renderers:
            if renderer.isValid():
                renderer.render(painter, QRectF(0, 0, self.width(), self.height()))
        painter.end()


class OctagonButton(QPushButton):
    """A symbol button as the shared UI draws its own (the Panel's + and ×): the octagon glyph at the
    same size, its face filled on hover and press. set_colors on a theme change."""
    def __init__(self, kind, colors):
        super().__init__(objectName='octagonAction')
        self.kind = kind
        self.colors = dict(colors)
        octagon_svg(kind, self.colors, self.colors['surface'])  # (a kind it can draw)
        self.setFixedSize(OCTAGON_BUTTON_SIZE, OCTAGON_BUTTON_SIZE)
        self.setAttribute(Qt.WidgetAttribute.WA_Hover, True)

    def set_colors(self, colors):
        self.colors = dict(colors)
        self.update()

    def event(self, event):
        if event.type() in (QEvent.Type.HoverEnter, QEvent.Type.HoverLeave):
            self.update()
        return super().event(event)

    def paintEvent(self, _event):
        c = self.colors
        face = (c['selected'] if self.isDown() else
                c['control-hover'] if self.underMouse() and self.isEnabled() else c['surface'])
        svg = octagon_svg(self.kind, c, face, c['focus'] if self.hasFocus() else None)
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)
        if not self.isEnabled():
            painter.setOpacity(.35)
        inset = (OCTAGON_BUTTON_SIZE - OCTAGON_ART_SIZE) / 2
        QSvgRenderer(QByteArray(svg.encode('utf-8'))).render(
            painter, QRectF(inset, inset, OCTAGON_ART_SIZE, OCTAGON_ART_SIZE))
        painter.end()


class SegmentedBattery(QWidget):
    """Four slanted 25% sections, with partial fill for the exact charge level."""
    def __init__(self):
        super().__init__()
        self.setFixedSize(58, 16)
        self.percent = None
        self.colors = dict(CLASSIC_COLORS)

    def set_reading(self, percent, colors):
        if self.percent == percent and self.colors == colors:
            return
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


class SeparatedTabBar(QTabBar):
    """The PC app's tab buttons (its tabs, Systems' parts, Settings' two): each outlined in the
    theme (the stylesheet), with a short line in the theme's colour between neighbours."""
    def __init__(self, parent=None, objectName=''):
        super().__init__(parent)
        if objectName:
            self.setObjectName(objectName)
        self.setDrawBase(False)   # Qt's line along the bar: each tab has its own outline
        self.separator_color = QColor('#7050b8')

    def set_separator_color(self, color):
        self.separator_color = QColor(color)
        self.update()

    def paintEvent(self, event):
        super().paintEvent(event)
        if self.count() < 2:
            return
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)
        pen = QPen(self.separator_color)
        pen.setWidthF(1.5)
        pen.setCapStyle(Qt.PenCapStyle.RoundCap)
        painter.setPen(pen)
        for index in range(self.count() - 1):
            left, right = self.tabRect(index), self.tabRect(index + 1)
            if right.left() < left.right():
                continue  # moved past each other while a tab is dragged
            x = (left.right() + right.left() + 1) / 2
            # The tabs' margins: the line stands in the gap, as tall as a tab's middle part.
            middle = left.center().y() - 3
            reach = max(6, left.height() * 0.24)
            painter.drawLine(QPointF(x, middle - reach), QPointF(x, middle + reach))
        painter.end()


class NavigationPages(QWidget):
    """Pages chosen by a SeparatedTabBar that lives elsewhere: the window's navigation rail, so the
    tabs keep their place whichever page is open (a QTabWidget's bar moves with its pane). Its own
    QWidget holds the stack, so a view laid over the pages (the Frame's web view) stays on top."""
    currentChanged = Signal(int)

    def __init__(self, bar=None):
        super().__init__()
        self.bar = bar or SeparatedTabBar()
        self.bar.setDrawBase(False)
        self.bar.setExpanding(False)
        self.stack = QStackedWidget(self)
        layout = QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.addWidget(self.stack)
        self.bar.currentChanged.connect(self._bar_changed)
        self.bar.tabMoved.connect(self._moved)
        self.stack.currentChanged.connect(self.currentChanged)

    def tabBar(self):
        return self.bar

    def addTab(self, page, label):
        index = self.stack.addWidget(page)
        self.bar.addTab(label)
        return index

    def count(self):
        return self.stack.count()

    def currentIndex(self):
        return self.stack.currentIndex()

    def currentWidget(self):
        return self.stack.currentWidget()

    def widget(self, index):
        return self.stack.widget(index)

    def indexOf(self, page):
        return self.stack.indexOf(page)

    def setCurrentIndex(self, index):
        self.bar.setCurrentIndex(index)

    def setCurrentWidget(self, page):
        self.setCurrentIndex(self.stack.indexOf(page))

    def _bar_changed(self, index):
        if 0 <= index < self.stack.count():
            self.stack.setCurrentIndex(index)

    def _moved(self, before, after):
        """A tab dragged to a new place: its page moves with it, still the one shown."""
        page = self.stack.widget(before)
        with QSignalBlocker(self.stack):
            self.stack.removeWidget(page)
            self.stack.insertWidget(after, page)
            self.stack.setCurrentIndex(max(0, self.bar.currentIndex()))


class ThemedSwitch(QCheckBox):
    """Keyboard-accessible on/off slider matching the Frame controls."""
    def __init__(self, label, *, progress=False):
        super().__init__(label)
        self.setCursor(Qt.CursorShape.PointingHandCursor)
        self.setMinimumHeight(40)
        self.change_pending = False
        self._has_progress = progress
        self._change_text = ''
        self._requested = False
        self._feedback_timer = QTimer(self, singleShot=True)
        self._feedback_timer.timeout.connect(self._update_feedback)

    def hitButton(self, pos):
        return self.rect().contains(pos)

    def _show_feedback(self, text):
        self._change_text = text
        self.setAccessibleDescription(text)
        self.update()

    def _update_feedback(self):
        self._show_feedback(('Enabling…' if self._requested else 'Disabling…') if self.change_pending else '')

    def begin_change(self, enabled):
        self.change_pending = True
        self._requested = enabled
        self._show_feedback('')
        self.setEnabled(False)
        self._feedback_timer.start(400)

    def finish_change(self, checked):
        feedback_visible = bool(self._change_text)
        self._feedback_timer.stop()
        with QSignalBlocker(self):
            self.setChecked(checked)
        self.change_pending = False
        self.setEnabled(True)
        if feedback_visible:
            self._show_feedback(('On' if checked else 'Off') if checked == self._requested else 'Unchanged')
            self._feedback_timer.start(650)

    def sizeHint(self):
        width = self.fontMetrics().horizontalAdvance(self.text())
        if self._has_progress:
            width += self.fontMetrics().horizontalAdvance('Disabling…') + 10
        return QSize(64 + width + 8, 40)

    def paintEvent(self, _event):
        colors = getattr(self.window(), 'colors', CLASSIC_COLORS)
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)
        dimmed = not self.isEnabled() and (not self.change_pending or bool(self._change_text))
        track = QColor(colors['accent'] if self.isChecked() and not dimmed else colors['inactive'])
        if dimmed:
            track.setAlphaF(.55)
        labeled = bool(self.text())
        x = 0 if labeled else max(0, self.width() - 72)
        y = (self.height() - 30) / 2
        painter.setPen(Qt.PenStyle.NoPen)
        painter.setBrush(track)
        painter.drawRoundedRect(QRectF(x, y, 52, 30), 15, 15)
        painter.setBrush(QColor('#ffffff'))
        painter.drawEllipse(QRectF(x + (25 if self.isChecked() else 3), y + 3, 24, 24))
        if self.hasFocus():
            painter.setBrush(Qt.BrushStyle.NoBrush)
            painter.setPen(QPen(QColor(colors['focus']), 2))
            painter.drawRoundedRect(QRectF(x + 1, y + 1, 50, 28), 14, 14)
        painter.setPen(QColor(colors['inactive'] if dimmed else colors['text']))
        painter.drawText(QRectF(64, 0, max(0, self.width() - 64), self.height()),
                         Qt.AlignmentFlag.AlignLeft | Qt.AlignmentFlag.AlignVCenter, self.text())
        if self._change_text:
            font = painter.font()
            if font.pointSizeF() > 0:
                font.setPointSizeF(font.pointSizeF() * 0.9)
            painter.setFont(font)
            painter.setPen(QColor(colors['text']))
            offset = 74 + self.fontMetrics().horizontalAdvance(self.text()) if labeled else 0
            right = self.width() if labeled else x - 10
            align = Qt.AlignmentFlag.AlignLeft if labeled else Qt.AlignmentFlag.AlignRight
            painter.drawText(QRectF(offset, 0, max(0, right - offset), self.height()),
                             align | Qt.AlignmentFlag.AlignVCenter, self._change_text)
        painter.end()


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


GRID_COLUMNS, GRID_GAP = 12, 16
GRID_PITCH = DASHBOARD_GRID_PITCH
GRID_MIN_WIDTH, GRID_MIN_HEIGHT, GRID_MAX_HEIGHT, GRID_MAX_Y = 3, 8, 280, 14000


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
        self.chevron = QPushButton(objectName='cardChevron')
        self.chevron.setFixedSize(28, 28)
        self.chevron.setIconSize(QSize(22, 22))
        self.chevron_color = '#a675ff'
        self.chevron.setIcon(action_icon('chevron_down', self.chevron_color))
        self.chevron.setToolTip('Collapse card')
        self.chevron.setAccessibleName('Collapse ' + title)
        self.chevron.clicked.connect(self.toggle_collapse)
        header_row.addWidget(self.chevron)
        self.header_row = header_row
        self.icon = None
        heading = QLabel(title, objectName='cardHeading')
        heading.setWordWrap(False)
        heading.setToolTip(title)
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

    def min_units(self, width=None):
        """Rows needed to show the whole card without clipping its content."""
        minimum = self.minimumSizeHint().height()
        if width is not None and self.layout().hasHeightForWidth():
            minimum = max(minimum, self.layout().heightForWidth(width))
        return max(GRID_MIN_HEIGHT, ceil((minimum + GRID_GAP) / GRID_PITCH))

    def natural_units(self):
        return max(self.default_units or 0, self.min_units(),
                   ceil((self.sizeHint().height() + GRID_GAP) / GRID_PITCH))

    def set_collapsed(self, collapsed, save=True):
        self.collapsed = bool(collapsed)
        self.body.setVisible(not self.collapsed)
        self.divider.setVisible(not self.collapsed)
        self.chevron.setIcon(action_icon('chevron_right' if self.collapsed else 'chevron_down', self.chevron_color))
        self.chevron.setToolTip(('Expand' if self.collapsed else 'Collapse') + ' card')
        self.chevron.setAccessibleName(('Expand ' if self.collapsed else 'Collapse ') + self.title)
        self.resize_handle.setVisible(not self.collapsed)
        if self.overview_board:
            self.overview_board.reflow()
        if save and self.collapse_changed:
            self.collapse_changed()

    def set_chevron_color(self, color):
        """The theme's accent for the collapse chevron (ThemeMixin.apply_theme)."""
        self.chevron_color = color
        self.chevron.setIcon(action_icon('chevron_right' if self.collapsed else 'chevron_down', color))

    def toggle_collapse(self):
        self.set_collapsed(not self.collapsed)

    def set_header_action(self, button):
        self.header.addWidget(button)

    def set_icon(self, icon):
        """The module's icon, between the chevron and the title."""
        self.icon = icon
        self.header_row.insertWidget(1, icon, 0, Qt.AlignmentFlag.AlignVCenter)

    def resizeEvent(self, event):
        super().resizeEvent(event)
        self.handle.move((self.width() - self.handle.width()) // 2, 3)
        self.handle.raise_()
        self.resize_handle.move(self.width() - 29, self.height() - 29)
        self.resize_handle.raise_()

    def event(self, event):
        result = super().event(event)
        if event.type() == QEvent.Type.LayoutRequest and self.overview_board:
            self.overview_board.reflow()
        return result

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
        if not (0 <= x < GRID_COLUMNS and 0 <= y <= GRID_MAX_Y and GRID_MIN_WIDTH <= w <= GRID_COLUMNS and
                x + w <= GRID_COLUMNS and GRID_MIN_HEIGHT <= h <= GRID_MAX_HEIGHT):
            return None
        return [x, y, w, h]

    def _free_spot(self, w, h):
        for y in sorted({0, *(rect[1] + rect[3] for rect in self.rects.values())}):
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
            # A card can ask for its own width (the Files card's two panes want the whole row).
            span = max(GRID_MIN_WIDTH, min(GRID_COLUMNS, getattr(item, 'default_span', None) or self.default_span))
            rect = self._free_spot(span, item.natural_units())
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

    def set_grid(self, positions):
        self.rects = settle_grid({item: self.valid_rect(positions.get(item.card_id)) or self.rects[item]
                                  for item in self.cards})
        self._sort_cards()
        self.reflow()

    def _sort_cards(self):
        self.cards.sort(key=lambda item: (self.rects[item][1], self.rects[item][0]))

    def _narrow(self):
        return self.width() < 640

    def _column_pitch(self):
        return (max(320, self.width()) + GRID_GAP) / GRID_COLUMNS

    def _minimum_span(self, item):
        return min(GRID_COLUMNS, ceil((item.minimumSizeHint().width() + GRID_GAP) / self._column_pitch()))

    def _shown(self, rects):
        """Fit content at the current width without overwriting the saved layout."""
        narrow = self._narrow()
        shown = {}
        for item, (x, y, w, h) in rects.items():
            w = GRID_COLUMNS if narrow else max(w, self._minimum_span(item))
            rect = [min(x, GRID_COLUMNS - w), y, w, h]
            minimum = item.min_units(self._pixels(rect)[2])
            rect[3] = minimum if item.collapsed else max(h, minimum)
            shown[item] = rect
        if narrow:
            y = 0
            for item in sorted(shown, key=lambda card: (shown[card][1], shown[card][0])):
                shown[item] = [0, y, GRID_COLUMNS, shown[item][3]]
                y += shown[item][3]
            return shown
        return settle_grid(shown) if shown != rects else shown

    def _pixels(self, rect):
        unit = self._column_pitch()
        left = round(rect[0] * unit)
        return (left, rect[1] * GRID_PITCH, round((rect[0] + rect[2]) * unit) - GRID_GAP - left,
                rect[3] * GRID_PITCH - GRID_GAP)

    def reflow(self):
        if self._laying_out:
            return
        self._laying_out = True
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
        unit = self._column_pitch()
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
        x, y, w, h = self.rects[item]
        narrow = self._narrow()
        if not narrow:
            minimum = max(GRID_MIN_WIDTH, self._minimum_span(item))
            x = min(x, GRID_COLUMNS - minimum)
            w = max(minimum, min(GRID_COLUMNS - x, round((width + GRID_GAP) / self._column_pitch())))
        pixels = self._pixels([x, y, GRID_COLUMNS if narrow else w, h])[2]
        h = max(min(item.min_units(pixels), GRID_MAX_HEIGHT),
                min(GRID_MAX_HEIGHT, round((height + GRID_GAP) / GRID_PITCH)))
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


def set_color(widget, color):
    """Text colour by stylesheet, set only when it changes: each setStyleSheet repolishes."""
    if widget.property('fw_color') != color:
        widget.setProperty('fw_color', color)
        widget.setStyleSheet('color: ' + color + ';')


def row(*widgets):
    line = QHBoxLayout()
    line.setSpacing(12)
    for widget in widgets:
        line.addWidget(widget)
    return line


# The Frame's own glyphs (64-unit SVG paths stroked with its blue-to-accent gradient), so both
# apps draw the same marks.
FRAME_GLYPHS = {
    'plug_bolt': 'M12 14v10 M24 14v10 M8 24h20v7a10 10 0 0 1-20 0z M18 41v11 M50 12L38 33h10l-5 19 14-24H46z',
    'plug_check': 'M12 14v10 M24 14v10 M8 24h20v7a10 10 0 0 1-20 0z M18 41v11 M36 34l7 8 14-18',
}


STATE_COLORS = {'warn': '#ffb35c', 'bad': '#ff7d7a'}


def frame_glyph(name, colors, size):
    blue, accent = colors.get('blue', ''), colors.get('accent', '')
    if name not in FRAME_GLYPHS or not all(re.fullmatch(r'#[0-9a-fA-F]{6}', c) for c in (blue, accent)):
        raise ValueError('Invalid glyph')
    svg = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64"><defs>'
           '<linearGradient id="g" x1="0%" y1="0%" x2="100%" y2="100%">'
           f'<stop offset="0%" stop-color="{blue}"/><stop offset="100%" stop-color="{accent}"/></linearGradient></defs>'
           f'<path d="{FRAME_GLYPHS[name]}" fill="none" stroke="url(#g)" stroke-width="4" '
           'stroke-linecap="round" stroke-linejoin="round"/></svg>')
    renderer = QSvgRenderer(QByteArray(svg.encode('utf-8')))
    pixmap = QPixmap(size * 2, size * 2)
    pixmap.fill(Qt.GlobalColor.transparent)
    painter = QPainter(pixmap)
    renderer.render(painter)
    painter.end()
    pixmap.setDevicePixelRatio(2)
    return pixmap


class PowerMark(QLabel):
    """The mark beside a battery, as on the Frame: a plug with a bolt while charging, a plug
    with a check mark when plugged in but not charging, nothing on battery power."""
    def __init__(self, size=22):
        super().__init__(objectName='powerMark')
        self.mark_size = size
        self.setFixedSize(size, size)
        self.state = (False, False)
        self.hide()

    def set_state(self, charging, plugged, colors):
        self.state = (bool(charging), bool(plugged))
        if not charging and not plugged:
            self.hide()
            return
        self.setPixmap(frame_glyph('plug_bolt' if charging else 'plug_check', colors, self.mark_size))
        label = 'Plugged in, charging' if charging else 'Plugged in, not charging'
        self.setToolTip(label)
        self.setAccessibleName(label)
        self.show()


def set_pill(label, state, text):
    """A status pill like the Frame's: a coloured dot (good, warn, bad, or off) and a few words."""
    color = label.accent if state == 'good' else STATE_COLORS.get(state)
    dot = f'<span style="color:{color}">●</span>' if color else '<span>○</span>'
    label.setText(dot + '&nbsp;&nbsp;' + text.replace('&', '&amp;').replace('<', '&lt;'))
    label.setAccessibleName(text)
    label.setProperty('state', state)


class StatusPill(QLabel):
    accent = CLASSIC_COLORS['accent']

    def set_accent(self, accent):
        self.accent = accent
        if self.property('state') == 'good':
            set_pill(self, 'good', self.accessibleName())


def pill(state='off', text='Checking'):
    label = StatusPill(objectName='pill')
    label.setTextFormat(Qt.TextFormat.RichText)
    set_pill(label, state, text)
    return label


class SwitchRow(QWidget):
    """The label and blank space in a switch-only row also activate the switch."""
    def __init__(self, switch):
        super().__init__(objectName='settingRow')
        self.switch = switch
        self.setCursor(Qt.CursorShape.PointingHandCursor)
        self._pressed = False

    def mousePressEvent(self, event):
        self._pressed = event.button() == Qt.MouseButton.LeftButton and self.switch.isEnabled()
        if self._pressed:
            event.accept()
        else:
            super().mousePressEvent(event)

    def mouseReleaseEvent(self, event):
        pressed, self._pressed = self._pressed, False
        if pressed and event.button() == Qt.MouseButton.LeftButton and self.rect().contains(event.position().toPoint()):
            if self.switch.isEnabled():
                self.switch.setFocus(Qt.FocusReason.MouseFocusReason)
                self.switch.click()
            event.accept()
        else:
            super().mouseReleaseEvent(event)


def setting_row(label, hint='', *controls):
    """One setting, laid out as on the Frame: its name (and a one-line hint) on the left, its
    controls on the right. `hint` may be a ready QLabel that the caller keeps updating."""
    switch_row = len(controls) == 1 and isinstance(controls[0], ThemedSwitch)
    widget = SwitchRow(controls[0]) if switch_row else QWidget(objectName='settingRow')
    line = QHBoxLayout(widget)
    line.setContentsMargins(16, 11, 16, 11)
    line.setSpacing(12)
    text = QVBoxLayout()
    text.setSpacing(2)
    name = QLabel(label, objectName='rowLabel')
    text.addWidget(name)
    note = hint if isinstance(hint, QLabel) else QLabel(hint, objectName='rowHint')
    if switch_row:
        for text_label in (name, note):
            text_label.setAttribute(Qt.WidgetAttribute.WA_TransparentForMouseEvents)
    note.setWordWrap(True)
    if not isinstance(hint, QLabel):
        note.setVisible(bool(hint))
    text.addWidget(note)
    line.addLayout(text, 1)
    for control in controls:
        line.addWidget(control, 0, Qt.AlignmentFlag.AlignVCenter)
    widget.label, widget.hint = name, note
    widget.setMinimumHeight(56)
    return widget


class SettingsGroup(QWidget):
    """A titled group of rows, as on the Frame's Customization, Tweaks and Settings pages."""
    def __init__(self, title='', aside=''):
        super().__init__(objectName='settingsGroup')
        self.title = title
        outer = QVBoxLayout(self)
        outer.setContentsMargins(0, 0, 0, 0)
        outer.setSpacing(7)
        head = QHBoxLayout()
        head.setContentsMargins(5, 0, 5, 0)
        self.heading = QLabel(title.upper(), objectName='groupTitle')
        self.aside = QLabel(aside, objectName='groupAside')
        head.addWidget(self.heading)
        head.addStretch()
        head.addWidget(self.aside)
        outer.addLayout(head)
        self.heading.setVisible(bool(title))
        self.body = QFrame(objectName='groupBody')
        self.rows = QVBoxLayout(self.body)
        self.rows.setContentsMargins(0, 0, 0, 0)
        self.rows.setSpacing(0)
        outer.addWidget(self.body, 1)

    def add(self, widget, stretch=0):
        if self.rows.count():
            line = QFrame(objectName='groupLine')
            line.setFixedHeight(1)
            self.rows.addWidget(line)
        self.rows.addWidget(widget, stretch)
        return widget

    def add_block(self, layout, stretch=0):
        """Free content (a file browser, a list) inside the group, with the rows' margins."""
        holder = QWidget(objectName='groupBlock')
        layout.setContentsMargins(16, 12, 16, 14)
        holder.setLayout(layout)
        return self.add(holder, stretch)
