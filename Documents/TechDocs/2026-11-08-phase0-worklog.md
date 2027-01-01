# Phase 0 work log (OpenS100): clean-up ahead of the library work (started 2026-11-08)

- Parent document: [roadmap](2026-11-08-roadmap-library-first.md) section 5, Phase 0. Basis: [code assessment](2026-11-08-code-assessment.md) section 4.
- Rule: when an item is finished, change it to `[x]` and write the commit hash. Other sessions start from the unfinished items. **Working branch `dev-jogm`.**
- Environment (checked 2026-11-08): VS 18 (2026) Community with MSVC 14.44 (v143) and 14.51 (v145) installed. vcpkg is at `C:\vcpkg`, HEAD `6cf5a3612342c3cf0d7dee5cf6687d0882ec6663` (2026-11-07). Manifest mode, triplet `x64-windows`, installed in `vcpkg_installed/`.
- Build check: `"C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe" OpenS100.sln -p:Configuration=Debug -p:Platform=x64 -m` (if the app is running, separate with `-p:OutDir=`).

## Work items

### A. Robustness bugs (shared with the KHOA viewer, the same patch on that side)

- [x] A1. `GISLibrary/S101Cell.cpp` `UpdateRemoveAll` (:223)/`RemoveAll` (:242): assign `nullptr` after `delete updateInformation`. (953739aa)
- [x] A2. `S101Cell.cpp:418, 572` 8211 record loop: when `subFieldCount < 1`, advance by `m_recordLength`, stop if it is 0. Stop if `curRecordAddress + m_recordLength > endOfBuf + 1`. A terminator mismatch is logged. (953739aa)
- [x] A3. The 5 places where a pugi `xml_parse_result` is not checked (`S100PCLineStylesReader.cpp:61`, `ExchangeCatalogue.cpp:27`, `IC_InteroperabilityCatalogue.cpp:9`, `LayerManager.cpp:1715, 1781`) return false/an empty result on failure. (953739aa)

### B. Toolchain (directive 6)

- [x] B1. `PlatformToolset` v143 → v145 and `LanguageStandard` stdcpp17 → stdcpp20 in all vcxproj files (9 projects, 54 configurations). In the baseline build (v143) the MFC projects failed with MSB8041 because VS2026 has no MFC for v143, so the move to v145 was mandatory. (6b095ed1)
- [~] B2. (6b095ed1, temporary measure) `/std:c++20` implies `/permissive-`, so every project went into strict mode and GISLibrary had about 180 conformance errors (C2664 94: string literal → `char*`, C2665 58: binding a temporary to a non-const reference, C2440 11: implicit conversion `CString` → `std::wstring`, and others). **Temporary measure:** `ConformanceMode=false` in `Common.props`, and FeatureCatalog and PortrayalCatalogue, which are already cleaned up, are pinned to `ConformanceMode=true` in their vcxproj. The conformance clean-up of GISLibrary, S100Engine and the OpenS100 app is a **Phase 1 item**. `/W4` cannot be raised through props because the per-project Level3 setting takes precedence (each project has to be changed).
- [x] B3. `BUILD.md` updated for VS2026/v145/C++20 (sections on command line build and tests added). The CMake 3.29 constraint is not checked (left as it is). (6b095ed1)

### B'. Build speed baseline (directive 17)

- [x] B4. Clean build and incremental build (one .cpp changed) times measured in x64 Debug and recorded (2026-11-08, table below).
- [x] B5. ~~Remove the Win32 and ARM64 configurations~~ **Withdrawn** (directive 19). The configurations are kept and checked with the CI matrix. The test project has x64 only, so only the `Build.0` mappings for the x86/ARM64 solution configurations were removed from the sln (the build is skipped in those configurations).
- [ ] B6. Check that the local vcpkg binary cache is used (`VCPKG_BINARY_SOURCES`, BUILD.md section 5).

### C. Dependencies

- [x] C1. `vcpkg.json`: name `opens100`, description, `builtin-baseline` = `6cf5a3612342c3cf0d7dee5cf6687d0882ec6663`, `gtest` added. (93aec60c)
- [ ] C2. (deferred to Phase 1) Replace the lua51 DLL/LIB of `extlibs/Lua` with the vcpkg `lua` port. Part 13 is based on Lua 5.1, so the port version has to be checked.

### D. Tests and CI

- [x] D1. `Tests/OpenS100Tests/` gtest console project. Links GISLibrary, FeatureCatalog and PortrayalCatalogue. First tests: (a) loading a `FeatureCatalogue` (`ProgramData/FC/S-101_FC.xml`), (b) opening 8211 with `S101Cell` (one of `D:\s100-reference\tds\KOR_TDS\S100_ROOT\S-101\DATASET_FILES\`. SKIP if the file is missing), (c) whether A2 stops on corrupt 8211 (a truncated buffer), (d) parsing an `ExchangeCatalogue` (`KOR_TDS\S100_ROOT\CATALOG.XML`, SKIP if missing). (93aec60c)
- [x] D2. Test project added to the solution (`04. TEST` folder). (93aec60c)
- [x] D3. (changed to `workflow_dispatch` only under decision 20) `.github/workflows/build.yml`: `workflow_dispatch` + push (dev-jogm, main). windows-latest, vcpkg binary cache (GitHub Actions cache), MSBuild x64 Release, run the tests. The first run takes long because hdf5 and libxslt are built from source (tens of minutes). Once the cache has built up, move to the push trigger. (93aec60c)

### E. Clean-up

- [ ] E1. Check the content of the `origin/makeUpdateFile` branch (update creation). If it can be merged, merge it into `dev-jogm`. If the conflicts are large, move it to upstream U2.
- [ ] E2. Deal with the `S100Geometry/` folder (not in the solution): delete or include.
- [x] E3. One paragraph in `README.md` redefining the project as "library oriented", and a link to TechDocs. (6b095ed1)

### F. Verification

- [x] F1. `OpenS100.sln` x64 Debug build passes (v145, C++20). 2026-11-08.
- [x] F2. All tests pass. 9/9 (2026-11-08). `Debug_x64\OpenS100Tests.exe`
- [ ] F3. Open one KOR_TDS S-101 cell in the app and check the render.

## What was fixed in the move to C++20 (record)

| File | Problem | Action |
|---|---|---|
| `FeatureCatalog/SpatialPrimitiveType.*` | A temporary passed to `StringToSpatialPrimitiveType(std::string&)` | `const std::string&` |
| `PortrayalCatalogue/AlertPrioritySelection.*` | The member name is the keyword `default` | `isDefault` |
| `PortrayalCatalogue/S100_Element.h` | A pointer member initialised with `= false` | `= nullptr` |
| `PortrayalCatalogue/Enum_RuleType.*`, `S100_SymbolFill.*` | A temporary passed to a non-const reference parameter | `const&` (for SymbolFill, a local variable `fullPath`) |
| `PortrayalCatalogue/S100_DisplayList.cpp`, `S100_LineStyle.cpp`, `S100_LineSymbol.cpp`, `OpenS100/DATASET_SUPPORTdlg.cpp`, `FC_PCSelectdlg.cpp` | The MSVC extension `for each` | Range-based for |
| `PortrayalCatalogue/ViewingGroup.cpp` | A temporary passed to `GetContents(pugi::xml_node&)` | Bound to a local variable |
| `GISLibrary/CI_Contact.cpp` | The variable name `or` (alternative token) | `onlineResource` |
| `LuaScriptingReference/point.h`, `spatial_association.h`, `multipoint.h`, `surface.h` | Because of `X() = default;` the type is no longer an aggregate in C++20 → `x = {a, b}` is a compile error | Declaration removed |
| `GISLibrary/SPoint.*`, `GeoMetryLibrary/GeoPoint.*` | Non-const `operator==` → ambiguity with the C++20 rewritten candidates | `const` member, `const&` parameter |

## Coupling problems the tests brought out (input for Phase 1)

- After parsing, `S101Cell::Open()` needs the D2D resources in `MakeFullSpatialData()` and elsewhere, so opening with `D2D1Resources* = nullptr` gives an access violation. That is, **a renderer is needed to open a dataset.** The tests call only `Read8211()` (the parser). Separating D2D from the core is the first task of Phase 1.
- `LuaScriptingReference.dll` requires `extlibs\Lua\bind\lua51.dll`, but no project copies it to OutDir (the app probably works through the PATH of the VS debug environment). A post-build copy was added to the test project, and the fundamental fix is to replace it with the vcpkg `lua` port (C2).

## Build time record

| Date | Conditions | Clean build | Incremental (1 TU) | Notes |
|---|---|---|---|---|
| 2026-11-08 | Development PC, v145, C++20, x64 Debug, `MSBuild -m -t:Rebuild`, vcpkg cache hit | **117s** (wall clock) | **4s** (`GISLibrary/S10XGML.cpp` touch) | Inclusive time per project: OpenS100 115.6s, OpenS100Tests 98.6s, GISLibrary 83.2s, PortrayalCatalogue 28.9s, LuaScriptingReference 15.4s, S100Engine 12.2s, FeatureCatalog 11.9s, GeoMetryLibrary 10.1s. The critical path is GISLibrary (61K lines; it is a single project, so only per-file parallelism is possible). As of commit 93aec60c |

## Commit record

| Commit | Item | Content |
|---|---|---|
| 71c5e1e5 | Documents | TechDocs created |
| 953739aa | A1 to A3 | 8211 loop guard, double delete, checking the pugi parse result |
| 6b095ed1 | B1 to B3, E3 | VS2026 v145 + C++20, conformance fixes, temporary relaxation of ConformanceMode in Common.props, BUILD.md/README |
| 93aec60c | C1, D1 to D3 | gtest project and solution folder, vcpkg.json tidied (gtest added), GitHub Actions |

## Notes for other sessions

- This repository has few encoding problems thanks to `/utf-8` in `Common.props`, but some files may still be CP949. Check with the `file` command before editing, and replace at byte level if needed.
- The test data is outside the repository (`D:\s100-reference\tds`). The tests take the path from the environment variable `S100_TDS_ROOT` (default `D:\s100-reference\tds`), and `GTEST_SKIP()` if it is missing.
