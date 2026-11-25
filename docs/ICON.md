# FrameWork icon: brief and file requirements

FrameWork draws its icon from one SVG file, `native/framework.svg`. The Frame and the PC each keep their own installed copy of it, and every place that shows the icon reads that copy. A new icon is a new version of this file. Nothing else needs to change.

Check any file with:

```
python3 tools/check_icon.py new-icon.svg --preview preview.png
```

This says whether the file can be used and why if not, and saves a sheet showing the icon as each place draws it, from 16 to 128 pixels.

## Where the icon appears

| Place | Size on screen | Colours it uses |
|---|---|---|
| Steam's bar button (Frame) | about 36 px | Grey when off; the theme's blue and accent, with a glow, when on |
| Bracer button on each wrist (Frame) | 192 px texture, seen small | The theme's face, blue and accent; the edge stays as drawn |
| Visor button (Frame) | small | As the Bracer |
| FrameWork button on the Bracer layout and preview (Panel and PC app) | 20–60 px | Face → the theme's surface; blue, accent and edge → the theme's accent |
| App icons: Frame launcher, PC window, tray and launcher | 16–256 px | As drawn on the Frame; the PC app recolours it to the theme |
| Monitor header bar (the PC's monitors in VR) | about 57 px, one colour | White mark: the face drops out, everything else is white |

## File requirements

### 1. Canvas

- `viewBox="0 0 64 64"`, exactly. `width` and `height` are ignored; any value is fine.
- Keep all artwork, strokes included, inside the box, with about 1 unit of margin. Anything outside the box is cut off.
- The artwork must be square and centred. Each place sizes the icon by its box.

### 2. Allowed SVG

Use only these elements: `svg`, `g`, `defs`, `path`, `circle`, `ellipse`, `rect`, `line`, `polyline`, `polygon`, `linearGradient`, `radialGradient`, `stop`.

| Don't use | Do this instead |
|---|---|
| Text | Convert it to paths (outline it) |
| Embedded or linked images (PNG, JPEG) | Draw everything as vector shapes |
| `<style>` blocks or CSS classes | Use presentation attributes such as `fill="#30b9ff"`. A `style="fill:…"` attribute is also accepted |
| Clipping paths and masks | Flatten them into plain paths (for example, Path → Intersection / Difference) |
| Filters: blur, drop shadow, glow | Leave them out. FrameWork adds a glow itself when the button is on |
| Clones and symbols (`<use>`, `<symbol>`) | Unlink them into real paths |
| Patterns | Use flat colours or gradients |
| Scripts, links, embedded HTML, external references | Leave them out. The only allowed links are to gradients in the same file (`url(#id)`, `href="#id"`) |
| A DOCTYPE or entities | Leave them out |

Other limits:
- The file must be at most 64 KB, with at most 400 elements.
- Editor leftovers are fine and get ignored: metadata, titles, `inkscape:`/`sodipodi:` attributes, `class`, `data-*`.

**Exporting:**
- **Inkscape:** Save As → *Plain SVG*, or *Optimized SVG*.
- **Illustrator:** Export As → SVG, with Styling: *Presentation Attributes*, Font: *Convert to Outlines*, Images: none, and *Minify* off.

### 3. Colours: the four role colours

FrameWork themes the icon by swapping four specific colours. Use these exact hex values (upper or lower case) for the parts that should follow the theme:

| Colour | Role | Use it for | How each place draws it |
|---|---|---|---|
| `#17283b` | **Face** | The background body (the inside of a badge, say) | Theme surface colour; dark when the bar button is off; **drops out** (transparent) on the monitor header |
| `#30b9ff` | **Blue** | The main colour, or a gradient's first stop | Theme blue; grey when off; white on the monitor header |
| `#9d66ff` | **Accent** | The second colour, or a gradient's last stop | Theme accent; grey when off; white on the monitor header |
| `#dfcaff` | **Edge** | Thin highlights and outlines | Light edge; light grey when off; theme accent on the Panel; white on the monitor header |

- **Gradients:** put the role colours on the stops (`<stop stop-color="#30b9ff"/>`) and fill or stroke with `url(#id)`. A blue → accent gradient follows each theme's pair.
- **Other colours:** any other colour is drawn exactly as given everywhere. It won't follow the theme, it won't grey out when the bar button is off, and on the monitor header it shows white in proportion to its brightness.
- **Opacity:** `opacity`, `fill-opacity`, `stroke-opacity` and `stop-opacity` are fine.

### 4. Design checks

- **Readable at 16 px:** no detail thinner than about 2 units of the 64-unit box.
- **Works in one colour:** on the monitor header, everything but the face becomes white. The shapes must still read with only face-coloured gaps between them.
- **Works in grey:** with the bar button off, blue and accent both become the same grey.
- **Silhouette:** keep the outer shape inside the square without a fixed outline colour (the current icon is an octagon, but that's not required).

## Delivering and installing a new icon

1. **Artist:** deliver `framework.svg`, meeting the requirements above, plus your editable source file.
2. **Check it:** run `python3 tools/check_icon.py framework.svg --preview preview.png`. Fix anything it reports and look over the preview.
3. **Replace the file:** replace `native/framework.svg` in the repository, then run the tests: `python3 tools/run_tests.py`.
4. **Install on the Frame:** run `install.sh`, or ship a release, which updates the Frame's copy. The FrameWork service, Steam's bar, the Panel pages, the Bracer and the Visor pick it up when FrameWork restarts, which the install does.
5. **Install on the PC:** run `pc/install-pc.sh`, which updates the PC's copy. The PC app picks it up when it restarts. The monitor header picks it up at the next SteamVR start.

## How it works (for developers)

- **`framework/app_icon.py`:** checks the file. It turns the file into a checked element tree for pages that can't load markup (Steam's UI and the panel never take markup), passing on only the allowed elements and attributes.
- **The `framework_icon` service call:** Steam's bar and the pages use it to get that tree. In the PC app, the bridge answers from the PC's own copy, so the icon shows even while the Frame is away.
- **`drawIcon`** (in `bar.js` and `ui/03-widgets.js`, kept identical by a test): builds the SVG with the role colours as CSS variables `--fw-icon-face`, `--fw-icon-blue`, `--fw-icon-accent` and `--fw-icon-edge`. Each place sets these variables to theme the icon.
- **Native code reads the file directly:**
  - The Bracer and Visor read it with `QSvgRenderer` and swap the role colours.
  - The PC app recolours its window, tray and launcher icons with `themed_svg`, in the Frame's last theme. The launcher entry names a file of its own for each colouring (`icons/framework-<hash>.svg`, `pc/pc_gui/saved_theme.py`), so desktops that keep icons by path show the new one.
  - The Monitors helper renders the PC's `framework-template.svg` as a white mark (`pc/native/screens_icon.hpp`).
- **Tests:** `tests/test_app_icon.py` checks the requirements, and fails if any code draws its own copy of the icon.
