/* The C API of OpenS100 (opens100::c).
 *
 * A view of S-100 datasets from C, and from every language that calls C: catalogues and datasets
 * are opened as the layers of a view, the view is moved and zoomed, and it is drawn with no
 * window as pixels or as a PNG file. An application puts the pixels on its own window.
 *
 *   opens100_view* view = opens100_view_create();
 *   opens100_view_add_catalogues(view, "S-101_FC.xml", "portrayal_catalogue.xml");
 *   opens100_view_set_size(view, 1600, 1000);
 *   opens100_view_add_layer(view, "101KR005X01NE.000");
 *   opens100_view_fit(view);
 *   opens100_view_draw(view);
 *   opens100_view_write_png(view, "chart.png");
 *   opens100_view_destroy(view);
 *
 * Rules of the API:
 *   - Functions that can fail return 1 on success and 0 on failure; after a failure
 *     opens100_view_last_error says why. No C++ exception leaves a function.
 *   - Texts and paths are UTF-8, ended by a zero byte.
 *   - Positions are longitude and latitude in degrees (WGS 84); pixels count from the upper left
 *     corner of the view.
 *   - A view is used from one thread at a time, which need not be the same one:
 *     opens100_view_add_layer may run on a worker thread while nothing else uses the view. Only
 *     opens100_view_cancel_draw may be called while another thread is in a function of the view.
 *     Views are not used at the same time from several threads either: the library keeps its
 *     display settings for the process, and puts those of a view in place when it is called.
 *   - Lists and trees are returned as JSON (UTF-8). A member may be added to an object in a
 *     later version; ignore those you do not know.
 *   - The version is 0.x: a minor version may change the API. From 1.0 the ABI holds within a
 *     major version.
 */
#ifndef OPENS100_C_H
#define OPENS100_C_H

#include <stddef.h>
#include <stdint.h>

#if defined(OPENS100_C_SHARED) && defined(_WIN32)
#  ifdef OPENS100_C_BUILDING
#    define OPENS100_C_API __declspec(dllexport)
#  else
#    define OPENS100_C_API __declspec(dllimport)
#  endif
#elif defined(OPENS100_C_SHARED) && defined(__GNUC__)
#  define OPENS100_C_API __attribute__((visibility("default")))
#else
#  define OPENS100_C_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* A view: catalogues, layers, where it looks, and its last picture. */
typedef struct opens100_view opens100_view;

/* The version of the library, as "0.2.3". The text is the library's. */
OPENS100_C_API const char* opens100_version(void);

/* A new view, or NULL when there is no memory for one. Destroy it with opens100_view_destroy. */
OPENS100_C_API opens100_view* opens100_view_create(void);

/* Frees a view and all it holds. NULL is allowed. */
OPENS100_C_API void opens100_view_destroy(opens100_view* view);

/* Why the last function that failed on this view did. An empty text when none failed. The text is
 * the view's and holds until the next call on it. */
OPENS100_C_API const char* opens100_view_last_error(const opens100_view* view);

#define OPENS100_ERROR_NONE 0
#define OPENS100_ERROR_FAILED 1         /* any other reason: see the text */
#define OPENS100_ERROR_NO_CATALOGUE 2   /* no catalogue of the dataset's product is loaded */
#define OPENS100_ERROR_CANCELLED 3      /* opens100_view_cancel_draw or the progress callback ended it */
#define OPENS100_ERROR_NOT_FOUND 4      /* no such file */
#define OPENS100_ERROR_FORMAT 5         /* the file cannot be read as what it should be */
#define OPENS100_ERROR_PROTECTED 6      /* a permit or a key is missing, wrong or damaged */
#define OPENS100_ERROR_NO_DATABASE 7    /* opens100_view_open_database comes first */

/* The kind of that failure: one of OPENS100_ERROR_*. */
OPENS100_C_API int opens100_view_last_error_code(const opens100_view* view);

/* Reads the feature catalogue and the portrayal catalogue of one product. Call once a product,
 * before the datasets of that product are added. */
OPENS100_C_API int opens100_view_add_catalogues(opens100_view* view, const char* feature_catalogue, const char* portrayal_catalogue);

/* Reads every catalogue of a folder laid out as the ProgramData of OpenS100: FC/<any>.xml and
 * PC/<any>/portrayal_catalogue.xml. Files that are no catalogue are passed over. Returns how
 * many catalogues were read; 0 is a failure. */
OPENS100_C_API int opens100_view_add_catalogue_folder(opens100_view* view, const char* folder);

/* The catalogues loaded, as JSON: [{"kind":"feature"|"portrayal","product":"S-101",
 * "version":"2.0.0","name":"..."}]. The text is the view's and holds until the next call on it. */
OPENS100_C_API const char* opens100_view_catalogues(const opens100_view* view);

/* A font file to write texts in; the first one added is the display font. With none the font is
 * asked of the system, which only Windows answers. Takes effect at the next draw. */
OPENS100_C_API int opens100_view_add_font(opens100_view* view, const char* font_file);

/* The size of the view in pixels, at least 2 each way. Set it before opens100_view_fit and
 * before drawing. Set again (a window resized), the view keeps its centre and its scale. */
OPENS100_C_API int opens100_view_set_size(opens100_view* view, int width, int height);

/* A background layer under the datasets (a shapefile of the world). */
OPENS100_C_API int opens100_view_add_background(opens100_view* view, const char* shapefile);

/* Opens a dataset as the top layer: reads it and runs the portrayal rules of its product. The
 * CATALOG.XML of an exchange set opens the set as one layer. */
OPENS100_C_API int opens100_view_add_layer(opens100_view* view, const char* dataset);

/* Called with how much is done of something long: the features the rules of an S-101 dataset have
 * drawn, while a layer is added or the layers are rebuilt (each dataset counts from the start), and
 * the bytes or files of an import into the database. Return 0 to end it: no layer is added, a
 * rebuild leaves the datasets it had not finished as they were, an exchange set installs nothing,
 * the import of a folder keeps the files it had finished, and the function fails with
 * OPENS100_ERROR_CANCELLED. It runs on the thread of that function, and must
 * not call the API. NULL ends the calls. */
typedef int (*opens100_progress)(size_t done, size_t total, void* user);
OPENS100_C_API int opens100_view_set_progress(opens100_view* view, opens100_progress callback, void* user);

/* The number of layers, the background not counted. */
OPENS100_C_API int opens100_view_layer_count(const opens100_view* view);

/* Shows all the layers. */
OPENS100_C_API int opens100_view_fit(opens100_view* view);

/* Puts a position at the middle of the view, keeping the scale. */
OPENS100_C_API int opens100_view_set_center(opens100_view* view, double longitude, double latitude);

/* The denominator of the scale (25000 for 1:25 000), true at the middle of the view. */
OPENS100_C_API int opens100_view_scale(const opens100_view* view);
OPENS100_C_API int opens100_view_set_scale(opens100_view* view, int scale);

/* Moves the chart by a number of pixels: to the right and down when positive. */
OPENS100_C_API int opens100_view_pan(opens100_view* view, int dx, int dy);

/* Zooms about a pixel, which keeps its position: factor 2 shows the chart twice as large,
 * 0.5 half as large. */
OPENS100_C_API int opens100_view_zoom(opens100_view* view, double factor, int x, int y);

/* The position at a pixel, and the pixel of a position. */
OPENS100_C_API int opens100_view_pixel_to_position(const opens100_view* view, int x, int y, double* longitude, double* latitude);
OPENS100_C_API int opens100_view_position_to_pixel(const opens100_view* view, double longitude, double latitude, int* x, int* y);

/* Draws the view as it is now. The picture holds until the next draw. */
OPENS100_C_API int opens100_view_draw(opens100_view* view);

/* Draws the view with that many pixels more on every side, so that a picture that is dragged
 * shows no empty edge: the picture is wider and higher by twice the margin, and the upper left
 * corner of the view is at (margin, margin) in it. The view itself stays as it is. */
OPENS100_C_API int opens100_view_draw_with_margin(opens100_view* view, int margin);

/* Cuts short the draw another thread is in. That draw fails with OPENS100_ERROR_CANCELLED and
 * leaves no picture. Does nothing when no draw is in hand. */
OPENS100_C_API void opens100_view_cancel_draw(opens100_view* view);

/* The pixels of the last draw, or NULL when it drew nothing: a byte a component in the order
 * blue, green, red, alpha, the colours multiplied by alpha, the top row first, row_bytes bytes a
 * row. Transparent where nothing was drawn. The pixels are the view's and hold until the next
 * draw. The three outputs may each be NULL. */
OPENS100_C_API const uint8_t* opens100_view_pixels(const opens100_view* view, int* width, int* height, size_t* row_bytes);

/* Writes the last draw as a PNG file, over a white background. */
OPENS100_C_API int opens100_view_write_png(const opens100_view* view, const char* png_file);

/* Draws straight into the pixels of the caller, without a copy: `height` rows of row_bytes, as large
 * as the view, laid out as those of opens100_view_pixels. They need not be cleared. The view has no
 * pixels of its own afterwards. */
OPENS100_C_API int opens100_view_draw_into(opens100_view* view, void* pixels, int width, int height, size_t row_bytes);

/* Writes the map at another size and resolution, for a print: the same centre, scale and rotation
 * on width by height pixels, pixels_per_cm of them to a centimetre (300 dpi: 118.11). The view and
 * its pixels stay as they are. */
OPENS100_C_API int opens100_view_export_png(opens100_view* view, const char* file, int width, int height, double pixels_per_cm);

/* Copies the last draw into pixels of the caller: height rows of row_bytes bytes, at least four
 * bytes a pixel of the draw's width. The layout is that of opens100_view_pixels. Fails when the
 * buffer is smaller than the draw (see the width and height of opens100_view_pixels). */
OPENS100_C_API int opens100_view_copy_pixels(const opens100_view* view, uint8_t* pixels, int width, int height, size_t row_bytes);

/* ---- where the view looks ---- */

/* Degrees the chart is turned clockwise about the middle of the view; 0 is north up. */
OPENS100_C_API int opens100_view_rotation(const opens100_view* view);
OPENS100_C_API int opens100_view_set_rotation(opens100_view* view, int degrees);

/* The range of longitudes and latitudes that holds what the view shows. */
OPENS100_C_API int opens100_view_extent(const opens100_view* view, double* west, double* south, double* east, double* north);

/* Shows a range of longitudes and latitudes, whole. */
OPENS100_C_API int opens100_view_fit_extent(opens100_view* view, double west, double south, double east, double north);

/* ---- layers: index 0 is the first one added, drawn first ---- */

/* Closes a layer. The layers after it move down one index. */
OPENS100_C_API int opens100_view_remove_layer(opens100_view* view, int index);

/* Whether a layer is drawn. */
OPENS100_C_API int opens100_view_layer_visible(const opens100_view* view, int index);
OPENS100_C_API int opens100_view_set_layer_visible(opens100_view* view, int index, int visible);

/* The file of a layer, or NULL for no such layer. The text is the view's and holds until the
 * next call on it. */
OPENS100_C_API const char* opens100_view_layer_path(const opens100_view* view, int index);

/* The range of longitudes and latitudes that holds a layer, and a view of all of it. */
OPENS100_C_API int opens100_view_layer_extent(const opens100_view* view, int index, double* west, double* south, double* east, double* north);
OPENS100_C_API int opens100_view_fit_layer(opens100_view* view, int index);

/* Moves a layer to another index; the others keep their order. */
OPENS100_C_API int opens100_view_move_layer(opens100_view* view, int from, int to);

/* What a layer is, as JSON: {"path","product","shown","west","south","east","north","datasets":
 * [{"file","edition","update","issued","features","informations"}]}. "datasets" lists the vector
 * datasets, of which an exchange set has several; edition, update and issued are of S-101 cells.
 * The text is the view's and holds until the next call on it. */
OPENS100_C_API const char* opens100_view_layer_info(const opens100_view* view, int index);

/* ---- what is at a place ----
 * A feature is named by three things, as opens100_view_pick gives them: the index of its layer,
 * the file of its dataset, and its identifier. For a layer of one dataset the dataset may be
 * NULL. */

/* The features at a pixel, as JSON, the topmost layer first: [{"layer":0,"dataset":"...",
 * "product":"S-101","id":"...","code":"LightAllAround","name":"Light All Around","geometry":
 * "Point"|"Curve"|"Surface"|"Multi Point","longitude":..,"latitude":..,"associations":2}].
 * Points and curves within `tolerance` pixels are taken. Layers not shown are left out. The text
 * is the view's and holds until the next call on it; NULL on failure, "[]" when there are none. */
OPENS100_C_API const char* opens100_view_pick(const opens100_view* view, int x, int y, int tolerance);

/* One feature, as JSON: {"id","code","name","geometry","attributes":[...],"features":[{"id",
 * "association","role","code","name"}],"informations":[the same]}. An attribute is {"code","name",
 * "value"}, with null for a value that is not known and "label" for the text of an enumerated one,
 * or {"code","name","attributes":[...]} when it is complex. The text is the view's and holds until
 * the next call on it. */
OPENS100_C_API const char* opens100_view_feature(const opens100_view* view, int layer, const char* dataset, const char* id);

/* One information type, as opens100_view_feature gives a feature, with no geometry. */
OPENS100_C_API const char* opens100_view_information(const opens100_view* view, int layer, const char* dataset, const char* id);

/* The features of a layer whose type has the code `code` (NULL: any type) and that have an
 * attribute value, at any depth, with `text` in it (NULL: any), as the JSON of
 * opens100_view_pick. At most `limit` of them. Case counts. */
OPENS100_C_API const char* opens100_view_find(const opens100_view* view, int layer, const char* code, const char* text, int limit);

/* The features of a layer whose type has the code `code` (NULL: any type) and that have an
 * attribute, at any depth, whose value compares so with `value`: ">", ">=", "=", "<" or "<=".
 * Numbers are compared as numbers; text is only equal or not, whatever its case. The value of an
 * enumeration is its code. As the JSON of opens100_view_pick, at most `limit` of them. */
OPENS100_C_API const char* opens100_view_find_by_value(const opens100_view* view, int layer, const char* code, const char* attribute,
	const char* comparison, const char* value, int limit);

/* Marks a feature in red in the draws that follow, until another is marked. NULL for the
 * identifier marks none. */
OPENS100_C_API int opens100_view_set_highlight(opens100_view* view, int layer, const char* dataset, const char* id);

/* Puts a feature at the middle of the view: a point at the scale there is, a curve or a surface
 * whole when it is larger than the view. */
OPENS100_C_API int opens100_view_show_feature(opens100_view* view, int layer, const char* dataset, const char* id);

/* Where a feature is, as a GeoJSON geometry: a Point, MultiPoint, MultiLineString or MultiPolygon
 * (with its holes) in degrees, longitude first. "null" for a feature without geometry. The text is
 * the view's and holds until the next call on it. */
OPENS100_C_API const char* opens100_view_feature_geometry(const opens100_view* view, int layer, const char* dataset, const char* id);

/* What the feature catalogue of a product ("S-101") says of a type, as JSON: {"code","name",
 * "definition","kind":"feature"|"information","geometries":["point"],"attributes":[...]}, each
 * attribute {"code","name","definition","lower","upper" (null: no limit),"type","unit","values":
 * [{"code","label","definition"}],"attributes":[...]}. With NULL for the code, a list of the types:
 * [{"code","name","kind"}]. The text is the view's and holds until the next call on it. */
OPENS100_C_API const char* opens100_view_type_info(const opens100_view* view, const char* product, const char* code);

/* The S-124 navigational warnings open, as JSON: [{"dataset","identifier","title","area","type",
 * "text","state":"In force"}]. */
OPENS100_C_API const char* opens100_view_warnings(const opens100_view* view);

/* The legend of the chart at a position (S-98 11.10: units, scale, data quality, datums, magnetic
 * variation, edition), as JSON: [{"name","value"}]. */
OPENS100_C_API const char* opens100_view_legend(const opens100_view* view, double longitude, double latitude);

/* Opens a dataset whose bytes the caller has. `name` is its file name, by which its product and
 * format are told. The bytes are copied to a temporary file of the view, which is deleted with
 * the view. */
OPENS100_C_API int opens100_view_add_layer_from_memory(opens100_view* view, const char* name, const void* data, size_t size);

/* The content of the datasets of a layer, as JSON: [{"file","edition","update","issued","features",
 * "informations","points","curves","surfaces","noGeometry","featureTypes":[{"code","name","count",
 * "points","curves","surfaces","noGeometry"}],"informationTypes":[the same]}]. */
OPENS100_C_API const char* opens100_view_dataset_summary(const opens100_view* view, int layer);

/* A file an attribute of a dataset names (fileReference, pictorialRepresentation), found next to the
 * dataset, in the SUPPORT_FILES folder of its exchange set, or in the database. The bytes are the
 * view's and hold until the next call of this function. */
OPENS100_C_API const void* opens100_view_support_file(const opens100_view* view, int layer, const char* dataset, const char* name, size_t* size);

/* The scales the S-101 datasets shown are made for against the scale of the view, as JSON:
 * [{"layer","dataset","minimum","optimum","maximum" (of its DataCoverage features, or null),
 * "overscale"}]: 2.0 is a display twice as large as the chart was made for, null one that is not
 * too large. */
OPENS100_C_API const char* opens100_view_scale_state(const opens100_view* view);

/* The update files (.001, .002 ...) next to an S-101 cell opened by itself, as JSON:
 * {"update":"0","files":["..."]}: its update number now, and those that follow it. */
OPENS100_C_API const char* opens100_view_update_files(const opens100_view* view, int layer);
/* Applies an update file, the next one of the cell. What was edited before is not undone any more. */
OPENS100_C_API int opens100_view_apply_update(opens100_view* view, int layer, const char* file);

/* What an S-128 dataset (Catalogue of Nautical Products) says was issued, as JSON: {"date",
 * "datasets":[{"product","name","edition","update","withdrawn"}]}. With NULL for the file, what the
 * S-128 datasets installed in the database say together. */
OPENS100_C_API const char* opens100_view_read_s128(const opens100_view* view, const char* file);

/* Soundings in a text file, a position and a depth in metres on a line, as JSON: {"points":
 * [[longitude, latitude, depth]],"skipped"}, with how many lines were not soundings. The position
 * is longitude first, or latitude first when latitude_first is not 0. */
OPENS100_C_API const char* opens100_view_read_xyz(const opens100_view* view, const char* file, int latitude_first);

/* The pages of ECDIS Chart 1 and the colour test diagram in a folder the S-164 datasets of them
 * are in, as JSON: [{"path","name","title","colourTest"}]. A page is opened as a layer. */
OPENS100_C_API const char* opens100_view_chart1_pages(const opens100_view* view, const char* folder);

/* Called with diagnostic text for a developer, of the library and of the portrayal rules, UTF-8. It
 * is one for the process, called on any thread, one call at a time, and must not call the API. NULL
 * ends it. Keys and permits are never in the text. */
typedef void (*opens100_log)(const char* text, void* user);
OPENS100_C_API void opens100_set_log(opens100_log callback, void* user);

/* ---- manual updates: what the mariner enters by hand (S-98 11.11.1) ---- */

/* Shows the manual updates kept in a file, which is made by the first one. `catalogue_folder` has
 * the catalogues of S-98 for them (ProgramData/ManualUpdates). They are the last layer. */
OPENS100_C_API int opens100_view_open_manual_updates(opens100_view* view, const char* catalogue_folder, const char* file);

/* {"symbols":[{"name","feature","geometry":1..3}],"updates":[{"id","feature","name","text",
 * "entered","removed" (null while it is shown),"positions":[[longitude, latitude]]}]}: what may be
 * entered, and what is. */
OPENS100_C_API const char* opens100_view_manual_updates(const opens100_view* view);

/* Enters an update: a feature of the symbols, its geometry (1 point, 2 line, 3 area) and positions,
 * a name and a remark (or NULL). Returns its identifier, or 0. */
OPENS100_C_API int opens100_view_add_manual_update(opens100_view* view, const char* feature, int geometry, const double* positions, int count,
	const char* name, const char* text);
/* Takes one off the chart, and keeps it for review; `restore` shows it again. */
OPENS100_C_API int opens100_view_remove_manual_update(opens100_view* view, int id, int restore);
/* A new voyage: those taken off are no longer kept. */
OPENS100_C_API int opens100_view_start_voyage(opens100_view* view);

/* ---- System Database: catalogues and charts that stay installed ---- */

/* Opens the database under a folder the application may write to, and makes it when there is none.
 * Its catalogues serve every dataset opened afterwards, and its charts are one layer of the view,
 * which chooses the datasets by the scale. */
OPENS100_C_API int opens100_view_open_database(opens100_view* view, const char* folder);
OPENS100_C_API int opens100_view_close_database(opens100_view* view);

/* Installs a dataset or an update, a feature catalogue, a portrayal catalogue (its folder, its
 * XML or a ZIP archive), an exchange set (its CATALOG.XML) or everything in a folder. Returns
 * JSON: {"results":[{"file","outcome":"added"|...,"message"}],"problems":[...]}; what was rejected
 * is in the results. NULL when nothing could be read. */
OPENS100_C_API const char* opens100_view_import(opens100_view* view, const char* path);

/* Installs protected data (S-100 Part 15): an exchange set folder, a ZIP archive of one, or one
 * dataset. permit_file may be NULL when the exchange set holds its PERMIT.XML. The hardware
 * identifier is given, or recovered from the user permit with the manufacturer key; the others may
 * be NULL. Returns the JSON of opens100_view_import with "files":[{"file","decrypted","message"}],
 * "expired":[{"file","date"}] and "warnings":[...]. The keys are not kept and are in no text. */
OPENS100_C_API const char* opens100_view_import_protected(opens100_view* view, const char* source, const char* permit_file,
	const char* hardware_id, const char* user_permit, const char* manufacturer_key);

/* What is installed, as JSON: {"catalogues":[{"id","kind":"feature"|"portrayal","product",
 * "version","issued"}],"datasets":[{"id","name","product","edition","update","issued","status",
 * "west","south","east","north"}]}. */
OPENS100_C_API const char* opens100_view_installed(const opens100_view* view);

#define OPENS100_REPORT_CHARTS 0         /* S-101, S-57, S-102, S-104 */
#define OPENS100_REPORT_PUBLICATIONS 1   /* every other product but S-128 and S-129 */

/* The ECDIS Update Status Report (S-98 Appendix C): what is installed against what the S-128
 * datasets installed with it say was issued, as JSON: {"name","content","date","referenceDate"
 * (null without S-128),"rows":[{"server","product","name","edition","update","issued","status"}],
 * "text"}, where the text is the report in columns, for a font of fixed pitch. With a corridor in
 * nautical miles it is of the datasets that far to either side of the route of the view; 0 is the
 * whole database. The name and the identifier of the vessel go into the text; each may be NULL. */
OPENS100_C_API const char* opens100_view_update_report(const opens100_view* view, int kind, double corridor, const char* vessel, const char* identifier);

#define OPENS100_INSTALLED_DATASET 0
#define OPENS100_INSTALLED_FEATURE_CATALOGUE 1
#define OPENS100_INSTALLED_PORTRAYAL_CATALOGUE 2

/* Removes what opens100_view_installed lists, its files with it. */
OPENS100_C_API int opens100_view_uninstall(opens100_view* view, int kind, long long id);

/* Which installed catalogues serve a dataset of a product and edition (NULL: not known), as JSON:
 * {"feature":{"match":"exact"|"other version"|"none","version"},"portrayal":{the same}}. */
OPENS100_C_API const char* opens100_view_catalogue_match(const opens100_view* view, const char* product, const char* version);

/* ---- editing ----
 *
 * The S-101 cells opened by themselves and the datasets made here are edited, named by their layer.
 * Each function is one step of undo and is shown by the next draw; what it refuses changes nothing.
 * Between opens100_view_begin_edit and opens100_view_end_edit all of them are one step, and the
 * dataset is portrayed again only once, at the end. */

/* Makes a dataset of a product ("S-101"), whose catalogues are added, as the last layer. Returns
 * the index of the layer as text, or NULL. Fit or set the view before the first draw: an empty
 * dataset has no extent. */
OPENS100_C_API const char* opens100_view_add_dataset(opens100_view* view, const char* product, const char* name);

/* Writes the dataset: GML for a file named .gml, ISO 8211 for any other. */
OPENS100_C_API int opens100_view_save_dataset(opens100_view* view, int layer, const char* file);

/* Writes what was edited in an S-101 cell as its next update file. `before` is the base file (.000)
 * of the cell as it was, with the update files the cell has next to it; NULL is the file the cell
 * was opened from, which must not have been saved over. The file is named as the update is, .001
 * for the first. The date of issue is YYYYMMDD, today for NULL. Returns what is in it, as JSON:
 * {"edition","update","inserted","deleted","modified"}, or NULL, as when nothing was edited. The
 * cell itself stays at the update it has. */
OPENS100_C_API const char* opens100_view_make_update(opens100_view* view, int layer, const char* before, const char* update, const char* date);

/* What the feature catalogue finds wrong, as JSON: [{"kind":"feature"|"information","id","code",
 * "attribute" (its path, or null),"message"}]. Empty when nothing is. */
OPENS100_C_API const char* opens100_view_validate(const opens100_view* view, int layer);

OPENS100_C_API int opens100_view_begin_edit(opens100_view* view, int layer);
OPENS100_C_API int opens100_view_end_edit(opens100_view* view, int layer);
/* Takes back everything since opens100_view_begin_edit, and ends the edit. */
OPENS100_C_API int opens100_view_cancel_edit(opens100_view* view, int layer);
OPENS100_C_API int opens100_view_undo(opens100_view* view, int layer);
OPENS100_C_API int opens100_view_redo(opens100_view* view, int layer);

/* {"undo":2,"redo":0,"open":false,"changed":["12"]}: the steps there are, whether an edit is open,
 * and the features the last step, undo or redo added or changed. */
OPENS100_C_API const char* opens100_view_edit_state(const opens100_view* view, int layer);

#define OPENS100_GEOMETRY_NONE 0
#define OPENS100_GEOMETRY_POINT 1
#define OPENS100_GEOMETRY_MULTIPOINT 2
#define OPENS100_GEOMETRY_CURVE 3
#define OPENS100_GEOMETRY_SURFACE 4

/* Makes a feature of a type, and returns its identifier, or NULL. `positions` holds `count` pairs
 * of longitude and latitude; a ring is closed by itself. `depths` holds the depth of each sounding
 * of a multipoint, and is NULL otherwise. */
OPENS100_C_API const char* opens100_view_create_feature(opens100_view* view, int layer, const char* code, int geometry,
	const double* positions, const double* depths, int count);
/* One like it, without its associations. Returns its identifier. */
OPENS100_C_API const char* opens100_view_copy_feature(opens100_view* view, int layer, const char* id);
OPENS100_C_API int opens100_view_delete_feature(opens100_view* view, int layer, const char* id);
OPENS100_C_API int opens100_view_set_feature_type(opens100_view* view, int layer, const char* id, const char* code);
OPENS100_C_API int opens100_view_set_feature_geometry(opens100_view* view, int layer, const char* id, int geometry,
	const double* positions, const double* depths, int count);
OPENS100_C_API int opens100_view_add_hole(opens100_view* view, int layer, const char* id, const double* positions, int count);

OPENS100_C_API const char* opens100_view_create_information(opens100_view* view, int layer, const char* code);
OPENS100_C_API int opens100_view_delete_information(opens100_view* view, int layer, const char* id);

#define OPENS100_RECORD_FEATURE 0
#define OPENS100_RECORD_INFORMATION 1

/* Sets an attribute, named by its path: "featureName[2]/name" is the name within the second
 * featureName. What is missing on the way is added, where the feature catalogue permits it. An
 * enumeration takes its code or its label. "" is a value that is not known, and adds a complex
 * attribute; NULL takes the attribute out, with everything within it. */
OPENS100_C_API int opens100_view_set_attribute(opens100_view* view, int layer, int kind, const char* id, const char* path, const char* value);

/* The associations the feature catalogue permits from one record to another, as JSON:
 * [{"association","role"}]. */
OPENS100_C_API const char* opens100_view_association_choices(const opens100_view* view, int layer, int from_kind, const char* from,
	int to_kind, const char* to);
/* Adds or takes out an association, at both ends between two features. */
OPENS100_C_API int opens100_view_add_association(opens100_view* view, int layer, int from_kind, const char* from,
	int to_kind, const char* to, const char* association, const char* role);
OPENS100_C_API int opens100_view_remove_association(opens100_view* view, int layer, int from_kind, const char* from,
	int to_kind, const char* to, const char* association, const char* role);

/* The vertices of a feature, as JSON: [{"record","number","index","longitude","latitude"}]. The
 * first three name the vertex in the functions below. Features may share it: all of them move. */
OPENS100_C_API const char* opens100_view_vertices(const opens100_view* view, int layer, const char* id);
/* The vertex of a feature nearest to a pixel within `radius` pixels, and the place on its lines
 * nearest to it, where a vertex can be inserted: {"vertex":{...}|null,"segment":{...}|null}. */
OPENS100_C_API const char* opens100_view_pick_vertex(const opens100_view* view, int layer, const char* id, double x, double y, double radius);
OPENS100_C_API int opens100_view_move_vertex(opens100_view* view, int layer, int record, int number, int index, double longitude, double latitude);
OPENS100_C_API int opens100_view_insert_vertex(opens100_view* view, int layer, int record, int number, int index, double longitude, double latitude);
OPENS100_C_API int opens100_view_delete_vertex(opens100_view* view, int layer, int record, int number, int index);

/* ---- over the chart ---- */

#define OPENS100_SHAPE_LINE 0
#define OPENS100_SHAPE_AREA 1
#define OPENS100_SHAPE_SYMBOL 2
#define OPENS100_SHAPE_TEXT 3

/* Lays a shape over the chart, in the draws that follow. `positions` holds `count` pairs of
 * longitude and latitude; a symbol or a text takes one. `rgba` is 0xRRGGBBAA. `size` is the width
 * of a line in pixels (0 for an area without an outline), the height of a text in pixels, or the
 * pixels to a millimetre of a symbol (0: as the charts have it). `text` is the text, or the name of
 * a symbol of the S-101 portrayal catalogue; NULL for the others. */
OPENS100_C_API int opens100_view_add_shape(opens100_view* view, int kind, const double* positions, int count,
	unsigned int rgba, float size, const char* text);
OPENS100_C_API int opens100_view_clear_shapes(opens100_view* view);

/* The scale bar and the north arrow (S-98 11.9), and the note of a viewing date that is not
 * today. Off until it is set. */
OPENS100_C_API int opens100_view_set_furniture_visible(opens100_view* view, int visible);

/* The colour of a token ("DEPDW", "CHBLK") in the palette in use, of the S-101 portrayal
 * catalogue, as 0xRRGGBBAA. */
OPENS100_C_API int opens100_view_color(const opens100_view* view, const char* token, unsigned int* rgba);

/* A symbol of the portrayal catalogue of a product, as large as it fits in so many pixels, on
 * nothing. The pixels are as those of opens100_view_pixels, width * 4 bytes a row, and hold until
 * the next call of this function. NULL for a symbol the catalogue does not have. */
OPENS100_C_API const void* opens100_view_symbol(opens100_view* view, const char* product, const char* symbol, int width, int height);

/* ---- ships, and the route ---- */

/* Own ship: position in degrees, heading and course in degrees true, speed in knots, length and
 * beam in metres (0: not known). NAN for a heading, course or speed that is not known. */
OPENS100_C_API int opens100_view_set_own_ship(opens100_view* view, double longitude, double latitude, double heading,
	double course, double speed, double length, double beam);
OPENS100_C_API int opens100_view_clear_own_ship(opens100_view* view);

/* An AIS target, by its MMSI; given again it is moved. Units as for own ship. name may be NULL. */
OPENS100_C_API int opens100_view_set_target(opens100_view* view, unsigned int mmsi, const char* name, double longitude,
	double latitude, double heading, double course, double speed, int dangerous);
/* mmsi 0 removes every target. */
OPENS100_C_API int opens100_view_remove_target(opens100_view* view, unsigned int mmsi);

/* Reads a route (RTZ or S-421) and shows it; writes the one shown, by the extension of the file:
 * .rtz, or .gml for S-421. */
OPENS100_C_API int opens100_view_load_route(opens100_view* view, const char* file);
OPENS100_C_API int opens100_view_save_route(opens100_view* view, const char* file);
OPENS100_C_API int opens100_view_clear_route(opens100_view* view);

/* The route, as JSON: {"name","distance","waypoints":[{"name","longitude","latitude","radius",
 * "port","starboard","speed","bearing","distance"}],"issues":["..."]}. Distances are in nautical
 * miles, the corridor limits too; those of a waypoint are of the leg that leads to it. */
OPENS100_C_API const char* opens100_view_route(const opens100_view* view);

/* Adds a waypoint before `index`, or at the end for the number of waypoints there is. The first
 * one begins a route. */
OPENS100_C_API int opens100_view_insert_waypoint(opens100_view* view, int index, double longitude, double latitude);
OPENS100_C_API int opens100_view_move_waypoint(opens100_view* view, int index, double longitude, double latitude);
OPENS100_C_API int opens100_view_remove_waypoint(opens100_view* view, int index);
/* The turn radius at a waypoint and the leg that leads to it. */
OPENS100_C_API int opens100_view_set_waypoint(opens100_view* view, int index, double radius, double port, double starboard, double speed);

/* Where a ship is on the route that has sailed `distance` nautical miles of it, and then so many
 * seconds more at the speed of each leg (`speed` knots on a leg that has none), as JSON:
 * {"distance","longitude","latitude","course","speed","waypoint" (the index of the one ahead),
 * "finished"}. To simulate own ship, give the distance back with the seconds since, and the place to
 * opens100_view_set_own_ship. */
OPENS100_C_API const char* opens100_view_sail_route(const opens100_view* view, double distance, double seconds, double speed);

/* Checks the route against the charts (S-98 11.9) and marks what it finds in the draws that
 * follow, until the route changes: the layers shown, and of the database and of an exchange set the
 * datasets along the whole route, whatever the view shows. Returns JSON: {"priority":"Alarm"|null,
 * "alerts":[{"leg","priority","message","alert","code","id","dataset"}],"charts","leftOut"}: how
 * many datasets were searched, and how many were not because there are too many along the route. */
OPENS100_C_API const char* opens100_view_check_route(opens100_view* view);

/* What lies ahead of own ship within so many minutes, and so many metres to both sides together,
 * in the JSON of opens100_view_check_route, without "leg". */
OPENS100_C_API const char* opens100_view_check_ahead(opens100_view* view, double minutes, double width);

/* ---- grids (S-102, S-104, S-111) ---- */

/* The values of the grids shown at a position, as JSON: [{"dataset","product","title","values":
 * [{"name":"Depth","value":"12.3 m"}]}]. The grids are those of the process. The text is the
 * view's and holds until the next call on it. */
OPENS100_C_API const char* opens100_view_grid_values(const opens100_view* view, double longitude, double latitude);

/* The times the grids shown have records at, as JSON, in order: ["2024-01-02T03:00:00Z"]. */
OPENS100_C_API const char* opens100_view_times(const opens100_view* view);

/* The time the grids are drawn at, as those texts; NULL goes back to the clock of the system. */
OPENS100_C_API int opens100_view_set_time(opens100_view* view, const char* time);

/* Whether S-104 water levels are drawn as numbers. */
OPENS100_C_API int opens100_view_water_levels_visible(const opens100_view* view);
OPENS100_C_API int opens100_view_set_water_levels_visible(opens100_view* view, int visible);

/* ---- the depths of S-102 (S-98 Appendix D); takes effect at the next draw ---- */

/* Whether the safety contour is drawn from the grid, at the safety contour that is set, in place
 * of the one of the S-101 chart under it. On unless it is turned off. The safety, shallow and deep
 * contours are the context parameters SafetyContour, ShallowContour and DeepContour. */
OPENS100_C_API int opens100_view_set_enhanced_safety_contour(opens100_view* view, int enhanced);

/* Whether the vertical uncertainty is taken off the depths. */
OPENS100_C_API int opens100_view_set_depth_uncertainty(opens100_view* view, int applied);

/* Whether the seabed is lit by a sun: its azimuth clockwise from north (0 to 360 degrees), and its
 * elevation (5 to 90). It is not drawn in the base and standard display. */
OPENS100_C_API int opens100_view_set_sun(opens100_view* view, int lit, double azimuth, double elevation);

/* Draws the depths in colours of the caller in place of the depth zones of the chart (which is not a
 * display of S-98): `count` colours, 0xRRGGBBAA of which the alpha is not used, spread evenly from
 * the lowest depth to the highest in metres, or NAN for both to take those of each grid. With
 * `classes` they are that many bands of one colour, with 0 they run into each other. A count of 0
 * goes back to the chart. */
OPENS100_C_API int opens100_view_set_depth_colors(opens100_view* view, const unsigned int* colors, int count, int classes, double lowest, double highest);

/* Adds the water levels of the S-104 datasets that are open to the depths: those at a time
 * ("2024-01-02T03:00:00Z"), or the lowest from one time to another. NULL for both turns it off. */
OPENS100_C_API int opens100_view_set_water_level_adjustment(opens100_view* view, const char* from, const char* to);

/* The depth settings, and what the water level adjustment did at the last draw, as JSON:
 * {"safetyContour","shallowContour","deepContour","enhancedSafetyContour","uncertainty","sun":{"on",
 * "shown","azimuth","elevation"},"colors":null|{"colors","classes","lowest","highest"},"waterLevel":
 * {"from","to","applied","indication","issues":["datums","time"],"chartDatum","waterLevelDatum",
 * "firstRecord","lastRecord"}}. The indication ("WLA 03:00
 * 02 Jan 2024") has to be on the screen while it is not null. Of the issues, "datums" is that the
 * vertical datums of S-102 and S-104 differ, "time" that the S-104 data do not cover the time. */
OPENS100_C_API const char* opens100_view_depth_state(const opens100_view* view);

/* ---- measuring, on the WGS 84 ellipsoid ---- */

/* From one position to another: metres, and degrees clockwise from true north. The rhumb line is
 * the course as steered, the geodesic the shortest path with the bearing it starts at. Each
 * output may be NULL. */
OPENS100_C_API int opens100_measure(double from_longitude, double from_latitude, double to_longitude, double to_latitude,
	double* rhumb_distance, double* rhumb_bearing, double* geodesic_distance, double* geodesic_bearing);

/* ---- display settings: every view has its own ---- */

#define OPENS100_PROJECTION_MERCATOR 0
#define OPENS100_PROJECTION_POLAR_NORTH 1
#define OPENS100_PROJECTION_POLAR_SOUTH 2
#define OPENS100_PROJECTION_EQUIRECTANGULAR 3
#define OPENS100_PROJECTION_TRANSVERSE_MERCATOR 4   /* of the UTM zone the view is in */

/* The projection of the chart: one of OPENS100_PROJECTION_*. Setting it reads the layers of the
 * view again. */
OPENS100_C_API int opens100_view_projection(const opens100_view* view);
OPENS100_C_API int opens100_view_set_projection(opens100_view* view, int projection);

/* The viewing groups of the S-101 portrayal catalogue, as JSON: [{"id":13030,"name":"...",
 * "visible":true}]. What is in a group switched off is not drawn, whatever the display mode. */
OPENS100_C_API const char* opens100_view_viewing_groups(const opens100_view* view);
OPENS100_C_API int opens100_view_set_viewing_group_visible(opens100_view* view, int group, int visible);

/* The dates the chart is looked at, "2026-12-31", from and to: features in force on any of them
 * are drawn. NULL for both goes back to today. */
OPENS100_C_API int opens100_view_set_viewing_dates(opens100_view* view, const char* from, const char* to);

/* S-98 interoperability of the products shown: an interoperability catalogue, and the level, 1 or
 * 2. Level 0 turns it off, and takes no catalogue. */
OPENS100_C_API int opens100_view_set_interoperability(opens100_view* view, const char* catalogue, int level);

/* Whether the features of a type (its code in the S-101 catalogue, "Sounding") are drawn. */
OPENS100_C_API int opens100_view_feature_type_visible(const opens100_view* view, const char* code);
OPENS100_C_API int opens100_view_set_feature_type_visible(opens100_view* view, const char* code, int visible);

#define OPENS100_PALETTE_DAY 0
#define OPENS100_PALETTE_DUSK 1
#define OPENS100_PALETTE_NIGHT 2

/* The colours of the chart: one of OPENS100_PALETTE_*. Takes effect at the next draw. */
OPENS100_C_API int opens100_view_palette(const opens100_view* view);
OPENS100_C_API int opens100_view_set_palette(opens100_view* view, int palette);

#define OPENS100_DISPLAY_BASE 0
#define OPENS100_DISPLAY_STANDARD 1
#define OPENS100_DISPLAY_ALL 2

/* How much of the chart is shown: one of OPENS100_DISPLAY_*. Takes effect at the next draw. */
OPENS100_C_API int opens100_view_display_mode(const opens100_view* view);
OPENS100_C_API int opens100_view_set_display_mode(opens100_view* view, int mode);

/* Whether texts are drawn. */
OPENS100_C_API int opens100_view_text_visible(const opens100_view* view);
OPENS100_C_API int opens100_view_set_text_visible(opens100_view* view, int visible);

/* Whether a feature is left out at scales smaller than its scale minimum (SCAMIN). */
OPENS100_C_API int opens100_view_scale_minimum_applied(const opens100_view* view);
OPENS100_C_API int opens100_view_set_scale_minimum_applied(opens100_view* view, int applied);

/* How large symbols are drawn: 1 is the size of the catalogue. */
OPENS100_C_API double opens100_view_symbol_scale(const opens100_view* view);
OPENS100_C_API int opens100_view_set_symbol_scale(opens100_view* view, double scale);

/* The pixels in a centimetre of the device, which every scale is counted with (a display of
 * 96 pixels an inch has 37.8). Set it before the view is sized and the layers are added. */
OPENS100_C_API double opens100_view_pixels_per_cm(const opens100_view* view);
OPENS100_C_API int opens100_view_set_pixels_per_cm(opens100_view* view, double pixels_per_cm);

/* ---- context parameters of a product's portrayal catalogue ("S-101": SafetyContour,
 *      SafetyDepth, ShallowContour, DeepContour, SimplifiedSymbols, PlainBoundaries, ...) ---- */

/* The number of parameters the catalogue of a product has; 0 without that catalogue. */
OPENS100_C_API int opens100_view_context_parameter_count(const opens100_view* view, const char* product);

/* The name of a parameter by index, or NULL. The text is the view's and holds until the next
 * call on it. */
OPENS100_C_API const char* opens100_view_context_parameter_name(const opens100_view* view, const char* product, int index);

/* The value of a parameter as text ("30", "true"), or NULL when the catalogue has none of that
 * name. The text is the view's and holds until the next call on it. */
OPENS100_C_API const char* opens100_view_context_parameter(const opens100_view* view, const char* product, const char* name);

/* Sets a parameter. The layers keep the drawing they have until opens100_view_rebuild. The safety,
 * shallow and deep contours are one setting of the mariner: set for S-101 or S-102, they are set
 * for both. */
OPENS100_C_API int opens100_view_set_context_parameter(opens100_view* view, const char* product, const char* name, const char* value);

/* Runs the portrayal rules of every layer again, with the context parameters as they are now. */
OPENS100_C_API int opens100_view_rebuild(opens100_view* view);

/* Whether a context parameter was changed since, so that the layers need opens100_view_rebuild. The
 * other settings take effect at the next draw, and never need it. */
OPENS100_C_API int opens100_view_rebuild_needed(const opens100_view* view);

#ifdef __cplusplus
}
#endif

#endif /* OPENS100_C_H */
