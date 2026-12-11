# Images — the SVG editor

An SVG opens in Kode as its preview (View > Show Source: its text). What
the preview edits it edits in the text, through the document: each change
one undo step of Kode's, saved as any edit. Nothing is kept beside the
text but what a view needs (the selection, elements hidden while looking).

The editor beyond choosing and recoloring an element, in stages, each
tested before the next (`tests/tst_svgedit`, `tests/tst_svgmodel`).

## 1. Principles

- The text is the model. An edit is the smallest change of the text that
  does it, made by `src/Svg*` (no Kode, tested) and applied as one edit
  (`svg::difference()`). The rest of the text, its formatting and comments,
  stays as written.
- Geometry changes go into the element's `transform`, before what it has
  (in its parent's units), unless asked to be made into its geometry
  (Apply Transform).
- While dragging, the copy drawn changes, not the text: one undo step when
  the drag ends.
- Kode's shortcuts stay Kode's except where an SVG editor's are expected
  and only while the preview has the focus (⌘D, ⌘G, ⌘[ ⌘], ⌘C ⌘X ⌘V ⌘A).
- Drawn by Qt's `QSvgRenderer` (SVG Tiny 1.2 and more); what it does not
  draw is told (section S8).

## 2. Stages

| Stage | Status |
|---|---|
| S0 — Remove and move: Delete, a drag, the arrows | ✅ |
| S1 — Selection: several, a rectangle, hover, ⌥click below, Tab, same color; the source | ✅ |
| S2 — Editing: duplicate, copy and paste, order, group, flip, align and distribute | ✅ |
| S3 — Transforming: handles to resize and rotate, X Y W H, geometry, Apply Transform | ✅ |
| S4 — The inspector: opacity, stroke, id and label, classes, text, gradients, where a value comes from | ✅ |
| S5 — Drawing and paths: shapes and text drawn, a path's points, booleans, stroke to path | ✅ |
| S6 — Precision: pixel grid and snapping, smart guides, measuring, rulers, the pointer's place | ✅ |
| S7 — Icons: backgrounds, sizes, currentColor, the canvas, exporting, copying | ✅ |
| S8 — Clean-up: optimize, what Qt does not draw, title and description | ✅ |
| S9 — Drawn by the system: View > Draw with macOS | ✅ |

### S0 — Remove and move ✅

Delete or Backspace (or Remove in the inspector) takes the element out
with its line when alone on it; a drag (from inside the element chosen, or
from another shape, which is chosen) or the arrows (Shift: 10) move it: a
`translate()` before its transform, added to a leading one. The canvas
scrolls by the wheel and the scroll bars only (`acceptedButtons`).

### S1 — Selection ✅

- Several elements: ⇧click adds or takes one; a drag from where nothing is
  chosen draws a rectangle choosing what it touches (⇧: added). The
  primary one (the last chosen) is the inspector's.
- The element under the pointer outlined, in the canvas and the layers.
- ⌥click: the shape under the one chosen at that point (again: the next).
- Tab, ⇧Tab: the next and previous shape; ⌘A: every shape; Escape: the
  group around, then nothing.
- Select Same Fill, Same Stroke (the inspector's buttons beside each).
- The source: the element chosen is the editor's selection in the text
  (`Workspace.activeView`, SDK 1.12) and its lines a band (SDK 1.6), so
  Show Source lands on it; back in the preview, the element at the caret is
  chosen.

### S2 — Editing ✅

- Duplicate (⌘D): a copy after each, ids made unique, moved by 10 pixels
  of the image.
- Copy, Cut, Paste (⌘C ⌘X ⌘V): the elements as an SVG document
  (`image/svg+xml` and text: other apps paste them), pasted after the
  primary one or at the end; an SVG file's elements too.
- Order: Bring Forward/Backward (⌘] ⌘[), to Front/Back (⇧⌘] ⇧⌘[), among
  its siblings; a layer dragged in the layers (to before or after another,
  into its group).
- Group (⌘G) the elements of one parent, Ungroup (⇧⌘G): the group's
  transform before each child's, its presentation attributes to children
  without them.
- Flip Horizontally/Vertically (⇧H, ⇧V) about the selection's center.
- Align (left, center, right, top, middle, bottom) to the selection's
  bounds, or to the canvas when one element; Distribute horizontally and
  vertically (three or more).

### S3 — Transforming ✅

- Eight handles around the selection resize it (⇧: proportions kept, ⌥:
  about its center), one above it rotates it (⇧: by 15°); drawn moved while
  dragged, written once.
- The inspector's X, Y, W, H (the selection's bounds in the view box's
  units): typed values move and scale it; the element's own geometry
  attributes (x, y, width, height, r, cx, … points, d) edited as text.
- Apply Transform: the element's transform made into its geometry (a path
  and polygon by any affine map; a rect and ellipse when not rotated nor
  skewed, a circle when scaled evenly; else turned into a path).

### S4 — The inspector ✅

- Opacity, fill-opacity, stroke-width, stroke-linecap, stroke-linejoin,
  stroke-dasharray.
- The id (renamed with its references: `url(#…)`, `href="#…"`), the label
  (`inkscape:label`), the classes.
- A `<text>`'s content (when it is text alone), font family, size, weight.
- A gradient fill's stops: offset, color, opacity; added and removed.
- The inspector is as wide as its left edge is dragged (kept); its layers'
  groups collapse and expand (opened again when something in them is
  chosen).
- A right click on a shape or a layer: a menu of what can be done to the
  elements chosen (the bar's and the keys' actions).
- An inherited value says where from: a group above (a click chooses it)
  or a style sheet.

### S5 — Drawing and paths ✅

- Tools (V select, R rectangle, O ellipse, L line, T text): a drag draws
  the shape (⇧: a square or circle, a line by 45°) in the primary element's
  group (else the root), filled as the last shape drawn; text at a click,
  typed in place at once. A text's content is typed where it is drawn too
  (a double click on it, or Return; Escape leaves it as it was).
- A path's points (double-click a path, Return; Escape leaves): anchors and
  control points dragged, a point removed (Delete), one added by a double
  click on a segment. Written as absolute commands.
- Union, Subtract, Intersect, Exclude two or more shapes into one path (in
  the bottom one's place, its look kept).
- Stroke to Path: the stroke made a filled path (`QPainterPathStroker`).
- Convert to Path: a shape as a path.

### S6 — Precision ✅

- A pixel grid past 800%, snapping to it while moving and resizing.
- Smart guides: the moving bounds snap to other shapes' edges and centers
  and the canvas', the lines shown.
- Measuring: ⌥ held over a shape shows the distances from the selection.
- Rulers at the top and left, in the view box's units.
- The pointer's place, at the preview's bottom left.

### S7 — Icons ✅

- The canvas over a checkerboard, white or black (the bar).
- The icon at 16, 24, 32 and 64 points beside the inspector's colors.
- Make Monochrome: every color as `currentColor`.
- The canvas: Fit to Content (the view box around what is drawn),
  Canvas Size… (width, height, view box), Center Content.
- Export: PNG at 1×, 2×, 3×, all three (name, name@2x, name@3x), ICNS.
- Copy as PNG, as SVG, as a data URI.

### S8 — Clean-up ✅

- Optimize…: metadata, editors' namespaces and attributes, comments, empty
  groups and unused definitions removed, numbers rounded (precision
  chosen), colors shortened; its saving in bytes shown before it is made.
- What Qt's renderer does not draw: its warnings while reading (`qt.svg`,
  caught by a message handler while the text is read), a warning button in
  the bar listing them; a click draws with macOS (S9).
- Title and description (`<title>`, `<desc>`) edited.

### S9 — Drawn by the system ✅

macOS draws SVGs itself: `NSImage(data:)` reads them through
`_NSSVGImageRep`, which draws CSS (classes, `<style>`) and filters (a blur
included) that `QSvgRenderer` leaves out (checked with a small Swift
program over such files). View > Draw with macOS (or the bar's warning
button) draws the preview's tiles so (`src/SvgSystem.mm`, an `NSImage`
drawn into a `CGBitmapContext` over the tile's pixels); choosing, outlines
and handles still come from Qt's reading, so a shape only CSS places is
chosen where Qt sees it.

## 3. Left out

- Booleans and Stroke to Path go through `QPainterPath`, which turns
  curves into line segments: the path is right but longer than a drawing
  app's.
- Text is edited as a whole: no `<tspan>` layout, no text on a path.
- Gradients are edited by their stops; their direction and the
  gradientTransform stay in the text.
- Masks, clip paths, patterns, filters and markers are kept and drawn, not
  edited.
