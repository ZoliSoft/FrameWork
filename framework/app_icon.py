"""FrameWork's icon: native/framework.svg is the one file every place draws it from.

Where it shows, and how each place reads the file:
  - The Bracer, the Visor's button and the Frame's app icons: the Frame's native app and the
    launcher load the installed file as it is (Qt's SVG renderer), recoloured to the theme.
  - The PC app's window, tray and launcher icon: its own copy (framework-template.svg).
  - The monitors' header mark: the PC's Monitors helper renders that copy as a white mark.
  - Steam's bar button and the Panel, Bracer and PC app pages: they ask the service for
    `framework_icon` (the PC app answers from its own copy) and draw the tree this module makes.

The pages get a checked element tree rather than the file's text: Steam's UI and the panel never
take markup, and only drawing elements and attributes are passed on (no scripts, links, images,
text or styles). docs/ICON.md is the artist's brief; tools/check_icon.py checks a file against it.

Imported on its own by the PC app (installed beside it as app_icon.py): no package imports.
"""
import re
import xml.etree.ElementTree as ET
from pathlib import Path

SVG = '{http://www.w3.org/2000/svg}'
XLINK_HREF = '{http://www.w3.org/1999/xlink}href'
VIEWBOX = '0 0 64 64'
MAX_BYTES = 64 * 1024
MAX_ELEMENTS = 400

# The four colours each place replaces with its own (the theme's, or grey when off). Any other
# colour is drawn as it is everywhere. In the monitors' white mark, the face colour drops out.
ROLE_COLOURS = {'#17283b': 'face', '#30b9ff': 'blue', '#9d66ff': 'accent', '#dfcaff': 'edge'}

# Shapes, groups and gradients: what Qt's SVG renderer (the Frame's and the PC's native icons)
# and the browser pages both draw the same.
ELEMENTS = {'svg', 'g', 'defs', 'path', 'circle', 'ellipse', 'rect', 'line', 'polyline', 'polygon',
            'linearGradient', 'radialGradient', 'stop'}
WHY_NOT = {
    'text': 'convert text to paths', 'tspan': 'convert text to paths',
    'image': 'embed no images: draw shapes', 'style': 'use attributes, not a <style> block',
    'clipPath': 'flatten clips into plain paths', 'mask': 'flatten masks into plain paths',
    'filter': 'leave out effects (FrameWork adds the glow when on)', 'use': 'unlink clones',
    'symbol': 'unlink clones', 'pattern': 'use flat colours or gradients',
    'script': 'remove scripts', 'foreignObject': 'remove embedded content', 'a': 'remove links'}
# Editor leftovers, left out without complaint.
IGNORED_ELEMENTS = {'title', 'desc', 'metadata'}
ATTRIBUTES = {
    'id', 'd', 'cx', 'cy', 'r', 'rx', 'ry', 'x', 'y', 'x1', 'y1', 'x2', 'y2', 'fx', 'fy', 'width',
    'height', 'points', 'transform', 'fill', 'stroke', 'stroke-width', 'stroke-linejoin',
    'stroke-linecap', 'stroke-miterlimit', 'stroke-dasharray', 'stroke-dashoffset', 'opacity',
    'fill-opacity', 'stroke-opacity', 'fill-rule', 'clip-rule', 'offset', 'stop-color',
    'stop-opacity', 'gradientUnits', 'gradientTransform', 'spreadMethod', 'href', 'display', 'visibility'}
# Attributes an editor adds that change nothing drawn.
IGNORED_ATTRIBUTES = {'version', 'class', 'xml:space', 'style', 'enable-background', 'preserveAspectRatio'}
COLOUR_ATTRIBUTES = {'fill', 'stroke', 'stop-color'}
REFUSED = re.compile(r'<!(DOCTYPE|ENTITY)', re.I)
URL = re.compile(r'url\(\s*#([A-Za-z_][\w.-]*)\s*\)')
HEX = re.compile(r'#[0-9a-fA-F]{6}\b|#[0-9a-fA-F]{3}\b')


class IconError(ValueError):
    """The file cannot be used as FrameWork's icon (the message says why)."""


def _local(tag):
    return tag[len(SVG):] if tag.startswith(SVG) else None


def _colour(value):
    value = value.strip()
    if re.fullmatch(r'#[0-9a-fA-F]{3}', value):
        value = '#' + ''.join(c * 2 for c in value[1:])
    return value.lower() if re.fullmatch(r'#[0-9a-fA-F]{6}', value) else value


def _style(value):
    """style="fill:#30b9ff;stroke-width:2" as attributes (editors often write it this way)."""
    found = {}
    for part in value.split(';'):
        name, _, setting = part.partition(':')
        name, setting = name.strip(), setting.strip()
        if name:
            found[name] = setting
    return found


def check(source):
    """(tree, notes) for SVG text, or IconError. `notes` lists what was left out."""
    if isinstance(source, bytes):
        if len(source) > MAX_BYTES:
            raise IconError('The icon is larger than %d KB' % (MAX_BYTES // 1024))
        source = source.decode('utf-8')
    if len(source.encode('utf-8')) > MAX_BYTES:
        raise IconError('The icon is larger than %d KB' % (MAX_BYTES // 1024))
    if REFUSED.search(source):
        raise IconError('The icon has a DOCTYPE or entity declaration: export it as plain SVG')
    try:
        root = ET.fromstring(source)
    except ET.ParseError as exc:
        raise IconError('The icon is not valid SVG: %s' % exc) from None
    if _local(root.tag) != 'svg':
        raise IconError('The icon must be an <svg> element in the SVG namespace')
    view = ' '.join(root.get('viewBox', '').replace(',', ' ').split())
    if view != VIEWBOX:
        raise IconError('The icon must have viewBox="%s" (it has "%s")' % (VIEWBOX, root.get('viewBox', '')))
    notes, count, ids = [], [0], set()

    def convert(element, top=False):
        tag = _local(element.tag)
        if tag is None:
            notes.append('left out <%s> (not SVG)' % element.tag.split('}')[-1])
            return None
        if tag in IGNORED_ELEMENTS:
            return None
        if tag not in ELEMENTS:
            raise IconError('The icon has a <%s> element, which FrameWork does not draw%s' % (
                tag, ': ' + WHY_NOT[tag] if tag in WHY_NOT else ''))
        count[0] += 1
        if count[0] > MAX_ELEMENTS:
            raise IconError('The icon has more than %d elements: simplify it' % MAX_ELEMENTS)
        attributes = {}
        raw = dict(element.attrib)
        for name, value in _style(raw.pop('style', '')).items():
            raw.setdefault(name, value)
        for name, value in raw.items():
            if name == XLINK_HREF:
                name = 'href'
            if name.startswith('{') or ':' in name:
                notes.append('left out %s' % name.split('}')[-1])
                continue
            if name.lower().startswith('on'):
                raise IconError('The icon has an event handler (%s)' % name)
            if top and name in ('width', 'height', 'x', 'y', 'viewBox'):
                continue
            if name in IGNORED_ATTRIBUTES or name.startswith('data-') or name.startswith('aria-'):
                continue
            if name in ('clip-path', 'mask', 'filter'):
                raise IconError('The icon uses %s on <%s>: %s' % (name, tag, WHY_NOT['filter' if name == 'filter' else 'clipPath' if name == 'clip-path' else 'mask']))
            if name not in ATTRIBUTES:
                notes.append('left out %s="%s" on <%s>' % (name, value[:30], tag))
                continue
            value = value.strip()
            if name == 'href' and not re.fullmatch(r'#[A-Za-z_][\w.-]*', value):
                raise IconError('The icon links outside itself (%s="%s"): only #id links are drawn' % (name, value[:60]))
            if 'url(' in value and not URL.fullmatch(value):
                raise IconError('The icon refers outside itself (%s="%s"): only url(#id) is drawn' % (name, value[:60]))
            if name in COLOUR_ATTRIBUTES:
                value = _colour(value)
            if name == 'id':
                ids.add(value)
            attributes[name] = value
        children = [child for child in (convert(c) for c in element) if child is not None]
        return [tag, attributes, children]

    tree = convert(root, top=True)
    tree[1] = {**tree[1], 'viewBox': VIEWBOX}   # what the root sets (fill="none"…) its children inherit
    for match in URL.finditer(ET.tostring(root, encoding='unicode')):
        if match.group(1) not in ids:
            raise IconError('The icon refers to #%s, which it does not define' % match.group(1))
    return tree, notes


def roles(tree):
    """The role colours the tree uses, by name."""
    used = set()

    def walk(node):
        for name, value in node[1].items():
            if name in COLOUR_ATTRIBUTES and value in ROLE_COLOURS:
                used.add(ROLE_COLOURS[value])
        for child in node[2]:
            walk(child)
    walk(tree)
    return used


def load(path):
    """The checked tree of the icon file at `path` (IconError if it cannot be used)."""
    path = Path(path)
    try:
        data = path.read_bytes()
    except OSError as exc:
        raise IconError('Cannot read %s: %s' % (path, exc.strerror or exc)) from None
    return check(data)[0]


_cache = {}


def cached(path):
    """load(), read again only when the file changes."""
    path = Path(path)
    try:
        stamp = path.stat()
        key = (stamp.st_mtime_ns, stamp.st_size)
    except OSError as exc:
        raise IconError('Cannot read %s: %s' % (path, exc.strerror or exc)) from None
    if _cache.get(path, (None,))[0] != key:
        _cache[path] = (key, load(path))
    return _cache[path][1]
