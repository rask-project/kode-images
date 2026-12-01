# Images

A [Kode](https://rask-project.github.io/kode/) plugin that shows images in a
split instead of sending them to Preview or the system's app for them, and
makes the small edits an image in a project needs.

## Using it

- Open a PNG, JPEG, GIF, WebP, HEIC, TIFF, SVG, ICO… as any file: from the
  sidebar, ⌘K or the Finder. It fits the split; **⌘+ ⌘- ⌘0** (View),
  ⌘ or ⌥ with the scroll wheel, a pinch, or a double click zoom it. Past
  300 % its pixels show sharp.
- The bar: rotate, flip, **Crop** (free or a ratio; drag the frame, its
  corners and edges; Return crops, Escape cancels), **Resize** (pixels or a
  percentage, its proportions kept), **Adjust** (brightness, contrast,
  saturation, blur and a few looks, shown live, then applied), Revert to
  Saved and **Export…** (PNG, JPEG, WebP, HEIC, TIFF).
- Each edit is one step of Kode's **Undo**/**Redo**; **⌘S** saves over the
  file in its own format (SVG, GIF and ICO are only shown: export them).
- Works the same for a host's files (ssh://), read and written through Kode.

## Installing

Each release's `kode-plugin-images-<version>-macos-arm64.zip` (GitHub
Releases): Settings > Plugins > Install…. Needs a Kode with SDK 1.3.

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

- `kode-plugin.json`: the manifest: a viewer for `public.image` and the
  extensions the system may not know as images.
- `qml/Viewer.qml`: the viewer Kode shows in a split (`ViewerRef`: saving,
  undo, zoom), its bar, the stage, resizing and exporting;
  `qml/CropOverlay.qml`, `qml/AdjustPanel.qml` (the adjustments a
  `MultiEffect` shows, grabbed into the image when applied).
- `src/ImageEditor`: the file read and written through the SDK's `Files`,
  decoded and encoded on a worker, the edits and their history.
- `src/ImageCanvas`: the image as a mipmapped texture (sharp pixels when
  zoomed in).
- `src/ImageOps`: what needs no Kode: decoding, encoding, the edits, the
  undo history with a memory budget.
- `tests/tst_images.cpp`: `ImageOps`' tests.
- `tools/fetch-sdk.sh`: Kode's SDK from its releases.
- `.github/workflows/`: `ci.yml` (build, tests, qmllint, the zip as an
  artifact) and `release.yml` (a `v*` tag: the zip on a GitHub Release).
