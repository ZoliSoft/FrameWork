# FrameWork module icons

Each SVG here supplies the artwork for one module. The panel rail, PC preview, and Bracer buttons use the same drawing. FrameWork draws the octagon around it.

Open the existing SVGs in a vector editor to edit the named objects on their **Module artwork** layer. The SVGs have 1024 × 1024 editing canvases.

To import a finished icon, export it as a plain SVG and run this from the repository root:

```sh
python3 tools/build_main_ui.py --replace monitors /path/to/new-icon.svg
```

Use the file name without `.svg` to select a different module. FrameWork checks the artwork before saving it and regenerates the shared panel script in the same command. Reinstall from that checkout or build and install a package from it.

Exports with a `viewBox` or pixel dimensions are accepted. FrameWork centers and fits those canvases inside the octagon while preserving proportions. The [blank octagon template](../../../docs/artwork/module-icon-template.svg) uses the same `0 0 64 64` viewBox as the existing artwork. That viewBox preserves the artist's exact placement. Keep the drawing guide on a separate layer and hide it before export. Use vector shapes and presentation attributes, and outline text or flatten masks before exporting. See the [supported SVG elements](../../../docs/ICON.md#2-allowed-svg).

Use flat magenta `#FF00FF` for the gradient, `#101C2B` for a separate background shape inside the frame, and `#17283B` for the solid face. Add any of `--gradient-start`, `--gradient-end`, `--background` and `--face` to the import command to set fixed colors. The [color swatch guide](../../../docs/ICON.md#3-colour-swatches) shows an example.

To color the module's interior, you can copy the octagon from the template onto the artwork layer, remove its stroke, and give it the background fill. Keep the template's viewBox so the interior lines up with FrameWork's frame.

`keyboard.svg` is the Keyboard module's Bracer artwork. The separate FrameWork launcher icon is [native/framework.svg](../../../native/framework.svg).
