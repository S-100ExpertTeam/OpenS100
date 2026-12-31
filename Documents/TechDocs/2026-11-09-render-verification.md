# Render verification record (2026-11-09)

Phase 1 moved the drawing code several times (GDI drawing → `GdiGeometryRenderer`, D2D view transforms → `D2DView.h`,
the `Scaler` API change, the `/W4` cleanup, and so on). As directive 23 says, these are changes that must be checked on a real screen.

## Screen capture was not possible at first

With `agent-desktop` I started the viewer and could read the accessibility tree, but the screenshot failed
(`BitBlt failed for display capture`; PowerShell `CopyFromScreen` also gave `The handle is invalid`).
The cause was that the user's session was in the remote-disconnected state (`Disc` according to `qwinsta`). A disconnected RDP session
does not draw the desktop, so no capture API works. Try again when the session is connected.

## Check on the real screen (afternoon of the same day, session connected)

After the session was connected I checked again with `agent-desktop`. In `Release_x64\OpenS100.exe` (the build at the end of Phase 1)
I opened `101KR001C0000.000` and captured the screen.

![OpenS100 app screen](assets/2026-11-09-render-check/onscreen-OpenS100-101KR001C0000.png)

Land and depth area fills, the coastline, lighthouse symbols and light character strings (`Fl R 20M`, `Iso W 19M`), light arcs, wrecks, sounding numbers and depth contour labels,
place names (VLADIVOSTOK, NAKHODKA), information symbols and leader lines, and dashed boundaries are all drawn. It looks the same as the offscreen result and there is no sign of anything wrong.

How to automate it (for the next time):

- `agent-desktop` on this server allows accessibility actions only (no mouse or keyboard input). The toolbar buttons have no names, so they cannot be pressed through accessibility.
- So send the app's commands directly: `WM_COMMAND` to the main window (`PostMessage(hwnd, 0x0111, id, 0)`). The command IDs are in `resource.h`:
  `T1` (322, open) `T3` (324, zoom in) `T4` (325, zoom out) `T6` (327, fit to layer).
- The open dialog is a standard dialog, so handle it through accessibility: put the path in the file name box (automation id 1148) and press `Open` (id 1).
- A dataset path given as a command line argument is not opened (`ProcessShellCommand` only creates the document and does not add a layer). On the viewer side it is opened.

## For when the session is disconnected: the offscreen render test

`Tests/OpenS100Tests/RenderSmokeTest.cpp`

- It draws through the same path as the viewer (`CGISLibraryApp::Draw(HDC)`), but the target is a 32-bit memory bitmap.
  It needs neither a window nor an interactive desktop (confirmed to work in a disconnected session too).
- It saves the result as a PNG. The output location is the environment variable `S100_RENDER_OUT` (the test temporary folder if it is not set).
- `RenderSmoke.DrawsKoreanS101CellOffscreen`: draws the smallest cell of KOR_TDS and asserts only "not a blank screen" (about 1.3 seconds).
- `RenderSmoke.DrawsCellsFromEnvironment`: draws the cells listed in `S100_RENDER_CELLS` (paths separated by `;`). Skipped by default.

```
cd Debug_x64
set S100_RENDER_OUT=C:\temp\render
set S100_RENDER_CELLS=D:\s100-reference\tds\KOR_TDS\S100_ROOT\S-101\DATASET_FILES\101KR005G3E12\101KR005G3E12.000
OpenS100Tests.exe --gtest_filter=RenderSmoke.*
```

Pixel-level golden image comparison goes in together with the display list IR (Phase 3). For now this is for a person or an agent
to look at the PNG directly.

## This result (as of commit 5466bc38, Debug x64)

| Cell | Image | What was checked |
|---|---|---|
| 101KR003G2M00 (open sea) | `assets/2026-11-09-render-check/101KR003G2M00.png` | Depth area fills, area patterns, sounding numbers, place name text, information symbols |
| 101KR005G3E12 (near Tongyeong) | `assets/2026-11-09-render-check/101KR005G3E12.png` | Land and depth area colours, depth contours, light strings (`Fl R 4s11m8M`), buoy, bridge and harbour names, light sectors |
| 101KR004F4H20 (Gwangyang, Yeosu) | `assets/2026-11-09-render-check/101KR004F4H20.png` | Same as above + an area dense with aids to navigation, traffic separation and precautionary area boundaries |

No sign of anything wrong was seen. Text and symbols look overlapped because the whole cell is drawn fitted to one screen:
it is a full view with no scale filter applied.

## Performance baseline (Release x64, 1600x1000 memory bitmap, whole-cell view)

`RenderSmokeTest` prints the time of each stage (the `[ timing ]` lines).

| Cell | Catalogue load | Open + portrayal | First frame | 4 later frames |
|---|---|---|---|---|
| 101KR003G2M00 | 85 ms | 10 ms | 478 ms | 13 / 13 / 13 / 13 ms |
| 101KR005G3E12 | 71 ms | 1,625 ms | 185 ms | 133 / 130 / 606 / 273 ms |
| 101KR004F4H20 | 210 ms | 2,746 ms | 385 ms | 818 / 277 / 754 / 282 ms |

- The Debug build took 336 seconds for the same two detailed cells (because of iterator debugging). Judge performance with Release only.
- Open + portrayal (8211 parsing + running the Lua rules) is the largest, at 1.6 to 2.7 seconds per cell.
- Frame times are uneven, 130 to 800 ms. They do not rise monotonically, so it is not an accumulation bug, but it is slow for interaction.
  This is because there is no per-scale filtering or spatial index and the whole thing is redrawn every frame. Use this table as the baseline when setting the target numbers for Phase 3 (display list + Skia).
- The measurement environment was a disconnected remote session, so Direct2D may have been on the software path. Measure once more in a connected session.
