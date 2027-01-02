// The C API (opens100.h) over a view and its Skia frame. Every function ends what C++ throws
// here: the caller is C, or a language that calls C.
#include "opens100.h"

#include "../GISLibrary/GISLibrary.h"
#include "../GISLibrary/SkiaViewFrame.h"
#include "../GeoMetryLibrary/ENCCommon.h"
#include "../PortrayalCatalogue/ContextParameter.h"

#include <cmath>
#include <cstring>
#include <exception>
#include <filesystem>
#include <new>
#include <string>
#include <vector>

#ifndef OPENS100_VERSION
#define OPENS100_VERSION "0.0.0"
#endif

struct opens100_view
{
	CGISLibraryApp app;
	GISLibrary::SkiaViewFrame frame;
	std::vector<std::filesystem::path> fonts;
	bool fontsChanged = false;
	int width = 0;
	int height = 0;
	std::string error;
	std::string text;
};

namespace
{
	// A path of the API: UTF-8 on every platform.
	std::filesystem::path Path(const char* text)
	{
		const std::string bytes(text);
		return std::filesystem::path(std::u8string(bytes.begin(), bytes.end()));
	}

	int Fail(const opens100_view* view, std::string why)
	{
		// The error text is not part of what a view is to its caller.
		const_cast<opens100_view*>(view)->error = std::move(why);
		return 0;
	}

	// Runs a function of the API: 0 and the reason when it throws.
	template <typename Function>
	int Guarded(const opens100_view* view, Function function)
	{
		if (view == nullptr)
		{
			return 0;
		}
		try
		{
			return function();
		}
		catch (const std::exception& e)
		{
			return Fail(view, e.what());
		}
		catch (...)
		{
			return Fail(view, "an unknown error");
		}
	}

	bool Sized(const opens100_view* view)
	{
		return view->width > 0 && view->height > 0;
	}

	// The view and its scaler do not change what they are asked about, but the functions that
	// answer are not const.
	CGISLibraryApp& App(const opens100_view* view)
	{
		return const_cast<opens100_view*>(view)->app;
	}

	ScreenRect Screen(const opens100_view* view)
	{
		ScreenRect screen{};
		screen.right = view->width;
		screen.bottom = view->height;
		return screen;
	}

	std::string Utf8(const std::filesystem::path& path)
	{
		const std::u8string text = path.u8string();
		return std::string(text.begin(), text.end());
	}

	// A text the API returns: the view's, until its next call.
	const char* Keep(const opens100_view* view, std::string text)
	{
		opens100_view* own = const_cast<opens100_view*>(view);
		own->text = std::move(text);
		return own->text.c_str();
	}

	// The layer at an index, or null.
	Layer* LayerAt(const opens100_view* view, int index)
	{
		LayerManager* layers = App(view).GetLayerManager();
		return index >= 0 && index < layers->LayerCount() ? layers->GetLayer(index) : nullptr;
	}

	// A box of the world as the range of longitudes and latitudes that holds it.
	bool Degrees(MBR range, double* west, double* south, double* east, double* north)
	{
		if (!(range.xmin <= range.xmax) || !(range.ymin <= range.ymax))
		{
			return false;
		}
		inverseProjection(range);
		if (!std::isfinite(range.xmin) || !std::isfinite(range.ymin) || !std::isfinite(range.xmax) || !std::isfinite(range.ymax))
		{
			return false;
		}
		if (west != nullptr) *west = range.xmin;
		if (south != nullptr) *south = range.ymin;
		if (east != nullptr) *east = range.xmax;
		if (north != nullptr) *north = range.ymax;
		return true;
	}

	// The context of a product's portrayal catalogue, or null without that catalogue.
	Portrayal::Context* ContextOf(const opens100_view* view, const char* product)
	{
		if (product == nullptr)
		{
			return nullptr;
		}
		PortrayalCatalogue* catalogue = App(view).GetCatalogManager()->getPC(std::string(product));
		return catalogue != nullptr ? catalogue->GetContext() : nullptr;
	}
}

extern "C" {

const char* opens100_version(void)
{
	return OPENS100_VERSION;
}

opens100_view* opens100_view_create(void)
{
	try
	{
		return new opens100_view();
	}
	catch (...)
	{
		return nullptr;
	}
}

void opens100_view_destroy(opens100_view* view)
{
	try
	{
		delete view;
	}
	catch (...)
	{
	}
}

const char* opens100_view_last_error(const opens100_view* view)
{
	return view != nullptr ? view->error.c_str() : "no view";
}

int opens100_view_add_catalogues(opens100_view* view, const char* feature_catalogue, const char* portrayal_catalogue)
{
	return Guarded(view, [&] {
		if (feature_catalogue == nullptr || portrayal_catalogue == nullptr)
		{
			return Fail(view, "no catalogue file");
		}
		if (!view->app.GetCatalogManager()->addFC(Path(feature_catalogue).wstring()))
		{
			return Fail(view, std::string("cannot read the feature catalogue ") + feature_catalogue);
		}
		if (!view->app.GetCatalogManager()->addPC(Path(portrayal_catalogue).wstring()))
		{
			return Fail(view, std::string("cannot read the portrayal catalogue ") + portrayal_catalogue);
		}
		return 1;
	});
}

int opens100_view_add_font(opens100_view* view, const char* font_file)
{
	return Guarded(view, [&] {
		if (font_file == nullptr)
		{
			return Fail(view, "no font file");
		}
		const std::filesystem::path path = Path(font_file);
		std::error_code ignored;
		if (!std::filesystem::is_regular_file(path, ignored))
		{
			return Fail(view, std::string("cannot read the font ") + font_file);
		}
		view->fonts.push_back(path);
		view->fontsChanged = true;
		return 1;
	});
}

int opens100_view_set_size(opens100_view* view, int width, int height)
{
	return Guarded(view, [&] {
		if (width <= 0 || height <= 0)
		{
			return Fail(view, "the size of a view is at least one pixel each way");
		}
		view->width = width;
		view->height = height;
		ScreenRect screen{};
		screen.right = width;
		screen.bottom = height;
		view->app.SetScreen(screen);
		return 1;
	});
}

int opens100_view_add_background(opens100_view* view, const char* shapefile)
{
	return Guarded(view, [&] {
		if (shapefile == nullptr || !view->app.AddBackgroundLayer(Path(shapefile).wstring()))
		{
			return Fail(view, std::string("cannot read the background ") + (shapefile != nullptr ? shapefile : ""));
		}
		return 1;
	});
}

int opens100_view_add_layer(opens100_view* view, const char* dataset)
{
	return Guarded(view, [&] {
		if (dataset == nullptr || !view->app.AddLayer(Path(dataset).wstring()))
		{
			return Fail(view, std::string("cannot open the dataset ") + (dataset != nullptr ? dataset : ""));
		}
		return 1;
	});
}

int opens100_view_layer_count(const opens100_view* view)
{
	if (view == nullptr)
	{
		return 0;
	}
	try
	{
		return App(view).GetLayerManager()->LayerCount();
	}
	catch (...)
	{
		return 0;
	}
}

int opens100_view_fit(opens100_view* view)
{
	return Guarded(view, [&] {
		if (!Sized(view))
		{
			return Fail(view, "the view has no size");
		}
		ScreenRect screen{};
		screen.right = view->width;
		screen.bottom = view->height;
		// The map range the layers left is given the shape of the view.
		view->app.ReMBR();
		const MBR* all = view->app.GetMBR();
		view->app.SetMap(all->xmin, all->ymin, all->xmax, all->ymax);
		view->app.SetViewMBR(screen);
		return 1;
	});
}

int opens100_view_set_center(opens100_view* view, double longitude, double latitude)
{
	return Guarded(view, [&] {
		if (!Sized(view))
		{
			return Fail(view, "the view has no size");
		}
		if (!(std::fabs(latitude) <= 90.0) || !(std::fabs(longitude) <= 180.0))
		{
			return Fail(view, "a position is within 90 degrees of latitude and 180 of longitude");
		}
		const int scale = view->app.GetCurrentScale();
		double x = longitude, y = latitude;
		projection(x, y);
		view->app.MoveMap(view->width / 2, view->height / 2, x, y);
		// The scale is true where the view is: set again at the centre it was moved to.
		view->app.SetScale(scale);
		return 1;
	});
}

int opens100_view_scale(const opens100_view* view)
{
	if (view == nullptr)
	{
		return 0;
	}
	try
	{
		return App(view).GetCurrentScale();
	}
	catch (...)
	{
		return 0;
	}
}

int opens100_view_set_scale(opens100_view* view, int scale)
{
	return Guarded(view, [&] {
		if (!Sized(view))
		{
			return Fail(view, "the view has no size");
		}
		if (scale <= 0)
		{
			return Fail(view, "a scale is greater than zero");
		}
		view->app.SetScale(scale);
		return 1;
	});
}

int opens100_view_pan(opens100_view* view, int dx, int dy)
{
	return Guarded(view, [&] {
		if (!Sized(view))
		{
			return Fail(view, "the view has no size");
		}
		// The position at the middle goes to the pixel that far from it.
		double x = 0, y = 0;
		view->app.DeviceToWorld(view->width / 2, view->height / 2, &x, &y);
		view->app.MoveMap(view->width / 2 + dx, view->height / 2 + dy, x, y);
		view->app.UpdateScale();
		return 1;
	});
}

int opens100_view_zoom(opens100_view* view, double factor, int x, int y)
{
	return Guarded(view, [&] {
		if (!Sized(view))
		{
			return Fail(view, "the view has no size");
		}
		if (!(factor > 0.0) || !std::isfinite(factor))
		{
			return Fail(view, "a zoom factor is greater than zero");
		}
		const double scale = std::round(view->app.GetCurrentScale() / factor);
		if (!(scale >= 1.0) || scale > 2000000000.0)
		{
			return Fail(view, "the view cannot be zoomed that far");
		}
		double mx = 0, my = 0;
		view->app.DeviceToWorld(x, y, &mx, &my);
		view->app.SetScale(static_cast<int>(scale));
		// The position under the pixel stays under it.
		view->app.MoveMap(x, y, mx, my);
		view->app.UpdateScale();
		return 1;
	});
}

int opens100_view_pixel_to_position(const opens100_view* view, int x, int y, double* longitude, double* latitude)
{
	return Guarded(view, [&] {
		if (!Sized(view))
		{
			return Fail(view, "the view has no size");
		}
		double mx = 0, my = 0;
		App(view).DeviceToWorld(x, y, &mx, &my);
		inverseProjection(mx, my);
		if (!std::isfinite(mx) || !std::isfinite(my))
		{
			return Fail(view, "the pixel is not on the chart");
		}
		if (longitude != nullptr)
		{
			*longitude = mx;
		}
		if (latitude != nullptr)
		{
			*latitude = my;
		}
		return 1;
	});
}

int opens100_view_position_to_pixel(const opens100_view* view, double longitude, double latitude, int* x, int* y)
{
	return Guarded(view, [&] {
		if (!Sized(view))
		{
			return Fail(view, "the view has no size");
		}
		if (!(std::fabs(latitude) <= 90.0) || !(std::fabs(longitude) <= 180.0))
		{
			return Fail(view, "a position is within 90 degrees of latitude and 180 of longitude");
		}
		double mx = longitude, my = latitude;
		projection(mx, my);
		long sx = 0, sy = 0;
		App(view).WorldToDevice(mx, my, &sx, &sy);
		if (x != nullptr)
		{
			*x = static_cast<int>(sx);
		}
		if (y != nullptr)
		{
			*y = static_cast<int>(sy);
		}
		return 1;
	});
}

int opens100_view_draw(opens100_view* view)
{
	return Guarded(view, [&] {
		if (!Sized(view))
		{
			return Fail(view, "the view has no size");
		}
		if (view->fontsChanged)
		{
			view->frame.SetFontFiles(view->fonts);
			view->fontsChanged = false;
		}
		view->frame.Draw(view->app);
		return 1;
	});
}

const uint8_t* opens100_view_pixels(const opens100_view* view, int* width, int* height, size_t* row_bytes)
{
	GISLibrary::FramePixels pixels;
	if (view != nullptr)
	{
		try
		{
			pixels = view->frame.Pixels();
		}
		catch (...)
		{
			pixels = GISLibrary::FramePixels();
		}
	}
	if (width != nullptr)
	{
		*width = pixels.data != nullptr ? pixels.width : 0;
	}
	if (height != nullptr)
	{
		*height = pixels.data != nullptr ? pixels.height : 0;
	}
	if (row_bytes != nullptr)
	{
		*row_bytes = pixels.data != nullptr ? pixels.rowBytes : 0;
	}
	return pixels.data;
}

int opens100_view_write_png(const opens100_view* view, const char* png_file)
{
	return Guarded(view, [&] {
		if (png_file == nullptr)
		{
			return Fail(view, "no picture file");
		}
		if (!view->frame.WritePng(Path(png_file), GISLibrary::ColorF{ 1.0f, 1.0f, 1.0f, 1.0f }))
		{
			return Fail(view, std::string("cannot write the picture ") + png_file);
		}
		return 1;
	});
}

int opens100_view_copy_pixels(const opens100_view* view, uint8_t* pixels, int width, int height, size_t row_bytes)
{
	return Guarded(view, [&] {
		const GISLibrary::FramePixels drawn = view->frame.Pixels();
		if (drawn.data == nullptr)
		{
			return Fail(view, "nothing was drawn");
		}
		if (pixels == nullptr || width < drawn.width || height < drawn.height || row_bytes < static_cast<size_t>(drawn.width) * 4)
		{
			return Fail(view, "the buffer is smaller than the picture");
		}
		for (int row = 0; row < drawn.height; row++)
		{
			std::memcpy(pixels + static_cast<size_t>(row) * row_bytes, drawn.data + static_cast<size_t>(row) * drawn.rowBytes,
				static_cast<size_t>(drawn.width) * 4);
		}
		return 1;
	});
}

int opens100_view_rotation(const opens100_view* view)
{
	if (view == nullptr)
	{
		return 0;
	}
	try
	{
		return App(view).GetScaler()->GetRotationDegree();
	}
	catch (...)
	{
		return 0;
	}
}

int opens100_view_set_rotation(opens100_view* view, int degrees)
{
	return Guarded(view, [&] {
		view->app.GetScaler()->SetRotationDegree(degrees);
		return 1;
	});
}

int opens100_view_extent(const opens100_view* view, double* west, double* south, double* east, double* north)
{
	return Guarded(view, [&] {
		if (!Sized(view))
		{
			return Fail(view, "the view has no size");
		}
		MBR range;
		App(view).GetMap(&range);
		return Degrees(range, west, south, east, north) ? 1 : Fail(view, "the view shows nothing of the chart");
	});
}

int opens100_view_fit_extent(opens100_view* view, double west, double south, double east, double north)
{
	return Guarded(view, [&] {
		if (!Sized(view))
		{
			return Fail(view, "the view has no size");
		}
		if (!(std::fabs(south) <= 90.0) || !(std::fabs(north) <= 90.0) || !(std::fabs(west) <= 180.0) || !(std::fabs(east) <= 180.0)
			|| !(south < north) || west == east)
		{
			return Fail(view, "a range is west, south, east, north in degrees, south below north");
		}
		// The box of the world that holds the range, which is not its corners in every projection.
		MBR range(west, south, east, north);
		projection(range);
		view->app.SetMap(range.xmin, range.ymin, range.xmax, range.ymax);
		view->app.SetViewMBR(Screen(view));
		return 1;
	});
}

int opens100_view_remove_layer(opens100_view* view, int index)
{
	return Guarded(view, [&] {
		if (LayerAt(view, index) == nullptr)
		{
			return Fail(view, "no such layer");
		}
		view->app.DeleteLayer(index);
		view->app.ReMBR();
		return 1;
	});
}

int opens100_view_layer_visible(const opens100_view* view, int index)
{
	if (view == nullptr)
	{
		return 0;
	}
	try
	{
		Layer* layer = LayerAt(view, index);
		return layer != nullptr && layer->IsOn() ? 1 : 0;
	}
	catch (...)
	{
		return 0;
	}
}

int opens100_view_set_layer_visible(opens100_view* view, int index, int visible)
{
	return Guarded(view, [&] {
		Layer* layer = LayerAt(view, index);
		if (layer == nullptr)
		{
			return Fail(view, "no such layer");
		}
		if (visible != 0)
		{
			layer->LayerOn();
		}
		else
		{
			layer->LayerOff();
		}
		return 1;
	});
}

const char* opens100_view_layer_path(const opens100_view* view, int index)
{
	if (view == nullptr)
	{
		return nullptr;
	}
	try
	{
		Layer* layer = LayerAt(view, index);
		if (layer == nullptr)
		{
			return nullptr;
		}
		return Keep(view, Utf8(std::filesystem::path(layer->GetLayerPath())));
	}
	catch (...)
	{
		return nullptr;
	}
}

int opens100_view_layer_extent(const opens100_view* view, int index, double* west, double* south, double* east, double* north)
{
	return Guarded(view, [&] {
		Layer* layer = LayerAt(view, index);
		if (layer == nullptr)
		{
			return Fail(view, "no such layer");
		}
		return Degrees(layer->GetMBR(), west, south, east, north) ? 1 : Fail(view, "the layer has no range");
	});
}

int opens100_view_fit_layer(opens100_view* view, int index)
{
	return Guarded(view, [&] {
		if (!Sized(view))
		{
			return Fail(view, "the view has no size");
		}
		Layer* layer = LayerAt(view, index);
		if (layer == nullptr)
		{
			return Fail(view, "no such layer");
		}
		const MBR range = layer->GetMBR();
		if (!(range.xmin < range.xmax) || !(range.ymin < range.ymax))
		{
			return Fail(view, "the layer has no range");
		}
		view->app.SetMap(range.xmin, range.ymin, range.xmax, range.ymax);
		view->app.SetViewMBR(Screen(view));
		return 1;
	});
}

int opens100_view_palette(const opens100_view*)
{
	return static_cast<int>(ENCCommon::m_eColorTable);
}

int opens100_view_set_palette(opens100_view* view, int palette)
{
	return Guarded(view, [&] {
		if (palette < OPENS100_PALETTE_DAY || palette > OPENS100_PALETTE_NIGHT)
		{
			return Fail(view, "a palette is one of OPENS100_PALETTE_*");
		}
		ENCCommon::m_eColorTable = static_cast<GeoMetryLibrary::ColorTable>(palette);
		view->app.GetLayerManager()->ChangeS100ColorPalette(ENCCommon::m_eColorTable);
		return 1;
	});
}

int opens100_view_display_mode(const opens100_view*)
{
	return static_cast<int>(ENCCommon::DISPLAY_MODE);
}

int opens100_view_set_display_mode(opens100_view* view, int mode)
{
	return Guarded(view, [&] {
		if (mode < OPENS100_DISPLAY_BASE || mode > OPENS100_DISPLAY_ALL)
		{
			return Fail(view, "a display mode is one of OPENS100_DISPLAY_*");
		}
		ENCCommon::DISPLAY_MODE = static_cast<GeoMetryLibrary::DisplayModeTable>(mode);
		return 1;
	});
}

int opens100_view_text_visible(const opens100_view*)
{
	return ENCCommon::TEXTOUT ? 1 : 0;
}

int opens100_view_set_text_visible(opens100_view* view, int visible)
{
	return Guarded(view, [&] {
		ENCCommon::TEXTOUT = visible != 0;
		return 1;
	});
}

int opens100_view_scale_minimum_applied(const opens100_view*)
{
	return ENCCommon::APPLY_SCALE_MIN ? 1 : 0;
}

int opens100_view_set_scale_minimum_applied(opens100_view* view, int applied)
{
	return Guarded(view, [&] {
		ENCCommon::APPLY_SCALE_MIN = applied != 0;
		return 1;
	});
}

double opens100_view_symbol_scale(const opens100_view*)
{
	return ENCCommon::DISPLAY_SYMBOL_SCALE;
}

int opens100_view_set_symbol_scale(opens100_view* view, double scale)
{
	return Guarded(view, [&] {
		if (!(scale > 0.0) || !std::isfinite(scale))
		{
			return Fail(view, "a symbol scale is greater than zero");
		}
		ENCCommon::DISPLAY_SYMBOL_SCALE = static_cast<float>(scale);
		return 1;
	});
}

double opens100_view_pixels_per_cm(const opens100_view*)
{
	return GetDotsPerCM();
}

int opens100_view_set_pixels_per_cm(opens100_view* view, double pixels_per_cm)
{
	return Guarded(view, [&] {
		if (!(pixels_per_cm > 0.0) || !std::isfinite(pixels_per_cm))
		{
			return Fail(view, "the pixels in a centimetre are more than zero");
		}
		SetDotsPerCM(pixels_per_cm);
		return 1;
	});
}

int opens100_view_context_parameter_count(const opens100_view* view, const char* product)
{
	if (view == nullptr)
	{
		return 0;
	}
	try
	{
		Portrayal::Context* context = ContextOf(view, product);
		return context != nullptr ? context->GetCountOfParameter() : 0;
	}
	catch (...)
	{
		return 0;
	}
}

const char* opens100_view_context_parameter_name(const opens100_view* view, const char* product, int index)
{
	if (view == nullptr)
	{
		return nullptr;
	}
	try
	{
		Portrayal::Context* context = ContextOf(view, product);
		if (context == nullptr || index < 0 || index >= context->GetCountOfParameter())
		{
			return nullptr;
		}
		Portrayal::ContextParameter* parameter = context->GetContextParameter(index);
		return parameter != nullptr ? Keep(view, parameter->GetId()) : nullptr;
	}
	catch (...)
	{
		return nullptr;
	}
}

const char* opens100_view_context_parameter(const opens100_view* view, const char* product, const char* name)
{
	if (view == nullptr || name == nullptr)
	{
		return nullptr;
	}
	try
	{
		Portrayal::Context* context = ContextOf(view, product);
		Portrayal::ContextParameter* parameter = context != nullptr ? context->GetContextParameter(std::string(name)) : nullptr;
		return parameter != nullptr ? Keep(view, parameter->getValue()) : nullptr;
	}
	catch (...)
	{
		return nullptr;
	}
}

int opens100_view_set_context_parameter(opens100_view* view, const char* product, const char* name, const char* value)
{
	return Guarded(view, [&] {
		if (name == nullptr || value == nullptr)
		{
			return Fail(view, "no parameter name or value");
		}
		Portrayal::Context* context = ContextOf(view, product);
		if (context == nullptr)
		{
			return Fail(view, std::string("no portrayal catalogue of the product ") + (product != nullptr ? product : ""));
		}
		Portrayal::ContextParameter* parameter = context->GetContextParameter(std::string(name));
		if (parameter == nullptr)
		{
			return Fail(view, std::string("the portrayal catalogue has no context parameter ") + name);
		}
		parameter->setValue(std::string(value));
		return 1;
	});
}

int opens100_view_rebuild(opens100_view* view)
{
	return Guarded(view, [&] {
		view->app.S101RebuildPortrayal();
		return 1;
	});
}

}
