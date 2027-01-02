#pragma once
// What the files of the C API share: the view as C++ has it, and the helpers of its functions.
// Not installed, and no part of the API.
#include "../opens100.h"

#include "../../GISLibrary/CoverageDataset.h"
#include "../../GISLibrary/DatasetSummary.h"
#include "../../GISLibrary/FeatureHighlight.h"
#include "../../GISLibrary/FeaturePick.h"
#include "../../GISLibrary/GF_FeatureType.h"
#include "../../GISLibrary/GF_InformationType.h"
#include "../../GISLibrary/GISLibrary.h"
#include "../../GISLibrary/LayerContainer.h"
#include "../../GISLibrary/S100Layer.h"
#include "../../GISLibrary/S100SpatialObject.h"
#include "../../GeoMetryLibrary/ChartProjection.h"
#include "../../GISLibrary/ManualUpdates.h"
#include "../../GISLibrary/ProcessS101.h"
#include "../../GISLibrary/RouteCheck.h"
#include "../../GISLibrary/S98Interoperability.h"
#include "../../GISLibrary/S101EditHistory.h"
#include "../../GISLibrary/SkiaViewFrame.h"
#include "../../GISLibrary/SystemDatabaseSession.h"
#include "../../Coverage/CoverageTime.h"
#include "../../FeatureCatalog/ComplexAttribute.h"
#include "../../FeatureCatalog/FeatureType.h"
#include "../../FeatureCatalog/InformationType.h"
#include "../../FeatureCatalog/ListedValue.h"
#include "../../FeatureCatalog/SimpleAttribute.h"
#include "../../GeoMetryLibrary/ENCCommon.h"
#include "../../LatLonUtility/Geodesy.h"
#include "../../PortrayalCatalogue/ContextParameter.h"
#include "../../Route/Route.h"
#include "../../Ship/Ship.h"

#include <pugixml.hpp>

#include <algorithm>
#include <charconv>
#include <sstream>
#include <locale>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace opens100_detail
{
	// The display settings the library keeps one of for the process. Every view has its own: they
	// are put in place when a function of another view than the last is called (Enter).
	struct Settings
	{
		GeoMetryLibrary::ColorTable palette = ENCCommon::m_eColorTable;
		GeoMetryLibrary::DisplayModeTable mode = ENCCommon::DISPLAY_MODE;
		bool texts = ENCCommon::TEXTOUT;
		bool scaleMinimum = ENCCommon::APPLY_SCALE_MIN;
		float symbolScale = ENCCommon::DISPLAY_SYMBOL_SCALE;
		std::set<int> hiddenGroups = ENCCommon::HIDDEN_VIEWING_GROUPS;
		int dateFrom = ENCCommon::VIEWING_DATE_FROM;
		int dateTo = ENCCommon::VIEWING_DATE_TO;
		double dotsPerCM = GetDotsPerCM();
		std::shared_ptr<const ChartProjection> projection = GetChartProjection();
		GISLibrary::CoverageDataset::DisplaySettings grids = GISLibrary::CoverageDataset::GetDisplaySettings();
		GISLibrary::CoverageDataset::DepthSettings depths = GISLibrary::CoverageDataset::GetDepthSettings();
		// The contours the layers were portrayed with (SyncDepths).
		double safetyContour = ENCCommon::SAFETY_CONTOUR;
		double shallowContour = ENCCommon::SHALLOW_CONTOUR;
		double deepContour = ENCCommon::DEEP_CONTOUR;
		S100::S98Interoperability* interoperability = S100::S98Interoperability::Active();

		void Install() const
		{
			ENCCommon::m_eColorTable = palette;
			ENCCommon::DISPLAY_MODE = mode;
			ENCCommon::TEXTOUT = texts;
			ENCCommon::APPLY_SCALE_MIN = scaleMinimum;
			ENCCommon::DISPLAY_SYMBOL_SCALE = symbolScale;
			ENCCommon::HIDDEN_VIEWING_GROUPS = hiddenGroups;
			ENCCommon::VIEWING_DATE_FROM = dateFrom;
			ENCCommon::VIEWING_DATE_TO = dateTo;
			SetDotsPerCM(dotsPerCM);
			::SetMapProjection(projection);
			GISLibrary::CoverageDataset::SetDisplaySettings(grids);
			GISLibrary::CoverageDataset::SetDepthSettings(depths);
			ENCCommon::SAFETY_CONTOUR = safetyContour;
			ENCCommon::SHALLOW_CONTOUR = shallowContour;
			ENCCommon::DEEP_CONTOUR = deepContour;
			S100::S98Interoperability::SetActive(interoperability);
		}
	};

	// The settings of the process before the first view was made: what a new view begins with.
	inline const Settings& FirstSettings()
	{
		static const Settings first;
		return first;
	}

	// The view whose settings are in place, or null.
	inline const opens100_view* entered = nullptr;
}

struct opens100_view
{
	// The settings of the view while another one's are in place.
	mutable opens100_detail::Settings settings = opens100_detail::FirstSettings();
	// A context parameter was changed since the portrayal was made.
	bool stale = false;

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

	// What the application laid over the chart.
	struct Shape
	{
		int kind = 0;
		std::vector<s100::route::Position> positions;
		GISLibrary::ColorF colour;
		float size = 1.0f;
		std::string text;
	};
	std::vector<Shape> overlay;
	bool furniture = false;

	std::optional<s100::ship::OwnShip> ship;
	std::vector<s100::ship::AisTarget> targets;
	std::optional<s100::route::RoutePlan> route;
	s100::route::RouteCheckResult routeCheck;   // of the route as it is; empty until it is checked

	S100::S98Interoperability interoperability;
	GISLibrary::SkiaViewFrame symbolFrame;      // what opens100_view_symbol draws on

	// What was edited, by dataset; forgotten with its layer.
	std::map<const void*, std::unique_ptr<S101EditHistory>> histories;

	std::string support;                        // the bytes of the last support file

	GISLibrary::ManualUpdates manualUpdates;
	GISLibrary::ManualUpdateCatalogues manualCatalogues;
	std::filesystem::path manualFile;

	opens100_progress progress = nullptr;
	void* progressUser = nullptr;
	// Files opened from memory, and where they are kept until the view is destroyed.
	std::filesystem::path scratch;
	// After the view it draws its chart in, so that it lets go of it first.
	std::unique_ptr<GISLibrary::SystemDatabaseSession> database;

	opens100_view() = default;
	opens100_view(const opens100_view&) = delete;
	opens100_view& operator=(const opens100_view&) = delete;
	~opens100_view()
	{
		if (opens100_detail::entered == this)
		{
			opens100_detail::entered = nullptr;
		}
		if (S100::S98Interoperability::Active() == &interoperability)
		{
			S100::S98Interoperability::SetActive(nullptr);
		}
		database.reset();
		if (!scratch.empty())
		{
			std::error_code ignored;
			std::filesystem::remove_all(scratch, ignored);
		}
	}
};

namespace opens100_detail
{
	// A path of the API: UTF-8 on every platform.
	inline std::filesystem::path Path(const char* text)
	{
		const std::string bytes(text);
		return std::filesystem::path(std::u8string(bytes.begin(), bytes.end()));
	}

	inline int Fail(const opens100_view* view, std::string why, int code = OPENS100_ERROR_FAILED)
	{
		// The error is not part of what a view is to its caller.
		opens100_view* own = const_cast<opens100_view*>(view);
		own->error = std::move(why);
		own->errorCode = code;
		return 0;
	}

	// Puts the settings of a view in place, and keeps those of the one before.
	inline void Enter(const opens100_view* view)
	{
		if (view == nullptr || view == entered)
		{
			return;
		}
		if (entered != nullptr)
		{
			entered->settings = Settings();
		}
		entered = nullptr;
		view->settings.Install();
		entered = view;
	}

	// Thrown out of a long import when the callback asks for it to end.
	struct Cancelled
	{
	};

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
			Enter(view);
			return function();
		}
		catch (const Cancelled&)
		{
			return Fail(view, "cancelled", OPENS100_ERROR_CANCELLED);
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

	// Tells the progress callback of the view of the features the rules have drawn, while it lives.
	class PortrayalProgress
	{
	public:
		explicit PortrayalProgress(const opens100_view* view)
		{
			if (view->progress != nullptr)
			{
				ProcessS101::portrayalProgress = [this, view](std::size_t done, std::size_t total) {
					ended = ended || view->progress(done, total, view->progressUser) == 0;
					return !ended;
				};
			}
		}
		~PortrayalProgress() { ProcessS101::portrayalProgress = nullptr; }
		PortrayalProgress(const PortrayalProgress&) = delete;
		PortrayalProgress& operator=(const PortrayalProgress&) = delete;

		bool ended = false;
	};

	inline bool Sized(const opens100_view* view)
	{
		return view->width > 0 && view->height > 0;
	}

	// The view and its scaler do not change what they are asked about, but the functions that
	// answer are not const.
	inline CGISLibraryApp& App(const opens100_view* view)
	{
		return const_cast<opens100_view*>(view)->app;
	}

	inline ScreenRect Screen(const opens100_view* view)
	{
		ScreenRect screen{};
		// The right and bottom of the scaler are the last pixels, not the ones after them.
		screen.right = view->width - 1;
		screen.bottom = view->height - 1;
		return screen;
	}

	inline std::string Utf8(const std::filesystem::path& path)
	{
		const std::u8string text = path.u8string();
		return std::string(text.begin(), text.end());
	}

	// A text the API returns: the view's, until its next call.
	inline const char* Keep(const opens100_view* view, std::string text)
	{
		opens100_view* own = const_cast<opens100_view*>(view);
		own->text = std::move(text);
		return own->text.c_str();
	}

	// The layer at an index, or null.
	inline Layer* LayerAt(const opens100_view* view, int index)
	{
		LayerManager* layers = App(view).GetLayerManager();
		return index >= 0 && index < layers->LayerCount() ? layers->GetLayer(index) : nullptr;
	}

	// A box of the world as the range of longitudes and latitudes that holds it.
	inline bool Degrees(MBR range, double* west, double* south, double* east, double* north)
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
	// The number a text begins with. std::from_chars reads none with a point on every platform.
	inline std::optional<double> RealOf(const std::string& text)
	{
		std::istringstream in(text);
		in.imbue(std::locale::classic());
		double value = 0.0;
		return in >> value ? std::optional(value) : std::nullopt;
	}

	inline Portrayal::Context* ContextOf(const opens100_view* view, const char* product)
	{
		if (product == nullptr)
		{
			return nullptr;
		}
		PortrayalCatalogue* catalogue = App(view).GetCatalogManager()->getPC(std::string(product));
		return catalogue != nullptr ? catalogue->GetContext() : nullptr;
	}

	// ---- JSON ----

	inline std::string Quoted(std::string_view text)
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

	inline std::string Quoted(const std::wstring& text)
	{
		return Quoted(std::string_view(pugi::as_utf8(text)));
	}

	// A number with a point whatever the locale of the process is; null where JSON has none.
	inline std::string Number(double value)
	{
		if (!std::isfinite(value))
		{
			return "null";
		}
		char digits[32];
		const auto end = std::to_chars(digits, digits + sizeof digits, value);
		return std::string(digits, end.ptr);
	}

	inline void Append(std::string& list, const std::string& item)
	{
		if (list.size() > 1)
		{
			list += ',';
		}
		list += item;
	}

	// ---- datasets and features ----

	inline S100SpatialObject* VectorOf(Layer* layer)
	{
		return layer != nullptr && layer->IsS100Layer() && layer->GetFileType() == S100_FileType::FILE_S_100_VECTOR
			? static_cast<S100Layer*>(layer)->GetS100SpatialObject() : nullptr;
	}

	// The vector datasets of a layer: its own, or those of the layers it draws (an exchange set).
	inline std::vector<S100SpatialObject*> DatasetsOf(Layer* layer)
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

	inline std::string FileOf(const S100SpatialObject& dataset)
	{
		return Utf8(std::filesystem::path(dataset.GetFilePath()));
	}

	// The dataset of a layer with that file; with no file named, the only one there is.
	inline S100SpatialObject* DatasetAt(Layer* layer, const char* file)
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

	// Every vector dataset shown, those of exchange sets and of the database included.
	inline std::vector<S100SpatialObject*> ShownDatasets(const opens100_view* view)
	{
		std::vector<S100SpatialObject*> datasets;
		for (Layer* layer : App(view).GetLayerManager()->layers)
		{
			if (layer->IsOn())
			{
				const std::vector<S100SpatialObject*> own = DatasetsOf(layer);
				datasets.insert(datasets.end(), own.begin(), own.end());
			}
		}
		return datasets;
	}

	// Null for an identifier the dataset does not have. That of an ISO 8211 cell is a number, and
	// other text throws when it is read as one.
	inline GF::FeatureType* FeatureIn(S100SpatialObject* dataset, const std::string& id)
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

	inline GF::InformationType* InformationIn(S100SpatialObject* dataset, const std::string& id)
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

	inline std::string TypeName(S100SpatialObject& dataset, const std::string& code, bool information)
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

	inline std::string FeatureJson(int layer, S100SpatialObject& dataset, const GISLibrary::PickedFeature& feature)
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
	// The value of a simple attribute, empty when it is not known. GetValue() gives the text the
	// portrayal rules know an unknown value by, which is not for the application.
	inline std::string ValueOf(GF::ThematicAttributeType* attribute)
	{
		const auto* simple = dynamic_cast<GF::SimpleAttributeType*>(attribute);
		return simple != nullptr ? simple->value : attribute->GetValue();
	}

	inline std::string AttributesJson(FeatureCatalogue* catalogue, const std::vector<GF::ThematicAttributeType*>& attributes)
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
			const std::string value = ValueOf(attribute);
			std::string item = "{\"code\":" + Quoted(code) + ",\"name\":" + Quoted(type != nullptr ? type->GetName() : code)
				+ ",\"value\":" + (value.empty() ? std::string("null") : Quoted(value));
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

	inline bool HasText(const std::vector<GF::ThematicAttributeType*>& attributes, const std::string& text)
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
			return ValueOf(attribute).find(text) != std::string::npos;
		});
	}

	inline std::string AssociationJson(S100SpatialObject& dataset, const std::string& id, const std::string& association, const std::string& role, bool information)
	{
		const std::string code = pugi::as_utf8(information ? dataset.GetInformationTypeCodeByID(id) : dataset.GetFeatureTypeCodeByID(id));
		return "{\"id\":" + Quoted(id) + ",\"association\":" + Quoted(association) + ",\"role\":" + Quoted(role)
			+ ",\"code\":" + Quoted(code) + ",\"name\":" + Quoted(TypeName(dataset, code, information)) + "}";
	}

	// The marked feature, or null when there is none any more.
	inline GF::FeatureType* Marked(const opens100_view* view)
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

	// The contours of the mariner are context parameters of S-101 and S-102, but the S-102 grids
	// and the manual updates take them from the settings: they are brought there before a
	// portrayal is made.
	inline void SyncDepths(const opens100_view* view)
	{
		for (const auto& [name, setting] : { std::pair{ "SafetyContour", &ENCCommon::SAFETY_CONTOUR },
			std::pair{ "ShallowContour", &ENCCommon::SHALLOW_CONTOUR }, std::pair{ "DeepContour", &ENCCommon::DEEP_CONTOUR } })
		{
			for (const char* product : { "S-101", "S-102" })
			{
				Portrayal::Context* context = ContextOf(view, product);
				Portrayal::ContextParameter* parameter = context != nullptr ? context->GetContextParameter(std::string(name)) : nullptr;
				if (parameter != nullptr)
				{
					if (const auto value = RealOf(parameter->getValue()))
					{
						*setting = *value;
						break;
					}
				}
			}
		}
		if (view->manualCatalogues.Ready())
		{
			GISLibrary::SetManualUpdateSafetyContour(view->manualCatalogues.pc, ENCCommon::SAFETY_CONTOUR);
		}
	}

	// What the API draws over the charts: the route, the ships, the marked feature, what the
	// application laid over the chart, the scale bar and the north arrow (over.cpp).
	void DrawOver(opens100_view* view, GISLibrary::SkiaViewFrame& frame);

	// Draws the view on the screen the scaler has now, and the marked feature over it.
	inline int DrawNow(opens100_view* view)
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
		if (!view->frame.Draw(view->app, [view](GISLibrary::SkiaViewFrame& frame) { DrawOver(view, frame); }))
		{
			return Fail(view, "the draw was cancelled", OPENS100_ERROR_CANCELLED);
		}
		return 1;
	}

	// ---- times ----

	inline std::string TimeText(s100::coverage::TimePoint time)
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

	inline const char* NoText(const opens100_view* view, std::string why)
	{
		Fail(view, std::move(why));
		return nullptr;
	}

	// A feature or an information type of the API's three names, as JSON.
	inline const char* ObjectJson(const opens100_view* view, int layer, const char* file, const char* id, bool information)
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
