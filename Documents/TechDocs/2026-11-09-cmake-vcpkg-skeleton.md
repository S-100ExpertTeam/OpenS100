# CMake and vcpkg skeleton: break through end to end first (2026-11-09)

- Status: in progress. A preliminary piece of [Phases 4 and 5](2026-11-08-roadmap-library-first.md) of the roadmap.
- Directives: 16 (the KHOA viewer references OpenS100 through vcpkg), 18 (all platforms), 17 (build speed).

## Why now

The roadmap puts the move to CMake (Phase 4) and the vcpkg port (Phase 5) after the upstream and the backport. But the final form,
"the viewer uses OpenS100 through vcpkg", is a long chain of configure → build → install → `find_package` → port → external consumer,
and this chain is needed just the same even with only one module. So **the whole chain is set up first with only the modules
that are already platform neutral**, and the other modules go onto the same frame as their Windows dependencies come out. It runs in parallel with the content work of Phases 2 and 3.

`.sln`/`.vcxproj` remain the full build. CMake builds the same source files (every `*.cpp` of the directory, checked to be
identical to the vcxproj list), so that the two builds do not drift apart.

## What exists now

| File | Role |
|---|---|
| `CMakeLists.txt` | A static library per module. `opens100_add_module(<target> <directory> DEPENDS …)` |
| `cmake/opens100Config.cmake.in` | Configuration for `find_package(opens100 CONFIG)`. It finds the dependencies (pugixml, GeographicLib, utf8cpp) again |
| `ports/opens100/` | Overlay port. Inside a checkout it builds that checkout, and when copied somewhere else (a registry) it fetches the pinned commit from GitHub |
| `examples/consumer/` | A separate project. It gets opens100 through a vcpkg manifest + `overlay-ports` and reads an FC |

Targets (namespace `opens100::`):

| Target | Source | Depends on |
|---|---|---|
| `latlon` | `LatLonUtility/` | GeographicLib |
| `geometry` | `GeoMetryLibrary/` | latlon |
| `featurecatalog` | `FeatureCatalog/` | latlon, pugixml, utf8cpp |

Headers are installed as `<prefix>/include/opens100/<module directory>/<header>`. This is the same relative layout as the source tree, so
the `"../LatLonUtility/x.h"` includes between modules keep working after installation, and a consumer writes
`#include <FeatureCatalog/FeatureCatalogue.h>`. The final header path (`s100/…`) is decided at the module reorganisation of Phase 4.

## Verification (2026-11-09, x64-windows)

```
:: 1) the library only
cmake -S . -B build/cmake -G Ninja -DCMAKE_BUILD_TYPE=Release ^
      -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake ^
      -DVCPKG_INSTALLED_DIR=%CD%\vcpkg_installed\x64-windows -DOPENS100_WARNINGS_AS_ERRORS=ON
cmake --build build/cmake && cmake --install build/cmake --prefix build/install

:: 2) through the port up to the external consumer
cmake -S examples/consumer -B build/consumer -G Ninja -DCMAKE_BUILD_TYPE=Release ^
      -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake
cmake --build build/consumer
build\consumer\opens100_consumer.exe ProgramData\FC\S-101_FC.xml
```

Result: 86 translation units pass with `/W4 /WX /permissive-`, the port builds in 19 seconds (debug + release), the consumer prints
`product: S-101 / feature types: 190`. It uses the VS developer command prompt (vcvars64) and the CMake 4.x and Ninja included in VS.
`-DVCPKG_INSTALLED_DIR` is there to reuse the packages MSBuild has already installed (without it the whole manifest is installed anew).

Notes:
- With a port that builds the checkout directly, vcpkg does not know about source changes. After changing the library, make it build again
  with `vcpkg remove opens100` (in manifest mode, delete `vcpkg_installed`) or by increasing `port-version`.
- The port builds static libraries only (`vcpkg_check_linkage(ONLY_STATIC_LIBRARY)`). DLL export macros come after the public API is settled.

## What was fixed along the way

- `LatLonUtility` is also `/W4` + warnings as errors (the unconditional `#define _CRT_SECURE_NO_WARNINGS` in a header, unused local variables,
  `To_Lowercase`, which used `towlower` on `char`).
- The bug where `FeatureCatalogue::SetVersionNumber` did not store the original text, so `GetVersionNumber()` was always an empty string.
  It showed up in the output of the consumer example.

## Next

- [x] The KHOA viewer gets this port through `overlay-ports` and uses it (2026-11-09, viewer commit 633437fa). The first target is not the FC but the **geodesy functions (`opens100::latlon`)**. The viewer has forks of `FeatureCatalog`, `GeoMetryLibrary` and `LatLonUtility` with the same class names, so the same module cannot be linked while the forks stay as they are. So (1) the functions that were only in the viewer fork were moved up into OpenS100 (upstream U0, 85f9c919), (2) feature selection was added to the port so that the viewer gets only the default package (`latlon`) (4899a312), and (3) the viewer's `LatLonUtility.h` was turned into a thin header that forwards to the OpenS100 headers and 17 duplicate implementations were deleted. The viewer's Debug x64 build and run (loading a cell) were checked. `GeoMetryLibrary` and `FeatureCatalog` follow in the same order (move up → separate as a feature → remove the fork).
- [x] `GeoMetryLibrary` convergence: **decided not to do it** (surveyed 2026-11-09). The `Scaler` (CRect, D2D matrix, function pointers) and `Geometry` (HDC/CDC drawing virtual functions, POINT helpers) of the viewer fork are tied to MFC and Direct2D, and are code that will disappear when the viewer engine is replaced as a whole. The viewer does not turn on the port feature `geometry`.
- [x] `FeatureCatalog` convergence (2026-11-09, 6058305f, viewer branch `jogm-opens100-fc` commit 502bd0e9). What was only in the viewer fork was moved up: the path constructor, `isProductId`, the association binding lookups `FindFeatureBinding`/`FindInformationBinding` (searching up to the super types of the target) and their reverse `AdmittedFeatureTypes`/`AdmittedInformationTypes`. The viewer gets `opens100[feature-catalogue]` and deleted the fork (131 files). The porting rules and the verification scope on the viewer side are in section 3 of `Document/TechDocs/2026-11-08-khoa-viewer-plan.md` in the viewer repository. Lessons learned:
  - When the source behind an overlay port is changed, `port-version` has to be raised. Deleting only `vcpkg_installed` restores the old build from the binary cache (1 → 3 this time). The MSBuild integration on the consumer side installs again only when `.msbuildstamp-<triplet>.stamp` is deleted too.
  - Because the API has `W` pairs (`GetNameW()` and others), porting the wide string consumer was mechanical (about 110 places out of 346 errors). On the other hand, accessors that return `std::string` contrary to their name, such as `GetAttributeCodeAsWstring()`, remain. They are removed at the public API clean-up (Phase 4).
  - `LuaScriptingReference` creates the same Lua binding repeatedly, once per target type, for every binding (`CreateFeatureBinding(ls, fb, i)` does not use `i`). The port on the viewer side creates it only once per binding. To be fixed on this side too.
- [x] `portrayalcatalogue` target (557bc717, 2026-11-16): port feature `portrayal-catalogue` (default). It is catalogue data only, and symbols, line styles, area fills and colour profiles are read by the `Portrayal::ResourceStore` that the app provides (2-3c(a) of Phase 1).
- [ ] `iso8211` and `gml` targets: the 8211/GML model and readers have to be detached from the render and Win32 code in `GISLibrary` (the `S101Cell` separation of Phase 4).
- [ ] Build the tests with CMake (`OPENS100_BUILD_TESTS`), add a CMake job to GitHub Actions (keep the manual run).
- [x] `x64-linux` and macOS configurations (700fa4fe, ec157193, 04e46464, 2026-11-16): see 5-2 of Phase 1. The GitHub Actions `port` job (manual run) builds the port on the two platforms. Version 0.2.0 (db3c03d0).
- [x] `view` and `view-skia` targets (2026-11-24): the remaining sources of `GISLibrary` (the layer manager, the drawing of grids, shapefiles and exchange catalogues, the System Database charts) came into the targets. No source in the `GISLibrary` directory remains outside the targets. [R8](2026-11-24-r8-view-on-every-platform.md). The port features `view` and `view-skia` also exist (2026-11-26, R8 4.4).
- [ ] Publish the port in our own Git registry (`S-100ExpertTeam/vcpkg-registry`): together with the first tag (0.1.0).
