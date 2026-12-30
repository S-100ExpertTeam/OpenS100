# OpenS100

**An open-source C++ library for IHO S-100 data, with a reference Windows viewer.**

[![License: MPL 2.0](https://img.shields.io/badge/License-MPL_2.0-brightgreen.svg)](LICENSE.txt)
![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg)
![S-100 Edition 5.2](https://img.shields.io/badge/S--100-Edition_5.2-0a7ea4.svg)
![Platform: Windows x64](https://img.shields.io/badge/platform-Windows_x64-lightgrey.svg)

OpenS100 reads S-100 datasets (ISO 8211, GML, HDF5), loads feature and portrayal catalogues, and draws
them with the S-100 Part 9 portrayal engine. It started as the KHOA S-100 Viewer and is being reshaped
into a library that any application can build on: add it with vcpkg, link a CMake target, and start
reading S-100 data.

![OpenS100 viewer drawing the PowerUp cells of the IHO S-164 test data](docs/img/s101-powerup-micklefirth.webp)

## Use it in your project

OpenS100 ships a vcpkg port and CMake package. A complete, working consumer is in
[examples/consumer](examples/consumer).

**1. Point vcpkg at the port** (`vcpkg-configuration.json`, path to your OpenS100 checkout):

```json
{ "overlay-ports": ["path/to/OpenS100/ports"] }
```

**2. Depend on it** (`vcpkg.json`):

```json
{ "dependencies": [{ "name": "opens100", "features": ["dataset"] }] }
```

**3. Link the modules you need** (`CMakeLists.txt`):

```cmake
find_package(opens100 CONFIG REQUIRED)
target_link_libraries(app PRIVATE opens100::dataset)
```

**4. Read an S-101 ENC:**

```cpp
#include <FeatureCatalog/FeatureCatalogue.h>
#include <GISLibrary/S101Cell.h>
#include <iostream>

int main()
{
    // The feature catalogue tells the reader what the dataset contains.
    FeatureCatalogue fc;
    if (!fc.Read(std::string("ProgramData/FC/S-101_FC.xml")))
        return 1;

    // Open an ISO 8211 cell. No window or renderer is needed.
    S101Cell cell(&fc);
    if (!cell.Open(L"SampleData/101KR005X01NE.000"))
        return 1;

    std::cout << cell.GetFeatureCount() << " features, "
              << cell.GetCount_CurveRecord() << " curves, "
              << cell.GetCount_SurfaceRecord() << " surfaces\n";
}
```

> [examples/consumer](examples/consumer) is this program as a complete project: it reads a feature
> catalogue, a portrayal catalogue and an S-101 cell from the installed package.

### Modules

Each module is a separate CMake target, so you only pull in the dependencies you use.

| Target | vcpkg feature | What it does | Depends on |
|---|---|---|---|
| `opens100::latlon` | (base) | Geodesy and coordinate utilities | GeographicLib |
| `opens100::geometry` | `geometry` (default) | Geometry primitives, map scaler, display settings | |
| `opens100::featurecatalog` | `feature-catalogue` (default) | S-100 Part 5 feature catalogue model and reader | pugixml, utfcpp |
| `opens100::portrayalcatalogue` | `portrayal-catalogue` (default) | S-100 Part 9 portrayal catalogue model and reader: rules, viewing groups, display modes, context parameters. Symbols, line styles, area fills and colour profiles go to a `Portrayal::ResourceStore` the application supplies | pugixml |
| `opens100::dataset` | `dataset` | Dataset model and readers: S-101 ISO 8211 cells (`S101Cell`), GML (`S10XGML`) and HDF5 (`S100H5`) datasets. No window or renderer | portrayalcatalogue, HDF5, pugixml, polyclipping, Boost.Geometry |
| `opens100::luascripting` | `lua-scripting` | Lua session of S-100 Part 9a portrayal (Lua 5.1 on LuaJIT), host-call table, drawing instruction results | featurecatalog, LuaJIT |
| `opens100::portrayal` | `portrayal` | Portrayal run over a dataset: the drawing instruction model (S-100 Part 9), the Lua host for S-101 rules, the XSLT engine. Leaves instructions for a renderer to visit, or as JSON text that is the same on every platform (`DisplayListJson.h`); draws nothing | dataset, luascripting, libxslt, libxml2 |
| `opens100::render-skia` | `render-skia` | Skia backend of the renderer (what the viewer draws with): draws the instructions on a Skia canvas the application supplies, texts in font files it hands over; a CPU surface with PNG output is included | portrayal, Skia |
| `opens100::coverage` | `coverage` | S-100 Part 10c HDF5 coverages, depth lines, water level adjustment | HDF5 |
| `opens100::sdb` | `system-database` | Local store of installed datasets and catalogues, S-98 dataset selection, S-100 Part 15 data protection | SQLite, OpenSSL, zlib, pugixml |

The viewer of the Visual Studio solution draws charts with Skia, the same backend
(`render-skia`) that draws them on Linux: S-100 vector datasets, grids (S-102, S-104, S-111) and
the overlay of an exchange set, the highlight of a picked feature, the background map of the
world. There is no Direct2D and no GDI+ in the solution; the window itself is MFC, which copies
the finished picture to the screen and draws its own rubber band and a few labels. Building the
solution installs Skia through vcpkg the first time (several minutes, and a download of LLVM).

`ports/` also carries a copy of vcpkg's `skia` port that compiles Skia with clang-cl on Windows
x64 ([ports/skia](ports/skia/README.md)): Skia built by MSVC draws on the CPU about six times
slower. Pointing `overlay-ports` at `ports/` is enough to get it; vcpkg fetches LLVM itself.

## What it supports

OpenS100 is catalogue-driven: a product specification is supported through its feature catalogue and
portrayal catalogue rather than through product-specific code. It targets **S-100 Edition 5.2** and the
ECDIS behaviour described in **S-98**.

| Area | Status |
|---|---|
| S-101 ENC (ISO 8211, Lua portrayal) | Supported |
| S-102 Bathymetric Surface (HDF5), with the S-98 enhanced safety contour | Supported |
| S-104 Water Level, with S-98 water level adjustment of S-102 | Supported |
| GML products with XSLT portrayal (S-122 to S-131, S-201, S-4xx, ...) | Supported |
| S-111 Surface Currents | Regular grids are drawn as the portrayal catalogue's arrows, thinned as the chart is zoomed out (S-111 9.3.2), at the system clock or a record time chosen in the settings (data with no record at the system clock opens at its first record, with an indication) |
| Chart projection | Mercator, or polar stereographic about the North or South Pole for data Mercator cannot show; chosen in the viewer's settings |
| S-100 Part 15 data protection (encrypted and signed exchange sets) | Supported |
| S-100 Part 17 exchange sets and the S-98 dataset loading algorithm | Supported |

Feature and portrayal catalogues for 27 product specifications are included in
[ProgramData](ProgramData), among them S-101, S-102, S-104, S-111, S-122 to S-131, S-201, S-411 to
S-414 and S-421.

## Build and run the viewer

Requirements:

- Windows 10 or later, x64
- Visual Studio 2026 (v145 toolset, C++20) with the **Desktop development with C++** workload and **MFC**
- [vcpkg](https://vcpkg.io/) (dependencies are restored automatically from `vcpkg.json`)

Steps:

1. Clone the repository and open `OpenS100.sln`.
2. Select the `x64` platform and set `OpenS100` as the startup project.
3. Build and run.

[BUILD.md](BUILD.md) has the detailed, verified setup, including the command-line build and the
recommended vcpkg binary cache.

To try it right away, open a dataset from [SampleData](SampleData). It contains S-101 cells, S-102
bathymetry and GML datasets (S-127, S-129, S-201).

## Tests

The GoogleTest suite in [Tests/OpenS100Tests](Tests/OpenS100Tests) has about 170 tests covering the
dataset readers, catalogues, coverages, the system database, data protection and off-screen rendering.

```bat
Debug_x64\OpenS100Tests.exe
```

Tests that need data not shipped in the repository are skipped automatically.

## Windows release package

[tools/package-windows.sh](tools/package-windows.sh) makes the package that is attached to a release.
Build `OpenS100.sln` (Release, x64), then run it in Git Bash from the repository root:

```sh
sh tools/package-windows.sh 0.2.1 ../release
```

The result is the folder `OpenS100-<version>-win-x64` and a `.zip` of it, with the viewer, its
libraries, the Visual C++ and MFC runtime, `ProgramData` as it is committed (catalogues, sample charts)
and the licences of the libraries. Set `VCREDIST` to the x64 folder of the Visual C++ redistributables
when the script does not find them.

## Documentation

- [BUILD.md](BUILD.md): build setup
- [CONVENTIONS.md](CONVENTIONS.md): coding conventions
- [DOXYGEN.md](DOXYGEN.md): generating the API reference
- [OSS Notice.md](OSS%20Notice.md): third-party licenses

## Contributing

Issues and pull requests are welcome at
[S-100ExpertTeam/OpenS100](https://github.com/S-100ExpertTeam/OpenS100). Please follow
[CONVENTIONS.md](CONVENTIONS.md) and add a test for what you change.

## Security

To report a vulnerability, and for the versions that fix the published ones (CVE-2026-22208,
CVE-2026-35001), see [SECURITY.md](SECURITY.md).

## License

OpenS100 is released under the [Mozilla Public License 2.0](LICENSE.txt).

## Project participants

- [Korea Hydrographic and Oceanographic Agency (KHOA)](https://www.khoa.go.kr/eng/)
- [Korea Research Institute of Ships and Ocean Engineering (KRISO)](https://www.kriso.re.kr/eng/)
- THE PROST Inc. (until 2021)
- [BLUEMAP Inc.](https://bluemap.kr)

## References

- [IHO S-100 Universal Hydrographic Data Model](https://iho.int/en/s-100-universal-hydrographic-data-model)
- [Digital Incubator](https://digitalincubator.maritimeconnectivity.net/framework/)
