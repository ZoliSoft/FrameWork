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

Installed beside the PC app with icon_artwork.py, the shared SVG validator and palette tool.
"""
from pathlib import Path

if __package__:
    from .icon_artwork import COLOUR_ATTRIBUTES, ROLE_COLOURS, IconError, check as check_artwork  # noqa: F401
else:
    from icon_artwork import COLOUR_ATTRIBUTES, ROLE_COLOURS, IconError, check as check_artwork  # noqa: F401

VIEWBOX = '0 0 64 64'


def check(source, *, any_canvas=False):
    """Validate artwork for the FrameWork renderers' installed icon canvas."""
    return check_artwork(source, required_viewbox=None if any_canvas else VIEWBOX)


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
