#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generate app icons from flat-colour SVG artwork using only Python's standard library."""

import argparse
import json
import math
import re
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

SVG = '{http://www.w3.org/2000/svg}'
XLINK_HREF = '{http://www.w3.org/1999/xlink}href'
INKSCAPE = 'http://www.inkscape.org/namespaces/inkscape'
EDITOR_LABELS = {f'{{{INKSCAPE}}}groupmode', f'{{{INKSCAPE}}}label'}
MAX_BYTES = 64 * 1024
MAX_ELEMENTS = 400

# Swatches in the editable SVG and their default output colours.
ROLE_COLOURS = {'#17283b': 'face', '#30b9ff': 'blue', '#9d66ff': 'accent', '#dfcaff': 'edge',
                '#101c2b': 'background'}

# A portable subset of shapes, groups and gradients supported by browsers and Qt.
ELEMENTS = {'svg', 'g', 'defs', 'path', 'circle', 'ellipse', 'rect', 'line', 'polyline', 'polygon',
            'linearGradient', 'radialGradient', 'stop'}
WHY_NOT = {
    'text': 'convert text to paths', 'tspan': 'convert text to paths',
    'image': 'embed no images: draw shapes', 'style': 'use attributes, not a <style> block',
    'clipPath': 'flatten clips into plain paths', 'mask': 'flatten masks into plain paths',
    'filter': 'leave out effects', 'use': 'unlink clones',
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


class IconError(ValueError):
    """The file cannot be used as the icon (the message says why)."""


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


def check(source, *, required_viewbox=None):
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
    if required_viewbox is None:
        if not view:
            width, height = (root.get(attr, '').strip().removesuffix('px') for attr in ('width', 'height'))
            view = f'0 0 {width} {height}'
        try:
            x, y, width, height = map(float, view.split())
        except ValueError:
            raise IconError('Give the SVG a viewBox or a canvas width and height in pixels') from None
        if not all(map(math.isfinite, (x, y, width, height))) or min(width, height) <= 0:
            raise IconError('The SVG canvas must have finite coordinates and a positive width and height')
        view = ' '.join(format(value, '.15g') for value in (x, y, width, height))
    elif view != required_viewbox:
        raise IconError('The icon must have viewBox="%s" (it has "%s")' % (required_viewbox, root.get('viewBox', '')))
    notes, count, ids = [], [0], set()

    def convert(element, top=False):
        tag = _local(element.tag)
        if tag is None:
            notes.append('left out <%s> (not SVG)' % element.tag.split('}')[-1])
            return None
        if tag in IGNORED_ELEMENTS:
            return None
        if tag not in ELEMENTS:
            raise IconError('The icon has a <%s> element, which the icon format does not support%s' % (
                tag, ': ' + WHY_NOT[tag] if tag in WHY_NOT else ''))
        count[0] += 1
        if count[0] > MAX_ELEMENTS:
            raise IconError('The icon has more than %d elements: simplify it' % MAX_ELEMENTS)
        attributes = {}
        raw = dict(element.attrib)
        for name, value in _style(raw.pop('style', '')).items():
            raw.setdefault(name, value)
        for name, value in raw.items():
            if name in EDITOR_LABELS:
                continue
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
    tree[1] = {**tree[1], 'viewBox': view}   # what the root sets (fill="none"…) its children inherit
    for match in URL.finditer(ET.tostring(root, encoding='unicode')):
        if match.group(1) not in ids:
            raise IconError('The icon refers to #%s, which it does not define' % match.group(1))
    return tree, notes


DEFAULT_COLOURS = {role: colour for colour, role in ROLE_COLOURS.items()}
GRADIENT_SWATCH = re.compile(r'(?:#ff00ff|magenta|fuchsia|rgb\(\s*255(?:\s*,\s*|\s+)0(?:\s*,\s*|\s+)255\s*\))', re.I)
FACE_PAINT = re.compile(r'(?:#000000|black|currentColor|rgb\(\s*0(?:\s*,\s*|\s+)0(?:\s*,\s*|\s+)0\s*\))', re.I)
PALETTE_OPTIONS = {
    'gradient-start': ('blue', 'the first gradient stop'),
    'gradient-end': ('accent', 'the last gradient stop'),
    'background': ('background', 'the background swatch (#101C2B)'),
    'face': ('face', 'the face swatch (#17283B)'),
}


def fixed_colour(spec):
    if not isinstance(spec, str) or not re.fullmatch(r'#?[0-9a-fA-F]{6}', spec):
        raise argparse.ArgumentTypeError('use a six-digit hex colour, for example F2C078')
    value = '#' + spec.removeprefix('#').lower()
    if value in ROLE_COLOURS or GRADIENT_SWATCH.fullmatch(value):
        # Keep an explicit choice fixed even when it is the same colour as a swatch.
        # Decimal RGB also distinguishes fixed magenta from the automatic gradient swatch.
        red, green, blue = (int(value[i:i + 2], 16) for i in (1, 3, 5))
        return f'rgb({red}.0,{green},{blue})'
    return value


def add_palette_arguments(parser):
    parser.add_argument('--palette', type=Path, metavar='JSON', help='read colours from a reusable JSON palette')
    for option, (_, description) in PALETTE_OPTIONS.items():
        parser.add_argument(f'--{option}', metavar='HEX', type=fixed_colour, help=f'fixed colour for {description}')


def palette_from_args(args):
    palette = {}
    if args.palette is not None:
        values = json.loads(args.palette.read_text(encoding='utf-8'))
        if not isinstance(values, dict):
            raise ValueError('The palette must be a JSON object')
        for key, value in values.items():
            if key not in PALETTE_OPTIONS:
                raise ValueError(f'Unknown palette key {key!r}. Use {", ".join(PALETTE_OPTIONS)}.')
            palette[PALETTE_OPTIONS[key][0]] = fixed_colour(value)
    for option, (role, _) in PALETTE_OPTIONS.items():
        colour = getattr(args, option.replace('-', '_'))
        if colour is not None:
            palette[role] = colour
    return palette


def add_gradient(tree):
    """Replace flat magenta fills and strokes with a diagonal gradient."""
    ids, paints = set(), []

    def find_paints(node):
        _, attributes, children = node
        if 'id' in attributes:
            ids.add(attributes['id'])
        for name in ('fill', 'stroke'):
            if GRADIENT_SWATCH.fullmatch(attributes.get(name, '')):
                paints.append((attributes, name))
        for child in children:
            find_paints(child)

    find_paints(tree)
    if not paints:
        return
    gradient_id = 'icon-artwork-gradient'
    suffix = 1
    while gradient_id in ids:
        gradient_id = f'icon-artwork-gradient-{suffix}'
        suffix += 1

    x, y, width, height = map(float, tree[1]['viewBox'].split())
    if not all(map(math.isfinite, (x + width, y + height))):
        raise IconError('The SVG canvas is too large for the gradient')
    gradient = ['linearGradient', {
        'id': gradient_id, 'gradientUnits': 'userSpaceOnUse',
        'x1': f'{x:.15g}', 'y1': f'{y:.15g}', 'x2': f'{x + width:.15g}', 'y2': f'{y + height:.15g}',
    }, [
        ['stop', {'offset': '0%', 'stop-color': DEFAULT_COLOURS['blue']}, []],
        ['stop', {'offset': '100%', 'stop-color': DEFAULT_COLOURS['accent']}, []],
    ]]
    tree[2].insert(0, ['defs', {}, [gradient]])
    for attributes, name in paints:
        attributes[name] = f'url(#{gradient_id})'


def apply_palette(tree, colours, *, current_colour_role=None):
    _, attributes, children = tree
    for name in COLOUR_ATTRIBUTES & attributes.keys():
        value = attributes[name]
        role = current_colour_role if value.lower() == 'currentcolor' else ROLE_COLOURS.get(value)
        if role:
            attributes[name] = colours[role]
    for child in children:
        apply_palette(child, colours, current_colour_role=current_colour_role)


def svg_element(node):
    tag, attributes, children = node
    element = ET.Element(tag, {
        'xlink:href' if name == 'href' else name: value for name, value in attributes.items()
    })
    element.extend(svg_element(child) for child in children)
    return element


def serialize_svg(root):
    root.set('xmlns', 'http://www.w3.org/2000/svg')
    root.set('xmlns:xlink', 'http://www.w3.org/1999/xlink')
    ET.indent(root, space='  ')
    return ET.tostring(root, encoding='utf-8') + b'\n'


def _nodes(tree):
    yield tree
    for child in tree[2]:
        yield from _nodes(child)


def _face_artwork(tree, source):
    artwork, _ = check(source)
    add_gradient(artwork)
    x, y, width, height = map(float, artwork[1].pop('viewBox').split())
    left, top, base_width, base_height = map(float, tree[1]['viewBox'].split())
    # A 36-unit square on the stock 64-unit canvas fits inside its outline.
    size = min(base_width, base_height) * (36 / 64)
    scale = size / max(width, height)
    center_x = left + (base_width - width * scale) / 2 - x * scale
    center_y = top + (base_height - height * scale) / 2 - y * scale
    if scale <= 0 or not all(map(math.isfinite, (scale, center_x, center_y))):
        raise IconError('The face SVG canvas has coordinates too large or too small to fit')

    # Imported gradients stay local to the face even when the base uses the same IDs.
    used = {attributes.get('id') for _, attributes, _ in _nodes(tree)}
    used.add('face')
    renamed = {}
    suffix = 1
    for _, attributes, _ in _nodes(artwork):
        original = attributes.get('id')
        if original is None:
            continue
        if original in renamed:
            raise IconError(f'The face SVG defines #{original} more than once')
        while f'face-artwork-{suffix}' in used:
            suffix += 1
        new_id = f'face-artwork-{suffix}'
        renamed[original] = new_id
        attributes['id'] = new_id
        suffix += 1

    for _, attributes, _ in _nodes(artwork):
        for key, value in attributes.items():
            ref = URL.fullmatch(value)
            if ref or key == 'href':
                original = ref.group(1) if ref else value[1:]
                if original not in renamed:
                    raise IconError(f'The face SVG refers to #{original}, which it does not define')
                attributes[key] = f'url(#{renamed[original]})' if ref else f'#{renamed[original]}'
            elif key in ('fill', 'stroke') and FACE_PAINT.fullmatch(value):
                attributes[key] = DEFAULT_COLOURS['face']

    fit = f'translate({center_x:.15g} {center_y:.15g}) scale({scale:.15g})'
    artwork[1]['transform'] = (fit + ' ' + artwork[1].get('transform', '')).rstrip()
    artwork[1].setdefault('fill', DEFAULT_COLOURS['face'])
    artwork[0] = 'g'
    return artwork


def set_face_layer(tree, source=None):
    """Replace the editable Face layer, or create it above the existing artwork."""
    layers = tree[2]
    for index, (tag, attributes, _) in enumerate(layers):
        if tag == 'g' and attributes.get('id') == 'face':
            break
    else:
        index = len(layers)
        if any(attributes.get('id') == 'face' for _, attributes, _ in _nodes(tree)):
            raise IconError('Use a top-level group with id="face" for the Face layer')
        if source is None:
            raise IconError('The SVG has no top-level group with id="face" to clear')

    layer = ['g', {'id': 'face'}, [_face_artwork(tree, source)] if source is not None else []]
    layers[index:index + 1] = [layer]


def render_svg(source, palette, *, face_source=None, clear_face=False):
    """Return a portable SVG with the gradient and flat colours baked in."""
    tree, _ = check(source)
    if face_source is not None or clear_face:
        set_face_layer(tree, face_source)
    add_gradient(tree)
    apply_palette(tree, {**DEFAULT_COLOURS, **palette})
    output = serialize_svg(svg_element(tree))
    check(output)
    return output


def template_svg(face_source=None):
    tree = ['svg', {
        'xmlns:inkscape': INKSCAPE, 'width': '1024', 'height': '1024', 'viewBox': '0 0 64 64',
    }, [
        ['g', {'id': 'background', 'inkscape:groupmode': 'layer',
               'inkscape:label': 'Octagon background and gradient outline'}, [
            ['path', {'d': 'M20 3H44L61 20V44L44 61H20L3 44V20Z',
                      'fill': DEFAULT_COLOURS['background'], 'stroke': '#ff00ff', 'stroke-width': '3'}, []],
        ]],
        ['g', {'id': 'face'}, []],
    ]]
    if face_source is not None:
        set_face_layer(tree, face_source)
    tree[2][-1][1].update({'inkscape:groupmode': 'layer', 'inkscape:label': 'Face'})
    output = serialize_svg(svg_element(tree))
    check(output)
    return output


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    render = commands.add_parser('render', help='turn flat swatches into a finished SVG')
    render.add_argument('source', type=Path, metavar='SOURCE.svg')
    render.add_argument('output', type=Path, metavar='OUTPUT.svg')
    add_palette_arguments(render)
    face_options = render.add_mutually_exclusive_group()
    face_options.add_argument('--face-artwork', type=Path, metavar='SVG', help='use this SVG as the Face design')
    face_options.add_argument('--clear-face', action='store_true', help='empty the existing Face layer')
    template = commands.add_parser('template', help='write an editable octagon with a separate Face layer')
    template.add_argument('output', type=Path, metavar='OUTPUT.svg')
    template.add_argument('--force', action='store_true', help='replace an existing template output')
    template.add_argument('--face-artwork', type=Path, metavar='SVG', help='use this SVG as the Face design')
    args = parser.parse_args(argv)
    try:
        face_source = args.face_artwork.read_bytes() if args.face_artwork is not None else None
        output = (template_svg(face_source) if args.command == 'template'
                  else render_svg(args.source.read_bytes(), palette_from_args(args),
                                  face_source=face_source, clear_face=args.clear_face))
        if args.command == 'template' and not args.force:
            try:
                with args.output.open('xb') as target:
                    target.write(output)
            except FileExistsError:
                raise IconError(f'{args.output} already exists. Choose a new name or use --force.') from None
        else:
            with tempfile.TemporaryDirectory(dir=args.output.parent, prefix='.icon-artwork-') as work:
                temporary = Path(work) / 'icon.svg'
                temporary.write_bytes(output)
                temporary.replace(args.output)
    except (argparse.ArgumentTypeError, OSError, ValueError) as exc:
        parser.error(str(exc))
    return 0


if __name__ == '__main__':
    sys.exit(main())


