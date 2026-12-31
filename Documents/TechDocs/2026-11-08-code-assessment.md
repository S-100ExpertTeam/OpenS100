# OpenS100 codebase assessment (2026-11-08)

- Subject: `OpenS100.sln` (`dev-jogm`, as of commit `6d15077a`). 9 vcxproj files, about 100,000 lines of C++ (GISLibrary 61K, OpenS100 app 11K, PortrayalCatalogue 11K, FeatureCatalog 8.7K, S100Engine 5.2K, GeoMetryLibrary 3.9K, LuaScriptingReference 1.4K). 835 commits, 2021-12 to 2026-11.
- Compared with: KHOA S-100 Viewer (`S-100SimpleEditor`, KHOA below). The assessment of that side is in that repository, `Document/TechDocs/2026-11-08-code-assessment.md`.
- Legend: `[ ]` shows whether an item is handled. When fixed, `[x]` and the commit hash.

## 1. Overall

| Area | Score (10) | One-line summary |
|---|---|---|
| Feature scope | 5 | S-101 8211/GML, loading of 27 FC/PC for all products, version-aware catalogue management, S-102 HDF5 (early), exchange set reading, 8211 writing, S101Creator editing API. **No S-104/111/413 rendering, no S-98 IC drawing, no update creation** |
| Architecture | 6 | Clearly newer than KHOA: generic `S100Layer`/`S100SpatialObject`, `CatalogManager` (product + version), a separate `PortrayalCatalogue` project, Part 9 drawing instruction classes, the S-100 Ed5 model (GM_*, CI_*, signatures, Permit). But MFC and D2D coupling remains in the core |
| Code quality | 5 | Smart pointers in 284 places (6 in KHOA), UTF-8 convention adopted (176 getters with the W suffix). Even so, raw `new` in 631 places is the majority. `S101Cell.cpp` is 5,620 lines |
| Engineering practice | 3 | 0 automated tests, no CI. The documentation is better than KHOA's (BUILD.md, CONVENTIONS.md, DOXYGEN.md, Common.props) |

It is a **cleaned-up fork** of the KHOA viewer. It is not a complete rewrite (the common files share 30 to 40% of their lines after normalisation), and the design is newer on the OpenS100 side. It is a better starting point for a library than KHOA. However, the state is "features in KHOA, structure in OpenS100", so the structure has to be kept while the KHOA features are brought in.

## 2. What is done well

- `GISLibrary/CatalogManager`: selects the FC/PC by product and **version**. The same direction as `CatalogueRegistry` in opens100-web (there is no ready/fallback/unresolved state model yet).
- `GISLibrary/S10XGML.cpp` (1,735 lines): product-independent reading of S-1xx GML. It branches on extension and product at `S100Layer.cpp:51`.
- The `PortrayalCatalogue` project is separate, CSP Context/ContextParameter, PC settings UI (recent commits).
- `S101Creator.cpp` (1,234 lines): API to add/delete feature and information records, attributes and geometry. 8211 and GML writing through `S101Cell::Save`/`SaveAsENC`/`SaveAsGML` (`S101Cell.cpp:3438`).
- S-100 Ed5 model classes: `GM_*`, `CI_*`, `S100_SE_*` (signatures), Permit, `ExchangeCatalogue`.
- `CONVENTIONS.md` and `OpenS100.Common.props` (`/utf-8`) block encoding problems at the build level. KHOA does not have this.
- The `FeatureCatalog` project compiles without MFC (`UseOfMfc=false`). The first case of separating the core.
- `LayerManager.cpp` is 1,911 lines (9,749 lines in KHOA).

## 3. Problems

### 3.1 Robustness (bugs shared with KHOA)

- [ ] **Possible double delete.** `GISLibrary/S101Cell.cpp:227, 248` `delete updateInformation` without assigning nullptr afterwards. The same pattern as KHOA. Fix after checking the call paths (constructor, destructor, reopen).
- [ ] **8211 record loop.** `S101Cell.cpp:418, 572` when `subFieldCount < 1`, it does `continue` without advancing the pointer. An infinite loop is possible on a corrupt file. No validation of record length or buffer bounds.
- [ ] Check the places that receive a pugi `xml_parse_result` and do not check it: `S100Engine/S100PCLineStylesReader.cpp:61`, `GISLibrary/ExchangeCatalogue.cpp:27`, `IC_InteroperabilityCatalogue.cpp:9`, `LayerManager.cpp:1715, 1781`.
- [ ] The XSLT path makes a round trip to disk through `..\TEMP\input.xml` (`LayerManager.cpp:1314`).

### 3.2 Architecture

- [ ] **MFC and D2D coupling in the core.** `ID2D1Factory`/`ID2D1StrokeStyle` in `PortrayalCatalogue.h`. `PortrayalCatalogue` and `GeoMetryLibrary` use `UseOfMfc=Dynamic`. `S100Engine` has `CString` in 50 places and D2D/GDI in about 250 places (it has the role of a renderer, so some of it is justified). The layer and spatial object APIs of `GISLibrary` take `CString`/`HDC`, and the constructor takes `D2D1Resources*` (`S100Layer::Open`). The model and the rendering are not separated.
- [ ] `S101Cell.cpp` is 5,620 lines: 8211 I/O, the model, applying updates (lines 2426 to 3243), writing and GML output are in one class.
- [ ] The pick report is in the view (`OpenS100View.cpp:1191-1375`), not in the library.
- [ ] The `IC_*` model (about 530 lines) exists, but its only use is one commented-out line (`OpenS100View.cpp:119`).
- [ ] `S100H5.cpp` is 67 lines: a stub that reads only the root group. No S-104/111/413 rendering.
- [ ] Every `Add*` of `S101Creator` comes in two versions, `std::string`/`std::wstring` (duplication intended by the convention, but it can be reduced with a template or a conversion layer).
- [ ] The `S100Geometry/` folder exists but is not in the solution (a dead folder?).

### 3.3 Engineering practice

- [ ] **0 automated tests.** `OpenS100/TestGISLibrary.cpp` is manual code inside the app. No CI (no `.github`).
- [ ] The Doxygen configuration exists, but 2 headers have documentation comments.
- [ ] The name in `vcpkg.json` is `my-geospatial-app`, no baseline, no version pinning. The lua51 DLL/LIB in `extlibs/Lua` is tracked in git (it can be replaced with the vcpkg `lua` port).
- [ ] Toolset v143 (VS2022), C++17. BUILD.md is also based on VS2022. It does not match directive 6 (C++20, VS2026).
- [ ] Warning setting Level3, `/permissive-` and warnings as errors are not set.
- [ ] Most commit messages are one word ("mac", "local", "host"). `dev-jogm` is 41 commits ahead of `main`. The remote-only branch `makeUpdateFile` (the update creation feature) is not merged.
- [ ] Large tracked files: `Documents/OpenS100.eap` 5.4MB, `ProgramData/PC/S413_Portrayal/S413_Portrayal.zip`, the Lua DLL/LIB, fonts. The FC XML files total several MB (S-101 is 2MB).

## 4. Improvement priorities

1 to 5 in Phase 0 ([work log](2026-11-08-phase0-worklog.md)), the rest from Phase 1 on.

1. Fix the shared bugs of 3.1 (the same patch as on the KHOA side).
2. Move to C++20 + VS2026 v145, add `/W4 /permissive-` to `Common.props`.
3. Tidy `vcpkg.json` (name, baseline), Lua as a vcpkg port.
4. A gtest project and GitHub Actions (manual trigger, then push trigger after a binary cache).
5. Review and merge the `makeUpdateFile` branch.
6. Remove MFC and D2D from the core (Phase 1). Move the D2D types of `PortrayalCatalogue.h` to the render module, remove the `D2D1Resources*` dependency of `S100Layer::Open`.
7. Split `S101Cell`: 8211 reader/writer, model, applying updates.
8. The KHOA upstream (Phase 2) and the opens100-web backport (Phase 3) are in their own plan documents.
