# Images

A [Kode](https://rask-project.github.io/kode/) plugin that shows images in a
split instead of sending them to Preview or the system's app for them, and
makes the small edits an image in a project needs.

![A PNG in Kode with the Markup tools open: an arrow and a box drawn over the image](docs/images/markup.png)

## Using it

- Open a PNG, JPEG, GIF, WebP, HEIC, TIFF, ICO… as any file: from the
  sidebar, ⌘K or the Finder. It fits the split; **⌘+ ⌘- ⌘0** (View),
  ⌘ or ⌥ with the scroll wheel, a pinch, or a double click zoom it. Past
  300 % its pixels show sharp. Animated GIFs and WebPs play.
- The bar:
  - rotate, flip, **Straighten** (an angle, the part kept outlined);
  - **Crop** (free or a ratio; Return crops, Escape cancels), **Resize**
    (pixels or a percentage), **Canvas** (margins of a color, made square,
    or **Trim** the border away);
  - **Adjust** (brightness, contrast, saturation, blur and a few looks,
    shown live; Sharpen, Invert), **Markup** (arrows, boxes, ellipses,
    highlights, text; ⌘Z takes the last back), **Hide a Part** (pixelate or
    a black box: tokens and e-mails out of a screenshot), **Pick a Color**
    (a click copies it as hex);
  - **Compare** (hold: what was saved), Revert to Saved, **Export…**
    (PNG, JPEG, WebP, HEIC, TIFF at a quality and scale, how large it will
    be; a macOS `.icns` or Windows `.ico` with every size).
- Each edit is one step of Kode's **Undo**/**Redo**; **⌘S** saves over the
  file in its own format (GIF and ICO are only shown: export them).
  Saving leaves out the file's metadata (camera, place): an **EXIF** tag
  in the bar says it has some, and its menu removes it.
- **SVG**: drawn sharp at any zoom, beside its text (**View > Show
  Source**, ⌥⌘↩, or the split's `</>` button; another split shows both), and
  edited as a drawing app would ([docs/SVG.md](docs/SVG.md)):
  - choose a shape (⇧: several, or sweep a rectangle; ⌥click: the one
    below; Tab: the next; Escape: its group), its lines banded in the
    source, the source's caret choosing the element it is in;
  - move it (a drag, the arrows; snapped to the other shapes and the
    pixels), resize and turn it (handles), Delete, Duplicate ⌘D, Copy, Cut,
    Paste (as SVG, other apps too), order (⌘] ⌘[), Group ⌘G, Ungroup,
    flip, align, distribute, Apply Transform;
  - draw rectangles, ellipses, lines and text (R, O, L, T; a text typed
    where it is drawn: a double click on it); a path's points
    (Return, or a double click) dragged, added and removed; unite,
    subtract, intersect, exclude; Outline Stroke, Convert to Path;
  - the inspector (its edge dragged wider): fill and stroke (where an inherited one comes from),
    stroke width, ends, joins and dashes, opacity, place and size, id
    (renamed with its references), label, the element's attributes, a
    text's content and font, a gradient's stops, the colors used (one
    replaced everywhere), the icon at 16–64 on light and dark, the layers
    (hidden while looking, dragged to reorder);
  - the pixel grid, rulers, ⌥ measures to the shape under the pointer,
    backgrounds; the canvas (Fit to Content, Size, Center), Make
    Monochrome (`currentColor`), Optimize…, title and description, what
    Qt does not draw (and **Draw with macOS** for CSS and filters);
  - export PNG at 1×–3× (or all three) and ICNS; copy as PNG, SVG or a
    data URI.

  Every change is an edit of the text: Kode's Undo and Save.

  ![An SVG in Kode: a group chosen, its fill in the inspector, the colors used and the layers listed](docs/images/svg.png)
- **Icon Composer icons** (`.icon`): drawn by Apple's renderer, the
  `ictool` that comes with Xcode's Icon Composer (without Xcode, an
  approximation: the layers without Liquid Glass), in each appearance
  (Default, Dark, Clear, Tinted) or all six, for macOS, iOS or watchOS.
  The inspector changes the background, hides groups and layers, sets a
  group's shadow, translucency, specular highlight and opacity and a
  layer's Liquid Glass and opacity: Kode's Undo, and Save writes
  `icon.json`. The pencil opens a layer's SVG in Kode (its colors edited
  there); saving it draws the icon again. Export writes a PNG.

  ![An Icon Composer icon in Kode: its six appearances drawn by Apple's renderer, a group's shadow, translucency and specular highlight in the inspector](docs/images/icon.png)
- Works the same for a host's files (ssh://), read and written through Kode.

## Installing

Each release's `kode-plugin-images-<version>-macos-arm64.zip` (GitHub
Releases): Settings > Plugins > Install…. Needs a Kode with SDK 1.12 (the SVG editor's link to its source).

## Building

Against Kode's plugin SDK: the `KodeSdk-<version>-macos-arm64.tar.xz` of a
Kode release (`tools/fetch-sdk.sh <folder>` downloads the newest that fits
the manifest's `sdk`, with `gh`), or a Kode build's `sdk/` folder.

```sh
cmake -B build -G Ninja -DCMAKE_PREFIX_PATH=/opt/Qt/6.12.0/macos -DCMAKE_BUILD_TYPE=Debug \
  -DKodeSdk_DIR="$(tools/fetch-sdk.sh build/sdk | tail -n 1)"
cmake --build build
ctest --test-dir build --output-on-failure
cmake --build build --target all_qmllint
cmake --build build --target package-plugin   # build/kode-plugin-images-<version>-macos-arm64.zip
```

## Running

```sh
/Applications/Kode.app/Contents/MacOS/Kode --plugin-folder "$PWD/build/plugin"
```

## Releasing

Set `version` in `kode-plugin.json`, then tag it (`git tag v0.1.0 && git
push origin v0.1.0`): `.github/workflows/release.yml` builds, tests and
publishes the zip and its SHA-256 on a GitHub Release.

## Layout

- `docs/images/`: the README's images, of Kode's own icon (`assets/kode.png`,
  `kode.svg`, `kode.icon` in Kode's repository).

- `kode-plugin.json`: the manifest: a viewer for `public.image` and the
  extensions the system may not know as images; a preview for `.svg`.
- `qml/Viewer.qml`: the viewer Kode shows in a split (`ViewerRef`: saving,
  undo, zoom), its bar and tools, the stage; `CropOverlay`, `AdjustPanel`
  (a `MultiEffect` shown live, grabbed into the image when applied),
  `MarkupLayer` (marks in the image's pixels until applied); the sheets
  `ExportSheet`, `CanvasSheet`, `ResizeSheet` (Rask's `Sheet`).
- `qml/SvgViewer.qml`: an SVG's preview and editor (`ViewerRef.document`:
  its text; tools, keys, dragging); `SvgBar` (its menus), `SvgOverlay`
  (outlines, handles, a path's points, guides, measures, the pixel grid),
  `SvgRuler`, `SvgInspector`, the sheets `SvgOptimizeSheet`,
  `SvgCanvasSheet`, `SvgDocumentSheet`.
- `src/ImageEditor`: the file read and written through the SDK's `Files`,
  decoded and encoded on a worker, the edits and their history, an
  animation played.
- `src/ImageCanvas`: the image as a mipmapped texture (sharp pixels when
  zoomed in).
- `src/SvgModel*`: an SVG's document for the editor: its reading (what
  Qt does not draw), the selection and its band in the source, every edit
  as one edit of the text (`SvgModelEdit`: arranging and moving;
  `SvgModelShapes`: drawing, paths, booleans; `SvgModelIcons`: the canvas,
  exporting, optimizing).
- `src/SvgPreview`: a model drawn at the zoom (the part in view, by Qt or
  by macOS: `src/SvgSystem.mm`), and `SvgThumbnail` at an icon's size.
- `qml/IconViewer.qml`, `qml/IconInspector.qml`, `src/IconEditor`: an
  `.icon` read into a copy, rendered by `ictool`, `icon.json` edited.
- `src/ImageOps`, `src/ImageTools`, `src/SvgSource`, `src/SvgPath`,
  `src/SvgEdit`, `src/SvgOptimize`, `src/IconFile`: what needs no Kode:
  decoding, encoding, the edits, icons, the undo history; an SVG's elements
  where they are in its text, a click's shape, its paths and transforms,
  the edits of its text (copying, pasting, grouping, ordering), optimizing.
- `tests/`: their tests, and `tst_svgmodel` (`SvgModel` over a stand-in
  Kode).
- `tools/fetch-sdk.sh`: Kode's SDK from its releases.
- `.github/workflows/`: `ci.yml` (build, tests, qmllint, the zip as an
  artifact) and `release.yml` (a `v*` tag: the zip on a GitHub Release).
