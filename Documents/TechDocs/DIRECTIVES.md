# Project directives (owner jogm)

The direction and principles the user stated directly. When writing code or plans, this document takes precedence over the other technical documents. When a new directive comes, add it with its date; when one changes, do not strike it through but record it under a "change" entry. A copy with the same content is in the KHOA S-100 Viewer repository (`S-100SimpleEditor/Document/TechDocs/DIRECTIVES.md`). If you edit one of the two, bring the other in line.

## Direction

1. **OpenS100 (this repository) is a library, not a viewer.** It must become the core C++ library of its field (S-100), as GEOS, GDAL and libcurl are of theirs, and the goal is to register it in vcpkg. (2026-11-08)
2. **S-100 means the whole set of S-100 related standards.** The scope includes Parts 1 to 17 and S-98, the S-1xx product specifications, S-4xx, and even, for the older generation, S-57/52/63. (2026-11-08)
3. **Core features and performance matter more than the UI.** A viewer in its present form is not suitable. A simple UI would still be good to have if it can be developed. (2026-11-08)
4. **KHOA S-100 Viewer (`gorogara/S-100SimpleEditor`) must become a viewer developed using OpenS100.** OpenS100 was derived from KHOA S-100 Viewer as open source. Library improvements are made in OpenS100, and the KHOA viewer is turned into a consumer app compatible with OpenS100. Core features that exist only in the KHOA viewer are moved up into OpenS100. (2026-11-08)
5. **Parallel development with opens100-web is unavoidable.** opens100-web was built with reference to OpenS100, but it is now ahead in features and technology. The parts that are ahead are moved back into OpenS100 (backport). The conceptual model and module boundaries of the two repositories are aligned. (2026-11-08)
6. **A more recent C++ standard, but only as far as VS2026 supports it stably.** Decision: C++20 by default (`/std:c++20`). C++23 is only partially supported by MSVC, so it is not used in the library's public API. Modules (`import`) are on hold until the vcpkg and CMake ecosystem is stable. (2026-11-08)
7. In the long term KHOA S-100 Viewer is a viewer that uses OpenS100, so only what is UI related, or separate code libraries for the application, should remain in it. 
8. OpenS100 and KHOA S-100 Viewer must use the same development environment. Use the latest stable versions where possible. 

## How to work

7. **Plans are always left as documents.** Write them as Markdown in `Documents/TechDocs/` so that other sessions can refer to them. Tick off completed items and write the commit hash. (2026-11-08)
8. **Commit in units of a reasonable size.** Commit per logical unit (one work item or a related group). **Changes to OpenS100 code are made on the `dev-jogm` branch.** (2026-11-08)
9. **Directives the user states are recorded in this document.** (2026-11-08)
10. **Before starting the long-term work (turning it into a library), do the preliminary cleanup (Phase 0) first.** Do not change the structure without tests. (2026-11-08)
11. Follow the existing repository conventions: `CONVENTIONS.md` (internal strings are `std::string` UTF-8, wstring getters carry a `W` suffix), `OpenS100.Common.props` (`/utf-8`), `BUILD.md`.

## Reference resources

12. **S-101 data for all of Korea:** `D:\s100-reference\tds\KOR_TDS\S100_ROOT` (exchange set structure: `CATALOG.XML`, `CATALOG.SIGN`, 808 `.000` files in `S-101\DATASET_FILES\`, `SUPPORT_FILES\`). It may be referred to during development and testing. It is not put in the repository. (2026-11-08)
13. KHOA test datasets and the IHO registry FC/PC: `D:\s100-reference\tds\KOR_TDS\KOR_S-1xx\`, `D:\s100-reference\tds\FC_PC\`. (2026-11-07)
14. Web implementation: `C:\Users\jogm\Desktop\Git\bluemap-github\opens100-web` (github.com/bluemap-github/opens100-web). The backport feasibility review is in that repository at `docs/plans/opens100-cpp-backport-feasibility.md` (based on OpenS100 `55cacf84`).
15. KHOA S-100 Viewer: `C:\Users\jogm\Desktop\Git\S-100SimpleEditor` (private, branch `jogm`). The code assessment and the viewer transition plan are in that repository under `Document/TechDocs/`.

## Additional directives (2026-11-08, second)

16. **KHOA S-100 Viewer is built by referencing OpenS100 through vcpkg.** It is received and linked as a vcpkg port (a private registry at first, the official one later), not as a submodule or a source copy.
17. **Bring build speed up to date.** Both OpenS100 and KHOA S-100 Viewer take a very long time to build. Include modernising the build system (CMake + Ninja, tidying up PCH/unity builds, the vcpkg binary cache, removing unnecessary configurations and platforms) in the plan.
18. **Remove MFC as far as possible.** OpenS100 must become a pure C++ library built around vcpkg, and it must **work on every platform (Windows, Linux, macOS, and WASM if possible)**. Windows-only APIs (MFC, ATL, Direct2D, GDI) remain only in the render backend and the app layer.

19. **For vcpkg registration, support x86 (32-bit), x64 and ARM64 Windows, all of them.** vcpkg CI builds with these triplets, so the configurations are not deleted. Local development may build x64 only, but the other configurations are kept from breaking and are included in the CI matrix (Linux and macOS after the core has moved off MFC and Win32). (2026-11-08)
20. **Decision (2026-11-08):** CI is not turned on for the time being (manual runs only). Reissuing the API key and publishing the editing features in OpenS100 are not done now. `dev-jogm` is merged into `main`.

21. **If work finishes earlier than planned, do not stop; carry on with the next thing that can be done.** In the order of the unfinished items in the plan documents. (2026-11-08)
22. **Write C++ in an object-oriented way, following the SOLID principles.** Single responsibility (one class does not serve as parser, model and renderer at once), open-closed (adding a product or format is an extension, not a modification of existing code), Liskov substitution (no override that breaks the base class contract), interface segregation (do not pile six kinds of Draw plus Open into one interface, as `SpatialObject` does), dependency inversion (the core depends on abstractions, not on concrete implementations such as D2D or MFC). New code is written to this standard, and existing code is moved in this direction when it is touched. (2026-11-08)

23. **Visual verification of rendering and UI changes is done directly with the agent-desktop MCP.** Start the app, open a KOR_TDS cell (for example `101KR003G2M00.000`), capture the screen, and compare before and after the change. Do not stop at "checked that it starts". The user approves the necessary permissions when asked. (2026-11-08)

24. **The render backend is Skia alone. Direct2D is used only as the reference implementation during the transition, and it is removed once the Skia renderer is confirmed to produce the same picture from the same display list.** Until then the D2D code is only isolated in the render module and touched as little as possible. The renderer sits behind the abstract interface `IRenderer` so that D2D and Skia can implement it side by side. (2026-11-08)

25. **Write modern C++ (C++20).** The concrete rules that apply to new code and to existing code that is touched: (a) ownership is `std::unique_ptr`/`std::shared_ptr`, raw `new`/`delete` are forbidden, arrays are `std::vector`/`std::array`; (b) strings are `std::string` (UTF-8)/`std::string_view`, paths are `std::filesystem::path`, `CString` and `wchar_t*` buffers are forbidden; (c) contiguous data is passed as `std::span`, a return that can fail is `std::optional` or `std::expected` (`tl::expected` or our own `Result` until C++23), exceptions only for truly exceptional situations; (d) `enum class`, `constexpr`, `[[nodiscard]]`, `const` correctness, structured bindings, range-based for and `<ranges>`/`<algorithm>`, designated initialisers; (e) C-style casts, macros, `#define` constants and `using namespace` (in headers) are forbidden, virtual functions state `override`/`final`, constructors are `explicit`; (f) MFC containers (`CMap`, `CArray`, `CList`, `POSITION`) are forbidden, use `std::unordered_map`/`std::map`/`std::vector`; (g) formatting is `std::format`, time is `<chrono>`, threads are `std::jthread`/`std::stop_token`. Existing code is not fixed all at once; when a file is touched, the function or class concerned is brought in line with these rules. (2026-11-08)

26. **Local S-100 data is managed by a single System Database.** Datasets, FCs, PCs and support files are all added to this DB and managed there. The present way, in which the Dataset Manager creates `IniCatalog.XML` and opens it, is not right and is not used. The design and work items are in `2026-11-10-system-database.md`. (2026-11-10)

27. **The KHOA viewer app (`GISViewer`) uses OpenS100 directly.** Instead of replacing its own engine forks (`GISLibrary`, `S100Engine`, `S101Portrayal`, `S100_SVG_D2D1_DLL`, `libS100HDF5`, `GeoMetryLibrary` and others) step by step, the app links `opens100[view-skia]` straight away. Features OpenS100 does not have yet (drawing the S-98 IC, creating update files, undo and snapping, S-413 and others) are **disabled, not deleted**, and are turned back on when they arrive in OpenS100. Steps 1b to 7 of the viewer transition plan (the strangler) are replaced by this directive. The plan and progress are in the viewer repository, `Document/TechDocs/2026-12-13-app-on-opens100.md`. (2026-12-13)

## Change history

- 2026-11-08 First written. At first it was written, in the KHOA viewer repository, as "turning that repository into a library", but the user corrected this: the thing to be turned into a library is OpenS100, and the KHOA viewer is the consumer (item 4).
- 2026-11-08 Items 16 to 18 added (referencing through vcpkg settled, build speed, removing MFC and every platform).
- 2026-11-08 Items 19 and 20 added (x86/x64/ARM64 support; decisions on CI, the key, editing, and merging into main).
- 2026-11-08 Items 21 and 22 added (carrying on autonomously, SOLID).
- 2026-11-08 Item 23 added (visual verification with the agent-desktop MCP).
- 2026-11-08 Item 24 added (render backend is Skia alone, D2D only for the transition).
- 2026-11-08 Item 25 added (modern C++ rules).
- 2026-11-10 Item 26 added (local data managed together by the System Database, the `IniCatalog.XML` way dropped).
- 2026-12-13 Item 27 added (the viewer app uses OpenS100 directly, missing features are disabled; replaces strangler steps 1b to 7).
