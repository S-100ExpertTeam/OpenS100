# View rotation: turned in one place, the coordinate transform (2026-11-27)

- Status: implementation and verification of the library, the viewer and `opens100-render` are done. The rotation of gridded data (S-102, S-104, S-111) is committed separately (section 5).
- Directives: 1 (library), 18 (all platforms), 23 (checking the picture). Related: [opens100-render](2026-11-27-opens100-render.md), [R8](2026-11-24-r8-view-on-every-platform.md).

## 1. What the problem was

`Scaler` had a rotation angle (`SetRotationDegree`, `Rotate`) and the viewer turned by ±10° with the Home and End keys. But the picture was not right: sounding digits were placed on land. Because of this, `rotation` was left out when `opens100-render` was made ([opens100-render](2026-11-27-opens100-render.md)).

The cause was that rotation was implemented **half each in two places**.

- `Scaler::WorldToDevice` and `DeviceToWorld` only accepted the `rotate` argument and did not use it. That is, the coordinate transform did not know about rotation.
- The drawing side (`DisplayListPainter`) turned things by hand in seven places: for point symbols, text and the end points of segments it rotated the screen coordinates directly, and areas and lines were turned with the renderer transform (`RotateAbout`).
- **The place that was missed**: when zoomed out (scale ≥ `NewGeometryScale`), areas and lines draw paths retained in dataset coordinates with `ViewTransform()`, and this transform had no rotation. So on a zoomed-out screen only points (soundings, symbols) turned and areas (land, depth areas) did not.
- Other things were wrong as well: the offset of text rotated together with the point, the mouse position (`DeviceToWorld`) and selection did not know about rotation, and bearings (light sectors, leading lines) did not know about rotation.

## 2. Design

**Rotation is done by the coordinate transform of `Scaler`.** The drawing side does not know about rotation.

- `WorldToDevice`, `WorldToDevice_F` and `DeviceToWorld` apply the rotation: a point on the map goes to its proper place on the turned screen, and a point on the screen goes to its proper place on the map. The rotation is clockwise about the centre of the screen (`sox`, `soy`).
- Passing `rotate = false` leaves the rotation out (the coordinates as they would be if the screen were north-up). It is used where the map extent is taken again from the screen corners (`AdjustScreenMap_Internal`) and where an axis-aligned picture is turned with the renderer transform (grid images).
- The angle is normalised to 0~359. **Meaning: the picture is turned clockwise by that much = north is that much clockwise from up.** To put course 040° up, give -40 (=320).
- `mxMin`~`myMax` (the map extent) is, as before, the extent of the **unrotated** screen. `GetMap()` gives the extent that the turned screen actually shows (the bounding box of the four corners) — it is used where layers and features are filtered.
- `Scaler::NorthOnScreen(mx, my)`: how many degrees clockwise from the top of the screen north is at that point. The rotation of the view + the `NorthAngle` of the polar projection. A place that draws bearings only has to add this.
- The arithmetic at 0° is the same as before (the same expressions, the same order): the picture must be byte-identical.

What changed on the drawing side:

| Subject | Before | Now |
|---|---|---|
| Positions of point symbols, text and segment end points | Rotated by hand | The coordinates as turned by `WorldToDevice` |
| Areas and lines when zoomed in (screen-coordinate paths) | Renderer transform `RotateAbout` | No transform (the coordinates are already turned) |
| Areas and lines when zoomed out (retained paths) | **Did not turn** | `RotateAbout` at the end of `ViewTransform()` |
| Symbols rotated relative to north (`GeographicCRS`), leading lines, light sector arcs | Only the `NorthAngle` of the polar projection | `NorthOnScreen` (rotation included) |
| Text, the other point symbols, area patterns | — | Stand upright (what is read does not turn) |
| Line styles (the catalogue's line symbols) | Did not turn | Follow the line (because the coordinates are turned) |

Besides that:

- `SetMapFromScreen` (a rectangle on the screen to the view): keeps the place on the map where the middle of the rectangle was, and takes the size as the size on the unrotated screen.
- `MoveMap`: when rotated, it is not the case that "the end of the world is a vertical line on the screen", so crossing the longitude wrap is handled by keeping the centre of the view within one turn of the world. The handling at 0° is as it was.
- The direction in which `GetMap()` rotates the corners was corrected (if the screen is clockwise, the corners are anticlockwise). The rectangle is symmetric about the middle, so the bounding box is the same as before.
- The polyline filtering of `GeometryPainter` uses `GetMap()` instead of `mxMin`~`myMax` (background shapefile).

## 3. Viewer

- Three buttons on the toolbar (three pictures were drawn into `res/toolbar3.bmp`): **10° to the left** (`T11`, Home), **10° to the right** (`T12`, End), **north up** (`T13`). The north-up button is enabled only while the view is turned.
- `COpenS100View::TurnMap(degrees)` turns the two views (`gisLib`, `gisLib2`) together. Before, Home and End turned only `gisLib`.
- Status bar: after scale, latitude and longitude, `North 30°` if the view is turned (how many degrees clockwise from up north is). The two copies of the code that displays this were gathered into one `ShowViewStatus()`.
- Area zoom (`ZOOM_AREA`) uses `Scaler::SetMapFromScreen`: on a turned screen too, the rectangle drawn by dragging becomes the view.
- Feature selection box (10 pixels around the point): the size is that of the unrotated screen, the place is where that point is on the turned screen.
- Dragging to move, wheel zoom, and the latitude and longitude of the mouse position go through `DeviceToWorld` and `MoveMap`, so there was nothing to fix.

## 4. `opens100-render`

`view.rotation` (integer, -360~360, default 0) was added. The report (JSON) gives `rotation` (0~359). When it is given together with `bbox`, the extent is that of the unrotated picture, and the `bbox` of the report is the extent that contains the turned picture. Documentation: [apps/render/README.md](../../apps/render/README.md).

## 5. Gridded data (S-102, S-104, S-111)

The rotation in `CoverageDataset.cpp` is **committed separately**: while this work was being done, other work was changing the same file.

- Grid images (S-102 depth colours, images resampled in the polar projection) are drawn as rectangles aligned with the axes of the screen. When rotated, they are placed with unrotated coordinates (`rotate = false`) and turned with the renderer transform. The check that skips a strip because it is off screen is not made when rotated.
- Symbols relative to north (S-111 arrows) add `NorthOnScreen`.

Until this commit goes in, in a rotated view the grid images do not turn and the direction of the arrows is off by the rotation (the position of the arrows is right). Nothing has been checked by drawing gridded data rotated.

## 6. Verification

- **At 0° the picture is as it was.** Windows Debug x64 and Release x64: 62 pictures are the same as before the change (0% differing pixels). Linux: four `opens100-render` pictures are byte-identical.
- New tests (Windows: of 237 in total, 233 pass and 4 are skipped):
  - `ScalerRotation.TurnsThePictureClockwiseAboutTheCentreOfTheScreen`: at 90° north is to the right, the centre stays where it is, `rotate=false` gives no rotation, angle normalisation.
  - `ScalerRotation.ScreenToMapUndoesMapToScreen`: round trip at six angles, `GetMap()` contains every point of the screen, `MoveMap` and `SetMapFromScreen` are right on a turned screen.
  - `RenderSmoke.ATurnedViewTurnsTheWholeChart`: draws a harbour cell at two scales, zoomed out and zoomed in, at 0°, 90°, 30° and 360°. 360° does not differ from 0° by a single pixel. The 90° picture, compared with the pixels of the 0° picture moved a quarter turn about the centre, differs in 9.4% (zoomed out) and 1.1% (zoomed in) of the pixels — that is the amount of the text, symbols and patterns that stand upright and of the edges of lines. Before the fix, areas did not turn when zoomed out, so this value would have been large (not measured).
- Pictures looked at by eye: Windows `rotation_out_030.png` and `rotation_in_030.png`, and the 30° picture of `opens100-render` on Linux (Busan harbour, 1:8 000) — the sounding digits are on the water and the text stands upright.

## 7. What could not be verified

- **The viewer screen.** It was built and it runs. The look of the toolbar buttons, and whether dragging to move, selection and area zoom are right on a turned screen, were not looked at on screen.
- Rotation in the polar projection, rotation of products other than S-101, rotation of the exchange catalogue and of System Database charts.
- Rotation of gridded data (section 5).
- Overlap of text and symbols when rotated: the places of the things that stand upright change, so where they overlap differs from 0°. Nothing was adjusted.
- The layer information box (the layer extent rectangle of `LayerManager`) is drawn, when rotated, as an axis-aligned rectangle joining the two corners of the extent. Not fixed.
