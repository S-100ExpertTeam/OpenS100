# KHOA S-100 Viewer → OpenS100 upstream plan (2026-11-08)

- Status: draft. Parent document: [roadmap](2026-11-08-roadmap-library-first.md) Phase 2. Directive 4.
- Source repository: `C:\Users\jogm\Desktop\Git\S-100SimpleEditor` (private, branch `jogm`). The plan from that side's point of view is in that repository, `Document/TechDocs/2026-11-08-khoa-viewer-plan.md`.
- Principle: **do not copy code; rewrite it to fit the boundaries and conventions of OpenS100 (UTF-8 `std::string`, smart pointers, no MFC or D2D in the core).** The KHOA implementation is a reference implementation and a test oracle. Every feature brought in gets gtest and TDS-based tests.

## 1. Comparison of the current state

KHOA code is given as paths in the KHOA repository, OpenS100 code as paths in this repository.

| Feature | KHOA | OpenS100 | Verdict |
|---|---|---|---|
| S-102 HDF5 | `libS100HDF5/S102.cpp` + `GISLibrary/S102Cell.cpp` (colour map, safety depth, no-go) | `GISLibrary/S102H5.cpp` 231 lines, D2D bitmap | Partial |
| S-104 / S-111 / S-413 HDF5 | `libS100HDF5/S104.cpp, S111.cpp, S413.cpp` + `*Cell.cpp` (time series, S-111 animation, arrow thinning) | `GISLibrary/S100H5.cpp` 67-line stub | **None** |
| BAG | `GISLibrary/BAG.cpp`, `BAGLayer.cpp` | None | None (low priority) |
| Exchange set | `S100ExchangeSet/` (3.4K): `ExchangeSetXML`, `ENC_ExchangeSet`, CATD | `GISLibrary/ExchangeCatalogue.cpp`, `S100ExchangeCatalogue.cpp`, dataset manager UI | Mostly equivalent. A diff of the differences is needed |
| S-98 IC | `DLL_InteroperabilityCatalog/` (3.8K) + `LayerManager::DrawS100Datasets_IC_ON/OFF` + ribbon UI | `GISLibrary/IC_*.cpp` model 530 lines, no drawing | Model partial, **no drawing** |
| 8211 writing | `DRReaderWriter`, `DRDirectoryInfoWriter`, `S101Cell::Save` | `S101Cell::SaveAsENC` (based on R_DDR) | Equivalent |
| Update file **creation** | `S101Cell::CreateUpdateFile` (:3811), merge (:5342) | Only in the remote branch `origin/makeUpdateFile` | Branch merge needed |
| Update **application** | `S101Cell::Update*` | `S101Cell.cpp:2426-3243` | Equivalent |
| Feature and geometry editing | `NewFeatureManager`, `ENCEditStructure`, `S100EditingResource`, snap, undo, relations | `S101Creator` (1.2K), `S100EditRender` | Partial |
| CS procedures (C++) | 11 `GISLibrary/S101_CS_*.cpp` files + `S101_ConditionalSymbol` | None (only the CS of the Lua PC) | None. **S-101 PC 2.0.0 includes Lua CS, so the C++ CS may be legacy. Check whether it is needed** |
| XSLT portrayal | `S101Portrayal/ProcessS101XSLT.cpp` | `ProcessS101::ProcessS100_XSLT` | Equivalent |
| SVG → D2D | `S100_SVG_D2D1_DLL/` (6.5K): geometry cache, WIC pattern bitmap | `S100Engine/SVGReader.cpp`, `S100SymbolManager.cpp` | Equivalent to partial. Compare the cache strategies |
| Pick report | `GISLibrary/PickReportResult`, `libS100HDF5/PickedFeature` (library) | `OpenS100View.cpp:1191-1375` (view) | KHOA is right about the location |
| Coverage layer and colour map | `ColorMap*`, `S101_CoverageLayer` | None | None |
| S-124 manager | `S124Manager` | `S10XGML` generic | Check whether the generic one is enough |
| S-57 / S-52 / S-63 | `ENC_S101_Factory`, `ENC_Feature/Vector` (detection only, loading refused), `PLLibrary` (S-52 style symbols) | None | **In scope** under directive 2. But low priority (after P3). The KHOA code only detects, so a separate design is needed |
| AIS/NMEA/ship monitoring, routes, SECOM, OpenAPI, tides | Many | None | **Left in the viewer.** But the core model of route monitoring (S-98 route monitoring) is an opens100-web backport item |

## 2. Upstream items (priority)

### P1. Core data (first half of Phase 2)

- [x] **U0. Geodesy functions (LatLonUtility convergence, first round).** (85f9c919) Great circle and rhumb line distance/bearing/destination point, degree-minute-second conversion and polygon centroid, which were only in the viewer fork, were moved up into `s100::geodesy` (`LatLonUtility/Geodesy.h`: `Position`, `Course`, `LengthUnit`, `RhumbInverse/Direct`, `GeodesicInverse/Direct`, `DmsToDegrees`, `PolygonCentroid`), and the old names the viewer uses (`GetDistanceRhumbLineMercator`, `CalcGreatCirclePosByGeographicLib`, `DMStoDegree` and others) are kept as thin wrappers. 9 tests. This is the precondition for the viewer to drop its own `LatLonUtility` fork and link `opens100::latlon`. Remaining differences: the coordinate string functions (`CheckFormWGS`, `GetDegree`, `LatLonToWGS` and others, wide strings), `UNIT` being an `enum class`, the virtual destructor of `Pos`. Not to be put in the core: `Convert` (PROJ-based EPSG conversion), the timestamp and file writing utilities, `TileCalculator`, `TimeUtil` — these stay in the viewer.
- [ ] **U1. HDF5 module.** Rewrite within the `s100-hdf5` boundary with `libS100HDF5` as reference: a common `S100H5File` (metadata, feature information group, axis and grid parameters), S-102 (depth grid, uncertainty), S-104 (water level time series), S-111 (current speed and direction time series, stations/grid), S-413 (weather). Rendering is separate (grid → coverage display instructions). Done when: the loading tests for the S-102/104/111 files of `D:\s100-reference\tds\KOR_TDS\KOR_S-1xx\` pass, and a visual check.
- [ ] **U2. Update creation.** Merge the `origin/makeUpdateFile` branch into `dev-jogm` and compare the result with KHOA `CreateUpdateFile`. Done when: a round-trip test of base+update → merge → decompose again.
- [ ] **U3. Fill the exchange set differences.** Diff KHOA `S100ExchangeSet` and OpenS100 `ExchangeCatalogue`. Fill in what is missing in the handling of CATD, signatures and support files. Done when: a parsing test of `KOR_TDS\S100_ROOT\CATALOG.XML` (808 cells).
- [ ] **U4. Pick report as a library.** Move the implementation in the view to `s100-sdk`, with the KHOA `PickReportResult` structure as reference. Includes HDF5 grid picking.

### P2. S-98 and render (second half of Phase 2)

- [ ] **U5. S-98 IC drawing model.** Redefine the logic of KHOA `DrawS100Datasets_IC_ON/OFF` as "apply the IC → filter the display list and adjust priorities" and separate it from the renderer. Design it together with the S-98 implementation of opens100-web (`dataset-loading.ts`, `update-report.ts`).
- [ ] **U6. Coverage and colour map.** S-102 colour map, colouring by safety depth, no-go areas. After U1.
- [ ] **U7. Unify the SVG cache strategy.** After comparing the two implementations, geometry created once + bitmap cache (combined with backport P1).

### P3. Editing (after Phase 2, after the user's decision)

- [ ] **U8. Editing model.** KHOA `NewFeatureManager`, snap, undo, relations and automatic relations on top of `S101Creator`. Whether the editing features go into the public library is the user's decision (separate the parts tied to KHOA requirements).

### Not to be done

- The `S101_CS_*` C++ CS procedures: check whether the S-101 PC 2.0.0 Lua CS has replaced them, and if so, do not bring them in.
- BAG: low priority. S-57/52/63 are included in the scope under directive 2, but they are not handled in Phase 2 (a separate plan).
- Viewer-specific things (AIS, route UI, SECOM, OpenAPI, tides, installation): left in KHOA.

## 3. Procedure (for each item)

1. Write down briefly the entry points, dependencies and inputs/outputs of the KHOA implementation (in this document or in a note per item).
2. Design the header (public API) that fits the OpenS100 boundary first. No MFC, D2D or `CString`.
3. Write the TDS-based tests first with gtest (with the KHOA result as oracle).
4. Implement. Smart pointers, UTF-8.
5. Visual check in the `OpenS100` app.
6. Check the item off in this document, commit.

## 4. Progress record

| Date | Item | Commit | Notes |
|---|---|---|---|
| 2026-11-08 | Document written | | Based on a comparative survey of the two repositories |
| 2026-11-09 | U0: geodesy functions upstream + `s100::geodesy` | 85f9c919 | Tests 26/26, also included in the CMake target `opens100::latlon` |
| 2026-11-09 | FC convergence: association binding lookup, path constructor, `isProductId` | 6058305f | Tests 30/30. The viewer deletes its `FeatureCatalog` fork and uses `opens100[feature-catalogue]` (viewer branch `jogm-opens100-fc`, 502bd0e9) |
