#!/usr/bin/env python3
"""Checks an SVG against FrameWork's icon brief (docs/ICON.md) before it replaces native/framework.svg.

    python3 tools/check_icon.py new-icon.svg                    # is it usable, and what it uses
    python3 tools/check_icon.py new-icon.svg --preview out.png  # also: how each place draws it

The preview (needs PySide6, as the PC app does) shows the icon as the file has it and as Steam's
bar (off and on), the Panel and Bracer pages, and the monitors' header mark draw it, from 16 to
128 pixels. Exit status 1 when the file cannot be used.
"""
import argparse
import os
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'framework'))
import app_icon  # noqa: E402

# How each place colours the roles (face, blue, accent, edge, background) in the default theme.
VARIANTS = [
    ('As the file has it', None, '#0d1520'),
    ("Steam's bar, off", ('#17283b', '#8793a2', '#8793a2', '#aab3bf', '#1a2e42'), '#1b2838'),
    ("Steam's bar, on", ('#17283b', '#30b9ff', '#9d66ff', '#dfcaff', '#1a2e42'), '#1b2838'),
    ('Panel and Bracer pages', ('#111e2c', '#30b9ff', '#a675ff', '#a675ff', '#1a2e42'), '#111e2c'),
    ('Monitor header (white mark)', ('#000000', '#ffffff', '#ffffff', '#ffffff', '#000000'), '#3a4a5a'),
]
MARK = VARIANTS[-1][0]   # drawn as the Monitors helper does: white, as opaque as it is bright
SIZES = (128, 64, 32, 16)


def recolour(svg, colours):
    replacements = dict(zip(app_icon.ROLE_COLOURS, colours))
    return re.sub('|'.join(replacements), lambda match: replacements[match[0].lower()], svg, flags=re.IGNORECASE)


def preview(svg, out):
    os.environ.setdefault('QT_QPA_PLATFORM', 'offscreen')
    try:
        from PySide6.QtCore import QByteArray, QRectF, Qt
        from PySide6.QtGui import QColor, QFont, QGuiApplication, QImage, QPainter
        from PySide6.QtSvg import QSvgRenderer
    except ImportError:
        print('Preview needs PySide6 (installed with the FrameWork PC app).', file=sys.stderr)
        return False
    app = QGuiApplication.instance() or QGuiApplication(sys.argv[:1])  # noqa: F841 (fonts)
    label, gap = 230, 16
    width = label + sum(SIZES) + gap * (len(SIZES) + 1)
    row = max(SIZES) + gap * 2
    sheet = QImage(width, row * len(VARIANTS), QImage.Format.Format_ARGB32_Premultiplied)
    sheet.fill(QColor('#0a0f16'))
    painter = QPainter(sheet)
    painter.setRenderHint(QPainter.RenderHint.Antialiasing)
    painter.setFont(QFont('sans', 11))
    for index, (name, colours, background) in enumerate(VARIANTS):
        top = index * row
        painter.fillRect(QRectF(0, top, width, row), QColor(background))
        painter.setPen(QColor('#e8eef5'))
        painter.drawText(QRectF(gap, top, label - gap, row), Qt.AlignmentFlag.AlignVCenter | Qt.TextFlag.TextWordWrap, name)
        renderer = QSvgRenderer(QByteArray((svg if colours is None else recolour(svg, colours)).encode('utf-8')))
        if not renderer.isValid():
            print("Qt's SVG renderer cannot draw this file (the Frame and the PC draw it with Qt).", file=sys.stderr)
            painter.end()
            return False
        x = label + gap
        for size in SIZES:
            if name == MARK:
                drawn = QImage(size, size, QImage.Format.Format_ARGB32_Premultiplied)
                drawn.fill(Qt.GlobalColor.transparent)
                inner = QPainter(drawn)
                inner.setRenderHint(QPainter.RenderHint.Antialiasing)
                renderer.render(inner, QRectF(0, 0, size, size))
                inner.end()
                mark = QImage(size, size, QImage.Format.Format_ARGB32)
                for y in range(size):
                    for x2 in range(size):
                        c = drawn.pixelColor(x2, y)
                        cover = (0.2126 * c.red() + 0.7152 * c.green() + 0.0722 * c.blue()) / 255 * c.alphaF()
                        mark.setPixelColor(x2, y, QColor(255, 255, 255, round(255 * cover)))
                painter.drawImage(int(x), int(top + (row - size) / 2), mark)
            else:
                renderer.render(painter, QRectF(x, top + (row - size) / 2, size, size))
            x += size + gap
    painter.end()
    if not sheet.save(str(out)):
        print('Could not write %s' % out, file=sys.stderr)
        return False
    print('Preview: %s' % out)
    return True


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('svg', type=Path)
    parser.add_argument('--preview', type=Path, metavar='PNG')
    args = parser.parse_args(argv)
    try:
        data = args.svg.read_bytes()
        tree, notes = app_icon.check(data)
    except OSError as exc:
        print('Cannot read %s: %s' % (args.svg, exc.strerror or exc), file=sys.stderr)
        return 1
    except app_icon.IconError as exc:
        print('Not usable: %s' % exc, file=sys.stderr)
        return 1
    used = app_icon.roles(tree)
    print('Usable as FrameWork\'s icon.')
    print('Role colours used: %s' % (', '.join('%s (%s)' % (role, colour) for colour, role in app_icon.ROLE_COLOURS.items()
                                             if role in used) or 'none'))
    if not used & {'blue', 'accent'}:
        print('Note: no blue (#30b9ff) or accent (#9d66ff): it will not take the theme\'s colours, '
              'and Steam\'s bar cannot grey it out when off.')
    if not used & {'face', 'background'}:
        print('Note: no face or background swatch. On the monitors\' header, fixed colours show by brightness.')
    for note in notes:
        print('Left out (draws nothing): %s' % note)
    if args.preview and not preview(data.decode('utf-8'), args.preview):
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
