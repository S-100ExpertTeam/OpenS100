// The C API (opens100.h) over a view and its Skia frame. Every function ends what C++ throws
// here: the caller is C, or a language that calls C.
#include "opens100.h"

#include "../GISLibrary/CoverageDataset.h"
#include "../GISLibrary/DatasetSummary.h"
#include "../GISLibrary/FeatureHighlight.h"
#include "../GISLibrary/FeaturePick.h"
#include "../GISLibrary/GF_FeatureType.h"
#include "../GISLibrary/GF_InformationType.h"
#include "../GISLibrary/GISLibrary.h"
#include "../GISLibrary/LayerContainer.h"
#include "../GISLibrary/S100Layer.h"
#include "../GISLibrary/S100SpatialObject.h"
#include "../GISLibrary/SkiaViewFrame.h"
#include "../Coverage/CoverageTime.h"
#include "../FeatureCatalog/ComplexAttribute.h"
#include "../FeatureCatalog/FeatureType.h"
#include "../FeatureCatalog/InformationType.h"
#include "../FeatureCatalog/ListedValue.h"
#include "../FeatureCatalog/SimpleAttribute.h"
#include "../GeoMetryLibrary/ENCCommon.h"
#include "../LatLonUtility/Geodesy.h"
#include "../PortrayalCatalogue/ContextParameter.h"

#include <pugixml.hpp>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <new>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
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
	int errorCode = OPENS100_ERROR_NONE;
	std::string text;
	// The feature marked: its layer (the identifier the layer manager gave it, which is not used
	// again), its dataset and its identifier. Looked up when drawn, as the layer may be gone.
	int markedLayer = -1;
	std::string markedDataset;
	std::string markedFeature;
};

namespace
{
	// A path of the API: UTF-8 on every platform.
	std::filesystem::path Path(const char* text)
	{
		const std::string bytes(text);
		return std::filesystem::path(std::u8string(bytes.begin(), bytes.end()));
	}

	int Fail(const opens100_view* view, std::string why, int code = OPENS100_ERROR_FAILED)
	{
		// The error is not part of what a view is to its caller.
		opens100_view* own = const_cast<opens100_view*>(view);
		own->error = std::move(why);
		own->errorCode = code;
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
		// The right and bottom of the scaler are the last pixels, not the ones after them.
		screen.right = view->width - 1;
		screen.bottom = view->height - 1;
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

	// ---- JSON ----

	std::string Quoted(std::string_view text)
	{
		std::string out = "\"";
		for (const char c : text)
		{
			switch (c)
			{
			case '"': out += "\\\""; break;
			case '\\': out += "\\\\"; break;
			case '\n': out += "\\n"; break;
			case '\r': out += "\\r"; break;
			case '\t': out += "\\t"; break;
			default:
				if (static_cast<unsigned char>(c) < 0x20)
				{
					char escaped[8];
					std::snprintf(escaped, sizeof escaped, "\\u%04x", static_cast<unsigned>(static_cast<unsigned char>(c)));
					out += escaped;
				}
				else
				{
					out += c;
				}
			}
		}
		return out + "\"";
	}

	std::string Quoted(const std::wstring& text)
	{
		return Quoted(std::string_view(pugi::as_utf8(text)));
	}

	// A number with a point whatever the locale of the process is; null where JSON has none.
	std::string Number(double value)
	{
		if (!std::isfinite(value))
		{
			return "null";
		}
		char digits[32];
		const auto end = std::to_chars(digits, digits + sizeof digits, value);
		return std::string(digits, end.ptr);
	}

	void Append(std::string& list, const std::string& item)
	{
		if (list.size() > 1)
		{
			list += ',';
		}
		list += item;
	}

	// ---- datasets and features ----

	S100SpatialObject* VectorOf(Layer* layer)
	{
		return layer != nullptr && layer->IsS100Layer() && layer->GetFileType() == S100_FileType::FILE_S_100_VECTOR
			? static_cast<S100Layer*>(layer)->GetS100SpatialObject() : nullptr;
	}

	// The vector datasets of a layer: its own, or those of the layers it draws (an exchange set).
	std::vector<S100SpatialObject*> DatasetsOf(Layer* layer)
	{
		std::vector<S100SpatialObject*> datasets;
		if (S100SpatialObject* own = VectorOf(layer))
		{
			datasets.push_back(own);
		}
		else if (layer != nullptr && !layer->IsS100Layer())
		{
			auto* container = dynamic_cast<GISLibrary::LayerContainer*>(layer->m_spatialObject);
			if (LayerManager* inner = container != nullptr ? container->GetInnerLayers() : nullptr)
			{
				for (Layer* each : inner->layers)
				{
					if (S100SpatialObject* dataset = VectorOf(each))
					{
						datasets.push_back(dataset);
					}
				}
			}
		}
		return datasets;
	}

	std::string FileOf(const S100SpatialObject& dataset)
	{
		return Utf8(std::filesystem::path(dataset.GetFilePath()));
	}

	// The dataset of a layer with that file; with no file named, the only one there is.
	S100SpatialObject* DatasetAt(Layer* layer, const char* file)
	{
		const std::vector<S100SpatialObject*> datasets = DatasetsOf(layer);
		if (file == nullptr || *file == '\0')
		{
			return datasets.size() == 1 ? datasets.front() : nullptr;
		}
		for (S100SpatialObject* dataset : datasets)
		{
			if (FileOf(*dataset) == file)
			{
				return dataset;
			}
		}
		return nullptr;
	}

	// Null for an identifier the dataset does not have. That of an ISO 8211 cell is a number, and
	// other text throws when it is read as one.
	GF::FeatureType* FeatureIn(S100SpatialObject* dataset, const std::string& id)
	{
		try
		{
			return dataset != nullptr ? dataset->GetFeatureType(id) : nullptr;
		}
		catch (const std::logic_error&)
		{
			return nullptr;
		}
	}

	GF::InformationType* InformationIn(S100SpatialObject* dataset, const std::string& id)
	{
		try
		{
			return dataset != nullptr ? dataset->GetInformationType(id) : nullptr;
		}
		catch (const std::logic_error&)
		{
			return nullptr;
		}
	}

	std::string TypeName(S100SpatialObject& dataset, const std::string& code, bool information)
	{
		if (FeatureCatalogue* catalogue = dataset.GetFC())
		{
			if (information)
			{
				if (auto* type = catalogue->GetInformationType(code))
				{
					return type->GetName();
				}
			}
			else if (auto* type = catalogue->GetFeatureType(code))
			{
				return type->GetName();
			}
		}
		return code;
	}

	std::string FeatureJson(int layer, S100SpatialObject& dataset, const GISLibrary::PickedFeature& feature)
	{
		const std::string code = pugi::as_utf8(feature.code);
		return "{\"layer\":" + std::to_string(layer) + ",\"dataset\":" + Quoted(FileOf(dataset))
			+ ",\"product\":" + Quoted("S-" + std::to_string(dataset.GetProductNumber()))
			+ ",\"id\":" + Quoted(feature.id) + ",\"code\":" + Quoted(code) + ",\"name\":" + Quoted(TypeName(dataset, code, false))
			+ ",\"geometry\":" + Quoted(std::wstring(GISLibrary::GeometryTypeName(feature.geometry)))
			+ ",\"longitude\":" + Number(feature.lon) + ",\"latitude\":" + Number(feature.lat)
			+ ",\"associations\":" + std::to_string(feature.relations) + "}";
	}

	// The attributes of a feature, an information type or a complex attribute, and all below them.
	std::string AttributesJson(FeatureCatalogue* catalogue, const std::vector<GF::ThematicAttributeType*>& attributes)
	{
		std::string list = "[";
		for (GF::ThematicAttributeType* attribute : attributes)
		{
			if (attribute == nullptr)
			{
				continue;
			}
			const std::string code = attribute->GetCode();
			if (auto* complex = dynamic_cast<GF::ComplexAttributeType*>(attribute))
			{
				auto* type = catalogue != nullptr ? catalogue->GetComplexAttribute(code) : nullptr;
				Append(list, "{\"code\":" + Quoted(code) + ",\"name\":" + Quoted(type != nullptr ? type->GetName() : code)
					+ ",\"attributes\":" + AttributesJson(catalogue, complex->carries) + "}");
				continue;
			}
			auto* type = catalogue != nullptr ? catalogue->GetSimpleAttribute(code) : nullptr;
			const std::string value = attribute->GetValue();
			std::string item = "{\"code\":" + Quoted(code) + ",\"name\":" + Quoted(type != nullptr ? type->GetName() : code)
				+ ",\"value\":" + Quoted(value);
			if (type != nullptr && !type->GetListedValuePointer().empty())
			{
				int number = 0;
				const auto read = std::from_chars(value.data(), value.data() + value.size(), number);
				ListedValue* listed = read.ec == std::errc() && read.ptr == value.data() + value.size() ? type->GetListedValue(number) : nullptr;
				if (listed != nullptr)
				{
					item += ",\"label\":" + Quoted(listed->GetLabel());
				}
			}
			Append(list, item + "}");
		}
		return list + "]";
	}

	bool HasText(const std::vector<GF::ThematicAttributeType*>& attributes, const std::string& text)
	{
		return std::any_of(attributes.begin(), attributes.end(), [&](GF::ThematicAttributeType* attribute) {
			if (attribute == nullptr)
			{
				return false;
			}
			if (auto* complex = dynamic_cast<GF::ComplexAttributeType*>(attribute))
			{
				return HasText(complex->carries, text);
			}
			return attribute->GetValue().find(text) != std::string::npos;
		});
	}

	std::string AssociationJson(S100SpatialObject& dataset, const std::string& id, const std::string& association, const std::string& role, bool information)
	{
		const std::string code = pugi::as_utf8(information ? dataset.GetInformationTypeCodeByID(id) : dataset.GetFeatureTypeCodeByID(id));
		return "{\"id\":" + Quoted(id) + ",\"association\":" + Quoted(association) + ",\"role\":" + Quoted(role)
			+ ",\"code\":" + Quoted(code) + ",\"name\":" + Quoted(TypeName(dataset, code, information)) + "}";
	}

	// The marked feature, or null when there is none any more.
	GF::FeatureType* Marked(const opens100_view* view)
	{
		if (view->markedFeature.empty())
		{
			return nullptr;
		}
		for (Layer* layer : App(view).GetLayerManager()->layers)
		{
			if (layer->GetID() == view->markedLayer && layer->IsOn())
			{
				return FeatureIn(DatasetAt(layer, view->markedDataset.c_str()), view->markedFeature);
			}
		}
		return nullptr;
	}

	// Draws the view on the screen the scaler has now, and the marked feature over it.
	int DrawNow(opens100_view* view)
	{
		if (!Sized(view))
		{
			return Fail(view, "the view has no size");
		}
		if (view->fontsChanged)
		{
			view->frame.SetFontFiles(view->fonts);
			view->fontsChanged = false;
		}
		if (!view->frame.Draw(view->app, [view](GISLibrary::SkiaViewFrame& frame) {
				GF::FeatureType* marked = Marked(view);
				if (marked == nullptr || marked->IsNoGeometry() || marked->GetGeometry() == nullptr || !frame.Begin(*view->app.GetScaler()))
				{
					return;
				}
				if (auto* renderer = frame.Renderer(nullptr))
				{
					GISLibrary::DrawFeatureHighlight(*renderer, *view->app.GetScaler(), marked->GetGeometry(), 0.0f, 0.0f);
				}
				frame.End();
			}))
		{
			return Fail(view, "the draw was cancelled", OPENS100_ERROR_CANCELLED);
		}
		return 1;
	}

	// ---- times ----

	std::string TimeText(s100::coverage::TimePoint time)
	{
		using namespace std::chrono;
		const auto day = floor<days>(time);
		const year_month_day date{ day };
		const hh_mm_ss clock{ floor<seconds>(time - day) };
		char text[40];
		std::snprintf(text, sizeof text, "%04d-%02u-%02uT%02d:%02d:%02dZ", static_cast<int>(date.year()), static_cast<unsigned>(date.month()),
			static_cast<unsigned>(date.day()), static_cast<int>(clock.hours().count()), static_cast<int>(clock.minutes().count()),
			static_cast<int>(clock.seconds().count()));
		return text;
	}

	// Runs a function of the API that gives a text: null, and the reason kept, when it cannot.
	template <typename Function>
	const char* Text(const opens100_view* view, Function function)
	{
		const char* text = nullptr;
		Guarded(view, [&] {
			text = function();
			return 1;
		});
		return text;
	}

	const char* NoText(const opens100_view* view, std::string why)
	{
		Fail(view, std::move(why));
		return nullptr;
	}

	// A feature or an information type of the API's three names, as JSON.
	const char* ObjectJson(const opens100_view* view, int layer, const char* file, const char* id, bool information)
	{
		if (id == nullptr)
		{
			return NoText(view, "no identifier");
		}
		S100SpatialObject* dataset = DatasetAt(LayerAt(view, layer), file);
		if (dataset == nullptr)
		{
			return NoText(view, "no such dataset in the layer");
		}
		const std::string key(id);
		GF::FeatureType* feature = information ? nullptr : FeatureIn(dataset, key);
		GF::ObjectType* object = information ? static_cast<GF::ObjectType*>(InformationIn(dataset, key)) : feature;
		if (object == nullptr)
		{
			return NoText(view, "the dataset has nothing with the identifier " + key);
		}
		const std::string code = pugi::as_utf8(information ? dataset->GetInformationTypeCodeByID(key) : dataset->GetFeatureTypeCodeByID(key));
		std::string json = "{\"id\":" + Quoted(key) + ",\"code\":" + Quoted(code) + ",\"name\":" + Quoted(TypeName(*dataset, code, information));
		if (feature != nullptr)
		{
			const bool none = feature->IsNoGeometry() || feature->GetGeometry() == nullptr;
			json += ",\"geometry\":" + (none ? std::string("\"No Geometry\"")
				: Quoted(std::wstring(GISLibrary::GeometryTypeName(feature->GetGeometry()->GetType()))));
		}
		json += ",\"attributes\":" + AttributesJson(dataset->GetFC(), object->attributes);
		std::string features = "[", informations = "[";
		if (feature != nullptr)
		{
			for (int i = 0; i < feature->GetFeatureRelationCount(); i++)
			{
				Append(features, AssociationJson(*dataset, feature->GetAssociatedFeatureID(i), dataset->GetFeatureAssociationCode(feature, i),
					dataset->GetFeatureAssociationRoleCode(feature, i), false));
			}
		}
		for (int i = 0; i < object->GetInformationRelationCount(); i++)
		{
			auto* type = feature == nullptr ? static_cast<GF::InformationType*>(object) : nullptr;
			Append(informations, AssociationJson(*dataset, object->GetAssociatedInformationID(i),
				feature != nullptr ? dataset->GetInformationAssociationCode(feature, i) : dataset->GetInformationAssociationCode(type, i),
				feature != nullptr ? dataset->GetInformationAssociationRoleCode(feature, i) : dataset->GetInformationAssociationRoleCode(type, i), true));
		}
		return Keep(view, json + ",\"features\":" + features + "],\"informations\":" + informations + "]}");
	}
}

extern "C" {

const char* opens100_version(void)
{
	return OPENS100_VERSION;
}

int opens100_measure(double from_longitude, double from_latitude, double to_longitude, double to_latitude,
	double* rhumb_distance, double* rhumb_bearing, double* geodesic_distance, double* geodesic_bearing)
{
	try
	{
		if (!(std::fabs(from_latitude) <= 90.0) || !(std::fabs(to_latitude) <= 90.0) || !std::isfinite(from_longitude) || !std::isfinite(to_longitude))
		{
			return 0;
		}
		const s100::geodesy::Position from{ .lat = from_latitude, .lon = from_longitude };
		const s100::geodesy::Position to{ .lat = to_latitude, .lon = to_longitude };
		const s100::geodesy::Course rhumb = s100::geodesy::RhumbInverse(from, to);
		const s100::geodesy::Course geodesic = s100::geodesy::GeodesicInverse(from, to);
		if (rhumb_distance != nullptr) *rhumb_distance = rhumb.distance;
		if (rhumb_bearing != nullptr) *rhumb_bearing = rhumb.bearing;
		if (geodesic_distance != nullptr) *geodesic_distance = geodesic.distance;
		if (geodesic_bearing != nullptr) *geodesic_bearing = geodesic.bearing;
		return 1;
	}
	catch (...)
	{
		return 0;
	}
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

int opens100_view_last_error_code(const opens100_view* view)
{
	return view != nullptr ? view->errorCode : OPENS100_ERROR_FAILED;
}

int opens100_view_add_catalogue_folder(opens100_view* view, const char* folder)
{
	return Guarded(view, [&] {
		if (folder == nullptr)
		{
			return Fail(view, "no folder");
		}
		// In the order of their names, which is the same on every system.
		const auto entries = [](const std::filesystem::path& in) {
			std::vector<std::filesystem::path> paths;
			std::error_code ignored;
			for (const auto& entry : std::filesystem::directory_iterator(in, ignored))
			{
				paths.push_back(entry.path());
			}
			std::sort(paths.begin(), paths.end());
			return paths;
		};
		CatalogManager* catalogues = view->app.GetCatalogManager();
		const std::filesystem::path root = Path(folder);
		int read = 0;
		for (const auto& file : entries(root / "FC"))
		{
			const std::string extension = Utf8(file.extension());
			if ((extension == ".xml" || extension == ".XML") && catalogues->addFC(file.wstring()) != nullptr)
			{
				read++;
			}
		}
		for (const auto& product : entries(root / "PC"))
		{
			const std::filesystem::path file = product / "portrayal_catalogue.xml";
			std::error_code ignored;
			if (std::filesystem::is_regular_file(file, ignored) && catalogues->addPC(file.wstring()) != nullptr)
			{
				read++;
			}
		}
		return read > 0 ? read : Fail(view, std::string("no catalogue in the folder ") + folder);
	});
}

const char* opens100_view_catalogues(const opens100_view* view)
{
	return Text(view, [&] {
		std::string list = "[";
		const auto add = [&list](const char* kind, const std::string& product, const std::string& version, const std::string& name) {
			Append(list, std::string("{\"kind\":\"") + kind + "\",\"product\":" + Quoted(product) + ",\"version\":" + Quoted(version)
				+ ",\"name\":" + Quoted(name) + "}");
		};
		for (FeatureCatalogue* catalogue : App(view).GetCatalogManager()->FCs)
		{
			add("feature", catalogue->getProductId(), catalogue->GetVersionNumber(), catalogue->GetName());
		}
		for (PortrayalCatalogue* catalogue : App(view).GetCatalogManager()->PCs)
		{
			add("portrayal", catalogue->getProduct(), catalogue->GetVersion(), catalogue->getProduct());
		}
		return Keep(view, list + "]");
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
		if (width < 2 || height < 2)
		{
			return Fail(view, "the size of a view is at least two pixels each way");
		}
		const bool resized = Sized(view);
		const int scale = view->app.GetCurrentScale();
		view->width = width;
		view->height = height;
		view->app.SetScreen(Screen(view));
		if (resized && scale > 0)
		{
			view->app.SetScale(scale);
		}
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
		if (dataset == nullptr)
		{
			return Fail(view, "no dataset file");
		}
		const std::wstring path = Path(dataset).wstring();
		if (!view->app.AddLayer(path))
		{
			const S100_FileType type = LayerManager::CheckFileType(path);
			if (type == S100_FileType::FILE_S_100_VECTOR || type == S100_FileType::FILE_S_100_GRID_H5)
			{
				const int product = view->app.GetLayerManager()->pathToProductNumber(path);
				CatalogManager* catalogues = view->app.GetCatalogManager();
				if (product > 0 && (catalogues->getFC(product) == nullptr || catalogues->getPC(product) == nullptr))
				{
					return Fail(view, "no catalogue of the product S-" + std::to_string(product) + " for the dataset " + dataset,
						OPENS100_ERROR_NO_CATALOGUE);
				}
			}
			return Fail(view, std::string("cannot open the dataset ") + dataset);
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
		const ScreenRect screen = Screen(view);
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
		return DrawNow(view);
	});
}

int opens100_view_draw_with_margin(opens100_view* view, int margin)
{
	return Guarded(view, [&] {
		if (!Sized(view))
		{
			return Fail(view, "the view has no size");
		}
		if (margin < 0 || margin > 8192)
		{
			return Fail(view, "a margin is 0 to 8192 pixels");
		}
		// A larger screen over a larger map range, a pixel of the same size on the ground and the
		// same centre, and the view put back as it was whatever the draw does.
		struct Restore
		{
			opens100_view* view;
			MBR range;
			~Restore()
			{
				view->app.SetScreen(Screen(view));
				view->app.SetMap(range);
			}
		};
		MBR range;
		view->app.GetMap(&range);
		const Restore restore{ view, range };
		const double pixel = std::max((range.xmax - range.xmin) / (view->width - 1), (range.ymax - range.ymin) / (view->height - 1));
		const double x = (range.xmin + range.xmax) / 2, y = (range.ymin + range.ymax) / 2;
		ScreenRect screen = Screen(view);
		screen.right += 2 * margin;
		screen.bottom += 2 * margin;
		const double halfWidth = pixel * static_cast<double>(screen.right) / 2, halfHeight = pixel * static_cast<double>(screen.bottom) / 2;
		view->app.SetScreen(screen);
		view->app.SetMap(x - halfWidth, y - halfHeight, x + halfWidth, y + halfHeight);
		return DrawNow(view);
	});
}

void opens100_view_cancel_draw(opens100_view* view)
{
	if (view != nullptr)
	{
		view->frame.CancelDraw();
	}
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

int opens100_view_move_layer(opens100_view* view, int from, int to)
{
	return Guarded(view, [&] {
		if (LayerAt(view, from) == nullptr || LayerAt(view, to) == nullptr)
		{
			return Fail(view, "no such layer");
		}
		auto& layers = view->app.GetLayerManager()->layers;
		const auto moved = std::next(layers.begin(), from);
		// The place is counted with the layer taken out.
		layers.splice(std::next(layers.begin(), to > from ? to + 1 : to), layers, moved);
		return 1;
	});
}

const char* opens100_view_layer_info(const opens100_view* view, int index)
{
	return Text(view, [&]() -> const char* {
		Layer* layer = LayerAt(view, index);
		if (layer == nullptr)
		{
			return NoText(view, "no such layer");
		}
		double west = NAN, south = NAN, east = NAN, north = NAN;
		Degrees(layer->GetMBR(), &west, &south, &east, &north);
		std::string json = "{\"path\":" + Quoted(Utf8(std::filesystem::path(layer->GetLayerPath()))) + ",\"product\":"
			+ (layer->IsS100Layer() ? Quoted("S-" + std::to_string(static_cast<S100Layer*>(layer)->GetProductNumber())) : std::string("null"))
			+ ",\"shown\":" + (layer->IsOn() ? "true" : "false") + ",\"west\":" + Number(west) + ",\"south\":" + Number(south)
			+ ",\"east\":" + Number(east) + ",\"north\":" + Number(north) + ",\"datasets\":";
		std::string datasets = "[";
		for (S100SpatialObject* dataset : DatasetsOf(layer))
		{
			const GISLibrary::DatasetSummary summary = GISLibrary::SummaryOf(*dataset);
			Append(datasets, "{\"file\":" + Quoted(FileOf(*dataset)) + ",\"edition\":" + Quoted(summary.edition)
				+ ",\"update\":" + Quoted(summary.updateNumber) + ",\"issued\":" + Quoted(summary.issueDate)
				+ ",\"features\":" + std::to_string(summary.features) + ",\"informations\":" + std::to_string(summary.informations) + "}");
		}
		return Keep(view, json + datasets + "]}");
	});
}

const char* opens100_view_pick(const opens100_view* view, int x, int y, int tolerance)
{
	return Text(view, [&]() -> const char* {
		if (!Sized(view))
		{
			return NoText(view, "the view has no size");
		}
		const GISLibrary::PickArea area = GISLibrary::pickArea(*App(view).GetScaler(), x, y, std::max(tolerance, 0));
		std::string list = "[";
		for (int index = App(view).GetLayerManager()->LayerCount() - 1; index >= 0; index--)
		{
			Layer* layer = LayerAt(view, index);
			// The values of a grid are not features: opens100_view_grid_values.
			if (layer == nullptr || !layer->IsOn() || (layer->IsS100Layer() && VectorOf(layer) == nullptr))
			{
				continue;
			}
			for (const GISLibrary::PickedDataset& picked : GISLibrary::PickFeatures(layer, area))
			{
				for (const GISLibrary::PickedFeature& feature : picked.features)
				{
					Append(list, FeatureJson(index, *picked.dataset, feature));
				}
			}
		}
		return Keep(view, list + "]");
	});
}

const char* opens100_view_feature(const opens100_view* view, int layer, const char* dataset, const char* id)
{
	return Text(view, [&] { return ObjectJson(view, layer, dataset, id, false); });
}

const char* opens100_view_information(const opens100_view* view, int layer, const char* dataset, const char* id)
{
	return Text(view, [&] { return ObjectJson(view, layer, dataset, id, true); });
}

const char* opens100_view_find(const opens100_view* view, int layer, const char* code, const char* text, int most)
{
	return Text(view, [&]() -> const char* {
		Layer* in = LayerAt(view, layer);
		if (in == nullptr)
		{
			return NoText(view, "no such layer");
		}
		std::string list = "[";
		int found = 0;
		for (S100SpatialObject* dataset : DatasetsOf(in))
		{
			for (int i = 0; i < dataset->GetFeatureCount() && found < most; i++)
			{
				GF::FeatureType* feature = dataset->GetFeatureTypeByIndex(i);
				if (feature == nullptr)
				{
					continue;
				}
				GISLibrary::PickedFeature row;
				row.code = dataset->GetFeatureTypeCodeByID(feature->GetID());
				if ((code != nullptr && pugi::as_utf8(row.code) != code) || (text != nullptr && !HasText(feature->attributes, text)))
				{
					continue;
				}
				row.id = feature->GetIDAsWString();
				row.lon = row.lat = NAN;
				if (!feature->IsNoGeometry() && feature->GetGeometry() != nullptr)
				{
					// The middle of what holds the geometry.
					row.geometry = feature->GetGeometry()->GetType();
					const MBR box = feature->GetGeometry()->GetMBR();
					row.lon = (box.xmin + box.xmax) / 2;
					row.lat = (box.ymin + box.ymax) / 2;
					inverseProjection(row.lon, row.lat);
				}
				row.relations = feature->GetFeatureRelationCount() + feature->GetInformationRelationCount();
				Append(list, FeatureJson(layer, *dataset, row));
				found++;
			}
		}
		return Keep(view, list + "]");
	});
}

int opens100_view_set_highlight(opens100_view* view, int layer, const char* dataset, const char* id)
{
	return Guarded(view, [&] {
		if (id == nullptr)
		{
			view->markedFeature.clear();
			return 1;
		}
		Layer* in = LayerAt(view, layer);
		S100SpatialObject* found = DatasetAt(in, dataset);
		if (FeatureIn(found, id) == nullptr)
		{
			return Fail(view, std::string("no feature ") + id + " in the layer");
		}
		view->markedLayer = in->GetID();
		view->markedDataset = FileOf(*found);
		view->markedFeature = id;
		return 1;
	});
}

int opens100_view_show_feature(opens100_view* view, int layer, const char* dataset, const char* id)
{
	return Guarded(view, [&] {
		if (!Sized(view))
		{
			return Fail(view, "the view has no size");
		}
		S100SpatialObject* in = DatasetAt(LayerAt(view, layer), dataset);
		GF::FeatureType* feature = id != nullptr ? FeatureIn(in, id) : nullptr;
		if (feature == nullptr)
		{
			return Fail(view, "no such feature in the layer");
		}
		if (feature->IsNoGeometry() || feature->GetGeometry() == nullptr)
		{
			return Fail(view, "the feature has no geometry");
		}
		const MBR box = feature->GetGeometry()->GetMBR();
		MBR range;
		view->app.GetMap(&range);
		const int scale = view->app.GetCurrentScale();
		// The box turned with the chart is within a circle about its middle.
		const double size = std::hypot(box.xmax - box.xmin, box.ymax - box.ymin);
		const double room = std::min(range.xmax - range.xmin, range.ymax - range.ymin);
		view->app.MoveMap(view->width / 2, view->height / 2, (box.xmin + box.xmax) / 2, (box.ymin + box.ymax) / 2);
		const double larger = room > 0.0 ? std::max(size * 1.1 / room, 1.0) : 1.0;
		view->app.SetScale(static_cast<int>(std::min(scale * larger, 2000000000.0)));
		return 1;
	});
}

const char* opens100_view_grid_values(const opens100_view* view, double longitude, double latitude)
{
	return Text(view, [&] {
		std::string list = "[";
		for (const auto& section : GISLibrary::CoverageDataset::PickAllAt({ longitude, latitude }))
		{
			std::string values = "[";
			for (const auto& [name, value] : section.rows)
			{
				Append(values, "{\"name\":" + Quoted(name) + ",\"value\":" + Quoted(value) + "}");
			}
			Append(list, "{\"dataset\":" + Quoted(section.dataset) + ",\"product\":" + Quoted(section.product) + ",\"title\":" + Quoted(section.title)
				+ ",\"values\":" + values + "]}");
		}
		return Keep(view, list + "]");
	});
}

const char* opens100_view_times(const opens100_view* view)
{
	return Text(view, [&] {
		std::string list = "[";
		for (const auto& time : GISLibrary::CoverageDataset::DisplayRecordTimes())
		{
			Append(list, Quoted(TimeText(time)));
		}
		return Keep(view, list + "]");
	});
}

int opens100_view_set_time(opens100_view* view, const char* time)
{
	return Guarded(view, [&] {
		auto settings = GISLibrary::CoverageDataset::GetDisplaySettings();
		settings.time.reset();
		if (time != nullptr)
		{
			settings.time = s100::coverage::parseS100DateTime(time);
			if (!settings.time)
			{
				return Fail(view, std::string("not a time: ") + time);
			}
		}
		GISLibrary::CoverageDataset::SetDisplaySettings(settings);
		return 1;
	});
}

int opens100_view_water_levels_visible(const opens100_view*)
{
	return GISLibrary::CoverageDataset::GetDisplaySettings().waterLevels ? 1 : 0;
}

int opens100_view_set_water_levels_visible(opens100_view* view, int visible)
{
	return Guarded(view, [&] {
		auto settings = GISLibrary::CoverageDataset::GetDisplaySettings();
		settings.waterLevels = visible != 0;
		GISLibrary::CoverageDataset::SetDisplaySettings(settings);
		return 1;
	});
}

int opens100_view_projection(const opens100_view*)
{
	return static_cast<int>(GetMapProjection());
}

int opens100_view_set_projection(opens100_view* view, int projection)
{
	return Guarded(view, [&] {
		if (projection < OPENS100_PROJECTION_MERCATOR || projection > OPENS100_PROJECTION_TRANSVERSE_MERCATOR)
		{
			return Fail(view, "a projection is one of OPENS100_PROJECTION_*");
		}
		view->app.SetMapProjection(static_cast<MapProjection>(projection));
		return 1;
	});
}

int opens100_view_feature_type_visible(const opens100_view* view, const char* code)
{
	int visible = 0;
	Guarded(view, [&] {
		visible = code != nullptr && App(view).GetLayerManager()->IsFeatureOn(pugi::as_wide(code)) ? 1 : 0;
		return 1;
	});
	return visible;
}

int opens100_view_set_feature_type_visible(opens100_view* view, const char* code, int visible)
{
	return Guarded(view, [&] {
		if (code == nullptr)
		{
			return Fail(view, "no feature type");
		}
		view->app.GetLayerManager()->SetFeatureOnOff(pugi::as_wide(code), visible != 0);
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
