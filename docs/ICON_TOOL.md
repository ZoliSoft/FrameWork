# SVG icon tool

[Download or copy `icon_artwork.py`](../framework/icon_artwork.py) into any project. It runs with Python 3.9 or newer using only the standard library. It takes a plain SVG and writes a finished SVG for use in any app that accepts SVG icons. [Project license](../LICENSE)

## Create the artwork

Start with your own vector drawing or generate an editable octagon with an empty **Face** layer.

```sh
python3 icon_artwork.py template icon-source.svg
```

Use a new file name for the template. To work in a vector editor, select **Face** and draw or paste your design into that layer. Save the drawing as plain SVG. To supply the face from another SVG, let the tool fit it to the center while keeping its proportions.

```sh
python3 icon_artwork.py template icon-source.svg --face-artwork my-design.svg
python3 icon_artwork.py render icon-source.svg app-icon.svg --face E96B58
```

You can also replace the face of an existing template at render time. This keeps the source file available for further editing.

```sh
python3 icon_artwork.py render icon-source.svg app-icon.svg --face-artwork my-design.svg --face E96B58
```

Use `render --clear-face` to remove the artwork from an existing Face layer in the output. Imported Face artwork takes the face colour for black fills and strokes or for a default fill. Other explicit colours and local gradients are preserved. Set the face swatch on desired details to include them in the face colour.

| Swatch | What it becomes |
|---|---|
| `#FF00FF` | A gradient from the top left to the bottom right of the artwork |
| `#101C2B` | The solid background behind the artwork |
| `#17283B` | The solid face or foreground |

The octagon is optional. The tool works with any silhouette and keeps the source viewBox. Convert text and raster layers to vector paths, then flatten masks and clips before export. An SVG containing embedded PNGs still needs the shapes traced as paths. The tool accepts vector shapes, groups, and local gradients in SVGs up to 64 KB and 400 elements. [Supported SVG elements](ICON.md#2-allowed-svg)

## Apply a palette

Set all four colour roles on the command line. This example uses three distinct colours by sharing one colour between the last gradient stop and the face.

```sh
python3 icon_artwork.py render icon-source.svg app-icon.svg \
  --gradient-start 16A6A0 --gradient-end F2C078 --background 142032 --face F2C078
```

To reuse the same colours across a set of icons, save them in a file such as `palette.json`.

```json
{
  "gradient-start": "#16A6A0",
  "gradient-end": "#F2C078",
  "background": "#142032",
  "face": "#F2C078"
}
```

```sh
python3 icon_artwork.py render icon-source.svg app-icon.svg --palette palette.json
```

An individual flag overrides the matching value from the file. Omitted colours use the built-in blue-to-violet gradient and dark background and face. Use the same colour for both gradient stops to make those shapes solid. Keep the swatch-based source and palette so you can render variants from the same drawing.

For FrameWork, pass the same palette to `tools/build_main_ui.py --replace`. Roles you leave out on that path follow the app's theme. [FrameWork import instructions](ICON.md#delivering-and-installing-a-new-icon)
