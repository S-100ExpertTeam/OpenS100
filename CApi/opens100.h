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
 *   - A view is used from one thread at a time. The chart projection and the display settings
 *     are those of the process, so the views of a process share them.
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

/* Reads the feature catalogue and the portrayal catalogue of one product. Call once a product,
 * before the datasets of that product are added. */
OPENS100_C_API int opens100_view_add_catalogues(opens100_view* view, const char* feature_catalogue, const char* portrayal_catalogue);

/* A font file to write texts in; the first one added is the display font. With none the font is
 * asked of the system, which only Windows answers. Takes effect at the next draw. */
OPENS100_C_API int opens100_view_add_font(opens100_view* view, const char* font_file);

/* The size of the view in pixels. Set it before opens100_view_fit and before drawing. */
OPENS100_C_API int opens100_view_set_size(opens100_view* view, int width, int height);

/* A background layer under the datasets (a shapefile of the world). */
OPENS100_C_API int opens100_view_add_background(opens100_view* view, const char* shapefile);

/* Opens a dataset as the top layer: reads it and runs the portrayal rules of its product. */
OPENS100_C_API int opens100_view_add_layer(opens100_view* view, const char* dataset);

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

/* The pixels of the last draw, or NULL when it drew nothing: a byte a component in the order
 * blue, green, red, alpha, the colours multiplied by alpha, the top row first, row_bytes bytes a
 * row. Transparent where nothing was drawn. The pixels are the view's and hold until the next
 * draw. The three outputs may each be NULL. */
OPENS100_C_API const uint8_t* opens100_view_pixels(const opens100_view* view, int* width, int* height, size_t* row_bytes);

/* Writes the last draw as a PNG file, over a white background. */
OPENS100_C_API int opens100_view_write_png(const opens100_view* view, const char* png_file);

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

/* ---- display settings: those of the process, shared by its views ---- */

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

/* Sets a parameter. The layers keep the drawing they have until opens100_view_rebuild. */
OPENS100_C_API int opens100_view_set_context_parameter(opens100_view* view, const char* product, const char* name, const char* value);

/* Runs the portrayal rules of every layer again, with the context parameters as they are now. */
OPENS100_C_API int opens100_view_rebuild(opens100_view* view);

#ifdef __cplusplus
}
#endif

#endif /* OPENS100_C_H */
