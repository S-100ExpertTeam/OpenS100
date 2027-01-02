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

#ifdef __cplusplus
}
#endif

#endif /* OPENS100_C_H */
