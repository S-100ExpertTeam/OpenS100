# R8: the view on every platform (2026-11-24)

- Status: R8a to R8f done (port features `view` and `view-skia` 4.4, COM and ATL removed from `stdafx.h` 4.5, `<windows.h>` removed 4.6, the port checked on Windows and the Lua error for features without geometry 4.7, dead code cleaned up 4.8, `HDC` removed from the library 4.9, `LibMFCUtil` deleted 4.10), and the cause of the instability in 4.1 was found and fixed (4.3). What remains is in section 5.
- Directives: 1 (library), 18 (every platform), 24 (Skia alone). Previous phase: [R7](2026-11-24-r7-viewer-on-skia-design.md).

## 1. Starting point

In R6, Linux already drew **a single cell** to a PNG (the consumer example's `--png`: dataset → portrayal → `DisplayListPainter` → Skia). But the "view" — the side that opens several layers, orders them, and draws the background map, grids (S-102/104/111), exchange catalogues and System Database charts together — was outside the CMake targets ("(no target)" in `cmake/GISLibraryDatasetSources.cmake`: 24 sources including `LayerManager`, `CoverageDataset`, `SHPFile`, `S100ExchangeCatalogue`, `SystemDatabaseChart`). Only the Visual Studio solution built it.

After Direct2D and GDI+ went away in R7, counting what tied these sources to Windows came to almost one thing: **the drawing functions take `HDC&`.** `SpatialObject::Draw(HDC&, …)`, `Layer::Draw`, the ten `LayerManager::Draw*`, `S100Layer::DrawGrid`, `CoverageDataset::DrawCoverage`. Inside the functions the `HDC` was not used; it was only passed along as far as `SkiaViewFrame::Shared().End(hDC)`. `SkiaViewFrame` too is platform neutral apart from the DIB and `AlphaBlend`.

## 2. Design

- **`ViewFrame`** (`GISLibrary/ViewFrame.h`, abstract): where one draw of the view is drawn. `Begin(scaler)` / `Renderer(catalogue)` / `Paint(priority, drawingSet, catalogue, scaler, texts)` / `End()`. A layer does not know whether there is a window or an in-memory picture behind the frame. All the drawing functions of the view take `ViewFrame&` instead of `HDC&`.
- **`SkiaViewFrame`** implements `ViewFrame`. The structure of recording (SkPicture) → splitting into bands that several threads rasterise is unchanged. On Windows the pixels are a DIB and `End(HDC)` and `Scene(frame, HDC)` lay them on with `AlphaBlend`. Elsewhere the pixels are its own buffer. The way to use it without a window: `Draw(CGISLibraryApp&)` (one scene) → `WritePng(path, background colour)`. For fonts, if files are given through `SetFontFiles` it uses those (the same glyphs on any system), and otherwise it looks up system fonts by name as it does now (only Windows answers).
- `CGISLibraryApp::Draw(ViewFrame&)` is the neutral entry point. `Draw(HDC&)` is declared only on Windows and defined by `SkiaViewFrame.cpp` (it opens a scene on the process's frame and calls the function above) — the call sites in the viewer and the tests are unchanged. The place that opens the scene moved up to here from `LayerManager::Draw` (the scene of the inner `LayerManager` was absorbed by the outer one anyway).
- CMake targets: **`opens100::view`** (the 24 view sources; depends on `portrayal`, `sdb` and `coverage`; knows no backend) and **`opens100::view-skia`** (`SkiaViewFrame`; depends on `view` and `render-skia`). Options `OPENS100_BUILD_VIEW` (default ON), `OPENS100_BUILD_EXAMPLES` (default OFF).
- Example `examples/view` (`opens100_view`): takes an FC, a PC and several datasets (optional: a background shapefile, font files) and writes the view to a PNG. It is built in the tree (it does not go through the port).

"One frame per surface" (R7 3.1) was not done: the structure where each layer calls `Begin`/`End` is unchanged, and the scene ties them together into a single rasterisation.

## 3. What was fixed on Linux

Five of the 24 `view` sources failed under GCC.

| File | What failed | What was fixed |
|---|---|---|
| `CoverageDataset.cpp` | `UINT32` | `std::uint32_t` |
| `S100Utilities.cpp`, `S100ExchangeCatalogue.cpp` | the `min`/`max` macros, implicit conversion `path` → `wstring` | `(std::min)`/`(std::max)`, `.wstring()` |
| `LayerManager.cpp` | `<mmsystem.h>` (unused) | deleted |
| `GISLibrary.cpp` | `<direct.h>`, `_mkdir("..\\TEMP")` | `std::filesystem::create_directory` |

What came out of running it: two places that join the rule file path with `L"Rules\\"` (`LayerManager.cpp`, `CoverageDataset.cpp`) — on Linux `Rules\main.lua` could not be opened, so the layer did not open. Changed to `L"Rules/"`.

## 4. Progress record

| Date | What was done | Verification |
|---|---|---|
| 2026-11-24 | **R8a** `ViewFrame`; the drawing functions of the view take `ViewFrame&` instead of `HDC&`. **R8b** `SkiaViewFrame` implements `ViewFrame` and builds on every platform (`Draw`, `WritePng`, `SetFontFiles`). **R8c** CMake targets `view` and `view-skia`, the example `opens100_view`, the fixes of section 3 | Windows Debug x64: solution build; of all 230 tests, 226 pass, 4 skipped, 0 fail. The comparison of the 62 pictures of the picture tests is in 4.1. Linux (Docker `opens100-lin`, Ubuntu 24.04, GCC 13, vcpkg `x64-linux`, `render-skia`): the 621-step build passes, `opens100_view` links (no undefined symbols). With `opens100_view`, drew the background map + `101KR00659C71` + `101KR00659C72` to a 1600×1000 PNG (832 ms to open, 664 ms to draw; checked by eye: land, depth areas, sounding numbers, symbols, text). |

### 4.1 The picture comparison, and an instability that was already there

The 62 pictures of `RenderSmoke.*` were drawn before the change (HEAD `fc95d229`, Debug) and after the change (Debug) and compared byte for byte: **58 identical, 4 different** (`s102-covers-data-esc-off/on`, `sdb-chart-s101-s124`, `sdb-chart-124KR.KCG.XI.S100.TEST2`).

To see whether the 4 different ones were due to the change, **the same executable of the HEAD before the change was run once more**: even between two runs of HEAD, **9 of the 62 differ** (4 `adjacent-*`, 2 `s102-covers-data-*`, 3 `sdb-chart-*`). When they differ, what it looks like is that sounding numbers, point symbols and pattern fills are missing wholesale from one of the pictures (a difference of 5 to 13%). That is, **HEAD produces a different picture from run to run** — something that was there regardless of R8, and its cause was not looked for. Suspicion: something since `9d3332ad` (performance) or `a5d7b03f` (opening on worker threads). These tests check only the number of colours and the number of white pixels, so they pass.

So all that can be said of the 4 pictures after the change is that they are "within the range of HEAD's own instability"; byte identity could not be confirmed.

### 4.2 Not verified

(The "byte identity could not be confirmed" of 4.1 was resolved in 4.3.)

- Builds of the Release, Win32 and ARM64 configurations (Release x64 could not be built because the user's viewer was running and the DLL was locked), CI, macOS.
- Checking on the viewer's screen (directive 23). The viewer-side code did not change (`OpenS100View` uses `Begin`/`End(HDC)` of `SkiaViewFrame` as before).
- The Linux picture was not compared numerically with the Windows picture. On Linux, grids (S-102/104/111), exchange catalogues and System Database charts were only compiled and linked, not drawn.
- When `opens100_view` is run on Linux, `PortrayalAPI.lua:806: Object given is of type "nil" not of type "SpatialType"` is printed twice. Whether it is the same on Windows was not looked at.
- `view` and `view-skia` in the Windows CMake build.

### 4.3 The cause of the instability and the fix (2026-11-25)

**Cause.** `SkiaViewFrame` remembered what it had read from a catalogue (symbol pictures, line styles, area fills, symbol images) by the `PortrayalCatalogue*` **address** (`State::catalogues`). The process's frame (`Shared()`) lives longer than the catalogues. When a catalogue was deleted and **a different catalogue was created at the same address** (when the heap handed the address out again), the frame went on using the earlier catalogue's things. If an S-101 catalogue comes to stand where an S-124 catalogue was, the sounding numbers, point symbols and patterns of S-101 are not in the S-124 symbol list, so they are left out. Whether the address is reused depends on the state of the heap, so it differed from run to run. In the tests it showed up because `CGISLibraryApp` is created anew for each test, and in the viewer the same thing could happen when a catalogue was unloaded and loaded again. It has nothing to do with the threads of `9d3332ad` and `a5d7b03f` (remembering by address dates from R7).

**Fix.** `PortrayalCatalogue::Lifetime()` gives a token (`weak_ptr`) that ends together with the catalogue (it also ends when the catalogue is emptied with `Delete`). `CatalogueResources` holds it too, and when the frame creates a renderer it first discards the things of any catalogue whose token has ended.

**Verification.** New test `RenderSmoke.ACatalogueMadeWhereAnotherWasIsDrawnWithItsOwnSymbols`: it creates an S-124 catalogue and then an S-101 catalogue in the same place and draws a buoy symbol. Fails before the fix (795 pixels differ), passes after it. The full Windows Debug x64 test run three times: each time 227 of 231 pass and 4 are skipped, and **the 62 pictures are byte for byte the same all three times.** 5 pictures differ from the Debug pictures before the fix (2 `s102-covers-data-*`, `sdb-chart-s101-s124`, `sdb-chart-124KR…TEST1/2`) — the ones before the fix are the pictures with symbols missing (`sdb-chart-s101-s124` was checked by eye: the sounding numbers, patterns and symbols are there).

Whether the pictures of R8a to R8c are the same as before the change could still not be compared directly (because the before-the-change pictures to compare against were unstable). However, 58 of the R8 pictures were the same as before the change, and the rest are explained by the cause above.

### 4.4 R8d: port features `view` and `view-skia` (2026-11-26)

- `ports/opens100`: features `view` (→ `portrayal`, `system-database`, `coverage`) and `view-skia` (→ `view`, `render-skia`). `portfile.cmake` turns `OPENS100_BUILD_VIEW` on and off to match the features. `port-version` 1.
- **R8c had left the port broken**: the default of `OPENS100_BUILD_VIEW` is ON but the port did not know that option, so an install that did not select all of `portrayal`, `system-database` and `coverage` (including the default features) stopped with `FATAL_ERROR` at the configure step. This was resolved when the features were added.
- Nothing needed changing in `opens100Config.cmake.in`: the dependencies the view looks for are the same as those of `portrayal`, `sdb` and `coverage`.
- Consumer example: if the package has `opens100::view-skia`, `opens100_consumer_view` is built as well. The source is `examples/view/main.cpp` as it is (the include paths were changed to `<GISLibrary/...>` so that it is used by both the in-tree build and the installed package).
- The `--png` side of the consumer example had not been compiling since `9d3332ad` (a member was inserted into `SkiaResources`, which threw the brace initialisation out of line). Fixed to fill in by member name.

Verification (Linux, Docker `opens100-lin`, vcpkg classic mode, overlay port): installing `opens100` (default features) passes, installing `opens100[core,view-skia]` passes (12 libraries), configuring and building the consumer example passes, `opens100_consumer` (reading the catalogues, one picture of a cell with `--png`) runs, and the PNG that `opens100_consumer_view` draws of the background map + 2 cells is **byte for byte the same** as the one drawn by `opens100_view` from the in-tree build. The in-tree build (621 steps) also passes again.

### 4.5 R8e: COM and ATL cleared out of `stdafx.h` (2026-11-26)

- `GISLibrary/stdafx.h`: `<tchar.h>`, `<comdef.h>`, `<atlbase.h>`, `<atlconv.h>`, `<atlsafe.h>`, `SafeRelease`, and the link directives for `ole32.lib` and `winmm.lib` were deleted. No source in `GISLibrary` used them (only traces in comments).
- `GISLIBRARY_MODEL_ONLY` is gone: the solution and CMake build the same code with the same headers.
- `<windows.h>` stayed. Taking it out entirely, seven sources failed for lack of the definitions of `POINT` and `RECT` (`DeviceTypes.h` only declares the Win32 types on Windows). Replacing those types with the library's own reaches as far as the viewer's call sites, so it is done separately (section 5).
- Warning C4505, which the ATL headers had been turning off, came to light, and the two unused static functions in `host_data.cpp` (`get_spatial_association(F_SPAS*)`, `get_simple_attribute_values(R_InformationRecord*, …)`) were deleted. `/wd4505` and `-Wno-unused-function` were also removed from `portrayal` and `view` in CMake (0 of those warnings in the Linux build).

Verification: Windows Debug x64 and Release x64 solution builds; in each, 227 of all 231 tests pass and 4 are skipped; the 62 pictures are the same as before the removal (0% of pixels differ). The Linux in-tree build passes its 621 steps. (Release x64 was run here for the first time for R8a to R8d and the fix of 4.3 as well: it passes, and the pictures are the same as Debug.)

### 4.6 R8f: `POINT` and `RECT` became the library's types; `stdafx.h` has no `<windows.h>` (2026-11-26)

- `GeoMetryLibrary/ScreenTypes.h`: `ScreenRect` (moved from `Scaler.h`) and `LongPoint` (two long integers). In `GISLibrary`, `POINT` → `LongPoint` and `RECT` → `ScreenRect` (20 files). The member names and sizes are the same as the Win32 ones.
- `DeviceTypes.h` includes `ScreenTypes.h` and declares only the name of `HDC`.
- **The public API changed**: `CGISLibraryApp::SetScreen(const ScreenRect&)`, `SetViewMBR(ScreenRect)`, `LayerManager::SetViewMBR(ScreenRect)`. `SetScreen(RECT*)` was removed. A Win32 `RECT` or an MFC `CRect` does not convert by itself, so call sites pass `ScreenRect{ r.left, r.top, r.right, r.bottom }`: 5 places in the viewer (`OpenS100View.cpp`), 22 in the tests, 1 in the example.
- `<windows.h>` was removed from `GISLibrary/stdafx.h`. A source that calls Windows includes it itself (`DebugOutput.cpp` was one more added; `PathUtil.cpp`, `SkiaViewFrame.cpp` and `SystemDatabaseSession.cpp` already did). `examples/view/main.cpp` also builds without `<windows.h>`.

Verification: Windows Debug x64 and Release x64 solution builds (including the viewer); in each, 227 of all 231 tests pass and 4 are skipped; the 62 pictures are the same as before the change (0% of pixels differ). The Linux in-tree build passes its 621 steps, and the picture from `opens100_view` is byte for byte the same as the one at R8c. The viewer was only built; its screen was not looked at. The build of the consumer example against the installed port was not run again after this change.

### 4.7 The port was checked on Windows; the Lua error for features without geometry was fixed (2026-11-27)

**The port (after R8f)**: on both platforms the dependencies were taken from the binary cache, `opens100` (default features) and `opens100[core,view-skia]` were installed in classic mode, and then `examples/consumer` was built against the installed package and run.

- Linux (GCC 13, `x64-linux`): install, build and run pass, and the picture from `opens100_consumer_view` is byte for byte the same as the one from the in-tree build.
- Windows (MSVC 19.51, `x64-windows`, `C:\vcpkg`): install passes (12 libraries), building and running the consumer example pass, and the picture of two cells was written. This is the first time the port was checked on Windows.
- The consumer must be built with the same MSVC toolset as the one that built the package. The package was built with v145 (VS 18), but the CMake 3.29 on the PATH picked VS 2022 (v143), and the STL's vectorised functions (`__std_find_first_not_of_trivial_pos_1` and others) did not resolve. This is not a defect of the port but the general rule for static libraries (something made with a newer toolset cannot be linked with an older toolset).

**The Lua error**: `PortrayalAPI.lua:806: Object given is of type "nil" not of type "SpatialType"` occurred once per cell (on Windows it is the same code; it merely went to `OutputDebugString` and was not seen). For a feature without geometry, `hd_get_feature_spatial_associations` returned a single association with an empty spatial type, the rule file stopped while building an association from it, and that feature received no portrayal. It now returns an empty list: the rules see that feature as the primitive `None`. Test `HostData.AFeatureWithNoGeometryHasNoSpatialAssociation`.

- Fixed along with it: `hd_get_curve` read topology indicator 3 (both beginning and end, a closed curve) as the end point only. It now fills in the start point as well (`R_CurveRecord.cpp` already reads 3 as both). No test data had this case: the pictures did not change.

Verification: Windows Debug x64 and Release x64 solution builds; in each, 228 of all 232 tests pass and 4 are skipped; the 62 pictures are the same as before the change. The Linux in-tree build passes, the Lua error is gone from `opens100_view`, and the picture is byte for byte the same. The new test was not run against the code before the fix.

### 4.8 Dead code left in comments and the traces of Direct2D were deleted (2026-11-27)

- **About 1,900 lines of commented-out code** (46 files) were deleted. The large ones: `SENC_PointInstruction.cpp` (old functions that collected points as `D2D1_POINT_2F`), `host_data.cpp` (the old implementation that looked up attributes in the 8211 records), `SENC_TextInstruction.cpp`, `SENC_AugmentedRay.cpp`, `S100_CIE.*`, `S100_Symbol.*`. Only lines that are `//` in their entirety were deleted, so what is compiled does not change. The criterion used: in a comment block, from the first line that reads as code to the last, when three or more lines read as code and they are two thirds or more (explanatory comments are kept).
- **13 comments that spoke of Direct2D** were corrected to the present facts (`LayerOpen.cpp`, `S100SpatialObjectPortrayal.cpp`, `DisplayListPainter.*`, `DrawTypes.h` and others). The words `Direct2D`, `D2D1` and `GDI+` no longer remain in the library modules and the tests.
- `GISLibrary/Namespace_GISLibrary.h` was deleted: it held nothing but declarations of classes that do not exist (`D2D1Resources`, and sixteen from S-57 and S-52).
- `<windows.h>` was removed from `LuaScriptingReference/stdafx.h` (`lua_session.cpp` includes it itself for `OutputDebugStringA`). No library module has an operating system header in its precompiled header.

Verification: Windows Debug x64 and Release x64 solution builds; in each, 229 of all 233 tests pass and 4 are skipped; the 62 pictures are the same as before the change. The Linux in-tree build passes, and the three pictures from `opens100-render` (whole, centre + scale, Night) are byte for byte the same as before the change.

Left in place: `namespace libS100Engine` (`PortrayalCatalogue/Color.*`; only the name is the old engine's), the `LibMFCUtil` project (only the viewer uses it; deleted in 4.10), and the eight `*.vcxproj.user` files that are in the repository.

### 4.9 `HDC` is gone from the library: the frame hands out pixels, and the application draws the window (2026-11-27)

Even after 4.6, one Windows type remained in the library: `HDC`. `SkiaViewFrame::End(HDC)`, `Scene(frame, HDC)` and `CGISLibraryApp::Draw(HDC&)` took it, the frame's pixels were a DIB on Windows, and `SkiaViewFrame.cpp` called `AlphaBlend`. Outside Windows the only way to get at what was drawn was `WritePng`, so it could not be shown in a window.

- **`GISLibrary::FramePixels`**: the frame's pixels (`data`, `width`, `height`, `rowBytes`, and `left` and `top`, where the view sits on the device). One byte per component, blue, green, red, alpha in memory order, colours premultiplied by alpha, top row first. Where nothing was drawn is transparent. They belong to the frame and are valid until the next frame begins.
- **`SkiaViewFrame::Pixels()`**: the pixels of the last rasterised frame. If nothing has been drawn, `data` is null.
- **`GISLibrary::FrameTarget`** (abstract, `Show(const FramePixels&)`): where the application shows a frame (a window, a device context, a texture). `Scene(frame, FrameTarget*)` and `End(FrameTarget*)` take over exactly the place where `HDC` used to be: `Show` is called once when the scene closes, and only when something was drawn.
- The frame's pixels are its own buffer on any platform (no DIB). `SkiaViewFrame.cpp` has neither `<windows.h>` nor `msimg32`. The `static_assert` of `kN32 == BGRA` is applied on every platform (the basis of the promise above).
- `CGISLibraryApp::Draw(HDC&)` was deleted. `GISLibrary/DeviceTypes.h` was deleted (all that was left in it was the name of `HDC`); the fourteen headers that included it include `GeoMetryLibrary/ScreenTypes.h` directly.
- **The Windows end is in the viewer**: `OpenS100/DeviceContextTarget.h` (a single header). `DeviceContextTarget` implements `FrameTarget`, moves the pixels into its own DIB and calls `AlphaBlend`. `DrawOnDeviceContext(view, hdc)` is the former `view.Draw(hdc)`. The viewer (three places in `OpenS100View.cpp`) and the tests (twenty-seven places in `RenderSmokeTest.cpp`) use it — the tests still draw by the same route as the viewer.

One thing that changed: the pixels are copied once when put on screen (before, Skia drew directly into the DIB). At 1600×1000 that is 6.4 MB, once per refresh. The time was not measured.

The way to draw to a window on another platform: implement `FrameTarget` (move the pixels into your own window's image in `Show`), or read `frame.Pixels()` after `frame.Draw(view)`. BGRA with premultiplied alpha is a format that Cocoa's `CGImage` (`kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little`), Qt's `QImage::Format_ARGB32_Premultiplied` and Cairo's `CAIRO_FORMAT_ARGB32` accept without a copy. No window has actually been put up by this route.

New test `RenderSmoke.AFrameHandsOutItsPixelsAndShowsATargetOnceAScene`: `Show` is called once for one scene, `Pixels()` equals those pixels and their size and position equal the scaler's screen rectangle, premultiplied alpha holds, and what is put up from those pixels with `DeviceContextTarget` does not differ by a single pixel from what is drawn with `DrawOnDeviceContext`.

Verification: Windows Debug x64 and Release x64 solution builds; in each, 230 of all 234 tests pass and 4 are skipped; the 62 pictures are the same as before the change (0% of pixels differ). The Linux (GCC 13) in-tree build passes, and the four pictures from `opens100-render` (fit, night, center, bbox) are byte for byte the same as before the change. The viewer was only built: it was not looked at on screen.

### 4.10 The `LibMFCUtil` project was deleted (2026-11-27)

`LibMFCUtil` was an MFC DLL project (string conversion, a tokenizer, point rotation and so on, 290 lines), and the library modules had already stopped using it in Phase 1. The only remaining user was the viewer, and on counting there were two calls and one class. The library had the same thing for all of them, so there was nothing to move into the viewer.

| What the viewer used | What replaced it |
|---|---|
| `LibMFCUtil::ConvertWCtoC` (`ConfigrationDlg.cpp`) | `s100::text::ToUtf8` (`GeoMetryLibrary/TextCodec.h`) |
| `LibMFCUtil::StringToWString` (`DockablePaneEditWindow.cpp`) | `pugi::as_wide` (what the line just above uses) |
| `StringTokenizer` (`ConfigrationDlg.cpp`, reading the settings file) | `s100::StringTokenizer` (`GeoMetryLibrary/StringTokenizer.h`) |

Both are UTF-8 conversions (`LibMFCUtil` called them with `CP_UTF8`), and the tokenizer behaves the same (consecutive delimiters count as one, no empty tokens).

- The `LibMFCUtil/` directory (15 files), the project entry in the solution, and the viewer's project reference were deleted. The viewer's executable is produced without `LibMFCUtil.dll` (that name is not in the executable).
- The two `LibMFCUtil` lines were removed from `Redist_header.bat`. This batch file also tries to copy directories that do not exist (`S100Engine`, `S100Geometry`): exporting the headers is done by the CMake package, so the file itself had lost its use. It was deleted later the same day: on starting, this file deleted the whole `Redist` directory, taking with it `Redist/OpenS100.bat` (which makes the viewer's distribution bundle), a file that is in the repository.
- Comments in three library headers that spoke of `LibMFCUtil` were corrected.

Found while looking: in the OK handling of `ConfigrationDlg.cpp`, **the text of the deep contour input box** goes into `DISPLAY_FONT_NAME` and `DISPLAY_FONT_SIZE` (it uses the `value` read just before as it is). The settings window has no font input box. Pressing OK in the settings window makes the font name a value such as "30", and Skia cannot find a font of that name and draws with a fallback font. It was like this before this change. **Fixed** (same day, the next commit): those two lines were deleted. The font stays exactly the value read from `ENCCommon` when the window is opened (`DISPLAY_FONT_NAME` and `DISPLAY_FONT_SIZE` of the settings file). The viewer was only built: whether the text stays as it was after pressing OK in the settings window was not looked at on screen.

Verification: Windows Debug x64 and Release x64 solution builds; in each, 230 of all 234 tests pass and 4 are skipped. Since only the viewer's sources and comments changed, the picture comparison and the Linux build were not done again. The viewer was only built: the settings window and the properties window were not looked at on screen.

## 5. What remains

- Only `view` was put into the CI `port` job (`render-skia` and `view-skia` are not in CI because the Skia build is heavy). CI has not been run.
- A background layer with a relative path is looked for in the executable's directory (`LayerOpen.cpp`, the viewer's old behaviour). A consumer of the library must pass an absolute path. Not changed.
- `LongPoint` is used both for screen pixels and for the integer coordinates of datasets (1e-7 degrees) (`POINT` was used that way). Separating the two was not done.
- One frame per surface (R7 3.1), a GPU surface (R7g).
