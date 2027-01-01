# R6: Skia backend design

Written 2026-11-19. User request: "R6 Skia design". This fleshes out the R6 row of the [render separation design](2026-11-17-render-separation-design.md) ("implement `IRenderer` with Skia, compare against the D2D result within a tolerance, remove D2D once it passes"). It follows directive 24 (Skia as the single backend; D2D, as the reference during the transition, is touched as little as possible), 22 and 25 (SOLID, modern C++), and 23 (verification on screen).

**Status: the five items in section 5 were decided as recommended on 2026-11-19 ("start as recommended"). R6-0 is done; R6a is next. Progress is recorded in section 8.**

## 1. What exists now and what does not

Up to R5, shared code (`DisplayListPainter`) decides "what goes where", and for 808 cells Windows and Linux produce the same call sequence (identical hashes). What remains is implementing the ten primitive operations (`IRenderer.h`) with Skia; three of them were left as "the backend knows the shape", so there is a lot to implement.

| `IRenderer` operation | When moved to Skia | Assessment |
|---|---|---|
| `SetTransform` | Multiply `SkMatrix` step by step | Easy |
| `StrokePath` (path, retained path), `Retain` | `SkPath` (`SkPathBuilder`), stroked with `SkPaint`. The width is fixed in device pixels, so it is divided by the scale of the transform. Dashes use `SkDashPathEffect` (multiples of the width → absolute lengths) | Easy |
| `FillPath` colour | Even-odd rule, anti-aliasing off | Easy |
| `MeasureText`, `FillText` | `SkFont`. **Where the font comes from is one of the Decisions** (section 5, item 2) | Medium |
| `DrawSymbol` | **The code that reads and draws symbols exists only on Windows** | Large |
| `FillPath` pattern (catalogue area fill, symbol tile) | The same symbol code as above + building the tile | Medium (after symbols) |
| `StrokeLineStyle` | The code that builds the line style strip and lays it along the line is tied to Direct2D | Large |

### 1.1 What the Direct2D backend relies on (findings)

- **Symbols**: `S100Engine/SVGReader` reads the catalogue SVG and turns it into `ID2D1PathGeometry`. The range it reads is narrow — it looks only at the direct children of `<svg>`; for `path` only absolute-coordinate `M`/`L`; besides that `rect` (the layout box and ordinary rectangles) and `circle` (the pivot and ordinary circles). Curves, arcs, relative coordinates, nested `<g>`, `line`/`polyline`/`polygon`/`ellipse`, `transform` and `stroke-dasharray` are either not read, or read and not used. For colour, the last word of `class` (starting with `f` means fill, otherwise stroke; the rest is the colour token) is resolved against the current palette at draw time. The stroke width is fixed at mm × 0.03937 × 96 pixels (unchanged when zooming in), and the symbol scale is pixels/mm. A missing symbol is drawn as `QUESMRK1`.
- **Line styles**: for each style one strip is drawn in advance as a WIC bitmap (dashes are 1-pixel lines — the pen width is not used; symbols use the symbol drawing above). `S100Render::DrawBitmapOnLine` applies a rotation transform for each segment and pastes the strip repeatedly. If a segment's length is an exact multiple of the strip length, that segment is not drawn, and if it is shorter than 20 pixels a thin dashed line is used instead. Off-screen segments are not filtered out.
- **Area fill patterns**: the tile size is set from the lattice vectors, and a WIC bitmap with the symbol drawn at the corners, in 4 places (or 5), is used as a repeating brush (nearest-neighbour sampling). It is rebuilt when the palette changes.
- **Text**: DirectWrite; the font is the display font from the viewer settings (default "Malgun Gothic"), regular weight, upright or italic. The size is truncated to an integer.
- **Surface**: a single `ID2D1DCRenderTarget`. The viewer draws to an `HDC`, and the picture test (`RenderSmoke`) draws to a GDI DIB and writes a PNG with GDI+.
- **Build**: the above (all of `S100Engine`, `D2DRenderer`, `LayerManager`) is not in any CMake target. It is built only from the Visual Studio solution. `IRenderer.h` and `DisplayListPainter` are in `opens100::portrayal`.

### 1.2 What is already platform-neutral

- Colour profile: `S100_ColorProfile::ReadFile` (`portrayalcatalogue`).
- Line style XML: `PortrayalCatalogue::GetLineStylesByPugiXml` → `S100_LineStyle`, `S100_CompositeLineStyle`.
- Symbol fill XML: `S100_SymbolFill::ReadFileByPugiXml`.
- **Missing: a neutral SVG reader.** `Portrayal::ResourceStore` is an interface that only hands over file paths, and its only implementation is `S100PCManager` (Windows).

### 1.3 Direct2D drawing that does not go through `IRenderer`

Even if Skia draws every instruction, D2D cannot be removed while the following remain. This is outside the scope of R6 and is handled in R7 (section 6).

| Where | What | What is needed to move it |
|---|---|---|
| `LayerManager` | Frame begin and end, traversal of cells and priorities | Traversal in neutral code (3.5) |
| `DepthSuppression` | S-98 depth suppression (`PushLayer` geometry mask) | A clip in `IRenderer` |
| `CoverageDataset` | S-102 and S-104 rasters, depth contours, S-111 arrows | Image drawing in `IRenderer` |
| `S100ExchangeCatalogue` | Exchange set coverage outlines and text | Possible with the existing operations |
| `S100EditRender` | Edit vertex handles | Possible with the existing operations |
| `ExchangeCatalogue`, `GISLibrary::DrawScaleBar`, `S100Render::DrawScale`, `BackgroundLayer` | Has no callers or is commented out | Delete |

## 2. The Skia port in vcpkg

I read `ports/skia` in the local vcpkg (baseline `6cf5a361`, the same as this repository's `builtin-baseline`).

- Version 148. Supports: `!(windows & arm32) & !mingw`. CMake target `unofficial::skia::skia`; the modules are `unofficial::skia::modules::*`.
- The default features are heavy: `dng`, `fontconfig` (Linux), `freetype` (except Windows and macOS), `gl`, `harfbuzz`, `icu`, `jpeg`, `png`, `webp`.
- **Turn the default features off and turn on only what is needed**: `png` (to write pictures to files), and, depending on the font decision (section 5, item 2), `freetype` (+ `fontconfig` if system fonts are used on Linux). GPU (`gl`, `vulkan`, `direct3d`, `metal`) is not turned on — 3.1.
- Without `harfbuzz` and `icu`, text shaping (Arabic script, Indic scripts) and bidirectional layout do not work. Hangul, Han characters and Latin script work by placing glyphs one at a time. DirectWrite does shaping today, so this is **a capability the Skia side loses**. It is added later as a single port feature (`render-skia-shaping`).
- Skia 148 is in the middle of making `SkPath` an immutable value (Milestone 144 release notes: paths are built with `SkPathBuilder` or factories). Only `SkPathBuilder` is used from the start.
- **Measured (R6a, 2026-11-20)**: building `skia[core,freetype,png]` takes 4.7 minutes on this PC (x64-windows, debug+release) and 3.9 minutes on Ubuntu 24.04 in Docker (x64-linux). Installing the whole repository manifest together with `render-skia` for the first time takes 7.2 minutes (other dependencies from the cache). `skia.dll` is 5.6 MB. What comes along: abseil, expat, freetype (+ bzip2, brotli, libpng, zlib), and on Windows dlfcn-win32 and opengl (registry headers). Much lighter than expected — thanks to leaving out GPU, ICU and HarfBuzz.
- **Font manager (confirmed in R6c)**: `SkFontMgr_New_Custom_Empty()` (`include/ports/SkFontMgr_empty.h`) creates a FreeType manager with no system fonts, and `makeFromData` reads the font files. The same route is used on Windows (the DirectWrite manager is not used).

## 3. Design

### 3.1 The surface belongs to the application; the renderer receives only an `SkCanvas`

```cpp
namespace s100::render {
    class SkiaRenderer final : public IRenderer {
    public:
        SkiaRenderer(SkCanvas& canvas, const SkiaResources& resources);
        // IRenderer ...
    };
}
```

- The renderer does not know whether the canvas is CPU raster or GPU. Creating the surface and presenting it on screen is the caller's job (single responsibility, dependency inversion).
- **R6 uses CPU raster only.** Reasons: (1) the current reference pictures are software-rendered (`S100_RENDER_SOFTWARE`), so the comparison target is the same. (2) GPU backends differ per platform (GL, Vulkan, Metal, D3D) and enlarge the package dependencies. (3) The viewer already draws to an `HDC` today — creating the Skia raster surface on top of DIB memory leaves the `Draw(HDC)` contract as it is. GPU is a matter of the application creating the canvas that way; when it becomes necessary, speed is measured and then it is decided.
- No colour space is specified (sRGB values are blended as they are). Direct2D does that today.
- Text anti-aliasing is greyscale. LCD subpixel is not used (it depends on the surface and the screen).

### 3.2 Symbols, line styles, patterns: write a new neutral model, and lower the drawing to the path operations of `IRenderer` (recommended)

Today `DrawSymbol`, `StrokeLineStyle` and pattern fill are "the backend knows the shape". Writing the same thing once more in the Skia backend would make two copies of the S-100 logic (which is what R5 removed). Options:

| | (a) Neutral symbol model + shared drawing | (b) Skia's SVG module (`SkSVGDOM`) |
|---|---|---|
| Reading SVG | Directly with pugixml (already a dependency). Catalogue SVG is the narrow subset defined by S-100 Part 9 (SVG Tiny) | Skia reads it |
| Colour tokens | `class` → token → palette, resolved at draw time (the same way as now) | Build CSS for each palette, insert it into the SVG and read it again (the way the web implementation does it) |
| Fixed width (unchanged when zooming in) | It is our code, so as is | Not a rule in SVG, so it needs separate handling |
| Same picture as D2D | High (same model, same rules) | Low |
| Dependencies | None | Skia module svg (+ its dependencies) |
| Other backends (future) | Used as is | Skia only |

**Recommendation: (a).** A new neutral model `SymbolPicture` (a list of shapes: closed and open polylines, circles, each with fill/stroke, colour token, width in mm, opacity; plus the box and the pivot) is placed next to `opens100::portrayal`, and the drawing is done by shared code with `IRenderer`'s `FillPath` and `StrokePath` (+ circles). The Skia backend does not know what a symbol is.

- The D2D side is not touched. `D2DRenderer::DrawSymbol` draws with `S100PCManager` as it does now (directive 24: as little as possible). `IRenderer`'s `DrawSymbol`, `StrokeLineStyle` and pattern `Fill` disappear from the interface and move into the painter when D2D is removed (R7). Until then the Skia backend receives these three operations and passes them to shared code (`SymbolPainter`, `LineStylePainter`, `PatternTile`) — a thin forwarding.
- **Reading range**: first read **the same range** as the current `SVGReader` (for the comparison to be meaningful). Widening it (curves, `<g>`, `polyline`, etc.) is done separately — first count whether any catalogue symbols are currently drawn with parts left out (not counted).
- **Pattern tile**: the tile is recorded as an `SkPicture` and used as a repeating shader (it is vector, so it does not blur when zoomed). Patterns are fixed in device pixels, so the shader's local matrix is given the inverse of the current transform (the same rule as the D2D backend).
- **Line styles**: the strip is kept not as a bitmap but as "a layout of dashes and symbols", and the computation that places it along the segments (`LineStylePainter`) calls `StrokePath` and the symbol drawing. Whether to follow D2D's current quirks is settled by the decision in section 5, item 4.

### 3.3 Text

`TextFont` holds only size and slant; the font belongs to the backend (`IRenderer.h`). The Skia backend receives the fonts through `SkiaResources`.

- A character missing from a font is looked up in the next font (in list order). The fallback that DirectWrite used to do is done by hand.
- If the values of `MeasureText` differ from DirectWrite, text positions (centre and right alignment) change. With the same font file the character widths are almost the same, and the height (what is taken as the line height) must be matched — start with ascent + descent + line gap and correct it by checking against the D2D values.
- The size is truncated to an integer like D2D (to match the current pictures. The "truncation" item in section 9.3 of the render separation design stays as it is).

### 3.4 The owner of retained paths

`DisplayListPainter` builds curve and area paths once in a slot on the geometry (`renderAttachment`). If two backends draw the same dataset (the comparison test), the Skia painter picks up a path that D2D built and hands it to `SkiaRenderer`, and the backend, following "do not draw someone else's path", **draws nothing**. This is a limitation that section 3.1 of the design document noted in advance.

**Fix (R6a)**: record the renderer that built the path alongside it in the slot, and rebuild if it differs. If the comparison test does not alternate the two backends on one dataset but draws to the end with one backend and then moves to the next, the rebuild happens only once.

### 3.5 Drawing traversal in neutral code

To produce pictures on Linux, "which instructions in which order" must be neutral. Today that traversal is in `LayerManager` (Windows, MFC), and the consumer example and the tests walk the display list in storage order (not the order for a picture).

- Move the traversal of `LayerManager::DrawS100Layers` (priority → layer → kind) into a single function in `opens100::portrayal` and have `LayerManager` call it. **The D2D pictures must be identical** (808 cells).
- It is the same place that R4b (the cross-cell merge sort that also includes display planes) touches. In R6 the order is **only moved, not changed**. R4b then becomes a matter of changing that one function.
- Depth suppression (`DepthSuppression`) needs a clip, so it is left out of R6's Skia pictures. Whether the KOR TDS 808-cell comparison is unaffected, because suppression is not switched on under its conditions, **must be checked** (not checked).

### 3.6 Targets and port features

```
opens100::portrayal      IRenderer.h, DisplayListPainter, (new) SymbolPicture·SymbolPainter·
                         LineStylePainter·PatternTile, drawing traversal   ← does not know Skia
opens100::render-skia    SkiaRenderer, SkiaResources, PNG writing helper   ← unofficial::skia::skia
```

- CMake option `OPENS100_BUILD_RENDER_SKIA` (default OFF), port feature `render-skia` (not a default feature, depends on `portrayal`, `skia` with `default-features: false`).
- Visual Studio solution: `OpenS100Tests` links `render-skia` and produces D2D and Skia pictures in the same process. The viewer (`OpenS100`) is not changed in R6.
- Consumer example: an optional argument such as `--png` draws one cell and writes it to a file. It becomes the first picture produced on Linux.

## 4. Verification: what counts as "the same picture"

Skia and Direct2D differ in anti-aliasing and text rasterisation, so they cannot be byte-identical. Instead it is looked at in layers.

1. **Call sequence** (already exists): the recording renderer's hash is the same across platforms. If Skia is wrong, it is the primitive operations that are wrong.
2. **Small per-operation pictures**: small scenes that use only one operation (colour fill, solid line, dashed line, arc, rotated symbol, pattern, text) are drawn with both backends and compared. The cause of a mismatch is visible at a glance.
3. **Per-kind cell pictures**: the 808 cells are drawn with areas only, lines only, symbols only and text only, and compared per kind (done by filtering the kind in the visitor). The full picture is compared too.
4. **A person looks** (directive 23): cells are picked in order of largest difference, and a page with the D2D, Skia and difference pictures side by side is made for the user to look at.

Comparison figures (per cell):
- **Fraction of changed pixels**: the fraction of pixels that differ by more than 16/255 in any channel.
- **Fraction after forgiving a 1-pixel shift**: if a close colour exists within the 3×3 neighbourhood in the other picture, it counts as the same. Anti-aliasing differences disappear here, and missing shapes, wrong colours and wrong positions remain.

**The tolerance is not fixed in advance.** The distribution is looked at in the first measurement (R6a's colour fills and solid lines) and per-kind thresholds are written in this document. Expectation (not measured): fills without anti-aliasing are nearly the same to within about one row at the boundary, strokes differ only at edge pixels, and text differs the most.

**Skia pictures across platforms**: even the same Skia can give different pixels depending on the CPU instruction set and the floating-point path. The Windows and Linux Skia pictures are also compared with the same figures as above, and byte identity is not expected.

**Performance**: `RenderSmoke`'s times (first draw, next 4 frames) are produced for Skia too. D2D software rendering (17.95 s for the next 4 frames of 150 cells) is the baseline. The target figure is set after the first measurement.

## 5. Decisions (2026-11-19, all as recommended)

1. **How to draw symbols, line styles and patterns** — recommended: (a) write a new neutral model and have shared code draw with path operations (3.2). Alternative: Skia's SVG module.
2. **Where the fonts come from**
   - (A) Look them up by name in the platform's font manager (DirectWrite on Windows, CoreText on macOS, fontconfig on Linux). Closest to the current picture on Windows. The picture differs per platform and depends on the installed fonts. Linux gains a `fontconfig` dependency.
   - (B) **Recommended**: the application passes font files (an ordered list, including fallbacks). They are read with FreeType on every platform. The pictures are closest across platforms, nothing relies on installed fonts, and it is the same in WASM. The viewer has to turn the font name in its settings into a file to pass (by looking in the Windows fonts folder). The package does not ship fonts — "Malgun Gothic" cannot be redistributed, and all the repository has is the Droid Sans and Open Sans of some catalogues (no Hangul).
   - Test font: with (B), the text tests can be pinned to the repository's Open Sans (Hangul separately).
3. **Where R6 ends** — recommended: up to "Skia draws the 808 cells without a screen, the difference from D2D is within the set threshold, and pictures come out on Linux too". Switching the viewer to Skia, moving the direct drawing of 1.3 and deleting D2D is split off as R7.
4. **Whether to follow D2D's current quirks** — recommended: follow the intent of the picture, fix obvious defects, and record what was fixed as "known differences" so that they are told apart in the comparison. What this applies to:
   - Line style: a segment whose length is an exact multiple of the strip length is not drawn (treated as a defect → draw it).
   - Line style: dashes are drawn 1 pixel wide regardless of the pen width (following the catalogue's width would change the picture noticeably → **match 1 pixel first**, and ask separately about applying the width).
   - Line style: the strip restarts from the beginning on every segment (the pattern breaks at bends → as is, first).
   - The area, line and text items in section 9.3 of the render separation design (no hatch or pixmap fill, truncated text size, etc.) belong to the shared painter, so they are the same in Skia.
5. **Scope of dependencies** — recommended: `skia[core,png]` + (if 2B) `freetype`. GPU, ICU, HarfBuzz, JPEG, WebP and DNG are left out. Text shaping (Arabic, Indic) as a later feature.

### 5.1 Additional decisions (2026-11-20)

Decided with the user after R6c:

6. **D2D is not kept, not even for Windows.** Keeping D2D as the Windows backend behind `IRenderer` was considered and rejected. If it were kept, there would be two sets of pictures (they already differ: full-circle arcs, the corners of 20 symbols, the darkness of text), one more copy of the S-100 logic for symbols, line styles and patterns would remain in `S100Engine`, `DrawSymbol`, `StrokeLineStyle` and pattern `Fill` could not be taken out of `IRenderer`, and verification would be needed per backend. It is deleted in R7, as directive 24 says.
7. **GPU is used at the viewer's surface. The renderer stays as it is.** `SkiaRenderer` receives only a canvas, so CPU raster and GPU are the same code. The CPU path is kept — it produces pictures where there is no GPU (servers, Docker, CI), verifies with the same picture across platforms, and is the place to fall back to on a PC where GPU initialisation fails. GPU backends are optional features of the port (not put in the default features).
9. **(From the R6f measurements. Decided 2026-11-24: keep a Skia overlay port in the repository — 8.8)** On Windows, the Skia that vcpkg builds with MSVC has a CPU raster 5.6 times slower than the GCC build (section 8.6). To move the viewer to Skia in R7, either a way to build Skia on Windows with clang-cl (a port overlay or a triplet) must be opened first, or the GPU surface must be the default.
8. **Order**: R6 finishes with CPU raster. Frame times are measured in R6f. When the viewer's surface is decided in R7, those figures decide whether GPU is the default, and the GPU backends to use on Windows (Direct3D, OpenGL, Vulkan) are investigated (not done yet). If performance falls short, D2D is not revived; the Skia side (GPU surface, the transform cost of retained paths, a symbol cache) is fixed instead.

## 6. Phases

Each phase is a commit unit in which the build and the tests pass. "D2D picture identical" is the same 808-cell byte comparison as up to now.

| Phase | Content | D2D picture | When finished |
|---|---|---|---|
| **R6-0** ✔ | Preparation: drawing traversal as a neutral function (3.5), owner mark on retained paths (3.4) | Must be identical | A meaningful clean-up even without Skia. A place for R4b appears |
| **R6a** ✔ | Port feature, CMake target and solution hookup; measuring Skia build time and size. `SkiaRenderer`: transform, strokes (solid, dashed, arc), retained paths, colour fill. PNG writing. Comparison tool (the figures of section 4 and a side-by-side view) | No change | **First picture on Linux** (colour areas and lines). The tolerance for fills and strokes is set |
| **R6b** ✔ | `SymbolPicture` (neutral SVG reader) + `SymbolPainter`. Skia's `DrawSymbol` | No change | Point symbols |
| **R6c** ✔ | Text: passing fonts, fallback, matching the measurement | No change | Text |
| **R6d** ✔ | Patterns: catalogue area fills and symbol tiles | No change | Areas complete |
| **R6e** ✔ | Line styles: neutral layout computation + drawing | No change | All six kinds |
| **R6f** (measurement ✔, awaiting the user's confirmation) | Full comparison of the 808 cells, the user checks the cells with large differences, performance measurement, cross-check of the Windows and Linux Skia pictures | No change | R6 completion verdict |
| R7 (separate) | Clip and image in `IRenderer`, moving the direct drawing of 1.3, the viewer on a Skia surface, removing D2D and `S100Engine`, taking `DrawSymbol`, `StrokeLineStyle` and pattern `Fill` out of the interface | Not applicable | Directive 24 complete |

R6b to R6e are almost independent of one another, so their order can be changed. Symbols (R6b) are a prerequisite for patterns and line styles.

Sense of the amount of work (estimate, not measurement): R6-0 small to medium, R6a medium (the build hookup is the variable), R6b medium, R6c medium, R6d small, R6e medium to large, R6f medium (including the human check).

## 7. Risks and unknowns

- **Skia build**: time and size have not been measured. Without the vcpkg binary cache, the first install in CI and on the consumer side gets long. That is why `render-skia` is kept out of the default features.
- **Skia API churn**: names change with every version (paths, font manager). `render-skia` can break every time the vcpkg baseline is raised. The files that use Skia headers are confined to a few, such as `SkiaRenderer.cpp` (public headers have only a forward declaration of `SkCanvas`).
- **Text**: the part that will differ most. Even with the same font file, DirectWrite and FreeType differ in hinting and rasterisation. A separate tolerance is kept for text alone.
- **Boundaries of fills without anti-aliasing**: the rule for when a pixel centre lies exactly on an edge may differ per backend. Whether one-row gaps or overlaps appear between neighbouring areas is looked at first with the small per-operation pictures.
- **Fixed-width strokes**: Skia has no "width independent of the transform" other than 0 (hairline). R6a **strokes the path after converting it to device coordinates** from the start (`SkPath::makeTransform`) — the width and the dash lengths are then device pixels as they are. Retained paths are also transformed on every draw, so there is a cost. Performance is measured in R6f and, if it is a problem, compared with the approach of dividing the width by the scale.
- **macOS**: cannot be checked on this PC. CI is run manually (directive), so the user has to run it.
- **Actual range of the catalogue symbols**: counted in R6b (section 8.3). S-101 is within the range read today; S-131, S-411 and S-412 have some outside it.

## 8. Progress record

| Date | Content | Commit | Verification |
|---|---|---|---|
| 2026-11-19 | Wrote the design draft. Investigated: difficulty per `IRenderer` operation, the resources the D2D backend relies on, drawing that does not go through `IRenderer`, the features of the vcpkg Skia port (148) | (document only) | No code change. Skia was not built |
| 2026-11-19 | **R6-0 preparation**. ① New `DrawingOrder` (`opens100::portrayal`): `CollectInstructions` (gathers the instructions the view shows, by priority and kind), `SuppressSharedCurves` (a curve shared by several line instructions is drawn only once, by the higher priority — formerly `LayerManager::SuppressS101Lines`), `PaintPriority` (one priority in the order areas, lines, rays, paths, points, text). `LayerManager` calls these three and keeps, as its `DrawingStages` implementation, only what Direct2D has to do between batches (view transform, S-98 depth suppression). The gathering, which existed as the same code twice (`DrawS100Layer`, `SetDrawingInstruction`), became one (`LayerManager.cpp` is 437 lines shorter). ② `IRenderer::Backend()`: retained paths and measured text sizes record the backend that made them, and are rebuilt when another backend draws (3.4). ③ The consumer example and the tests draw not in storage order but in **frame order** (gather → suppress → priorities) | a2d91cdb | **D2D pictures**: the KOR TDS 808 cells are byte-identical to the reference (`base_sw`). **Painter output**: all 808 cells have identical hashes on Windows (MSVC) and Linux (GCC) — the counts differ from before because they are now per frame: 2,335,705 symbols, 93,154 texts, 383,168 fills, 687,295 strokes, 10,015 line styles. The display list hashes are identical too. Tests 215/218 (new test `DrawingOrder.SampleCellFrameIsPaintedInOrder`, golden `73fcde194fa8c275`; also confirmed that paths and sizes are rebuilt when another backend draws). Time was not measured (the drawing calls are unchanged and a few virtual calls were added). Unverified: the pictures of drawing a batch of cells (`DrawS100Layers`) and of the `onIC` path — the 808-cell test does one cell at a time, so it only goes through `DrawS100Layer` (the three paths use the same `PaintPriority` and `CollectInstructions`). The viewer screen, macOS, CI |

| 2026-11-20 | **R6a Skia build and first picture**. ① Port feature `render-skia` (the repository manifest and `ports/opens100`), CMake option `OPENS100_BUILD_RENDER_SKIA` (default OFF), target `opens100::render-skia` (new directory `RenderSkia`). ② `SkiaRenderer(SkCanvas&)`: transform, strokes (solid, dashed, arc), retained paths, colour fill (even-odd rule, no anti-aliasing). Symbols, line styles, pattern fills and text are not drawn but counted (`NotDrawn`). ③ `SkiaImage`: an in-memory surface (N32 premul, no colour space) and PNG writing. ④ New `ColorPalette` (`opens100::portrayal`): reads one palette from the catalogue's colour profile file and answers the colour of a token — there was no way to get colours on the side that has no backend. ⑤ Consumer example `--png <directory>`: frames to pictures. The example's view was made the same as the viewer's (`SetMapFromScreen` after `SetMap`: the map extent is the extent the screen shows) — the scale changed, so the number of instructions in a frame differs from R6-0. ⑥ Comparison tool `tools/compare-pictures.py` (the two figures of section 4, side-by-side view). ⑦ D2D reference pictures: `S100_RENDER_PRIMITIVES=paths` in `RenderSmoke.DrawsCellsFromEnvironment` — `PathsOnly` in the test (an `IRenderer` that lets only path strokes and colour fills through) is put in front of `D2DRenderer` and draws with the neutral frame. The library's D2D code was not changed | 1c962623 | **First picture on Linux**: built the port (including `render-skia`) on Docker Ubuntu 24.04 (GCC) and drew the KOR TDS 808 cells. **Windows Skia vs Linux Skia**: 768 of the 808 pictures are pixel-identical, and in the rest at most 0.006% of pixels differ. **Painter output**: the hashes of the 808 cells are identical on Windows and Linux (totals for the new view: 900,934 symbols, 34,773 texts, 370,155 fills, 507,639 strokes, 2,300 line styles), and the display list hashes are identical too. **D2D vs Skia (paths only)**: section 8.2. Tests 216/219 (new test `ColorPalette.ReadsThePalettesOfTheS101Catalogue`). The D2D pictures were not compared again (no change to `LayerManager` or the D2D-side code). Unverified: macOS, CI, the time on the Skia side (drawing the 808 pictures took 8.2 minutes including portrayal — frame time was not measured separately) |

| 2026-11-20 | **R6b symbols**. ① New `SymbolPicture` (`opens100::portrayal`): a neutral model of a symbol file (SVG) read with pugixml — shapes (several polylines or a circle), fill/stroke, colour token, width (mm), opacity, box. `SymbolLibrary` finds the catalogue's symbols by name and reads them on first use. ② `DrawSymbolPicture`, `DrawSymbol`: draw the symbol with `IRenderer`'s `FillPath` and `StrokePath` (scale → rotation → translation). A circle is a closed polyline made of chords of half a pixel or less on screen. A missing name gives `QUESMRK1`; `INFORM01` is hidden depending on the setting (the same as D2D). ③ `Fill::smooth`: symbol fills are anti-aliased (D2D draws them that way. Chart areas stay off as now). The D2D backend does not look at this value — it draws symbols its own way, so it never receives it. ④ `SkiaResources` (symbol library, colour lookup) and `SkiaRenderer::DrawSymbol`: a thin forwarding to shared code. The backend does not know what a symbol is. ⑤ `S100_RENDER_PRIMITIVES=paths,symbols` for the D2D reference pictures | ad7e7902 | **D2D vs Skia (paths + symbols)**: section 8.3. **Windows Skia vs Linux Skia**: 766 of the 808 pictures are pixel-identical, and in the rest at most 0.004% of pixels differ. **Painter output**: the hashes of the 808 cells are identical on Windows and Linux. Symbols Skia could not draw: 0 (all 900,934). Tests 219/222 (3 new tests: reading a symbol file, drawing with paths, reading all 718 symbols of the S-101 catalogue without omission). The D2D pictures were not compared again (no change to the D2D-side code — only one field was added to `IRenderer.h`). Unverified: macOS, CI, time |

| 2026-11-20 | **R6c text**. ① `SkiaFonts`: the list of font files passed by the application. The first font is the display font (it gives the line height), and characters missing from that font are looked up in the following fonts in order. They are read with FreeType and system fonts are not searched. ② `SkiaRenderer::MeasureText`, `FillText`: the text is split into per-font runs and placed (no shaping, no bidi). The width of the box is the sum of the advance widths (excluding trailing spaces — the same as DirectWrite's `width`), the height is the display font's ascent + descent + line gap. The size is truncated to an integer (the same as D2D). Greyscale anti-aliasing, subpixel positioning, no hinting, linear advance widths. For slant, the text is skewed by 20° if the font has no italic face. ③ The surface of `SkiaImage` sets the text contrast to the maximum (this reduces the faint smearing of the thin strokes of small text). ④ Consumer example `--font <file>` (several times, in order). ⑤ `S100_RENDER_PRIMITIVES=paths,symbols,texts` for the D2D reference pictures | f29c608a | The font is Malgun Gothic on both sides (`malgun.ttf`; this PC's file was also attached read-only to the Linux container). **D2D vs Skia (paths + symbols + text)**: section 8.4. **Windows Skia vs Linux Skia**: 766 of the 808 pictures are pixel-identical, and in the rest at most 0.004% of pixels differ — text too is the same across platforms. **Painter output**: the hashes of the 808 cells are identical on Windows and Linux. Texts Skia could not draw: 0 (all 34,773). Tests 219/222 (there are no unit tests on the Skia side — 8.2). The D2D pictures were not compared again (no change to the D2D-side code). Unverified: slanted text (there was none in the cells looked at), fallback fonts (everything was drawn with Malgun Gothic alone), kerning, macOS, CI, time |

| 2026-11-20 | **R6d pattern fill**. ① New `PatternTile` (`opens100::portrayal`): builds a tile from the lattice (v1, v2) and the symbol — an integer-pixel rectangle and the places where the symbol is put. A straight lattice gives the four corners; a staggered lattice gives the four corners and the centre on a tile two rows high (the same rule as D2D's `S100PCManager::DrawAreaFill` and `GetAreaFillRect`). `AreaFillLibrary` finds the catalogue's area fill files (`AreaFills/*.xml`) by name (case-insensitive). `TileOf` produces the tile from a `Fill` (a named area fill and its fallback, or a lattice given by the rules). ② `SkiaRenderer`: records the tile as an `SkPicture` (shared code draws the symbols on this backend's renderer) and fills with a repeating shader. Because the path is converted to device coordinates before it is drawn, the pattern is laid in device pixels from the corner of the surface regardless of the transform. The shaders it has built are kept by the renderer and reused (D2D builds the tile of a lattice given by the rules anew on every fill). ③ `SkiaResources::areaFills`. ④ `patterns` for the D2D reference pictures (the environment variable is now a comma-separated list) | b1c6f777 | **Pattern positions**: in D2D and in Skia separately, the pixels that change when patterns are switched on were extracted and matched against each other (a sample of 101 cells). The fraction of pixels with no counterpart within 1 pixel has median 0.03%, 90% 0.25%, maximum 1.7% — the patterns are laid in the same places with the same shapes. **D2D vs Skia, everything** (paths + symbols + text + patterns, 808 pictures): changed pixels median 1.179%, 99% 10.194%, maximum 16.040% (text dominates — 8.4). Patterns Skia could not draw: 0 (all 159,169 times). **Windows Skia vs Linux Skia**: with threshold 16 the differing pixels are at most 0.004%, the same as before. However, **the pixel-identical pictures dropped to 4 of the 808** — pixels where patterns are laid differ by up to 5 per channel (in a sample of 81 pictures such pixels have median 1.2%, and those above 4 are 0.0001% or less). It is a magnitude that cannot be seen, and it is taken to be the floating-point path that builds the repeating shader's tile differing per platform (not checked). **Painter output**: the hashes of the 808 cells are identical on Windows and Linux. Tests 221/224 (2 new tests: building a tile from a lattice; reading the 25 area fills of the S-101 catalogue and whether all their symbols exist). The D2D pictures were not compared again (no change to the D2D-side code). Unverified: the actual picture of a staggered lattice (which of the S-101 area fills are staggered lattices was not counted), the half-pixel shift that comes from truncating the tile size to an integer (the positions are not truncated — left the same as D2D), macOS, CI, time |

| 2026-11-24 | **R6e line styles**. ① New `LineStylePicture` (`opens100::portrayal`): a neutral model of a line style file (`LineStyles/*.xml`) — the dashes (where, how long) and the symbols (where, rotated by how much) within one interval, and the pen's colour token. A composite line style is a set of parallel lines (offset, width, colour). `LineStyleLibrary` finds the catalogue's line styles by name. ② `DrawLineStyle`: for each segment of the polyline, the strip restarts at the first point and is laid in the direction of the segment. Dashes are one `StrokePath` (all the intervals of the segment), symbols are `DrawSymbol`. The last interval runs up to where the segment ends — dashes are cut there, and a symbol is drawn whole if its position is on the segment. A segment that is given a colour and is shorter than 20 pixels is a thin dashed line. A missing name gives `QUESMRK1`. The units of length are exactly what D2D has been using (6.25 pixels per mm along the line, symbols at the display symbol scale, dashes 1 pixel regardless of the pen width — decision 4). ③ `SkiaRenderer::StrokeLineStyle`: a thin forwarding to shared code. ④ `SkiaResources::lineStyles`. ⑤ `linestyles` for the D2D reference pictures | 60b81207 | **Skia draws all six kinds**: 0 not drawn in the 808 cells (900,934 symbols, 34,773 texts, 159,169 patterns, 2,300 line styles). **Line style positions**: section 8.5. **D2D vs Skia, everything** (808 pictures): changed pixels median 1.181%, 90% 2.781%, 99% 10.206%, maximum 16.040%; after forgiving a 1-pixel shift, median 1.030%, maximum 15.426% (text dominates — 8.4). **Windows Skia vs Linux Skia**: with threshold 16 the differing pixels are at most 0.004% (pixel-identical in 4 of the 808 pictures — because of the patterns of R6d; line styles did not change it). **Painter output**: the hashes of the 808 cells are identical on Windows and Linux. Tests 223/226 (2 new tests: reading the 59 line styles of the S-101 catalogue and whether all their symbols exist; laying along a line — repetition of the interval, cutting at the end, exact multiples, direction, short segments, composite, fallback). The D2D pictures were not compared again (no change to the D2D-side code). Unverified: the actual picture of composite line styles (below), macOS, CI, time |

| 2026-11-24 | **R6f full comparison and performance measurement** (the user's confirmation remains). ① Consumer example `--frames <count>`: draws the picture that many more times and reports the time of each frame (from gathering what the view shows to the last text; the renderer and the patterns are new for every frame). `SkiaImage::Clear`. ② The symbols of line styles are requested from the renderer (`IRenderer::DrawSymbol`), not from the shared symbol code — when a backend wants to retain symbols, it can do so in one place. The symbol library argument was removed from `DrawLineStyle`. The pictures are unchanged | 3841a173 | **The viewer's D2D pictures**: the 808 pictures are byte-identical to the reference (`base_sw`) — the D2D side did not change throughout R6. **The viewer's pictures vs Skia** (808 pictures; not the filtering used for the tests but the pictures the viewer actually draws): changed pixels median 1.226%, 90% 2.847%, 99% 10.422%, maximum 16.158%; after forgiving a 1-pixel shift, median 1.072%, maximum 15.525%. Not drawn by Skia: 0. The 808 Skia pictures drawn again with the final code are byte-identical to the pictures of the timed run. **Performance**: section 8.6. Tests 223/226. A review page was made (an artefact outside the repository: `build/r6f-review/index.html`, enlargements of the three matters to be judged, and D2D, Skia and difference for 12 cells). Unverified: the user's confirmation (R6 completion verdict), macOS, CI |
| 2026-11-24 | **Skia overlay port** (decision 9). `ports/skia`: a copy of vcpkg's `skia` port (148, baseline commit `6cf5a361`) with only the lines that pass `clang_win` on Windows x64 (except UWP) added (marked `OpenS100`, `ports/skia/README.md`). The root `vcpkg-configuration.json` points to `ports` as an overlay, so this repository's manifest build uses this port without any extra argument. Consumers already set `overlay-ports` to `ports/`, so they get it as well. This was written in the README and in the port's usage notice | `89d01b26` | Windows: the usual build script (no overlay argument) picks up `ports/skia` and builds with clang-cl (`clang_win` in `args.gn`), Skia 6.3 minutes. The picture of `101KR002F4000` is byte-identical to the picture from the experiment in section 8.8. The VS solution build and tests 223/226 are as before (the root `vcpkg-configuration.json` does not break the solution's manifest install). Linux container (Ubuntu 24.04, the port from `ports/`): Skia is built from that port with GCC (4 minutes; the Windows-only lines are not taken), the install of the port with all features, the consumer example and the 808 cells pass, and the hashes are identical to the earlier run. **The Windows (clang-cl) pictures and the Linux pictures are byte-identical in 763 of the 808** (with the MSVC build it was 4 — the small differences in the pattern pixels came from the scalar path of the MSVC build). Not explained: this time's Linux pictures are identical to the pictures of the timed Linux run of R6f in only 2 cases (in 4 sample pictures 0.8 to 2.7% of the pixels differ slightly, none by more than 16/255) — the pictures of that time may have been drawn with experimental code that was reverted, but this was not checked. Unverified: CI, x86 and arm64, static linking, running the debug configuration |

### 8.1 Things seen in R6-0 and not fixed

- **The suppression mark on curves is not cleared every frame.** The mark that `SuppressSharedCurves` sets (`SCurve::SetSuppress`) is cleared only when the dataset is read. Drawing again under the same conditions gives the same result, so it does not show, but if a feature type is switched off or the scale changes so that "the one that draws first" disappears, nobody draws that curve. This is the same behaviour as before the move.
- **The condition for applying suppression differs per path.** The path that draws one cell suppresses regardless of the product; the batch and `onIC` paths apply it only to S-101.
- **The `offset` argument of `DrawS100Layer` and others is not used** (the place that was meant for drawing the copy one turn of longitude to the side). The signatures were left as they are.
- **Depth suppression is in the D2D implementation of `DrawingStages`.** It is missing from the Skia frame (in R7, via the clip of `IRenderer`).

### 8.2 R6a measurements: D2D and Skia drawing paths only

KOR TDS 808 cells, 1600×1000, Day palette, white background. D2D is software rendering. Both sides drew only path strokes and colour fills. The figures are as defined in section 4 (threshold 16/255).

| | Median | 90% | 99% | Maximum |
|---|---|---|---|---|
| Changed pixels (when full-circle arcs are not drawn, like D2D) | 0.106% | 0.317% | 0.852% | 1.461% |
| After forgiving a 1-pixel shift (same conditions) | 0.069% | 0.243% | 0.654% | 1.117% |
| Changed pixels (when full-circle arcs are drawn as circles — the current code) | 0.110% | 0.421% | 1.137% | 5.989% |
| After forgiving a 1-pixel shift (same conditions) | 0.073% | 0.325% | 1.025% | 5.642% |

What was seen:

- **Colour fill**: no noticeable difference. Gaps or overlaps between neighbouring areas were not visible in the places that were enlarged (not everything was looked at).
- **Solid lines**: only the anti-aliasing of the edge pixels differs. Thick lines (those with a border, such as the arcs of light sectors) register many differing pixels.
- **Dashed lines**: measuring the lengths of ink and gap along one line, the two backends agree within 1 pixel. What differs is the two ends of the line — in D2D the ends of the line are flat and only the ends of the dashes are round, whereas Skia has a single cap shape, so both are round (they extend by half the width).
- **Full-circle arcs (a D2D defect)**: the sector of an all-round light is given by the rules as an arc from 180° to 540°. D2D cannot draw an arc whose start and end points are the same and **draws nothing**. The Skia backend draws a circle (decision 4: obvious defects are fixed). Among the 808 cells, almost all the cells with large differences are this (`101KR001F0000`: dozens of circles). **It is a change that alters the picture noticeably, so the user must confirm it** — if the circle is not right, it is one line in `Build` in `SkiaRenderer.cpp`.

**Tolerance (paths)**: under the conditions without full-circle arcs, "1.5% or less after forgiving a 1-pixel shift" is set as the threshold for paths (maximum 1.117%). The current code, which draws the circles, has cells that exceed this threshold in the comparison with D2D (because of the circles), and that is an intended difference. Whether to bring full-circle arcs to the same conditions when producing the D2D-side reference pictures is decided in R6f.

**What changed from the design**:

- The constructor of `SkiaRenderer` takes only a canvas. `SkiaResources` is added in R6b (symbols) and R6c (fonts), when there is something to put in it.
- Skia was not hooked into the Visual Studio solution (3.6 said that `OpenS100Tests` links it). Hooking it in would make everyone who builds the solution build Skia. Instead, two processes each write PNGs and a tool compares the files — the Linux pictures are compared the same way. That is why there are no unit tests for `SkiaRenderer` yet (there is no test target on the CMake side). It comes into the solution in R7, when the viewer comes to use Skia.
- The small per-operation pictures (item 2 of section 4) were not made. The path pictures of the 808 cells were judged to tell things apart well enough. They will be made if they become necessary for symbols and text.

### 8.3 R6b measurements and the range of the symbol files

**D2D vs Skia, paths and symbols** (conditions as in 8.2. Full-circle arcs are drawn as circles):

| | Median | 90% | 99% | Maximum |
|---|---|---|---|---|
| Changed pixels | 0.589% | 1.501% | 2.345% | 4.994% |
| After forgiving a 1-pixel shift | 0.493% | 1.307% | 2.025% | 4.629% |

- Larger than with paths only (median 0.073%). Enlarged, **shape and position are the same**, and what differs is the anti-aliasing of thin lines (the lines of symbols are mostly 0.32 mm = 1.2 pixels) — the same line comes out a little darker and narrower in D2D, and fainter and wider in Skia. Measuring the amount of ink (the sum of the differences from the background) in one area dense with symbols, the two backends agree within 1.7%. Sounding digits are symbols, so this difference is spread over most of the screen.
- "The figure after forgiving a 1-pixel shift" does not forgive differences in darkness. For thin lines this figure cannot pick out differences in shape, so symbols are judged by a person looking (R6f) and by the amount of ink.
- The two most different cells are still due to the circles of all-round lights (8.2).

**What changed from D2D's reading** (decision 4: obvious defects are fixed):

- **More than one `M` in a path**: D2D's `SVGReader` joins all the numbers of a path into one polyline. So the first point of `M -2,0 M -1.66,-1.6 L ...` intrudes into the shape. The neutral reader starts a new shape at every `M`. In S-101 this applies to 20 symbols (BCNTOW22~50, BOYCAN30·31, BOYPIL22~50, EMCOLREG, EMMARS01) — the corners of the colour bands change.
- **`Z`**: D2D does not close. In S-101 the 250 paths with `Z` are all fills, so the picture is the same (a fill treats an open shape as closed too).
- **Rectangles**: in D2D an open polyline with the first point plotted again; in the neutral model a closed shape (the join at one corner differs).
- **Strokes with no width**: not drawn (D2D also draws them with width 0 and they do not show. In Skia width 0 is a hairline, so passing it on as is would produce a line).
- What D2D reads and does not use (the rotation of `transform`, `stroke-dasharray`) is not read.

**What was widened**: relative commands (`m`, `l`) and `H`, `V`, `h`, `v`, `z`. Curves (`C`, `Q`) and arcs (`A`) are not read — on meeting such a command the path is kept only up to that point and it is counted in `SymbolPicture::unsupported`.

**Count over all the symbol files** (27 catalogues under `ProgramData/PC`, children of `<svg>` only):

- S-101 (718 files): only `rect`, `path`, `circle`. The path commands are only `M`, `L`, `Z`. **There is nothing that cannot be read** (pinned by a test).
- S-131 (126): 7 `<g>` (the 35 shapes inside them are not read — the same in D2D), paths with the curve commands `q`, `Q`, `c`, `C`.
- S-411 (49): 20 `polygon`, 68 `polyline`, `text`, `<g>`, the arc command `A` — mostly outside the current range. D2D does not draw them either.
- S-412 (83): one curve `C`.
- The remaining catalogues are within the `M`, `L`, `Z` range (S-121, S-123 and S-413 have paths with `transform` — the rotation is not applied. The same in D2D).

Widening this range (`<g>`, `polygon`, `polyline`, curves, `transform`) is a separate item outside R6. It does not affect the S-101 pictures.

### 8.4 R6c measurements: text

**D2D vs Skia, paths, symbols and text** (conditions as in 8.2. The font is Malgun Gothic on both sides):

| | Median | 90% | 99% | Maximum |
|---|---|---|---|---|
| Changed pixels | 1.113% | 2.573% | 10.158% | 16.047% |
| After forgiving a 1-pixel shift | 0.999% | 2.370% | 9.783% | 15.446% |

- **Position and size match.** In the places that were enlarged (centred text such as `EAST SEA`, place names next to soundings) the text starts and ends in the same pixel columns. Malgun Gothic has the same ascent and descent in hhea and OS/2 win (2229/495, line gap 0), so DirectWrite and FreeType give the same line height (size × 1.330). **In other fonts the two tables can differ, and then the vertical position changes** (not measured).
- **The darkness differs.** D2D has ClearType (subpixel, colour fringing) with contrast correction, so small text is dark. Skia is greyscale and thin strokes come out faint across two pixels. Raising the surface's text contrast to the maximum reduced this a little (contrast 0.5 → 1.0), and hinting (`kSlight`) made no noticeable difference, so it was left off. Even so the Skia side is fainter — **whether it is enough to read is for the user to see** (R6f). To make it darker there is the option of turning on LCD subpixel rendering (it needs to know the pixel layout of the surface and varies with the screen, so design 3.1 decided not to use it).
- For a cell dense with text (`101KR004F4G10`, 16%), nearly all the text pixels were registered as "differing pixels". For text, this figure in effect measures "how much text there is", so it cannot be used as a tolerance. The criterion for text is position (the start and end of the box) and a person's check.

**What changed from the design / what remains**:

- Fonts are received not through `SkiaResources` but as `SkiaFonts` (a list of files), and `SkiaResources` points to it.
- The text contrast of `SkiaImage` applies only to the in-memory surface. If the application uses its own surface, that surface's settings apply.
- Kerning: DirectWrite's layout applies the font's kerning and Skia's `drawSimpleText` does not. Whether there are character pairs whose width differs was not measured (no noticeable difference was seen in the Latin letters of Malgun Gothic).
- Text shaping (Arabic and Indic scripts) and bidi: absent (section 2). They are added later as a port feature that turns on HarfBuzz and ICU.
- Where the font files are obtained is the application's business. The package does not ship fonts (decision 2).

### 8.5 R6e measurements and what changed from D2D: line styles

**Positions**: in D2D and in Skia separately, the pixels that change when line styles are switched on were extracted and matched against each other (the 10 cells that have line styles among the sample of 101). The fraction of pixels with no counterpart within 1 pixel has median 3.1%, 90% 9.0%, maximum 10.6%. Enlarged, dashes and symbols are laid in the same places with the same shapes, and what differs is the width.

**Width**: D2D makes the strip as a bitmap and stamps it, rotated, on every segment (linear interpolation). A 1-pixel dash smears to two or three pixels on an oblique segment and looks thick and blurry. Shared code strokes the dashes as paths, so they stay 1 pixel and sharp. The number of pixels drawn by line styles in Skia is 0.81 times that of D2D (median). **It is a noticeable difference, so the user must look at it** (R6f) — it can be decided together with stroking the dashes at the catalogue's pen width (which decision 4 said to ask about separately).

**Deliberately made different from D2D** (decision 4):

- **When the segment length is an exact multiple of the interval**: D2D does not draw that segment (`fmodf(length, width) == 0`). It is drawn.
- **The symbol of the last interval**: D2D cuts the strip bitmap at the end of the segment, so a symbol can be cut in half. If the symbol's position is on the segment it is drawn whole, and otherwise it is not drawn. This is also because `IRenderer` has no clip (even when a clip arrives in R7, there seems to be no reason to go back to half symbols).
- **Symbols that were cut by the height of the strip**: D2D cuts the part that exceeds the height of the strip bitmap (computed from the box of the first symbol). It is not cut.
- **Composite line styles** (`INDHLT02`, `SCLBDY51`): D2D draws the lines at y = offset/0.32 in a 100×100 bitmap and stamps that bitmap centred on the line — the lines are drawn 50 pixels away from the line and a seam appears every 100 pixels. This is treated as a defect, and they are drawn as parallel lines offset from the line by the offset. The dashes of the component lines are not read (in both, the whole interval is a dash). Whether these two styles are used in the 808 cells was not counted.

**Left as is** (decision 4: as is, first):

- The strip restarts from the beginning on every segment (the pattern breaks at bends).
- Dashes are 1 pixel regardless of the pen width.
- Lengths along the line are 6.25 pixels per mm, but symbols are drawn at 5 pixels per mm (the display symbol scale) — the symbols are small compared with the dashes.
- The length of the interval is truncated to integer pixels (the positions of dashes and symbols are not truncated).
- Segments that run far off the screen are also laid in full (not cut).

### 8.6 R6f measurements: frame time

KOR TDS 808 cells, 1600×1000. For each cell the four frames after the first were averaged, and these were summed over the cells. They were run one at a time. A Skia frame is from gathering what the view shows to the last text (including clearing the surface, excluding PNG writing); a D2D frame is one `Draw` of the viewer.

| Backend | Sum of first frames | Sum of following frames | Median | 90% | Maximum |
|---|---|---|---|---|---|
| Skia, CPU, Windows (built by vcpkg with MSVC) | 136.8 s | 134.0 s | 152 ms | 281 ms | 1673 ms |
| Skia, CPU, Linux container (built by vcpkg with GCC, same PC) | 25.2 s | 24.1 s | 25 ms | 54 ms | 350 ms |
| Direct2D, software rendering | 41.9 s | 32.2 s | 35 ms | 65 ms | 412 ms |
| Direct2D, display adapter (the viewer's default) | 213.9 s | 49.8 s | 44 ms | 87 ms | 661 ms |

- **Skia built with GCC is faster than D2D on CPU alone**: 0.75 times the time of D2D software, 0.48 times that of the viewer default (adapter). It was measured inside Docker (WSL2), so it is not the figure the same code gives on Windows, but it is the same CPU of the same PC.
- **Skia built with MSVC is 5.6 times slower than that.** The cause is on the Skia side: `src/opts/SkRasterPipeline_opts.h` defines `SKRP_CPU_SCALAR` when the compiler is neither Clang nor GCC — the path that processes pixels is compiled without SIMD. A single pattern fill (`101KR003G2M00`: one wide area filled with a pattern) takes 107 ms in the MSVC build and 6 ms in the GCC build. vcpkg's Skia port uses MSVC on Windows (`win_vc`).
- What was tried before the cause was found (no effect, so reverted): recording symbols once as an `SkPicture` and reusing them, and making pattern tiles bitmaps instead of recorded pictures — in the MSVC build the time stayed the same with both. This is because what was slow was not the preparation for drawing but the filling of pixels. Whether these two help in the GCC build was not measured.
- Per kind (MSVC build, `101KR002F4000`, frame 611 ms): 165 ms without symbols, patterns and line styles, 134 ms without text as well. About 370 ms for 5,169 symbols.
- D2D's adapter path is especially slow on the first frame (sum 213.9 s). Because it is a DC render target, there is the cost of reading back to the GDI surface on every frame, and on this PC it was slower than software rendering.

**What this means**: in performance, the obstacle to Skia replacing D2D is not Skia itself but **the build on Windows**. Before R7, a way to build Skia on Windows with clang-cl must be confirmed (clang-cl is not installed on this PC, so it could not be measured). There appear to be three ways: overlaying the vcpkg port to pass `clang_win`, a clang-cl triplet, or having the viewer use a GPU surface (decision 7). The `opens100` port that goes into the vcpkg registry cannot choose the Skia that its consumers get, so this problem must also be written in the port's usage notice.

**A caution about the reference pictures**: the phase-by-phase comparisons of R6a to R6e used as the reference the pictures that the test drew directly on `D2DRenderer` with the neutral frame (`DrawingOrder`). These pictures differ slightly from the pictures the viewer actually draws — comparing the test's pictures with every kind switched on against the viewer's pictures, the changed pixels are median 0.06%, 99% 0.8%, maximum 1.7% (`101KR004F2K30`). The cause was not looked for (candidates: the feature on/off filtering on the viewer side, S-98 depth suppression, the brush setting before the text batch). The final comparison above was made with the viewer's actual pictures, so the conclusion stands, but what this difference is must be known before the viewer is moved in R7.

**(Added 2026-11-24) The cause was found**: [R7 design 7.1](2026-11-24-r7-viewer-on-skia-design.md). The test drew five frames on top of one another without clearing the canvas (a fault on the side of the viewer pictures), and rays did not set the transform and so were missing from the frame that has no hooks (a fault on the side of the neutral frame and Skia). The "viewer's pictures vs Skia" figures in this section are between pictures that contain the two faults.

### 8.7 What remains for the R6 verdict

Skia draws the KOR TDS 808 cells without a screen (the first condition of decision 3) and draws on Linux too (the third). The second — "the difference from D2D is within the set threshold" — has a numerical threshold only for paths (8.2: 1.5%), and for symbols, text and line styles it was written that the figures cannot pick out shape, so a person looks (8.3 to 8.5). What the user is to look at:

1. The circles of all-round lights (8.2) — it was already decided to keep them as circles. They are looked at again in the full picture.
2. The darkness of text (8.4) — is greyscale + maximum contrast enough, or should LCD subpixel be turned on.
3. The width of line styles (8.5) — stay at 1 pixel, or follow the catalogue's pen width.

And decision 9 (the Skia build on Windows) — the way was confirmed in section 8.8.

**(2026-11-24) The three judgements were put off** (the user: "let's move on for now"). R7 proceeds with the current values, and they are looked at on screen once the viewer draws with Skia.

### 8.8 Building Skia on Windows with clang-cl (2026-11-24, experiment)

**Result: it takes five lines. Skia built with clang-cl is faster than D2D on Windows.**

- Skia's GN build uses clang-cl and lld-link on Windows with the single argument `clang_win="<LLVM folder>"` (`gn/BUILDCONFIG.gn`, `gn/toolchain/BUILD.gn`). vcpkg's Skia port does not pass this argument.
- Experiment: vcpkg's `ports/skia` was copied outside the repository, the following was added after the `win_sdk` line of `portfile.cmake`, and it was used as an overlay port (`-DVCPKG_OVERLAY_PORTS=`). Nothing else was changed.

  ```cmake
  vcpkg_find_acquire_program(CLANG)
  get_filename_component(CLANG_WIN "${CLANG}" DIRECTORY)
  get_filename_component(CLANG_WIN "${CLANG_WIN}" DIRECTORY)
  string(APPEND OPTIONS " clang_win=\"${CLANG_WIN}\"")
  ```

  `vcpkg_find_acquire_program(CLANG)` makes vcpkg fetch LLVM (21.1.8 on this PC) into its own tools folder — the user does not need to install LLVM or the Clang component of Visual Studio. The Windows SDK and the headers and libraries of MSVC are used as they are.
- The build succeeded the first time. The package (MSVC, `/WX`) and the consumer example linked against this `skia.dll` without being changed. The whole manifest took 5.8 minutes (it was 7.2 minutes with the MSVC Skia), `skia.dll` is 7.2 MB (MSVC 5.6 MB).

| Backend (808 cells, same method as section 8.6) | Sum of first frames | Sum of following frames | Median | 90% | Maximum |
|---|---|---|---|---|---|
| Skia, CPU, Windows, **clang-cl build** | 24.0 s | 22.5 s | 23 ms | 50 ms | 340 ms |
| Skia, CPU, Windows, MSVC build | 136.8 s | 134.0 s | 152 ms | 281 ms | 1673 ms |
| Skia, CPU, Linux container, GCC build | 25.2 s | 24.1 s | 25 ms | 54 ms | 350 ms |
| Direct2D, software rendering | 41.9 s | 32.2 s | 35 ms | 65 ms | 412 ms |
| Direct2D, display adapter (the viewer's default) | 213.9 s | 49.8 s | 44 ms | 87 ms | 661 ms |

- 0.17 times the time of the MSVC build, 0.70 times that of D2D software, 0.45 times that of the viewer default (adapter).
- **Pictures**: compared against the 808 pictures of the MSVC build, not one picture has a pixel that differs by more than 16/255. 4 pictures are byte-identical (the same small per-channel differences as seen in Windows vs Linux). Not drawn by Skia: 0.

**Decision (2026-11-24, the user)**: 1 — keep it in the repository. 2 (proposing it to microsoft/vcpkg) was not done, and doing it needs the user's confirmation. Below are the options as they were at that time.

1. Keep a Skia overlay port (`ports/skia`) in this repository — the viewer and this repository's builds get faster straight away. It has to be kept up every time vcpkg's port changes (14 patches and auxiliary files end up being copied and carried).
2. Propose this option to the Skia port of microsoft/vcpkg (a feature or a triplet variable) — if it is accepted, consumers of the `opens100` port get the fast Skia too. It is something sent outside, so it needs the user's confirmation and takes time.
3. Both: do 1 first, and delete 1 if 2 is accepted.

The `opens100` port in the vcpkg registry cannot choose the Skia that its consumers get, so until 2 happens the port's usage notice must say "on Windows, CPU raster is slow with vcpkg's default Skia". Unverified: running the debug configuration, x86 and arm64, static linking (`x64-windows-static`), whether `vcpkg_find_acquire_program(CLANG)` works on the CI runners.
