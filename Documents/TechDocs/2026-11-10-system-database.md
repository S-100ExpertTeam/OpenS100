# System Database: managing local S-100 data in one place (2026-11-10)

The design and work plan for directive 26. One local DB manages datasets, FCs, PCs and support files, and the datasets to put on screen are chosen by the S-98 Annex E-1 algorithm from that DB's metadata.

## 1. The present structure and its problems

(This is the structure before SDB-7. For the behaviour after SDB-7 (109300fc), see the SDB-7 item in section 4.)

How the Dataset Manager (the app's `OpenS100/DATASET_SUPPORTdlg`, `DataSetManagerSupport`) behaves now:

- The DB is `..\TEMP\DatasetManager.db` (a path relative to where the app runs). Tables `FeatureCatalogue`, `PortrayalCatalogue`, `DatasetFiles`, `SupportFiles`.
- When the dialog is closed, it deletes everything in `DatasetFiles` and `SupportFiles` and inserts it again. At the same time it writes `..\TEMP\IniCatalog.XML` anew from the list, copies the files to `..\TEMP\`, and opens that catalogue as a single layer. Only in this session does `S100ExchangeCatalogue::DrawFiles` → `S100Utilities::SelectDataCoverages` do the loading and unloading.
- After a restart, `COpenS100View::OnCreate` calls `AddLayer` on the **original paths** in `DatasetFiles` one by one. With 808 cells it parses and loads all 808 cells, and draws them all, looking only at the MBR, with no selection algorithm.

Problems:

1. **The metadata is not in the DB.** `DatasetFiles` has only `fileName` and `filePath`. The coverage, scale, product and edition information is only in the XML (`IniCatalog.XML`), so running the selection algorithm has to go through the XML. That XML is a temporary file the app made, so it is not a standard exchange set either.
2. **The two stores disagree.** The DB has the original paths, `TEMP` has the copies, and the XML has paths relative to the copies. If an original is moved or deleted, the behaviour after a restart differs from the behaviour during the session.
3. **The `SupportFiles` table is not created.** The `CREATE TABLE` statement has the `filePath` column twice and fails with `duplicate column name`. The error goes out only through `TRACE`, so registering a support file fails silently every time.
4. The four-argument `insertData` (resourcePurpose) writes a column that does not exist and has only 2 placeholders (nothing calls it).
5. FCs/PCs are all parsed at start, looking only at the path. The link to the product and version a dataset refers to is not in the DB.
6. All of it is app (MFC) code. By directives 1 and 18 this feature must be in the library core.

## 2. Goals

- **System Database (SDB)**: one DB that manages the S-100 resources installed locally (datasets and their updates, FCs, PCs, support files, imported exchange sets).
- **No dataset file is opened at start.** Only the SDB's metadata (coverage polygons, scales, bounding boxes) is loaded into memory, and when the view changes only the datasets that are needed are opened and closed, according to the E-1 selection result.
- FCs/PCs are registered in the SDB by (product, version) and found by the product and version a dataset requires (`CatalogManager` → in the long term `CatalogueRegistry`).
- Importing an exchange set (`CATALOG.XML`), importing a single file, deleting and replacing all finish in one SDB transaction. No temporary XML is written.
- It is kept as library code (pure C++20, `sqlite3`, `std::filesystem`). The app dialog is a thin UI on top of the SDB API.

## 3. Design

### 3.1 Separation of responsibilities (directive 22)

| Component | Responsibility | Location |
|---|---|---|
| `s100::sdb::SystemDatabase` | SQLite connection, schema version and migration, transactions, record CRUD. Knows nothing about file contents | `s100-sdk` |
| `s100::sdb::Importer` | Reads exchange sets and single files and extracts metadata (the dataset's DataCoverage features, product, edition and update number, FC/PC product and version), copies to the managed store, records in the SDB | `s100-sdk` (the parsers used are `s100-core`/`s100-iso8211`) |
| `s100::sdb::ResourceStore` | Directory layout of the managed store, and copying and deleting files. Paths are recorded relative to the SDB root | `s100-sdk` |
| `CatalogueRegistry` | (product, version) → FC/PC resolution. Receives the list from the SDB and does the actual parsing when first needed | `s100-core` (replaces the existing `CatalogManager`) |
| `DatasetSelector` | S-98 E-1.3 data coverage selection. Input is the SDB coverage index and the view, output is the IDs of the datasets to draw and their order | `s100-sdk` (replaces `S100Utilities::SelectDataCoverages`, aligned with opens100-web `dataset-loading.ts`) |
| `DatasetCache` | LRU cache of open datasets. A cell that dropped out of the selection and came back in is not parsed again | `s100-sdk` |

### 3.2 Schema (v1)

All paths are relative to the SDB root (UTF-8). Times are ISO 8601 strings.

The schema version is kept in `PRAGMA user_version` (no separate table). `PRAGMA foreign_keys = ON` on every connection, and WAL for a file DB. Below is v1, and the code (`SystemDatabase/Schema.cpp`) is the reference. A step that has shipped is not edited; the next step is appended.

```sql
CREATE TABLE exchange_set (
  id INTEGER PRIMARY KEY,
  source_path TEXT NOT NULL,
  identifier TEXT NOT NULL DEFAULT '',
  issue_date TEXT NOT NULL DEFAULT '',
  imported_at TEXT NOT NULL
);

CREATE TABLE feature_catalogue (
  id INTEGER PRIMARY KEY,
  product TEXT NOT NULL,
  version TEXT NOT NULL,
  path TEXT NOT NULL UNIQUE,
  sha256 TEXT NOT NULL,
  issue_date TEXT NOT NULL DEFAULT '',
  imported_at TEXT NOT NULL,
  UNIQUE (product, version)
);

CREATE TABLE portrayal_catalogue (
  id INTEGER PRIMARY KEY,
  product TEXT NOT NULL,
  version TEXT NOT NULL,
  path TEXT NOT NULL UNIQUE,
  sha256 TEXT NOT NULL,
  issue_date TEXT NOT NULL DEFAULT '',
  imported_at TEXT NOT NULL,
  UNIQUE (product, version)
);

CREATE TABLE dataset (
  id INTEGER PRIMARY KEY,
  name TEXT NOT NULL,
  product TEXT NOT NULL,
  product_edition TEXT NOT NULL DEFAULT '',
  format TEXT NOT NULL CHECK (format IN ('iso8211', 'gml', 'hdf5')),
  edition INTEGER,
  update_number INTEGER NOT NULL DEFAULT 0,
  issue_date TEXT NOT NULL DEFAULT '',
  path TEXT NOT NULL UNIQUE,
  min_x REAL, min_y REAL, max_x REAL, max_y REAL,
  status TEXT NOT NULL DEFAULT 'active' CHECK (status IN ('active', 'cancelled')),
  exchange_set_id INTEGER REFERENCES exchange_set(id) ON DELETE SET NULL,
  imported_at TEXT NOT NULL,
  UNIQUE (product, name)
);
CREATE INDEX dataset_exchange_set ON dataset(exchange_set_id);

CREATE TABLE dataset_update (
  dataset_id INTEGER NOT NULL REFERENCES dataset(id) ON DELETE CASCADE,
  update_number INTEGER NOT NULL,
  path TEXT NOT NULL UNIQUE,
  issue_date TEXT NOT NULL DEFAULT '',
  applied INTEGER NOT NULL DEFAULT 0 CHECK (applied IN (0, 1)),
  PRIMARY KEY (dataset_id, update_number)
);

CREATE TABLE data_coverage (
  id INTEGER PRIMARY KEY,
  dataset_id INTEGER NOT NULL REFERENCES dataset(id) ON DELETE CASCADE,
  optimum_display_scale INTEGER,
  minimum_display_scale INTEGER,
  maximum_display_scale INTEGER,
  min_x REAL NOT NULL, min_y REAL NOT NULL, max_x REAL NOT NULL, max_y REAL NOT NULL,
  polygon BLOB NOT NULL
);
CREATE INDEX data_coverage_dataset ON data_coverage(dataset_id);

CREATE TABLE support_file (
  id INTEGER PRIMARY KEY,
  name TEXT NOT NULL,
  path TEXT NOT NULL UNIQUE,
  purpose TEXT NOT NULL DEFAULT '',
  edition INTEGER,
  format TEXT NOT NULL DEFAULT '',
  issue_date TEXT NOT NULL DEFAULT '',
  sha256 TEXT NOT NULL,
  imported_at TEXT NOT NULL
);

CREATE TABLE dataset_support_file (
  dataset_id INTEGER NOT NULL REFERENCES dataset(id) ON DELETE CASCADE,
  support_file_id INTEGER NOT NULL REFERENCES support_file(id) ON DELETE CASCADE,
  PRIMARY KEY (dataset_id, support_file_id)
);
CREATE INDEX dataset_support_file_reverse ON dataset_support_file(support_file_id);
```

- Coverage is read from **the DataCoverage features inside the dataset** (S-98 E-1, the same as opens100-web `readDataCoverages`). The exchange set's `S100XC:dataCoverage` is used only when the dataset has no coverage. It is parsed once at import, so there is no parsing at start.
- When the same (product, name) comes in again, the edition and update number are compared to decide between replacing, adding an update, and rejecting. An edition 0 update (cancellation) is `status = 'cancelled'`.
- Spatial queries are done at first with an in-memory index (all of `data_coverage` is read at start into a bounding box tree). That is enough at the scale of 808 cells. The SQLite R*Tree module is used if it becomes necessary.

### 3.3 The managed store

```
<SDB root>/
  sdb.sqlite
  FC/<product>/<version>/<file>.xml
  PC/<product>/<version>/...            (PC folder as delivered)
  DATASET/<product>/<name>/<name>.000, .001, ...
  SUPPORT/<product>/<file>
```

The default SDB root is the user data folder (Windows `%LOCALAPPDATA%\OpenS100\SDB`, Linux `$XDG_DATA_HOME/opens100/sdb`), and it can be changed through the API. The library only takes the root path as an argument and does not set a default. The app sets the default.

### 3.4 Runtime flow

1. App start: `SystemDatabase::open(root)` → register the FC/PC list in `CatalogueRegistry` (parsing is deferred) → load the coverage index into `DatasetSelector`. No dataset file is opened.
2. View change: `DatasetSelector::select(view, scale)` → list of dataset IDs (with drawing order) → `DatasetCache` opens only the ones it does not have (getting that product's FC/PC from the registry) and leaves the rest in the cache → render.
3. Import and delete: `Importer` handles them in a transaction and, when done, invalidates the selector index and the cache.

Whether to keep the `S100ExchangeCatalogue` layer (viewing an exchange set directly without installing it) needs a decision (section 6).

## 4. Work items

- [x] **SDB-1** Library `SystemDatabase`: schema v1, migration framework, transactions, record CRUD. gtest with a `:memory:` DB. (2026-11-10, 73234b71)
  - New directory `SystemDatabase/` (no MFC, depends on sqlite3 only). Added to `01. LIB` of the VS solution in 6 configurations, CMake target `opens100::sdb` (option `OPENS100_BUILD_SYSTEMDATABASE`), port feature `system-database` (not a default feature).
  - Parts: `Sqlite` (RAII for connection, statement and transaction; failure is `DatabaseError`), `Schema` (migration based on `user_version`), 5 repositories (`ExchangeSet`, `Catalogue` (serves both FC and PC), `Dataset` (including updates and links to support files), `Coverage`, `SupportFile`), the facade `SystemDatabase`.
  - Where a lookup may find nothing, `std::optional`; DB errors and constraint violations are exceptions (directive 25c).
  - Verification: 16 `SystemDatabase.*` tests pass (46 pass in total; the 1 SKIP is an existing environment-dependent test). Includes a DB file on a Korean path, rejecting a newer schema, cascading delete through foreign keys, and transaction rollback. CMake Release passes `/W4 /WX`, and the installed package was confirmed to link and run from an external project through `find_package(opens100)` → `opens100::sdb`.
- [x] **SDB-2** `ResourceStore`: root layout, copy (computing the hash), delete. Paths are UTF-8 and `std::filesystem::path`. (2026-11-10, 85f44c84)
  - `ResourceStore` (layout, copy, move, delete), `Sha256` (our own FIPS 180-4 implementation, no added dependency), `Utf8Path.h` (path ↔ UTF-8, without going through the Windows ANSI code page).
  - A product, version or name is only ever used as a single path component (`/ \ : * ? " < > |`, control characters, and trailing dots and spaces become `_`). `absolute()` rejects absolute paths and `..`.
  - A file copy writes to `<target>.part` and renames it into place. Delete and move remove parent folders that have become empty, up to but not including the root.
  - Verification: 2 `Sha256.*` tests (standard vectors, feeding in pieces) and 6 `ResourceStore.*` tests (including a Korean root) pass.
- [x] **SDB-3** `Importer`: single FC, single PC folder, single dataset (starting with 8211), support file, exchange set (`CATALOG.XML`). Extracting the dataset's DataCoverage. Rules for comparing edition and update. (2026-11-10, 9098bc41)
  - The readers are interfaces (`Inspection.h`: `DatasetInspector`, `CatalogueInspector`, `ExchangeSetReader`) and the implementations are in GISLibrary (`SdbReaders.h`), where the parsers are. The SDB module still depends on sqlite3 only. Adding a format is done by adding a reader.
  - `S101DatasetInspector`: reads the DSID and the DataCoverage features (`optimum/minimum/maximumDisplayScale`, the RIAS rings of the surface) from the 8211 records without an FC. `DSED` is "edition.update" (`2.4` = edition 2 including update 4), and `PROF` 2 is an update file. It collects the `fileReference` and `pictorialRepresentation` values as references to support files.
  - `XmlCatalogueInspector`: reads the product and version of an FC/PC from the XML root only (no full parse). `ExchangeCatalogueReader`: `CATALOG.XML` (Korean paths work, as the path goes through `ExchangeCatalogue::OpenFile`).
  - The edition and update rules are the pure function `decideDataset`: new dataset, new edition (replace), reissue of the same edition (replace), same file (unchanged), next update (recorded; applying it is SDB-8), edition 0 update (cancellation, dropped from selection). Rejected: an earlier edition, a skipped update, an update with no base, an update to a cancelled dataset.
  - One call is one transaction. Files are copied to `STAGING/` inside the store and moved into place after the commit (the folder of an edition being replaced is deleted before that). If it fails, the installed files are as they were. A failure to move after the commit is reported in `installProblems`.
  - Exchange set: all datasets are read before the transaction (the slow part), installed base first and then updates, and a dataset that could not be read is the only one rejected. Support files are installed first and linked to the datasets. Coverage is the dataset's DataCoverage, and the catalogue's only when there is none.
  - Verification: 12 tests of the rules and file handling with fake readers and 5 with the real readers pass. Importing all 808 KOR_TDS cells takes 19 seconds (Release x64, a test that runs only when `S100_SDB_FULL_IMPORT=1`), 0 rejected, coverage for every cell (821 in all), 22 support files with 850 links, 2.9 MB of coverage WKB in total.
- [x] **SDB-4** Filling `CatalogueRegistry` from the SDB. Removing `initFCList`/`initPCList`. Resolving FC/PC by the dataset's product and version (ready/fallback/unresolved, aligned with opens100-web `catalogue-registry.ts`). (2026-11-10, f20ca04e)
  - The verdict is the pure function `resolveCatalogue` in the SDB module (`CatalogueResolution.h`). The cases of the web tests were carried over with the same expected values. `2.0` and `2.0.0` are the same version (the KOR cells have `2.0`, the FC/PC `2.0.0`).
  - The registry was not made as a new separate class but attached to the existing `CatalogManager` (the whole viewer already passes this object around): `registerFeatureCatalogue`/`registerPortrayalCatalogue`/`registerInstalled(SDB, store)` read nothing, and `resolve(product, version)` reads when first needed. The per-product `getFC/getPC` also read the latest registered version first. A failed read is reported as unresolved and is not tried again. Each time a PC is read, `onPortrayalLoaded` leaves preparing the render cache to the app.
  - Removing `initFCList`/`initPCList` and the app's registration calls are done in SDB-7, which moves the app to the SDB (`DataSetManagerSupport` itself goes away).
  - The viewer project links SystemDatabase.
- [x] **SDB-5** `DatasetSelector`: backport opens100-web `selectDataCoverages` (including the boundary value fix) and test that the two implementations give the same result for the same input. Replaces the Clipper path of `S100Utilities::SelectDataCoverages`. (2026-11-10, 658b0c45)
  - `SystemDatabase/DatasetSelection.h`: `scaleBandOf` (1:10,000,000 is band 1), `scaleBandsOf`, the cell grid `DeviceRegion`, `selectDataCoverages` (ground bounds optional, pinned coverages included), and `DatasetSelector`, which reads the active coverages from the DB once. The cases and expected values of the web tests were carried over as they are and the same results confirmed.
  - The web's `coverageDisplayMasks` (masks that keep charts of different scales from showing overlapped between two selections) is the renderer's job and was not carried over. For now the selected cells are only drawn from the smallest scale up, so that the larger scale ends on top.
  - `GISLibrary::selectionView(Scaler&)`: scale, screen size, longitude/latitude → Mercator → device coordinates, and the ground bounds when there is no rotation.
  - `S100ExchangeCatalogue` (viewing an exchange set without installing it) also uses the same selector (the decision in section 6). The Clipper path (`S100Utilities::SelectDataCoverages` and the 2 `SCommonFuction` functions only it used) and the unused `DrawEx` were deleted.
  - Offscreen check (`RenderSmoke.ExchangeSetLoadsOnlyTheSelectedCells`): opening the KOR exchange set directly, it opens and draws only 2 of the 808 cells at Busan 1:52,843 and only 4 at the south coast 1:1,321,085. The picture is correct (a person checked the PNG).
- [x] **SDB-6** `DatasetCache` (LRU, the limit is a number of cells or memory). (2026-11-10, a4f5e347)
  - `SystemDatabase/LruCache.h`: an LRU that measures capacity in units of cost (1 per entry gives a number of cells, file size gives approximate memory).
  - The user of the cache is `GISLibrary::DatasetLayerSet`: it is kept in the `LayerManager` that draws the layers of the selected datasets; a layer that dropped out of the selection is not deleted but goes to the cache, and is taken out of the cache when selected again. Only the rest are opened. What is coming back in is taken out first, and only then is what drops out put in (a test caught a defect where, with a small cache, a cell about to be used was pushed out and parsed again). Drawing order is smaller scale underneath. A dataset that could not be opened is not retried every frame (`forgetFailures()`).
  - `LayerManager`: `CreateLayer`, which opens a layer without adding it; `CreateS100Layer`, which opens with the resolved catalogues; `ReleaseLayer`, which takes a layer out without deleting it. `AddLayer(path)` was moved on top of `CreateLayer`.
  - Viewing an exchange set directly (`S100ExchangeCatalogue`) also uses the same `DatasetLayerSet`. Going Busan → south coast → back to Busan, the first draw goes from 903 ms to 59 ms (no re-parsing).
  - Verification: 3 `LruCache.*` tests, 4 `DatasetLayerSetTest.*` tests (including checks for leaks and double deletion), and the render tests pass.
- [x] **SDB-7** App: rebuild the Dataset Manager dialog as a UI on top of the SDB. Remove `IniCatalog.XML`, the `TEMP` copy and `DatasetManager.db`. Remove the bulk `AddLayer` in `OnCreate`. A migration that reads the FC/PC/dataset paths from the existing `DatasetManager.db` and imports them once. (2026-11-10, 109300fc)
  - **Behaviour after a restart**: `OnCreate` opens the SDB (`%LOCALAPPDATA%\OpenS100\SDB`, which can be changed with the environment variable `OPENS100_SDB_ROOT`), only registers the installed FCs/PCs without reading them, and then adds a single "System Database" layer. This layer chooses datasets by E-1.3 every frame, opens only the chosen ones with the catalogues that match their product edition, and keeps the ones that dropped out in the LRU cache. Datasets and catalogues are parsed 0 times at start.
  - Library (GISLibrary): `SystemDatabaseChart` (the chart layer), `SystemDatabaseSession` (ties together the DB, the store, an Importer equipped with the readers, and the chart, and brings the catalogue registration and the chart in line after an import or delete), `LayerContainer` (passes palette changes and portrayal regeneration on to the chart and exchange set layers and empties the cache; these two are drawn below datasets opened separately). `CatalogManager::registerInstalled` was changed to a synchronisation (a deleted catalogue is unregistered, and for one that is unchanged what has been read is kept).
  - App: the two tabs of the Dataset Manager are a thin UI that shows the SDB lists. Load = install (`CATALOG.XML`, dataset and update files, support files, FC XML, PC folder), delete = remove (after confirmation). The result is reported in a summary box. `DataSetManagerSupport`, writing `IniCatalog.XML`, the `TEMP` copy, the `AddLayer` of everything at start, and the support file loop that read nothing were deleted.
  - Migration: if `..\TEMP\DatasetManager.db` exists, the files listed in it that are still there are installed into the SDB once and it is renamed `DatasetManager.db.migrated`. The user is told only when something could not be installed. The old `TEMP` copies and `IniCatalog.XML` are not touched.
  - When the System Database layer is selected and an object is picked (Pick), the pick is made in the topmost (largest scale) cell covering that point. If the layer has been deleted with the trash can, it is attached again at the next dataset import.
  - Verification: the render test `RenderSmoke.SystemDatabaseChartLoadsBySelectionAfterRestart` (install 7 Busan cells → open the same SDB with a new library instance → 0 cells and 0 catalogues open at start → only 1 cell opens at Busan harbour 1:26,421 → no re-parsing on going to the south coast and back). The real viewer (Release x64) was started with the 808-cell SDB, and it was confirmed that the chart is drawn, that the Dataset Manager lists show 1 FC, 1 PC, 808 datasets and 22 support files, and that it exits normally (code 0). The user's existing `DatasetManager.db` (7 FCs, 7 PCs) was actually migrated and 14 items were installed in the SDB (after backing up the original).
  - Remaining: selected cells are opened synchronously on the drawing thread (0.1 to 2.7 seconds per cell for an area seen for the first time). Opening in the background is follow-up work. Update files are only recorded and not applied (SDB-8). The web's masks between selections were not carried over.
- [x] **SDB-7.1** Improvements to the Dataset Manager and the layer list (the user's request, 2026-11-11).
  - Reads the `CATALOG.XML` of a signed exchange set: `dataStatus="unencrypted"` (the Part 15 spelling) is accepted regardless of case, and an exception thrown by the catalogue parser is turned into "unreadable catalogue". (f5616205)
  - A product specification filter and a Product column on the Datasets / SupportFiles tabs. (36171d1c)
  - **HDF5 datasets**: `Hdf5DatasetInspector` (S-102/S-104/S-111 and others; reads only the root attributes `productSpecification` and `issueDate` and the bounding box) was registered with the Importer. Before, there was only the S-101 inspector, so an `.h5` went in as a support file. These products have no display scale and so take no part in E-1.3; the chart therefore draws them below the selected cells when their bounding box overlaps the screen (the chart's drawing path, which drew a grid only as a name box, now sends it to the grid renderer). However, the existing `S102Renderer` draws nothing even in a layer opened directly, so S-102 is not visible yet. The 2 render tests (`DISABLED_SystemDatabaseChartDrawsS102Grid`, `DISABLED_DrawsS102GridAsLayer`) are turned on in the coverage renderer backport (`2026-11-11-coverage-backport-plan.md`). Also fixed a defect in `HDF5Wrapper`: reading a variable-length string attribute looked at the class as `H5T_VLEN` only, so it could not read an `H5T_STRING` variable-length string (the `productSpecification` of KOR S-102).
  - **Folder import** `Importer::importFolder`: imports the exchange sets (`CATALOG.XML`) under the folder first, and then imports one by one the datasets that no readable catalogue covers and the support files under `SUPPORT_FILES`. Within one call, files with the same name and SHA-256 are imported only once and the rest are reported as unchanged ("same file as ..."). A `CATALOG.XML` with the same content has its whole exchange set skipped. If the names differ they are kept separately even when the content is the same (because datasets refer to support files by name). Dataset Manager: "Load Folder..." in the right-click menu, and dragging and dropping a folder.
  - **Unreadable `CATALOG.XML`**: `importExchangeSet` reports the catalogue as rejected and imports the datasets and support files of that folder one by one.
  - **Layer list**: instead of the "System Database" layer itself, it shows the datasets that chart is drawing now (topmost = largest scale first). It is refilled on each draw if they have changed. A row is remembered as (layer number, number within the chart) and looked up again each time it is used. Trying to delete such a row with the trash can tells the user to delete it in the Dataset Manager. Fit to extent (Map Fill) and dataset properties work on that dataset.
  - Verification: 3 added to `ImporterTest` (unreadable catalogue, same file within a folder, copied exchange set), `SdbReaders.InspectsS102GridFromItsRootAttributes` (KOR S-102).
  - Commits: HDF5 datasets 8e7eebbe, folder import 3ef9f9ab, layer list 567bc272.
  - Reads `S100XC:filePath` (the folder written separately from the file name) of an S-100 4.0 exchange set catalogue. Before, every dataset of the KHOA 2020 TDS was "listed in the catalogue but not found" (found by the data protection session). (fd552a76)
  - Remaining: there is no inspector for GML datasets (S-122/123/124/127 and others), so they are rejected with "no reader for this kind of file".
  - S-102 display, PC zip, ESC and WLA are handed over to the [coverage backport plan](2026-11-11-coverage-backport-plan.md).
- [ ] **SDB-8** Applying update files (`.001` onwards), cancellation, and hooking up verification of the exchange set signature (`CATALOG.SIGN`).
- [ ] **SDB-9** Screen verification (directive 23): import the 808-cell KOR_TDS exchange set, capture selection and drawing while changing the scale, and record start time and memory.

## 5. Performance targets

- With the 808 KOR_TDS cells: 0 dataset parses at app start after the import, and a start time on the level of loading the FC/PC list.
- Selection computed in 10 ms or less on a view change (in-memory index).

## 6. Decisions and open questions

Decisions (2026-11-10, the user):
- **The feature of opening `CATALOG.XML` directly without installing (the `S100ExchangeCatalogue` layer) stays.** But it is changed to use the same `DatasetSelector` as the SDB (SDB-5).
- **The default location of the app's SDB root is the user data folder** (3.3).
- **Files are copied to the managed store at import** (3.3). The behaviour is the same even if the originals are moved or deleted, and the SDB manages updates and replacements consistently. All paths in the SDB are relative to the SDB root.

## Change history

- 2026-11-10 Draft. Started from directive 26.
- 2026-11-10 Decisions applied: opening an exchange set directly stays (same selector), the default SDB location is the user data folder.
- 2026-11-10 Decisions applied: copy to the managed store at import. The schema version is `PRAGMA user_version`.
- 2026-11-10 SDB-2 to 7 implemented (85f44c84, 9098bc41, f20ca04e, 658b0c45, a4f5e347, 109300fc). The `s100-sdk`/`s100-core` modules in the table of section 3.1 are not split yet, so the platform-neutral parts (repositories, import rules, catalogue resolution, selector, LRU) were put in `SystemDatabase` (CMake `opens100::sdb`), and the readers that use the parsers, the chart and the session in GISLibrary. They are moved as they are when the modules are split.
