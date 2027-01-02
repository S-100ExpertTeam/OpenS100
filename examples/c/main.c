/* A view from C: the datasets named on the command line are opened as the layers of a view, the
 * view is drawn with no window, and the picture is written as a PNG file. This file is C, not
 * C++: it shows that the C API (CApi/opens100.h) needs nothing of C++ from its caller.
 *
 *   opens100_c_view <feature catalogue xml> <portrayal catalogue xml> <picture.png>
 *                   [--font <file>]... <dataset>...
 */
#include <CApi/opens100.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail(opens100_view* view)
{
	fprintf(stderr, "opens100_c_view: %s\n", opens100_view_last_error(view));
	opens100_view_destroy(view);
	return 1;
}

int main(int argc, char** argv)
{
	opens100_view* view;
	const uint8_t* pixels;
	int width = 0, height = 0, i, x, y, drawn = 0, scale;
	size_t row_bytes = 0;
	double longitude = 0, latitude = 0;

	if (argc < 5)
	{
		fprintf(stderr, "usage: opens100_c_view <feature catalogue xml> <portrayal catalogue xml> <picture.png>"
			" [--font <file>]... <dataset>...\n");
		return 2;
	}

	view = opens100_view_create();
	if (view == NULL)
	{
		fprintf(stderr, "opens100_c_view: no view\n");
		return 1;
	}
	if (!opens100_view_add_catalogues(view, argv[1], argv[2]) || !opens100_view_set_size(view, 1600, 1000))
	{
		return fail(view);
	}
	for (i = 4; i < argc; i++)
	{
		if (strcmp(argv[i], "--font") == 0 && i + 1 < argc)
		{
			if (!opens100_view_add_font(view, argv[++i]))
			{
				return fail(view);
			}
		}
		else if (!opens100_view_add_layer(view, argv[i]))
		{
			return fail(view);
		}
	}
	if (!opens100_view_fit(view) || !opens100_view_draw(view) || !opens100_view_write_png(view, argv[3]))
	{
		return fail(view);
	}

	/* The pixels an application would put on its window. */
	pixels = opens100_view_pixels(view, &width, &height, &row_bytes);
	if (pixels == NULL)
	{
		fprintf(stderr, "opens100_c_view: nothing was drawn\n");
		opens100_view_destroy(view);
		return 1;
	}
	for (y = 0; y < height; y++)
	{
		for (x = 0; x < width; x++)
		{
			if (pixels[(size_t)y * row_bytes + (size_t)x * 4 + 3] != 0)
			{
				drawn++;
			}
		}
	}
	if (!opens100_view_pixel_to_position(view, width / 2, height / 2, &longitude, &latitude))
	{
		return fail(view);
	}
	printf("opens100 %s\n", opens100_version());
	printf("layers:  %d\n", opens100_view_layer_count(view));
	printf("picture: %s (%d x %d), %d pixels drawn\n", argv[3], width, height, drawn);
	printf("scale:   1:%d\n", opens100_view_scale(view));
	printf("centre:  %.6f %.6f\n", latitude, longitude);

	/* Moving the view: the position that was at the middle is followed through a zoom about the
	 * middle, which keeps it there, and a move of the chart by (100, 50) pixels. */
	scale = opens100_view_scale(view);
	if (!opens100_view_zoom(view, 2.0, width / 2, height / 2)
		|| !opens100_view_position_to_pixel(view, longitude, latitude, &x, &y))
	{
		return fail(view);
	}
	printf("zoom 2:  1:%d, the centre at pixel %d %d\n", opens100_view_scale(view), x, y);
	if (abs(x - width / 2) > 1 || abs(y - height / 2) > 1 || abs(opens100_view_scale(view) * 2 - scale) > scale / 50)
	{
		fprintf(stderr, "opens100_c_view: the zoom did not keep the centre or halve the scale\n");
		opens100_view_destroy(view);
		return 1;
	}
	if (!opens100_view_pan(view, 100, 50)
		|| !opens100_view_position_to_pixel(view, longitude, latitude, &x, &y))
	{
		return fail(view);
	}
	printf("pan:     the centre at pixel %d %d\n", x, y);
	if (abs(x - (width / 2 + 100)) > 1 || abs(y - (height / 2 + 50)) > 1)
	{
		fprintf(stderr, "opens100_c_view: the move did not take the chart with it\n");
		opens100_view_destroy(view);
		return 1;
	}

	opens100_view_destroy(view);
	return 0;
}
