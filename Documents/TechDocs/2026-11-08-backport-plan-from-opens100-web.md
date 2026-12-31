# opens100-web → OpenS100 backport plan (2026-11-08)

- Target repository: **OpenS100** (this repository, `dev-jogm`). It was first written in the KHOA viewer repository and was moved here. Part of the "OpenS100 (C++)" column of the table was written from the KHOA viewer code, so the items that need to be checked again against OpenS100's own code are marked (to be checked).

- Status: draft. Parent document: [roadmap](2026-11-08-roadmap-library-first.md). This document is the detail of Phase 3 of the roadmap.
- Source repository: `C:\Users\jogm\Desktop\Git\bluemap-github\opens100-web` (github.com/bluemap-github/opens100-web, v0.3.12, as of 191 commits)
- **Read first:** opens100-web already has `docs/plans/opens100-cpp-backport-feasibility.md` (2026-09-26, based on OpenS100 `55cacf84`). That document maps each web technique to its Direct2D equivalent and ranks them by effect. The measurements are in `docs/plans/visualisation-optimisation-handoff.md`. This document does not replace it; it sets the scope and the order again from the point of view of the library roadmap.

## 1. Where the two implementations stand now

| Area | opens100-web | OpenS100 (C++) | Backport direction |
|---|---|---|---|
| Module boundaries | core/gml/hdf5/iso8211/portrayal/render/sdk/openlayers/cesium separated | GISLibrary monolith + small libraries | Web → C++ (structure) |
| Product detection | DSID PRSP, GML `productIdentifier` and namespace, HDF5 `productSpecification`, CATALOG.XML, mismatch reporting | Exact match of the FC name string | Web → C++ |
| Catalogue management | `CatalogueRegistry`: product+version key, ready/fallback/unresolved, portrayal runs again even when a catalogue arrives late | FC/PC fixed when the layer is created | Web → C++ |
| Dataset validation | `validateDataset`: unresolved references, association targets, unknown roles, types and attributes, missing mandatory attributes, geometry, duplicate IDs, version mismatch | None | Web → C++ |
| Display list | A single `DisplayList` IR (`S100Presentation/5.2`), merged across cells and then sorted with `comparePainting` | Each cell drawn separately | Web → C++ |
| Lua | Lua 5.1 (WASM), a new state per cell, sandbox, worker pool, cancellation and timeout | LuaJIT, UI thread, global host state | Web → C++ (isolation, background) |
| Symbol render | Rasterised once per (symbol, size), a pattern as one grid cell | SVG → D2D geometry, `SENC_LineStyle` recreates the geometry every frame (the web backport document confirmed this in OpenS100 `55cacf84`) | Web → C++ |
| S-98 | WLA, enhanced safety contour, E-1 cell selection, overscale X1.3, update highlighting, pick report, alert catalogue, route monitoring | The `IC_InteroperabilityCatalogue` parser exists. The drawing model is in the KHOA viewer (to be checked) | Web → C++ |
| Exchange set | Part 17 reading and writing, zip | Reading only | Web → C++ (writing) |
| Cell cache | `.bmc` cell pack (a binary with the updates already applied) | SENC in-memory structure | Decide after evaluation |
| ISO 8211 | Reading + applying updates. **No writing** | Reading. Writing and update creation are in the KHOA viewer (to be upstreamed) | **C++ → web** (after the upstream) |
| Editing | S-128 spreadsheet editing only | `S101Creator` in OpenS100 (to be checked). Full editing is in the KHOA viewer | **C++ → web** |
| `HostSpatialRelate` | Not implemented (throw) | Implemented | **C++ → web** |
| S-100 edition | 5.2 only | 4.0 and 5.x mixed | C++ is wider |
| XSLT | The browser `XSLTProcessor` (to be removed from Chrome) | libxslt (round trip to disk) | C++ is more stable. Removing the round trip to disk is a C++ task |
| Tests | vitest 117 files, about 750 cases | 0 | Web → C++ (methodology) |

## 2. Backport items (priority)

P1 is Phase 2 of the roadmap, P2 is after Phase 3. Each item is written as "web reference → C++ target location → done when".

### P1. Structure and correctness

- [ ] **Catalogue registry.** Reference `packages/sdk/src/catalogue-registry.ts`, `products.ts`. Target `CatalogueRegistry` in `s100-core`: (product, version) → FC/PC, states ready/fallback/unresolved. It replaces the product detection of `LayerManager::AddLayer` (the current method on the OpenS100 side is to be checked). Done when: a dataset loads as fallback even with an FC of a different version, and a dataset without a catalogue is kept as "unresolved".
- [ ] **Product detection.** Reference `sdk/src/dataset-product.ts`, `gml-loader.ts#detectProductCode`. Target `s100::detectProduct()`: for 8211 the PRSP/PRED of the DSID, for GML `productIdentifier` → root namespace → xmlns → file name, for HDF5 the root `productSpecification`. Namespace and edition mismatches are reported as an Issue. Done when: the table of detection results for all TDS files is fixed by a test.
- [ ] **Dataset validation.** Reference `core/src/dataset-issues.ts`. Target `s100::validate(Dataset, FC)` → `std::vector<Issue>`. Done when: the same set of issue codes as the web, the same number of issues on the same TDS.
- [ ] **Common display list IR.** Reference `core/src/display-list.ts`, `parse-display-list.ts`, `portrayal/src/parse-lua-instructions.ts`. Target: align the C++ `SENC_DisplayList`/drawing instruction structures with the web IR field by field and add JSON serialisation. Done when: for the same cell and the same PC, the serialised results of the two implementations match after sorting (cross-validation test).
- [ ] **Unified sorting across cells.** Reference `comparePainting` (display plane → drawing priority → viewing group → cell precedence). Target: turn the per-cell drawing of `LayerManager::DrawS100Layer` into "merge the instructions of all cells → sort → draw once". Done when: at the boundary of adjacent cells the overlap order of areas and lines is as the S-52/S-101 PC intends.
- [ ] **Exchange set writing.** Reference `core/src/exchange-set-writer.ts`. Target `writeExchangeSet` in `s100-core`. So that the 8211 cells saved by an editor can be bundled into an exchange set.

### P1. Performance (measurements on the web side: render 335→71ms, S-102 1s→51ms)

- [ ] **Symbol bitmap cache + `ID2D1BitmapBrush` pattern.** Web `render/src/symbol-cache.ts#symbolBitmap`, `symbolFillPattern`. After deciding which to build on, the `S100_SVG_D2D1_DLL` of the KHOA viewer or the SVG handling of OpenS100. Add a bitmap cache per (symbol, size, colour profile). An area pattern is a bitmap of one grid cell + a skew matrix.
- [ ] **Remove the per-frame recreation of geometry.** `GetNewD2Geometry` of `SENC_LineStyle.cpp`, which the web document pointed out. Create the geometry once when the feature is loaded and do only the view transform with a matrix.
- [ ] **Interning of dash arrays and text state.** Web `canvas-renderer.ts`. In D2D, cache `ID2D1StrokeStyle` keyed by the content of the dash pattern, and the same for `IDWriteTextFormat`.
- [ ] **S-102 valid cell rings.** Web `core/src/valid-grid-rings.ts`. 28k rectangles → 1.6k rings. The same algorithm in the C++ S102 coverage drawing.
- [ ] **Depth and coverage resampling once.** Web `coverage-renderer.ts`. Once per revision.

### P2. Execution model

- [ ] **Lua isolation.** Create a new `lua_State` per cell, remove io/os/dofile, move the host function state from the statics of `host_data.cpp` to a session object. After that, a background thread pool + cancellation. Web `portrayal/src/lua-runtime.ts`, `worker-pool.ts`.
- [ ] **Render thread.** After sorting out the ownership of the D2D resources (`D2D1Resources`, the `BindDC` path). The web pattern of "show the last frame with a similarity transform and wait for the new frame" is also possible in D2D.
- [ ] **Remove the XSLT round trip to disk.** libxslt on memory buffers. Unrelated to the web, but in the same phase.
- [ ] **S-98 Annex D.** WLA (`core/water-level-adjustment.ts`), enhanced safety contour, E-1 cell selection (`dataset-loading.ts`), overscale, update highlighting (`update-report.ts`), pick report (chapter 14). Move the current C++ IC drawing onto this model.
- [ ] **Cell pack (`.bmc`).** Web `docs/plans/cell-pack-format.md`. Decide after evaluating whether it is worth using as the C++ SENC serialisation. If the format is shared, the web and C++ can read the same cache.

### Not to be ported

- Typed array packing for the worker boundary (`core/transfer.ts`), the GC budget (`CACHED_BYTES_PER_INSTRUCTION`). They exist because of browser constraints. (The web backport document reaches the same conclusion.)
- The OpenLayers/Cesium adapters, the Canvas/WebGL renderers themselves. The backend is different.
- The structure that depends on the browser `XSLTProcessor`. For C++, libxslt is better.

## 3. Candidates for the opposite direction (C++ → web)

These are items to be handled in the web repository, but they are written here so that both sides see the same list.

- ISO 8211 writing and update file creation (KHOA viewer `S101Cell::Save`, `CreateUpdateFile`; after the upstream to OpenS100).
- Implementation of `HostSpatialRelate` (based on `S100Geometry`).
- Feature and geometry editing model (snap, undo, relations and automatic relations).
- Loading S-100 4.0 data.
- Drawing every component of a compound line style (the web draws only the top level).

## 4. Cross-validation scheme (common to the two repositories)

- Common TDS: `D:\s100-reference\tds` and `ProgramData/KRS_TDS` (to be separated from the repository). There is a `conformance/manifest.json` through which the two repositories reference the same file list.
- Snapshots of expected results: per file (product detection result, feature count, list of validation issues, hash of the display list JSON). The web vitest and the C++ gtest read the same snapshots.
- The snapshot store is at first a copy in `test/fixtures` of each repository, and once stable it is separated into an `opens100-conformance` repository.

## 5. Progress record

| Date | Item | Commit | Notes |
|---|---|---|---|
| 2026-11-08 | Document written, moved to the OpenS100 repository | | Based on a survey of the opens100-web inventory |

## Change history

- 2026-11-08 Draft written.
