# FrameWork icon: brief and file requirements

The base logo is [native/framework.svg](../native/framework.svg). It opens on a 1024 × 1024 editing canvas with named layers for the octagons, spiral, and inner outline. The spiral is a compound path with eight subpaths. The PC and Frame use this file for their own installed copies.

For module artwork, see the [editable module SVGs](../modules/dock_folders/icons/).

For icons for other apps, use the [standalone SVG icon tool](ICON_TOOL.md). It uses the same swatches and reusable palette files.

Preview the base logo at app icon sizes:

```
python3 tools/check_icon.py native/framework.svg --preview preview.png
```

This says whether the file can be used and why if not, and saves a sheet showing the icon as each place draws it, from 16 to 128 pixels.

## Blank octagon template

Use the [editable SVG](artwork/module-icon-template.svg) or the [4096 × 4096 transparent PNG](artwork/module-icon-template.png) as a drawing guide. Draw on a separate layer and hide the guide when exporting a module icon. FrameWork adds the octagon around module artwork.

## Where the icon appears

| Place | Size on screen | Colours it uses |
|---|---|---|
| Steam's bar button (Frame) | about 36 px | Grey when off; the theme's blue and accent, with a glow, when on |
| Bracer button on each wrist (Frame) | 192 px texture, seen small | The theme's face, interior background, blue and accent; the edge stays as drawn |
| Visor button (Frame) | small | As the Bracer |
| FrameWork button on the Bracer layout and preview (Panel and PC app) | 20–60 px | The theme's surface, raised surface, blue and accent |
| App icons: Frame launcher, PC window, tray and launcher | 16–256 px | As drawn on the Frame; the PC app recolours it to the theme |
| Monitor header bar (the PC's monitors in VR) | about 57 px, one colour | The face and background swatches drop out. Blue, accent and edge swatches become white. Fixed colours show by brightness. |

## File requirements

### 1. Canvas

- The installed icon uses `viewBox="0 0 64 64"`. The importer accepts SVGs with other canvases and fits them proportionally within that square.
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

### 3. Colour swatches

The artist can use three flat swatches and export a plain SVG. Draw the background and face on separate shapes so they can be coloured independently.

| Flat swatch | Apply it to | Import options |
|---|---|---|
| `#FF00FF` | Fills or strokes that should get the diagonal gradient | `--gradient-start` and `--gradient-end` set the two stops independently |
| `#101C2B` | The filled shape inside the octagon, behind the design | `--background` |
| `#17283B` | The raised or foreground artwork you want in a solid colour | `--face` |

Each option takes six hex digits. Omitted options follow the theme. Repeat a hex value to use three distinct colours across the four roles. This example shares the warm colour between the end of the gradient and the face.

```sh
python3 tools/build_main_ui.py --replace framework /path/to/logo.svg \
  --gradient-start 16A6A0 --gradient-end F2C078 --background 142032 --face F2C078
```

The importer saves the chosen colours in the SVG that FrameWork packages. Keep the swatch-based SVG as your editable source so you can try another palette with the same drawing.

For solid theme colours, use `#30B9FF` for blue, `#9D66FF` for accent, and `#DFCAFF` for edge highlights. The gradient start and end options also set the blue and accent swatches when used as solids or in a hand-drawn gradient.

- **Hand-drawn gradients:** for custom placement, use the role colours on the gradient stops.
- **Fixed colours:** colours outside the swatches are drawn as supplied. On the monitor header, their brightness determines how much white shows through.
- **Opacity:** `opacity`, `fill-opacity`, `stroke-opacity` and `stop-opacity` are fine.

### 4. Design checks

- **Readable at 16 px:** no detail thinner than about 2 units of the 64-unit box.
- **Works in one colour:** check that the shapes stay distinct in the monitor header preview at small sizes.
- **Works in grey:** with the bar button off, blue and accent both become the same grey.
- **Silhouette:** keep the outer shape inside the square without a fixed outline colour (the current icon is an octagon, but that's not required).

## Delivering and installing a new icon

1. **Artist:** export the full logo, including its outline, as a plain SVG. Keep your editable source file.
2. **Import:** run `python3 tools/build_main_ui.py --replace framework /path/to/logo.svg` from the repository root. The command validates and normalizes the artwork before saving it to `native/framework.svg`.
3. **Check it:** run `python3 tools/check_icon.py native/framework.svg --preview preview.png` and `python3 tools/run_tests.py`.
4. **Install on the Frame:** run `install.sh`, or ship a release, which updates the Frame's copy. The FrameWork service, Steam's bar, the Panel pages, the Bracer and the Visor pick it up when FrameWork restarts, which the install does.
5. **Install on the PC:** run `pc/install-pc.sh`, which updates the PC's copy. The PC app picks it up when it restarts. The monitor header picks it up at the next SteamVR start.

## How it works (for developers)

- **`framework/app_icon.py`:** checks the file. It turns the file into a checked element tree for pages that can't load markup (Steam's UI and the panel never take markup), passing on only the allowed elements and attributes.
- **`framework/icon_artwork.py`** provides shared SVG validation, palette handling, and flat-swatch gradient generation. It also runs directly as the standalone icon tool.
- **The `framework_icon` service call:** Steam's bar and the pages use it to get that tree. In the PC app, the bridge answers from the PC's own copy, so the icon shows even while the Frame is away.
- **`drawIcon`** (in `bar.js` and `ui/03-widgets.js`, kept identical by a test): builds the SVG with the role colours as CSS variables. Each place sets these variables to theme the icon.
- **Native code reads the file directly:**
  - The Bracer and Visor read it with `QSvgRenderer` and swap the role colours.
  - The PC app recolours its window, tray and launcher icons with `themed_svg`, in the Frame's last theme. The launcher entry names a file of its own for each colouring (`icons/framework-<hash>.svg`, `pc/pc_gui/saved_theme.py`), so desktops that keep icons by path show the new one.
  - The Monitors helper renders the PC's `framework-template.svg` as a white mark (`pc/native/screens_icon.hpp`).
- **Tests:** `tests/test_app_icon.py` checks the requirements, and fails if any code draws its own copy of the icon.
