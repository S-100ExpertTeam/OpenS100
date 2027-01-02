# OpenS100 roadmap: from an S-101 viewer to the core S-100 library (2026-11-08)

- Status: draft. Owner: jogm. Other sessions read [DIRECTIVES.md](DIRECTIVES.md) and this document first, and on a change write it with the date in "Change history" below.
- Related documents: [code assessment](2026-11-08-code-assessment.md), [opens100-web backport](2026-11-08-backport-plan-from-opens100-web.md), [KHOA viewer upstream](2026-11-08-upstream-plan-from-khoa-viewer.md), [Phase 0 work log](2026-11-08-phase0-worklog.md)

## 1. Goal

Make OpenS100 **the core C++ library of the S-100 field**. Its position is the same as GEOS (geometry), GDAL (formats) and libcurl (protocols). It is "the basic library you pull in to handle the S-100 related standards", and in the end it is **registered in the official vcpkg registry as the `opens100` port**.

S-100 means the whole framework standard. Part 3 (data model), 4a (metadata), 5 (FC), 7 (spatial schema), 9/9a (portrayal, Lua), 10a/10b/10c (ISO 8211, GML, HDF5), 13 (scripting), 15 (security), 17 (exchange set), S-98 (interoperability), the S-101 to S-131, S-201 and S-4xx product specifications.

At present OpenS100 is, as the README says, an "open source S-101 ENC viewer". This definition changes. **The library is the centre, and the `OpenS100` app (MFC) becomes a thin consumer app that verifies the library.** Other consumers of the same library are the KHOA S-100 Viewer and, in the long term, the ECDIS and editors of other organisations.

## 2. Roles of the three repositories

| Repository | Role | Direction |
|---|---|---|
| **OpenS100** (this repository, public, MPL-2.0) | Core library + minimal verification app | Every core feature gathers here |
| **KHOA S-100 Viewer** (`S-100SimpleEditor`, private) | A complete viewer and editor that uses OpenS100. Organisation-specific features such as KHOA OpenAPI, SECOM, AIS, routes and tides | Drops its own engine (GISLibrary, 90K lines) and links OpenS100. **Core features that exist only in the KHOA viewer are upstreamed to OpenS100** |
| **opens100-web** (public, TS) | Browser implementation. It started with OpenS100 as reference but is ahead in structure, tests and performance | **The designs that are ahead are backported to OpenS100.** What the web lacks (8211 writing, editing) goes in the opposite direction |

The upstream (KHOA → OpenS100) and the backport (web → OpenS100) come into OpenS100 at the same time, so **the module boundaries of OpenS100 are set up first and things are accepted to fit those boundaries.** If the KHOA code is brought in as it is without boundaries, OpenS100 only becomes a copy of the KHOA viewer.

## 3. Target architecture

### 3.1 Module split (aiming at a 1:1 correspondence with the opens100-web packages)

| Module | Responsibility | OpenS100 now | To come from the KHOA viewer | opens100-web counterpart |
|---|---|---|---|---|
| `s100-core` | Data model (features, information, spatial objects, attributes), FC/PC/IC parsers, display list IR, product detection, catalogue registry, dataset validation, exchange set model | `S100Engine`, `FeatureCatalog`, `PortrayalCatalogue`, `GISLibrary/ExchangeCatalogue`, `IC_InteroperabilityCatalogue` | `S100ExchangeSet` (reading extensions), `DLL_InteroperabilityCatalog` merged after comparison | `packages/core` |
| `s100-iso8211` | Part 10a reading and writing, applying and creating updates | `GISLibrary/S101Cell` (reading), `DRReader*`, `R_*Record` | 8211 writing (`S101Cell::Save`), update creation and merge (`CreateUpdateFile`) after checking | `packages/iso8211` (no writing) |
| `s100-gml` | Part 10b reading and writing | `GISLibrary/S10XGML` | Compare `S100DatasetGML`, `GmlifileMakeByPugi` | `packages/gml` |
| `s100-hdf5` | Part 10c reading, grids and time series (S-102/104/111/413/507) | (being checked: S-102 test stage) | **All of `libS100HDF5`** | `packages/hdf5` |
| `s100-portrayal` | Lua (Part 13 host functions), XSLT engine, drawing instruction parser, CSP, viewing group and scale filters, S-98 Annex D | `LuaScriptingReference`, `GISLibrary/ProcessS101`, `host_*` | 23 `S101_CS_*`, compare the XSLT path | `packages/portrayal` |
| `s100-geometry` | Geometry operations, projection, MBR, spatial relations (`HostSpatialRelate`) | `GeoMetryLibrary`, `LatLonUtility` | Compare `S100Geometry` | Part of core |
| `s100-render-d2d` | Direct2D backend: SVG symbol geometry and bitmap cache, pattern brush, line styles, text | `GISLibrary` (the drawing part) | `S100_SVG_D2D1_DLL` | `packages/render` |
| `s100-sdk` | Facade: session, layer management, cell selection (S-98 E-1), picking, alerts, route monitoring | `GISLibrary/LayerManager` (1.9K lines) | Of the alerts and coverage of the KHOA `LayerManager`, only what belongs to the core | `packages/sdk` |
| `s100-c` | C ABI wrapper | None | `DLL_GisLibraryWrapper` as reference | Not applicable |
| `apps/opens100` | Minimal MFC verification app | `OpenS100` (11K lines) | None | `apps/viewer` |
| (KHOA repository) | Complete viewer | | `GISViewer`, `RoutePlanner`, `SECOMLib`, `AISStream`, `libOpenAPI`, `TideTables` | `apps/viewer-ol` |

Principles:
- The core modules (`s100-core` to `s100-sdk`) **do not include MFC, ATL, `d2d1.h`, `afx*.h` or `windows.h`** (directive 18, all platforms). Strings are internally `std::string` (UTF-8) as in CONVENTIONS.md. `CString` is removed from the core (at present 55 places in S100Engine, 325 places in GISLibrary).
- The core modules do not know the UI. Errors are returned as exceptions or in the `std::expected` style, and `AfxMessageBox`, `CFileDialog` and `OutputDebugString` are not called.
- Ownership is stated with `unique_ptr`/`shared_ptr` (at present used in 373 places, raw `new` in 705 places). Raw `new`/`delete` are removed from the core.
- Global state (Lua host statics, class static settings) moves to a session object.
- Dependency direction: core ← iso8211/gml/hdf5 ← portrayal ← sdk ← render-d2d ← apps. No includes in the reverse direction.

### 3.2 Build system

- **Move to CMake.** A vcpkg port in practice requires CMake. `.vcxproj`/`.sln` are kept during the transition, but the core modules move to CMake targets first and the app last.
- All dependencies come from the vcpkg manifest: pugixml, hdf5, geographiclib, libxml2, libxslt, lua (5.1 compatible), openssl, sqlite3, boost-geometry or clipper2, utfcpp. `extlibs/` and vendoring are removed. The name `my-geospatial-app` in the current `vcpkg.json` becomes `opens100`, and `builtin-baseline` is added.
- Compiler: `/std:c++20 /W4 /permissive- /utf-8`, warnings as errors in the core. Put in `OpenS100.Common.props` so that it applies to every project.

### 3.3 Build speed (directive 17)

At present the full build is very slow in both repositories. Candidate causes and countermeasures:

| Cause | Countermeasure | Phase |
|---|---|---|
| Win32/x64/ARM64 × Debug/Release configurations in every project | **The configurations are kept** (directive 19: the vcpkg CI builds the x86, x64 and arm64 triplets). Locally only x64 is built, and the other configurations are checked in the CI matrix. After the move to CMake the duplication of configurations disappears | Phase 4 |
| The PCH differs from project to project, and some include `<afx*.h>`, `<d2d1.h>` and the HDF5 headers in every TU without a PCH | Remove the heavy headers from the core (removing MFC and D2D is itself a build speed improvement), tidy the PCH per module, forward declarations | Phase 1 |
| Huge TUs (`S101Cell.cpp` 5.6K lines, KHOA `LayerManager.cpp` 9.7K lines) | Split | Phases 1 to 4 |
| vcpkg builds hdf5, libxslt, openssl and boost from source | Binary cache (local `files` + CI `GitHub Actions cache` or NuGet), and for header-only dependencies such as boost-geometry only the range needed | Phase 0 |
| The MSBuild incremental build is slow and `-m` parallelism is per project | Move to CMake + Ninja (per-file parallelism), `ccache`/`sccache` | Phase 4 |
| Overuse of templates, or implementation in headers | After measuring (`/d1reportTime`, `-ftime-trace`), tidy from the top headers | Phase 1 |

Measurement comes first: in Phase 0 the clean build and incremental build times are recorded (`MSBuild -clp:PerformanceSummary`, `/Bt+`), and after that they are measured again under the same conditions at every phase.

### 3.4 Shape of the public API (draft)

```cpp
namespace s100 {
  FeatureCatalogue   loadFeatureCatalogue(const std::filesystem::path&);
  PortrayalCatalogue loadPortrayalCatalogue(const std::filesystem::path&);
  class CatalogueRegistry;            // (product, version) -> FC/PC, ready/fallback/unresolved

  struct ProductInfo { std::string productId; std::string edition; Encoding enc; };
  ProductInfo detectProduct(const std::filesystem::path&);   // DSID/PRSP, GML namespace, HDF5 attr
  std::unique_ptr<Dataset> openDataset(const std::filesystem::path&, const CatalogueRegistry&);
  void applyUpdates(Dataset&, std::span<const std::filesystem::path>);
  void writeIso8211(const Dataset&, const std::filesystem::path&);
  void writeGml(const Dataset&, const std::filesystem::path&);
  std::vector<Issue> validate(const Dataset&, const FeatureCatalogue&);

  DisplayList portray(const Dataset&, const PortrayalCatalogue&, const ContextParameters&);
  DisplayList mergeAndSort(std::span<const DisplayList>);     // unified sorting across cells

  ExchangeSet readExchangeSet(const std::filesystem::path&);
  void writeExchangeSet(const ExchangeSet&, const std::filesystem::path&);
}
```

Rendering is a separate module that takes a `DisplayList` as input, and the core API does not know the renderer.

## 4. vcpkg registration requirements and path

1. A public Git repository (met) and **tagged releases** (SemVer). The port pins a tag/commit.
2. A **CMake build** with `install()` rules and a config export for `find_package(opens100 CONFIG)`.
3. Every dependency is a vcpkg port. No vendoring.
4. An OSI licence (MPL-2.0, met). The bundled FC/PC catalogues (works of IHO and KHOA) have a different licence, so they are **separated from the library source** into a separate data package.
5. `x86-windows`, `x64-windows`, `arm64-windows`, `x64-windows-static` (directive 19), then `x64-linux`, `arm64-osx`. Under directive 18 all platforms are the goal, so the core does not use Windows-only APIs. In the long term `wasm32-emscripten` (the possibility of sharing the core with opens100-web).
6. `portfile.cmake`, a `vcpkg.json` for the port, `usage`. Passing the vcpkg CI.

Recommended path: first make the port in **our own Git registry** (for example `S-100ExpertTeam/vcpkg-registry`) so that the KHOA viewer gets it through `vcpkg-configuration.json`. This is the technical form of "the KHOA viewer uses OpenS100". When the core is stable and the Linux build works, a PR to microsoft/vcpkg.

## 5. Phases

| Phase | Content | Done when |
|---|---|---|
| **Phase 0** Preliminary clean-up | Code assessment, memory and robustness bug fixes, C++20, tidying `vcpkg.json`, gtest project + GitHub Actions, developer documentation | Everything in the [Phase 0 work log](2026-11-08-phase0-worklog.md) checked. x64 Debug/Release builds pass |
| **Phase 1** Setting up the boundaries | Remove the MFC and D2D includes from the core projects (measured with a compile guard), remove `CString`, remove UI calls, global state to a session object, enforce the dependency direction | The core compiles without `afx*.h` and `d2d1.h`. The tests link only the core |
| **Phase 2** Upstream, first round | From the KHOA viewer: `libS100HDF5` (S-102/104/111/413), exchange set reading extensions, 8211 writing and update creation, the S-98 IC drawing model. Brought in by rewriting to fit the boundaries (3.1) | P1 of the [upstream plan](2026-11-08-upstream-plan-from-khoa-viewer.md) done. Loading tests for all TDS products |
| **Phase 3** Backport, first round | Catalogue registry, product detection, dataset validation, unified sorting of the display list across cells, symbol bitmap cache, removal of the per-frame recreation of geometry | P1 of the [backport plan](2026-11-08-backport-plan-from-opens100-web.md) done. Render time measurements documented |
| **Phase 4** Modularisation and CMake | Reorganise directories and targets as in the table of 3.1. Build the core with CMake. Split `S101Cell` into 8211 I/O and the model | The core and the tests build with `cmake --build`. The OpenS100 app links the CMake outputs |
| **Phase 5** API stabilisation and own registry | Tidy the public headers, C ABI, Doxygen, SemVer 0.x tags, a port in our own vcpkg registry. **The KHOA viewer starts linking this port** | The KHOA viewer uses one core feature (8211 loading) through `find_package(opens100)` |
| **Phase 6** Official registration | Linux and macOS build CI, separation of the catalogues, microsoft/vcpkg PR | The port is merged. The KHOA viewer switches to the official port |
| **Phase 7** Stable C API and Python bindings | A C API over the core (catalogues, datasets, portrayal to a display list, rendering to an image) that keeps its ABI within a major version, as GEOS does with its C API over C++. Python bindings on that C API, published as wheels. Other packagers follow (conda-forge, Linux distributions) | A program written in C and a Python script each open a dataset, portray it and write a PNG, in CI on Windows, Linux and macOS. `pip install` gives a working package |

The order of Phases 2 and 3 may be swapped, but **Phase 4 does not start without Phase 0.**

## 6. Decisions and open questions

Decisions:
- Library name `opens100`, namespace `s100`.
- **C++20 is the default standard** (directive 6). Stable in VS2026 (MSVC v145). `std::span`, `std::format`, concepts, ranges and designated initializers are used. C++23 and modules are on hold.
- **The priority is core features and performance, the UI comes after that** (directive 3). The `OpenS100` app is kept as a means of verification.
- Lua stays compatible with 5.1, which Part 13 is based on.
- **The KHOA viewer references OpenS100 as a vcpkg port** (directive 16). No submodule, no source copy.
- **Support for all platforms is the goal** (directive 18): Windows, Linux, macOS, and WASM if possible. The core does not use MFC, ATL, Direct2D, GDI or the Win32 API. File I/O is `std::filesystem`/`std::fstream`, strings are UTF-8 `std::string`, threads are `std::thread`/`std::jthread`. Windows-only code is only in `s100-render-d2d` and the app.
- **Build speed is managed as a separate work stream** (directive 17). Section 3.3 above.
- **The render backend is Skia alone** (directive 24). The same code on Windows, Linux, macOS and WASM (CanvasKit). Direct2D is kept during the transition only as a reference implementation to compare the results of the Skia renderer with, and is removed afterwards. `s100-render-d2d` in the module table is in the end replaced with `s100-render-skia`. It is introduced in Phases 3 to 4, when the display list IR is settled.

Open questions (the user's decision needed):
- The redistribution licence of the FC/PC catalogues (IHO, the KHOA provisional catalogues).
- Whether to keep the name `GISLibrary` or change to the module names of 3.1 (Phase 4).
- **The actual behaviour of the `RhumbLine` destination point functions** (found 2026-11-09): `LatLonUtility::GetDestinationPointRhumbLineMercator[ByGeographicLib]` has always computed along a geodesic (great circle), in both OpenS100 and the KHOA viewer. The difference from a true rhumb line, due east at 35N, is 19 m at 10 NM, 1.9 km at 100 NM and 16.9 km at 300 NM. The viewer's route legs, AIS prediction vectors and augmented ray use this function. For now the behaviour was kept (the test `GeodesyLegacy.RhumbNamedDestinationFollowsAGeodesic` fixes it). A decision is needed on whether to change it to a rhumb line. The correct rhumb line is `s100::geodesy::RhumbDirect`.

## Change history

- 2026-11-08 Draft. It was first written in the KHOA viewer repository, but the user corrected that the target is OpenS100, so it was moved to this repository and section 2 (roles of the three repositories) and the upstream phase were added.
- 2026-11-08 Directives 16 to 18 reflected: the vcpkg reference confirmed, the build speed section (3.3) added, all platforms and the removal of MFC made decisions.
- 2026-11-08 Directive 19 reflected: the plan to delete the Win32/ARM64 configurations withdrawn, x86 and arm64 added to the triplet list.
- 2026-11-08 Directive 24 reflected: the render backend is Skia alone, D2D is the reference implementation during the transition.
- 2026-11-09 Phase 1 complete (the 6 core projects have no MFC, `/permissive-`, `/W4` + warnings as errors). The skeleton of Phases 4 and 5 was set up ahead of schedule: CMake build, install, overlay port, consumer example, and the viewer started using `opens100::latlon` through vcpkg. For details see `2026-11-09-cmake-vcpkg-skeleton.md`.
- 2026-12-31 Phase 7 added at the user's request: a stable C API and Python bindings, so that other products can build on OpenS100 as they do on GEOS and GDAL. Phase 5 names a C ABI; Phase 7 is where it becomes the supported interface.
- 2027-01-02 Phase 7, first step: `opens100::c` (`CApi/opens100.h`, option `OPENS100_BUILD_C_API`, port feature `c-api`) is a C API over a view and its Skia frame: catalogues, layers, size, fit, centre, scale, pan, zoom, pixel and position, draw, pixels, PNG. `examples/c/main.c` is C and draws a sample cell on Windows (x64). Second step the same day, from the list of what a WinUI viewer needs: rotation, the extent in degrees and a fit to one, layers (remove, show and hide, path, extent, fit), palette, display mode, texts, scale minimum, symbol scale, pixels per centimetre, the context parameters of a product's catalogue and a rebuild of the portrayal, a copy of the pixels into the caller's buffer, and `opens100::c-shared` (option `OPENS100_BUILD_C_API_SHARED`): the same API as `opens100.dll`, loaded and drawn with from Python (ctypes) on Windows x64. Still to do: drawing straight into the caller's buffer, cancelling a draw, progress and log callbacks, a margin around the draw, layer order and information, exchange sets, a folder of catalogues, display settings a view instead of a process, viewing groups, languages, picking and attributes, grids in time, own ship and routes, editing, the shared library in the port and on ARM64, a CI run of the C example, the Python bindings.
- 2027-01-02 The C API has its tests in the repository: `Tests/CApiTests`, Python that loads the shared library with ctypes and reads the functions from `CApi/opens100.h`, run by ctest (option `OPENS100_BUILD_C_API_TESTS`) and by the Windows job of CI. They use only data the repository has, and fail when a function of the header is called by no test.
- 2027-01-02 The C API gives what the library gained since: features found by the value of an attribute (`opens100_view_find_by_value`), the depths in colours of the caller, a sail along the route, and route checks that search the charts of the database and of an exchange set along the whole route, whatever the view shows.
- 2027-01-02 Phase 7, third step: most of what a WinUI viewer asked for. Picking, features and grids as JSON, search, layer order, exchange sets, viewing groups and dates, languages, cancelling a draw, a margin, drawing into the caller's memory, a print at another size and resolution; the System Database (import, protected data, the catalogue that matches a dataset); shapes, own ship, targets, routes and their check, warnings, a legend; editing of S-101 with undo and redo (`GISLibrary/S101EditHistory.h`), associations, vertices and a check before saving; dataset summaries, support files, scales and overscale, update files, manual updates, S-128, XYZ soundings, Chart 1, error codes and a log. The depth settings of S-102 (enhanced safety contour, uncertainty, water level adjustment, sun), update files made from what was edited, and the ECDIS Update Status Report. Every view has its own display settings, and a layer that is added tells its progress and can be cancelled. Still to do: a portrayal of the edited features only (a whole one of a cell of 3000 features takes about 0.2 s), the shared library in the port and on ARM64, a CI run of the C example, the Python bindings.
