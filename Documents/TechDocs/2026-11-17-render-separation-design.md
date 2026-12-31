# Design for taking drawing out of the instruction model

- Written: 2026-11-17. Status: **in progress** — R1 done (section 9). Of the decisions in section 8, number 2 (resolve colours when drawing) was approved by the user as "from R1". The rest are decided before the phase concerned.
- Parent documents: [Roadmap](2026-11-08-roadmap-library-first.md) (Phase 3), [Directives](DIRECTIVES.md) 18, 22 and 24, [Phase 1 work log](2026-11-08-phase1-core-decoupling.md) 5-3 (5), [Backport plan](2026-11-08-backport-plan-from-opens100-web.md) ("a common display list IR", "unified sorting across cells").
- Request: "The Windows dependencies need to be stripped out further" → what is left is not stripping out but a structural change, so start with a design (the user, 2026-11-17).

## 1. Why it is needed

After doing up to 5-3 (5), 323 of the 347 GISLibrary sources compile on Linux. The remaining 24 and the 36 of S100Engine actually call Direct2D or GDI. There is one reason it cannot be reduced further.

**The portrayal result (the drawing instructions) draws itself with Direct2D.** `SENC_Instruction::DrawInstruction(D2D1Resources*, …)` is a virtual function, so linking the instruction model brings the Direct2D drawing code along with it. So

- Running portrayal (the Lua host, `ProcessS101`, `PCOutputSchemaManager`) cannot be put in the vcpkg package. The package at present goes as far as "it reads datasets" and has no "it knows what must be drawn".
- There is no place to attach the Skia backend of directive 24 alongside.
- It goes against directive 22 (one class does not do parsing, model and rendering together).

## 2. The current structure (as of 2026-11-17, checked in the code)

```
Lua rules / XSLT ─> S100_Instruction (PortrayalCatalogue module, pure data)
                        │  SENC_Instruction::S1002SENC / FromS100Instruction
                        ▼
                SENC_Instruction hierarchy + SENC_DisplayList   ← both model and renderer
                        │
   LayerManager::DrawS100Layer ─ per cell, per priority, per type GetDrawingInstruction
                        │
        ┌───────────────┴────────────────────────────┐
        │ points, text: LayerManager::AddSymbolDrawing draws directly │
        │ lines, areas, AugmentedRay/Path: instruction->DrawInstruction │
        │ line styles: SENC_LineStyleBase::DrawInstruction (virtual)   │
        └────────────────────────────────────────────┘
                        ▼
        D2D1Resources (render target, brushes, text formats) + S100Engine (D2D resources for SVG, line styles, area patterns, colour profiles)
```

Render-side state and behaviour mixed into the instruction model:

| What | Where | Nature |
|---|---|---|
| `DrawInstruction` (virtual) | `SENC_Instruction`, `SENC_LineStyleBase` and its 6 derived classes | Drawing behaviour |
| `ChangePallete` (virtual) | Instructions, line styles, area fills, `SENC_Color` | When the palette changes, refills the RGB inside the model |
| `geometryVector` (`ID2D1PathGeometry*`) | `SENC_LineStyleBase` | D2D geometry cache |
| `pGeometry` | `SENC_AugmentedRay` | D2D geometry cache |
| `textMatrix` (`DWRITE_TEXT_METRICS*`) | `SENC_TextInstruction` | Text size cache |
| `pColor`, `RGBColor`, `pen_color` | `SENC_Element`, `SENC_Color`, `SENC_LineStyle` | Colour resolved from the token |
| `pSvg` (`SVGReader*`) | `SENC_Symbol` | Pointer to a D2D symbol resource |
| `s100Render` | `SENC_LineStyle`, `SENC_LineStyleReference` | D2D helper |
| `GetDrawPoints` | Point and text instructions | Screen coordinate calculation (logic unrelated to the backend) |

Size of the drawing code: about 2,700 lines on the instruction side (`SENC_AreaInstruction` 352, `AugmentedPath` 299, `AugmentedRay` 385, `LineInstruction` 220, `LineStyle` 292, `LineStyleReference` 102, `CompositeLineStyle` 85, `TextInstruction` 330, `PointInstruction` 671 — about half is old code that is commented out), about 800 lines of drawing among the 2,130 lines of `LayerManager.cpp`, and 3,548 lines of S100Engine.

Reference implementation: opens100-web already has this structure. `core/src/display-list.ts` (446 lines, a pure data IR), `render/src/canvas-renderer.ts` (1,449 lines, draws the IR with Canvas 2D), `comparePainting` (display plane → priority → viewing group → cell priority).

## 3. The target structure

```
opens100::portrayal  (new target, all platforms)
   Lua host · ProcessS101 · PCOutputSchemaManager
   drawing instruction model (today's SENC_*, pure data)
   DisplayList  ── merging and sorting across cells, JSON serialisation (same fields as the web IR)
          │  read only
          ▼
s100::render::DisplayListPainter   (unrelated to the backend, all platforms)
   walks the instructions and works out "what goes where":
   projection, dash and symbol placement of line styles, area pattern placement, text position, colour token → colour
          │  calls only drawing primitives
          ▼
s100::render::IRenderer   (the abstract interface of directive 24)
   ┌──────────────┬──────────────┐
   D2DRenderer     SkiaRenderer    (also: a recording renderer for tests)
   (reference during the transition)     (final, all platforms)
```

### 3.1 The instruction model has data only

- Take `DrawInstruction` and `ChangePallete` out of the model. Only what Part 9 defines is left in the model: type, viewing group, display plane, priority, scale range, feature and spatial references, and the **description** of symbols, line styles, area fills and text (reference names, tokens, numbers).
- Colour is stored as **token and transparency only**. RGB is resolved with the current palette when drawing. Then the whole `ChangePallete` chain and `RGBColor`, `pen_color` and `pColor` go away, and switching the palette is finished with just "draw again" (at present it goes round every instruction refilling the colours).
- The render caches (`geometryVector`, `textMatrix`) are created and read by the renderer. A model object has only **one empty slot** whose content it does not know (`GISLibrary::RenderCacheSlot`, `RenderCacheSlot.h`), and when the object goes away the slot goes away with it. The content is defined by whoever uses that slot (`D2DGeometryCache` for geometry, `DisplayListPainter` for text size — `D2DInstructionCache` went away in the third piece of R5).
  - The draft was "a table in the renderer keyed by instruction pointer + a notification that clears it when the model's lifetime ends". R2 changed it to a slot. Reasons: (1) with a table, if a notification is missed, someone else's cache is read when a freed address is reused — with a slot the lifetime is right by construction. (2) A notification creates a dependency in the direction of the model calling the renderer. (3) There is no need to add an argument that passes the cache to the `DrawInstruction` signature (a signature that goes away in R3 anyway).
  - Limit of the slot: if two renderers draw one instruction at the same time they overwrite each other's slot (not a wrong picture; the cache is rebuilt every time). If this becomes a problem when D2D and Skia are run side by side in R5, split the slot per renderer.
  - `pGeometry` (ray) was used only while drawing, so it became a local variable; `pSvg` was only written and read nowhere, so it was deleted; and for `s100Render`, the two functions that do not use state were made `static` and the object was removed.
- Type dispatch is done with a visitor. The kinds of instruction are a closed set fixed by the standard, so a visitor fits (new backends are added; new kinds of instruction only when the standard is revised).

```cpp
namespace s100::portrayal {
    class InstructionVisitor {            // Model-side header. Does not know the backend.
    public:
        virtual ~InstructionVisitor() = default;
        virtual void Visit(const PointInstruction&) = 0;
        virtual void Visit(const LineInstruction&) = 0;
        virtual void Visit(const AreaInstruction&) = 0;
        virtual void Visit(const TextInstruction&) = 0;
        virtual void Visit(const AugmentedRay&) = 0;
        virtual void Visit(const AugmentedPath&) = 0;
        virtual void Visit(const NullInstruction&) {}
    };
    // Each instruction: void Accept(InstructionVisitor& v) const override { v.Visit(*this); }
    // Line styles (LineStyle/Reference/Composite) and area fills (Color/Symbol/Hatch/Pixmap/Reference) work the same way.
}
```

### 3.2 `IRenderer` is kept at canvas level (recommendation)

There are two options.

| | (A) Canvas-level `IRenderer` + a shared painter | (B) Implement an instruction visitor per backend |
|---|---|---|
| What a backend implements | About 20 primitives: filling and stroking paths, bitmaps/symbols, text, clip, transform and so on | All of the drawing for each instruction |
| S-100 logic (dash and symbol placement, patterns, text position) | Written once (the shared painter) | Written again for each backend |
| Likelihood that D2D and Skia give the same picture | High (the logic is the same and only the primitives differ) | Low (two sets of logic) |
| Amount of work right now | A lot (the logic has to be separated from the current D2D code) | Little (the current code is moved into a visitor as it is) |
| Correspondence with the web implementation | `canvas-renderer.ts` has the same structure on top of Canvas 2D | None |

**Recommendation: the final goal is (A), going through (B) once on the way.** First move the current D2D code, without modifying it, into `D2DInstructionPainter` (a visitor) to make the model clean (section 4, R3). After that, change it to the shared painter + `IRenderer` one kind of instruction at a time (R5). This also fits directive 24's "the D2D code is only isolated and touched as little as possible".

Draft of `IRenderer` (names and signatures are fixed in R5):

```cpp
namespace s100::render {
    struct Paint { ColorF color; float width; std::span<const float> dashes; LineCap cap; LineJoin join; };
    class IRenderer {
    public:
        virtual ~IRenderer() = default;
        virtual void Save() = 0;  virtual void Restore() = 0;
        virtual void SetTransform(const Matrix3x2&) = 0;
        virtual void ClipPath(const Path&) = 0;
        virtual void FillPath(const Path&, ColorF) = 0;
        virtual void FillPathWithPattern(const Path&, const Pattern&) = 0;
        virtual void StrokePath(const Path&, const Paint&) = 0;
        virtual void DrawSymbol(SymbolHandle, PointF at, float rotationDeg, float scale, const ColorOverride*) = 0;
        virtual TextMetrics MeasureText(std::u8string_view, const Font&) = 0;
        virtual void DrawText(std::u8string_view, const Font&, PointF at, ColorF) = 0;
        virtual void DrawImage(ImageHandle, const RectF& dest, float opacity) = 0;   // coverage raster
    };
}
```

**What changed in the first piece of R5 (2026-11-17)**: the `SetTransform(const Matrix3x2&)` of the draft above and arcs given by end points are not used. The painter passes the transform as a **sequence of steps** (`Rotate(degrees)`, `Translate(x, y)`) and an arc as **radius, start angle and end angle**, and the backend makes the matrix and the end points with its own maths (`IRenderer.h`). Reason: Direct2D's `Matrix3x2F::Rotation` uses its own approximation (there are values where `sin(-x) ≠ -sin(x)`) and cannot be reproduced bit for bit from outside — 7 formulas were compared over 144,001 angles and even the closest differed for 105,730. If the painter computes the matrix and passes it, "same picture" cannot be guaranteed; if it passes the angle and the meaning, the Direct2D side makes the same calls as before the move. Skia also takes an arc as angles (`SkPath::arcTo`). Dashes are passed as multiples of the line width (Direct2D's convention; a backend that uses absolute lengths multiplies).

`Path`, `Matrix3x2`, `PointF` and `ColorF` are value types of our own (`DrawTypes.h` is the start of that). The substance of symbols (SVG), patterns and images is created by the backend and only handles go back and forth. The catalogue side is already behind `Portrayal::ResourceStore`.

### 3.3 The drawing order is decided in one place

At present `DrawS100Layer` takes instructions out and draws them separately for each cell, by type inside the priority loop. The goal, as in the backport plan, is "collect the instructions of the visible cells, sort once with `comparePainting` → walk once". The ordering rule becomes one function on the model side, so it can be tested regardless of the backend. This change alters the overlap order at cell boundaries, so **the picture changes**. It is split off as a separate phase (R4b) and its result is looked at separately.

## 4. Phases

Each phase is a unit that passes build and tests by itself and can be committed. "Same picture" means drawing the 808 KOR TDS cells with `RenderSmoke.DrawsCellsFromEnvironment` and comparing the PNGs byte for byte (the method used for today's LuaJIT comparison, about 3 minutes per run).

| Phase | Content | Picture | When finished |
|---|---|---|---|
| **R1** ✔ | Store colour as token only. Resolve it with the palette when drawing. Delete the `ChangePallete` chain and the RGB inside the model | Must be the same | The colour profile (S100Engine) dependency disappears from the model |
| **R2** ✔ | Render caches out of the model (`geometryVector`, `pGeometry`, `textMatrix`, `pSvg`, `s100Render`). New `D2DInstructionCache` | Must be the same | The model has no D2D pointers |
| **R3** ✔ | Introduce the visitor. Move the `DrawInstruction` bodies and the point and text drawing of `LayerManager::AddSymbolDrawing` into `D2DInstructionPainter` **as they are** | Must be the same | All of `SENC_*` compiles and links without Direct2D |
| **R3p** ✔ | New target `opens100::portrayal`: instruction model + `PCOutputSchemaManager` + Lua host + `ProcessS101`. Port feature `portrayal`. The consumer example portrays one cell and gives the instruction counts | Not applicable | **The package gives "what to draw".** Same numbers on Windows and Linux |
| **R4a** ✔ | JSON serialisation of the display list (same fields as the web IR). Golden hash test | Not applicable | Results can be compared between platforms and with the web without pictures |
| **R4b** | Merge across cells + sort with `comparePainting`, then draw in one go | **Changes** (intended) | The overlap order at cell boundaries follows the standard |
| **R5** ✔ (rays and paths, point symbols, text, lines, areas) | `IRenderer` + `DisplayListPainter`. Implement `IRenderer` with D2D. Switch to the shared painter one kind of instruction at a time | Same, or within tolerance, per kind | The S-100 drawing logic is separated from the backend |
| **R6** ([design](2026-11-19-r6-skia-backend-design.md)) | Implement `IRenderer` with Skia (port feature `render-skia`). Compare with the D2D result within a tolerance. If it passes, remove D2D (directive 24) | Tolerance | Rendering on all platforms |

R1~R3 are "moving", so the picture must not change, and if it does it is a bug. R3p is the first result from the vcpkg point of view. In R4b, R5 and R6 the picture can change, so a person has to look (directive 23).

Feel for the amount of work (estimate, not measurement): R1 small, R2 small to medium, R3 medium (moving about 2,700 lines), R3p medium (checking link closure, and the port), R4a medium, R4b medium, R5 large, R6 large.

## 5. Verification

- **Pictures**: byte comparison of the PNGs of 808 cells (for R1~R3 all must be the same). The reference pictures are produced again from the commit just before the phase starts.
- **Instructions**: from R3p, the instruction counts per cell (by type) are compared between Windows and Linux. From R4a, by JSON hash.
- **Unit tests**: logic that has become unrelated to the backend, such as `comparePainting`, colour token resolution and dash calculation, goes into `OpenS100Tests`. `IRenderer` gets a test implementation that only records the calls.
- **Performance**: the times that `RenderSmoke` already gives (portrayal, first draw, following frames) are written down before and after a phase. R1 resolves colours when drawing, so the frame time may go up — if it does, keep the resolved result per palette in a renderer cache.

## 6. Risks and unknowns

- **The XSLT path**: for products other than S-101, `ProcessS101` portrays with libxslt. The result comes in as the same `SENC_*`, so the design is the same, but `opens100::portrayal` comes to have libxml2 and libxslt dependencies (whether to split the port feature into `portrayal` and `portrayal-xslt` is decided in R3p).
- **Global state such as `pTheFC`**: the Lua host sees the feature catalogue and the dataset through globals (12 unresolved `pTheFC` symbols in the closure check). They may have to be bundled into a session object in R3p. The extent has not been read yet.
- **Text**: at present text placement depends on DirectWrite's measurements. With Skia the fonts and the measurement differ, so this is the part where "same picture" is hardest. The R6 tolerance has to be set separately for text.
- **S100Engine**: it is the D2D resources of SVG, line styles and area patterns. In R5 it goes behind the symbol and pattern handles of `IRenderer`, and in R6 the Skia implementation replaces it. It is not touched before then.
- **Coverage (S-102 and others)**: `CoverageDataset` is not on the instruction path but does its own D2D drawing. Raster generation is already unrelated to the backend (the `Coverage` module), so in R5 it is attached with `DrawImage`. It is not included in R1~R4 of this document.
- **Exchange catalogue views, SHP background, edit render** (`ExchangeCatalogue`, `SHPFile`, `S100EditRender`): direct drawing that is not instructions. After R5, move them to `IRenderer` or bring them down to the app layer.
- **The weight of Skia**: the vcpkg `skia` port takes long to build and is large. Keep it as an optional feature only and do not put it in the default features.

## 7. What this design does not do

- Renaming the instruction classes (`SENC_*` → `s100::portrayal::*`), changing raw pointers to smart pointers. Needed, but mixing them with the move blurs the meaning of the same-picture verification, so they are done separately after R3.
- Separating the layer management, picking and alerts of `LayerManager` (the roadmap's `s100-sdk`).
- Tiles and progressive rendering, spatial index.

## 8. Decisions needed (the user)

1. ✔ In progress with (A) (2026-11-17, first piece of R5). **The level of `IRenderer`**: whether to go with the recommendation of 3.2, taking (A) canvas level + a shared painter as the final goal and going through (B).
2. **Resolving colours when drawing (R1)**: whether you agree to removing RGB from the model. The alternative is to leave RGB in the model and take only "apply palette" out into a function outside the model (a smaller change, but the model keeps holding palette state).
3. **Whether to do R3p before vcpkg registration**: if registered now, the package goes as far as "reading". With R3p done, it goes as far as giving the "portrayal result".
4. **Unified sorting across cells (R4b)**: a change that alters the picture. Whether to put it in this stream of work or split it off.
5. **The timing of Skia (R6)**: whether to go right after R5, or put it off until after vcpkg registration and the KHOA viewer switch.

## 9. Progress record

| Date | Content | Commit | Verification |
|---|---|---|---|
| 2026-11-17 | Design draft written | (document only) | No code change |
| 2026-11-17 | **R1**: instructions hold only colour tokens and the renderer resolves them when drawing (`GISLibrary::PortrayalRender::Color`). Deleted `SENC_Color::RGBColor`, `SENC_LineStyle::pen_color`, `SENC_Element::pColor` and the `ChangePallete` chain (14 model classes + `PCOutputSchemaManager`). For text, only "was a foreground colour specified" is kept, as `hasForeground` | fdaa6dee | The pictures of 808 KOR TDS cells are byte-for-byte the same as before the change. The new test `RenderSmoke.PaletteSwitchRedrawsAnOpenChartInTheNewColours` (the picture after changing the palette of an open chart to Night = the picture of one opened in Night) passes with both the code before and the code after the change, and the Night pictures of the two codes are the same. Tests 207/210 (3 skipped because they need external data). Time (150 cells, quiet machine): first draw 7.7 s → 7.3~7.4 s, next 4 frames 17.2 s → 16.3~16.6 s — it did not go up (within the margin of error). CMake `dataset` build passes. Viewer screen, Linux port build and CI not checked. The reference cell of the palette test (`101KR003G2M00`) is a deep-sea cell with few colours, so its power as a check is weak |
| 2026-11-17 | **R2**: took the Direct2D caches out of the model. Text sizes and arc geometries are put by `D2DInstructionCache` into the empty slot of the model object (`RenderCacheSlot`) (see the decision in 3.1). `SENC_AugmentedRay::pGeometry` became a local variable, `SENC_Symbol::pSvg` (read nowhere) was deleted, and the two bitmap line drawing functions of `S100Render` were made `static`, removing the `S100Render` object that was created for each line style. The only Direct2D names left in the model headers are the forward declarations for the `DrawInstruction` signature (they go away in R3) | 2c6b6386 | The pictures of 808 KOR TDS cells are byte-for-byte the same as the reference. Tests 207/210 (3 skipped because they need external data). CMake `dataset` build passes (`D2DInstructionCache` added to the display-side exclusion list — 49 excluded). Linux GCC syntax check: GISLibrary sources that compile without Direct2D 323 → 325 (`SENC_LineStyleBase` and `SENC_TextInstruction` added; the remaining 22 actually call Direct2D or GDI). Time (150 cells, R1 and R2 alternately, 2 rounds): portrayal 48.4/30.9 s → 43.7/26.4 s, first draw 12.5/8.2 s → 11.2/7.3 s, next 4 frames 29.4/19.6 s → 26.9/17.2 s — the variation between rounds is large, so all that can be said is "it did not get slower". Viewer screen, Linux port build and CI not checked |
| 2026-11-17 | **R3**: took drawing out of the model. Only the visitor interfaces (`SENC_InstructionVisitor`, `SENC_LineStyleVisitor`) and `Accept` are left in the model, and the 6 `DrawInstruction` bodies and the 2 point and text loop bodies of `LayerManager::AddSymbolDrawing` were moved into `D2DInstructionPainter` (1,179 lines) **as they are** — each function first takes aliases for the members the old body used, and then the old body follows. Only the work between batches of instructions (transform, brush reset, depth suppression section) is left in `AddSymbolDrawing`. A line style needs the curve being drawn as an argument, so the painter visits holding the curve (`DrawLineStyle`) | f62bea55 | The pictures of 808 KOR TDS cells are byte-for-byte the same as the reference (808 on the first run). Tests 207/210 (3 skipped because they need external data). CMake `dataset` build passes (50 excluded). Linux GCC syntax check: 325 → 332, **all `SENC_*` sources compile without Direct2D** (the remaining 16 are render and display code). Time (150 cells, before and after the change alternately, 2 rounds): first draw 8.1/7.1 s → 7.1/7.0 s, next 4 frames 18.0/16.7 s → 16.8/16.8 s — no difference. **Linking was not checked**: `SENC_*` has not yet been added to `opens100::dataset` (still in the display-side exclusion list), and checking the closed set is the job of R3p. Viewer screen, Linux port build and CI not checked |
| 2026-11-17 | **R3p**: new target `opens100::portrayal`, port feature `portrayal`. 36 sources = instruction model (`SENC_*` 29) + `PCOutputSchemaManager` + `S100SpatialObjectPortrayal` + Lua host (`host_data`, `host_functions`, `S101LuaScriptingReference`) + `ProcessS101` + `S100LayerBuildPortrayal` (`S100Layer::BuildPortrayalCatalogue`, split off from the display sources). Dependencies: `dataset`, `luascripting`, libxslt, libxml2. A `SOURCES` argument was added to `opens100_add_module` so that one directory gives two targets. The render-side `AreaFill` is created by the painter (`SENC_SymbolFill::as_AreaFill` deleted — the only symbol that did not link without S100Engine). The Lua `package.path` is built with the separator of the rules path (it could not find the rules with a `/` path). The consumer example portrays a cell and counts the instructions by kind with a visitor | 40ba1e07 | **Same result on Windows (MSVC) and Linux (GCC, vcpkg overlay port built with all features)**: `SampleData/10100AA_X01SE.000` → 82 instructions (61 points, 7 lines, 11 areas, 3 text). On Linux the 321 objects of dataset + portrayal link with `--whole-archive` with no unresolved symbols (the "link" criterion of R3 is met). Solution build and tests 207/210, pictures of 808 KOR TDS cells the same as the reference (after the path fix, rechecked with 150). Not checked: only one cell was compared (the instruction counts of the 808 cells were not compared between platforms — the job of R4a), the XSLT path (products other than S-101) was not run from the package, macOS, CI |
| 2026-11-17 | Took out the call to the debug dump that portrayal wrote into the working directory (`..\TEMP\drawingCommands.txt`). `SaveDrawingInstructions` is still there (whoever needs it calls it) | c66ee4c0 | Solution build, tests 207/210 |
| 2026-11-17 | **R4a**: the display list is given as JSON text (`GISLibrary::DisplayListToJson`, `InstructionToJson`, `JsonHash` — `DisplayListJson.h`, included in `opens100::portrayal`). Field names that are the same as in the web IR (`opens100-web/packages/core/src/display-list.ts`) were written the same: `type`, `featureReference`, `viewingGroups`, `displayPlane`, `drawingPriority`, `scaleMinimum/Maximum` (0 is null), `symbol`, `fill`, `textPoint`. What exists only in this model is written in addition as it is (for line styles the references are already resolved, so a `styles` array; `spatialReferences`; augmented geometry). Numbers are in locale-independent shortest round-trip notation (`std::to_chars`), one instruction per line. The consumer example takes several datasets, gives the counts and hash for each cell, and leaves the text with `--json <folder>`. **What serialisation revealed**: some 20 model members that the constructors gave no value (the display plane, priority and scale of `SENC_Instruction`, `SENC_Dash`, `SENC_LineSymbol`, `SENC_Hatch`, augmented geometry and others) were given defaults. `SENC_AreaFillReference::reference` (an integer) was a garbage value that nothing ever set — in the JSON the name (`fileStem`) is written as `reference` | ed34f892 | **The display list hashes of the 808 KOR TDS cells are all the same on Windows (MSVC) and Linux (GCC, vcpkg overlay port)**: 4,298,945 instructions (points 3,087,916 · lines 625,511 · areas 424,803 · text 155,302 · rays 2,452 · paths 2,961), 1.49 GB of text. Run twice on Windows with all 808 the same (deterministic between runs). New tests `DisplayListJson.*` (4 for fields and escaping, the sample cell golden hash `74cada0555afe32c` — the same as the value the consumer example gives on the two platforms). Tests 212/215 (3 skipped because they need external data). Pictures: the 808 cells are byte-for-byte the same as a reference newly produced with the R1 binary in the same session state (they could not be compared with the existing reference `base1` — see 9.1). Not checked: comparison with the display list produced by the web implementation (only the field names were matched — the web is in emission order and this is in priority and kind order, so they cannot be compared as they are), macOS, CI |
| 2026-11-17 | The two intermediate files of XSLT portrayal (`..\TEMP\input.xml`, `output.xml`) are moved to per-run names in the system temporary folder and deleted when done (`S100LayerBuildPortrayal.cpp`). The consumer example and the tests portray GML datasets too. The same code in `LayerManager` (the viewer path) is unchanged | e30846dd | `SampleData/12900MCTDS120TS.gml` (S-129) → 477 instructions (15 points, 1 line, 461 areas), and the hash `544183a60186ab0d` is **the same on Windows and Linux** — the first time the XSLT path was run from the package. On Linux no files are left in the working folder or the temporary folder. Golden test `DisplayListJson.XsltSampleMatchesTheGoldenHash`. Tests 213/216 |
| 2026-11-17 | Fixed `package.cpath = ” ` (U+201D) in the Lua sandbox to `''`. The error when a rule file cannot be found changes from `'package.cpath' must be a string` to a normal "module not found" | 058b5ebf | The hashes of the 808 KOR TDS cells are the same as before the fix (Windows), and Windows and Linux are the same |
| 2026-11-17 | Deleted the debug output left in the drawing command parser (`DebugOutput(L"A")`) — on Linux `A` was printed to standard error | 9fdbc295 | Included in the same run as above |
| 2026-11-17 | A switch for picture comparison: `D2D1Resources::softwareRenderTarget` (off by default — the viewer is unchanged). When on, the DC render target is created as software. `RenderSmoke.DrawsCellsFromEnvironment` turns it on when `S100_RENDER_SOFTWARE=1` (see 9.1) | 1a0a8b7e | 10 cells drawn twice in software are the same. The 21 `RenderSmoke.*` pass. New software reference pictures of the 808 cells were produced (the reference for the later phases) |
| 2026-11-17 | **R5 first piece — augmented geometry (rays and paths)**: number 1 of section 8 went ahead with recommendation (A) (the user instructed "proceed as far as possible"). `s100::render::IRenderer` (`SetTransform`, `StrokePath`) and value types (`IRenderer.h`), the backend-independent `DisplayListPainter` (ray: a line segment from a point by bearing and length, reflecting screen rotation and the north angle near the poles / path: sector arcs around a point), and the Direct2D implementation `D2DRenderer`. `D2DInstructionPainter` hands these two kinds over to `DisplayListPainter`. The arc geometry cache of line styles (`D2DInstructionCache::ArcGeometries`) and `SENC_LineStyleBase::renderCache` no longer had any users and were deleted (arcs are created each time they are drawn). `DisplayListPainter` is in `opens100::portrayal` for the time being (the target is split when there is a portable backend). A "renderer that only records" was put in the consumer example, giving the calls made by the painter as text and hash | e3c9fa6f | **Pictures**: the 808 KOR TDS cells are byte-for-byte the same as the software reference (`base_sw`) (including the 275 cells that have augmented geometry). Time (808, before → after the change): first draw 28.1 → 27.9 s, next 4 frames 95.3 → 94.3 s — the cache was removed but it did not get slower. **Painter output**: the hash of the calls drawn to the recording renderer is the same on Windows (MSVC) and Linux (GCC, vcpkg overlay port) for all 808 KOR TDS cells — 5,413 strokes in 275 cells. The display list hashes are also still the same on the two platforms. New test `DisplayListPainter.AugmentedGeometryOfTheSampleCellIsStrokedAsRecorded` (sample cell `10100AA_X01NE`: 10 rays, 10 paths → 20 strokes, golden hash `d89733292a9a0986` — the same as the value the consumer example gives). Tests 214/217 (3 skipped because they need external data). Not checked: viewer screen (hardware render), the picture with screen rotation, polar projection or `FULL_SECTORS` (the 808-cell render is rotation 0, Mercator and default settings only — the code was moved as it is), macOS, CI |
| 2026-11-18 | **R5 second piece — point instructions (symbols)**: `IRenderer::DrawSymbol(reference name, position, rotation angle, scale)`. `DisplayListPainter` decides where a point instruction is drawn (point, multipoint, a place inside an area), the screen rotation, the north angle near the poles and the symbol rotation, and `D2DRenderer` draws with the catalogue's symbol cache (`S100PCManager::Draw`). The look of a symbol (SVG) and the palette were left to the backend. `D2DInstructionPainter` does not create a `D2DRenderer` and a `DisplayListPainter` for each instruction but holds one of each. The recording renderer (tests and consumer example) writes numbers only to 1/1000 — one point at the edge of a cell came out as 1e-11 pixels on Windows and 0 on Linux, so the hashes of 3 of the 808 cells (4 symbols each) differed | 7820d75d | **Pictures**: the 808 KOR TDS cells are byte-for-byte the same as the software reference (`base_sw`). **Time** (150 cells, before and after the change alternately, 2 rounds, no other work running): first draw 9.08/9.19 s → 9.03/9.19 s, next 4 frames 27.79/27.87 s → 27.80/27.89 s — no difference. **Painter output**: the call hash of the recording renderer is the same on Windows (MSVC) and Linux (GCC) for all 808 cells — 3,146,099 symbols, 5,413 strokes. Test `DisplayListPainter.SampleCellIsPaintedAsRecorded` (sample cell: 531 symbols, 20 strokes, golden hash `42af51448573ee52` — the same as the value the consumer example gives on the two platforms). Tests 214/217 (3 skipped because they need external data). Not checked: viewer screen (hardware render), the picture with screen rotation or polar projection, macOS, CI. The `scaleFactor` and `offset` of a symbol were not used before the move and are not used now either |
| 2026-11-19 | **R5 third piece — text**: `IRenderer::MeasureText(text, font)` and `FillText(text, top-left position, font, colour)`. Text is UTF-8, and for the font only the size and whether it is italic are passed (the typeface is the backend's concern — as now, the application's display font). The name is not `DrawText` because it clashes with a macro in the Windows headers. `DisplayListPainter` decides the position from alignment, offset and screen rotation, and keeps the measured size in the instruction's cache slot. `D2DRenderer` measures and draws with DirectWrite. `D2DInstructionCache` (only text sizes were left in it) is deleted. Changed along with it: ① text of a feature with no geometry is skipped (the consumer example crashed on 2 sample cells. The viewer does not hand such instructions to the painter, so it had not shown up) ② text with no colour of its own is black (before, the previous colour left in the brush) ③ the brush opacity is not set again for each text but passed as the alpha of the colour ④ the debug output left in `SENC_TextInstruction::GetDrawPoints` ("A" if the feature ID is 250) deleted | 62f11c3a | **Pictures**: the 808 KOR TDS cells are byte-for-byte the same as the software reference (`base_sw`) (808 with the build before ① and ④ went in, 150 with the final build). **Time** (150 cells, before and after the change alternately, 6 rounds, no other work running): next 4 frames before 26.1~30.7 s, after 28.0~30.2 s — the fluctuation between rounds (±3%) is larger than the before/after difference, so the difference cannot be told. UTF-8 conversion costs twice per text (the model's wstring → UTF-8 → DirectWrite's wstring) but does not show in the measurement. **Painter output**: the hashes are the same on Windows (MSVC) and Linux (GCC) for all 808 cells — 3,146,099 symbols, 155,302 texts, 5,413 strokes. Test golden hash `acbb233d2d6fa7d0` (sample cell: 531 symbols, 39 texts, 20 strokes). Tests 214/217. The glyph size of the recording renderer is fake (half the font size per byte), so this hash only checks the consistency of the position calculation — the real glyph sizes were checked only by the Windows picture comparison. Not checked: viewer screen (hardware render), screen rotation, macOS, CI |
| 2026-11-19 | **R5 fourth piece — lines**: added to `IRenderer` ① the transform steps `Scale` and `RotateAbout` ② retained paths, `Retain(Path)` → `RetainedPath`, and a `StrokePath` that strokes one ③ catalogue line styles, `StrokeLineStyle(reference name, device coordinate polyline, colour for short sections)`. `DisplayListPainter` takes on choosing the curves of a line instruction (spatial references), visiting the line styles (simple, reference, composite), and computing pen width and dashes. A curve is built once as a path in dataset coordinates (x, -y) and kept in the curve's `renderAttachment` slot, and stroked under the view transform (`Translate`·`Scale`·`Translate`, the same arithmetic as `D2DView::Matrix`). When zoomed in to a scale larger than 5000, a device coordinate path is built every time, as before. The width is in device pixels regardless of the transform — `D2DRenderer` always strokes dashed lines with `STROKE_TRANSFORM_TYPE_FIXED` (the dashes of augmented geometry were `NORMAL` before, but the picture is the same). The work of laying the line style strip rotated for each segment was left in the backend (`S100Render::DrawBitmapOnPolyline` as it is) — a candidate for lifting the placement into the painter when the Skia backend is made. The curve side of `D2DGeometryCache` and the line code of `D2DInstructionPainter` are deleted (only areas are left). After lines are drawn the view transform is left set: the areas and the depth masking that are still drawn with D2D rely on that transform | 46e94ca6 | **Pictures**: the 808 KOR TDS cells are byte-for-byte the same as the software reference (`base_sw`). **Time** (150 cells, before and after the change alternately, 4 rounds): next 4 frames before 14.5/14.9/17.8/17.5 s, after 14.6/17.9/17.9/18.3 s — the state of the machine changed once during the measurement (second round), and in pairs with the same state (14.54↔14.57, 17.83↔17.89) there is no difference. **Painter output**: the hashes are the same on Windows (MSVC) and Linux (GCC) for all 808 cells — 3,146,099 symbols, 155,302 texts, 1,752,989 strokes, 10,598 line styles. Test golden hash `6ae9eb1654a20698` (sample cell: 582 retained paths, 7 line styles), and a check that drawing twice does not rebuild the paths. Tests 214/217. Not checked: viewer screen (hardware render), screen rotation, scale below 5000 (the device coordinate path branch — the test cells all take the retained path branch), macOS, CI |
| 2026-11-19 | **R5 fifth piece — areas (R5 done)**: `IRenderer::FillPath(path or retained path, Fill)`. `Fill` is one of three — a colour, a catalogue area fill (a name and a name to draw instead when it is missing), a symbol tile (symbol, two lattice vectors, offset). Fills use the even-odd rule, with no antialiasing (so that no seam shows between neighbouring areas), and patterns are laid in device pixels regardless of the transform — if the transform has a scale, `D2DRenderer` applies its inverse to the pattern brush (before, `LayerManager` applied it to every brush every frame. Those calls are still there but are no longer needed). `DisplayListPainter` chooses the kind of fill, and puts the rings of an area as closed figures into one path, built once and kept (before, a geometry was made for each ring and they were combined into a group — the picture is the same). `D2DInstructionPainter` is left as just a shell that hands all six kinds over to the shared painter. The area side of `D2DGeometryCache` is still used by exchange catalogue drawing (`ExchangeCatalogue`) | a428ba28 | **Pictures**: the 808 KOR TDS cells are byte-for-byte the same as the software reference (`base_sw`). **Time** (150 cells, before and after the change alternately, 4 rounds, no other work running): next 4 frames before 17.74/17.76/17.86/17.61 s, after 18.03/17.85/17.88/18.06 s — mean 17.74 → 17.95 s (+1.2%). After is higher in all four. It is put down to the cost of reading and inverting the transform for each fill, looking up the pattern name by converting back from UTF-8, and building the strings of `Fill` (not confirmed). First draw 5.09 → 5.06 s. **Painter output**: the hashes are the same on Windows (MSVC) and Linux (GCC) for all 808 cells — 3,146,099 symbols, 155,302 texts, 424,803 fills, 1,752,989 strokes, 10,598 line styles. Test golden hash `03d8aa8f9386d8e4` (sample cell: 126 fills, 66 of them patterns). Tests 214/217. Not checked: viewer screen (hardware render), screen rotation, the scale-below-5000 branch, symbol tile fills (whether they appear in KOR TDS and the sample cells was not counted), macOS, CI |

### 9.2 Things revealed in R3p and not fixed

- ✔ (the call was taken out in c66ee4c0) **It writes a debug file into the working directory.** Every time `ProcessS101_LUA` portrays, it dumps the commands to `..\TEMP\drawingCommands.txt`. In the Windows viewer that goes into the `TEMP` folder, but on Linux a file with exactly that name is created in the current directory. Not something a library should do — a decision is needed on whether to remove it or keep it as an option the caller turns on.
- ✔ (e30846dd, the package side only — the viewer path of `LayerManager` is unchanged) **The XSLT path also writes `..\TEMP\input.xml` and `output.xml`** (`S100Layer::BuildPortrayalCatalogue`). Outside Windows the same problem occurs.
- ✔ (058b5ebf) **A typo in the Lua sandbox string.** The `package.cpath = ” ` of `lua_session` is not an empty string (`''`) but a Unicode quotation mark (U+201D). LuaJIT accepts bytes of 0x80 and above as identifiers, so it becomes an assignment of "undefined global = nil" and works by chance (in the end `cpath` is nil). With PUC Lua 5.1 it would have been a syntax error and the whole sandbox would not have been applied. It is also the reason the error text comes out as `'package.cpath' must be a string` when a rule file cannot be found.
- **The global state of the Lua host** (`pTheFC`, `theInstance`) is unchanged: two portrayals cannot be run at the same time in one process.
- Installed headers such as `S100Layer.h` still have display-side declarations (`DrawGrid(D2D1Resources*, HDC&, …)`). Consumer code compiles, but it is something to clean up.

### 9.3 Things revealed in R4a and not fixed

These were seen while reading the serialised text and the standard error of the Linux run. All of them are fixes that change the picture or the result, so they were not touched.

- **The display plane is not used for the drawing order.** `displayPlane` is stored only as 0 for `UNDERRADAR` and 1 otherwise (`PCOutputSchemaManager::GetSENCFromS100Common`), and the key of `SENC_DisplayList` is only priority and kind. The web implementation sorts by display plane → priority. This is the job of R4b.
- **Typos in the name comparisons of `SENC_CommonFuc`**: font weight `"right"` (light), slant `"uplight"` (upright), line join `"bebel"` (bevel). When that value comes it is not recognised and becomes 0. The `fontWeight` of a text instruction holds not a name but the result of an integer conversion (`wcstol`) as it is.
- **CRS of augmented geometry**: `SENC_AugmentedRay/Path::areaCRSType` reads the CRS kind (`GeographicCRS` and so on) with the table of area CRS names (`GetAreaCRSType`) and is always 0. The drawing code does not use this value, so it had not shown up.
- **95 Lua errors in KOR TDS**: `PortrayalAPI.lua:806: Object given is of type "nil" not of type "SpatialType"`. The feature concerned is not portrayed. On Windows it went only to the debugger output and was not seen. The Windows and Linux hashes are the same, so it happens identically on the two platforms. The cause (data or host function) was not looked at.
- **`spatialReferences` is empty everywhere in the sample cell.** Whether the rules did not emit spatial references or the parser discards them was not checked.
- **Text (seen in the third piece of R5, left as it is while moving)**: ① of the elements of a text instruction, **only the first element** is drawn. ② vertical alignment `TOP` is computed to the same position as `BOTTOM` (-height). ③ the foreground transparency is stored as `(int)(value * 100)` and `1 - transparency` is used as the opacity when drawing — if the transparency is not 0 it becomes negative (KOR TDS has no such text, so it does not show in the pictures). ④ the weight, serif and proportional values of the font are not used (only italic). ⑤ the measured size is measured only once per instruction, so it is not measured again even if the display font is changed.
- **Lines (seen in the fourth piece of R5, left as it is while moving)**: ① a reference line style (`SENC_LineStyleReference`) does not turn with the screen rotation (a named `SENC_LineStyle` does). ② line style strip: if the segment length is an exact multiple of the strip width, that segment is not drawn (the `fmodf == 0` branch of `DrawBitmapOnLine`). ③ the strip bitmap is created anew with `CreateBitmapFromWicBitmap` every time it is drawn. ④ a line style with only symbols and no dash draws nothing. ⑤ solid lines have round caps and round joins and dashed lines have flat caps and miter joins, differing from each other (the `capStyle` and `joinStyle` of the line style are not used). ⑥ for dashes only the first dash and the gap are used. ⑦ paths are built with the curve coordinates narrowed to float (precision drops when the dataset coordinates are large). ⑧ the line instruction of a feature with no geometry is skipped (before, the viewer did not hand it over).
- **Areas (seen in the fifth piece of R5, left as it is while moving)**: ① at a scale below 5000 a symbol fill does not turn with the screen rotation (colour and reference fills do). ② a reference fill is drawn with `QUESMRK1` if the name is missing, but a symbol fill read from a file is not drawn if the name is missing. ③ a symbol fill defined in the instruction creates the tile bitmap and the brush anew every time it is drawn. ④ hatch fills (`SENC_HatchFill`) and pixmap fills are not drawn. ⑤ if the geometry of an area instruction is not a surface it is skipped (before, it was treated as a surface without a check). ⑥ the three `InverseMatrixBitmapBrush` calls in `LayerManager` are no longer needed (the backend applies it for each fill).
- **Unified drawing of a batch of cells already partly exists** (`LayerManager::DrawS100Layers`: priority outside, layer inside). R4b is not the job of "making what does not exist" but of moving this order into one function on the model side and adding the display plane.

### 9.1 Seen in the verification environment: a period when the picture wavered by ±1 from run to run

During R2 verification, 3 of the 808 cells differed from the reference on the first run. To tell the cause apart, the same batch of 120 was drawn repeatedly, and **the R1 build (the code before the change) too** differed in 0~42 cells from run to run, and the cells that differed were always a contiguous range. The difference is mostly ±1 in the channel values of antialiased pixels. The full 808-cell run after that had all 808 the same as the reference on the first run.

- It is a phenomenon unrelated to the code change, in which rasterisation on this PC is different for a certain time. The cause could not be confirmed. Conjecture: `D2D1Resources` creates the render target as `D2D1_RENDER_TARGET_TYPE_DEFAULT` and leaves the hardware/software choice to the system, and this PC has a remote display adapter, so the choice may change with the session state.
- In the earlier comparisons that day (LuaJIT, R1) the repeated runs all reproduced, so those results are valid.
- Later comparisons go as far as "draw the cells that came out different again and see whether the reference bytes are reproduced" (only a difference that is not reproduced is a real difference). Fixing the render target to software in the tests could get rid of it at the root — not done (decision needed: it touches the D2D code).
- **Added 2026-11-17 — the cause was narrowed down.** During R4a verification, 805 of the 808 differed from the reference (`base1`) (3~8 antialiased pixels, rarely more). Drawing again with the binary from before the change (R1) differed in exactly the same way, and the pictures of R1 and the new build were the same as each other. What had changed in between was the state of the user's session: `quser` reported the session as `Disc` (disconnected). That is, **the picture changes with the session state (console/remote/disconnected)** — which fits the conjecture above (the `DEFAULT` render target leaves hardware/software to the system). The earlier "±1 wavering" may also have been a weak form of the same cause (not confirmed).
- Response: the `D2D1Resources::softwareRenderTarget` switch (1a0a8b7e, off by default). When turned on in the tests with `S100_RENDER_SOFTWARE=1`, drawing is in software only. Drawing the same cell twice was confirmed to give the same, and later phases compare with the software reference pictures (`base_sw`, the build at the time of R4a). The default behaviour of the viewer was not changed — the screen the user sees (hardware) and the test pictures (software) may differ in antialiasing.
