// What the datasets and the catalogues hold, and the settings that choose what of it is drawn.
#include "opens100.h"

#include "Detail/View.h"

#include "../FeatureCatalog/AttributeBinding.h"
#include "../GISLibrary/AlertDisplayList.h"
#include "../GISLibrary/ChartLegend.h"
#include "../GISLibrary/NavigationalWarning.h"
#include "../GISLibrary/ViewingDate.h"
#include "../PortrayalCatalogue/S100_Description.h"
#include "../PortrayalCatalogue/ViewingGroup.h"
#include "../PortrayalCatalogue/ViewingGroups.h"

#include <ctime>
#include <list>
#include <set>

using namespace opens100_detail;

namespace
{
	std::string PositionJson(const s100::alert::Position& position)
	{
		return "[" + Number(position.lon) + "," + Number(position.lat) + "]";
	}

	std::string PathJson(const s100::alert::Path& path)
	{
		std::string list = "[";
		for (const auto& position : path)
		{
			Append(list, PositionJson(position));
		}
		return list + "]";
	}

	std::string GeoJson(const s100::alert::Geometry& geometry)
	{
		using Type = s100::alert::GeometryType;
		std::string list = "[";
		switch (geometry.type)
		{
		case Type::Point:
			return geometry.positions.empty() ? "null" : "{\"type\":\"Point\",\"coordinates\":" + PositionJson(geometry.positions.front()) + "}";
		case Type::MultiPoint:
			return "{\"type\":\"MultiPoint\",\"coordinates\":" + PathJson(geometry.positions) + "}";
		case Type::Curve:
			for (const auto& segment : geometry.segments)
			{
				Append(list, PathJson(segment));
			}
			return "{\"type\":\"MultiLineString\",\"coordinates\":" + list + "]}";
		case Type::Surface:
			for (const auto& patch : geometry.patches)
			{
				std::string rings = "[" + PathJson(patch.exterior);
				for (const auto& hole : patch.interiors)
				{
					Append(rings, PathJson(hole));
				}
				Append(list, rings + "]");
			}
			return "{\"type\":\"MultiPolygon\",\"coordinates\":" + list + "]}";
		}
		return "null";
	}

	// The attributes a type may have, and those within its complex ones. A catalogue that puts a
	// complex attribute within itself ends at `depth`.
	std::string BindingsJson(FeatureCatalogue& catalogue, const std::list<AttributeBinding*>& bindings, int depth = 0)
	{
		std::string list = "[";
		for (AttributeBinding* binding : bindings)
		{
			if (binding == nullptr || depth > 8)
			{
				continue;
			}
			const std::string code = binding->GetAttributeCode();
			Multiplicity& multiplicity = binding->GetMultiplicity();
			std::string item = "{\"code\":" + Quoted(code) + ",\"lower\":" + std::to_string(multiplicity.GetLower())
				+ ",\"upper\":" + (multiplicity.IsInfinite() ? std::string("null") : std::to_string(multiplicity.GetUpperCount()));
			if (auto* complex = catalogue.GetComplexAttribute(code))
			{
				item += ",\"name\":" + Quoted(complex->GetName()) + ",\"definition\":" + Quoted(complex->GetDefinition())
					+ ",\"type\":\"complex\",\"attributes\":" + BindingsJson(catalogue, complex->GetSubAttributeBindingPointer(), depth + 1);
			}
			else if (auto* simple = catalogue.GetSimpleAttribute(code))
			{
				std::string values = "[";
				for (ListedValue* value : simple->GetListedValuePointer())
				{
					Append(values, "{\"code\":" + std::to_string(value->GetCode()) + ",\"label\":" + Quoted(value->GetLabel())
						+ ",\"definition\":" + Quoted(value->GetDefinition()) + "}");
				}
				const std::string unit = simple->GetUOMRef().GetName();
				item += ",\"name\":" + Quoted(simple->GetName()) + ",\"definition\":" + Quoted(simple->GetDefinition())
					+ ",\"type\":" + Quoted(FCD::S100_CD_AttributeValueTypeToString(simple->GetValueType()))
					+ ",\"unit\":" + (unit.empty() ? std::string("null") : Quoted(unit)) + ",\"values\":" + values + "]";
			}
			Append(list, item + "}");
		}
		return list + "]";
	}
}

const char* opens100_view_feature_geometry(const opens100_view* view, int layer, const char* dataset, const char* id)
{
	return Text(view, [&]() -> const char* {
		GF::FeatureType* feature = id != nullptr ? FeatureIn(DatasetAt(LayerAt(view, layer), dataset), id) : nullptr;
		if (feature == nullptr)
		{
			return NoText(view, "no such feature in the layer");
		}
		const auto geometry = feature->IsNoGeometry() || feature->GetGeometry() == nullptr ? std::nullopt : s100::alert::GeometryOf(feature->GetGeometry());
		return Keep(view, geometry ? GeoJson(*geometry) : "null");
	});
}

const char* opens100_view_type_info(const opens100_view* view, const char* product, const char* code)
{
	return Text(view, [&]() -> const char* {
		FeatureCatalogue* catalogue = product != nullptr ? App(view).GetCatalogManager()->getFC(std::string(product)) : nullptr;
		if (catalogue == nullptr)
		{
			Fail(view, std::string("no feature catalogue of ") + (product != nullptr ? product : ""), OPENS100_ERROR_NO_CATALOGUE);
			return nullptr;
		}
		if (code == nullptr)
		{
			std::string list = "[";
			const auto add = [&list](auto&& types, const char* kind) {
				for (auto* type : types)
				{
					Append(list, "{\"code\":" + Quoted(type->GetCode()) + ",\"name\":" + Quoted(type->GetName()) + ",\"kind\":\"" + kind + "\"}");
				}
			};
			add(catalogue->GetFeatureTypes()->GetVecFeatureType(), "feature");
			add(catalogue->GetInformationTypes()->GetVecInformationType(), "information");
			return Keep(view, list + "]");
		}
		const std::string key(code);
		FeatureType* feature = catalogue->GetFeatureType(key);
		S100ObjectType* type = feature != nullptr ? static_cast<S100ObjectType*>(feature) : catalogue->GetInformationType(key);
		if (type == nullptr)
		{
			return NoText(view, "no type " + key + " in the catalogue");
		}
		std::string geometries = "[";
		if (feature != nullptr)
		{
			for (const SpatialPrimitiveType primitive : feature->GetPermittedPrimitivesPointer())
			{
				Append(geometries, Quoted(SpatialPrimitiveTypeToString(primitive)));
			}
		}
		return Keep(view, "{\"code\":" + Quoted(key) + ",\"name\":" + Quoted(type->GetName()) + ",\"definition\":" + Quoted(type->GetDefinition())
			+ ",\"kind\":\"" + (feature != nullptr ? "feature" : "information") + "\",\"geometries\":" + geometries + "],\"attributes\":"
			+ BindingsJson(*catalogue, type->GetAttributeBindingPointer()) + "}");
	});
}

const char* opens100_view_warnings(const opens100_view* view)
{
	return Text(view, [&] {
		// In one list, a warning that cancels another says so of it.
		GISLibrary::WarningList warnings;
		for (S100SpatialObject* dataset : ShownDatasets(view))
		{
			if (dataset->GetProductNumber() == 124)
			{
				if (auto warning = GISLibrary::WarningOf(*dataset))
				{
					warnings.Add(std::move(*warning));
				}
			}
		}
		std::string list = "[";
		const std::time_t now = std::time(nullptr);
		for (const auto& entry : warnings.Entries())
		{
			const auto& warning = entry.warning;
			Append(list, "{\"dataset\":" + Quoted(warning.dataset) + ",\"identifier\":" + Quoted(warning.identifier.Text())
				+ ",\"title\":" + Quoted(warning.title) + ",\"area\":" + Quoted(warning.generalArea) + ",\"type\":" + Quoted(warning.typeGeneral)
				+ ",\"text\":" + Quoted(warning.text)
				+ ",\"state\":" + Quoted(std::wstring(GISLibrary::WarningStateName(GISLibrary::WarningList::StateOf(entry, now)))) + "}");
		}
		return Keep(view, list + "]");
	});
}

const char* opens100_view_legend(const opens100_view* view, double longitude, double latitude)
{
	return Text(view, [&]() -> const char* {
		if (!std::isfinite(longitude) || !(std::fabs(latitude) <= 90.0))
		{
			return NoText(view, "a position that is not on the Earth");
		}
		// The topmost ENC with data there.
		Scaler* scaler = App(view).GetScaler();
		double x = longitude, y = latitude;
		projection(x, y);
		long deviceX = 0, deviceY = 0;
		scaler->WorldToDevice(x, y, &deviceX, &deviceY);
		const auto area = GISLibrary::pickArea(*scaler, deviceX, deviceY);
		S100SpatialObject* chart = nullptr;
		for (int index = App(view).GetLayerManager()->LayerCount() - 1; index >= 0 && chart == nullptr; index--)
		{
			Layer* layer = LayerAt(view, index);
			if (layer == nullptr || !layer->IsOn())
			{
				continue;
			}
			for (const auto& picked : GISLibrary::PickFeatures(layer, area))
			{
				if (picked.dataset->GetProductNumber() == 101 && !picked.features.empty())
				{
					chart = picked.dataset;
					break;
				}
			}
		}
		GISLibrary::LegendDisplay display;
		display.scale = scaler->GetCurrentScale();
		display.projection = GISLibrary::ProjectionNameOf(GetMapProjection());
		// The contour the mariner set for the rules, where there is one.
		if (Portrayal::Context* context = ContextOf(view, "S-101"))
		{
			const auto number = [context](const char* name) -> std::optional<double> {
				const auto* parameter = context->GetContextParameter(name);
				double value = 0.0;
				const std::string text = parameter != nullptr ? const_cast<Portrayal::ContextParameter*>(parameter)->GetDefault() : std::string();
				return !text.empty() && std::from_chars(text.data(), text.data() + text.size(), value).ec == std::errc() ? std::optional(value) : std::nullopt;
			};
			display.safetyContour = number("SafetyContour").value_or(display.safetyContour);
			display.safetyDepth = number("SafetyDepth");
		}
		std::string list = "[";
		for (const auto& item : GISLibrary::ChartLegendOf(chart, longitude, latitude, display))
		{
			Append(list, "{\"name\":" + Quoted(item.name) + ",\"value\":" + Quoted(item.value) + "}");
		}
		return Keep(view, list + "]");
	});
}

const char* opens100_view_viewing_groups(const opens100_view* view)
{
	return Text(view, [&]() -> const char* {
		PortrayalCatalogue* catalogue = App(view).GetCatalogManager()->getPC(std::string("S-101"));
		if (catalogue == nullptr || catalogue->GetViewingGroups() == nullptr)
		{
			Fail(view, "no portrayal catalogue of S-101", OPENS100_ERROR_NO_CATALOGUE);
			return nullptr;
		}
		std::string list = "[";
		for (Portrayal::ViewingGroup* group : *catalogue->GetViewingGroups()->GetViewingGroup())
		{
			const std::string id = group->GetId();
			int number = 0;
			if (std::from_chars(id.data(), id.data() + id.size(), number).ec != std::errc())
			{
				continue;
			}
			const std::string name = group->GetCountOfDescription() > 0 ? group->GetDescription(0)->Getname() : id;
			Append(list, "{\"id\":" + std::to_string(number) + ",\"name\":" + Quoted(name) + ",\"visible\":"
				+ (ENCCommon::HIDDEN_VIEWING_GROUPS.contains(number) ? "false" : "true") + "}");
		}
		return Keep(view, list + "]");
	});
}

int opens100_view_set_viewing_group_visible(opens100_view* view, int group, int visible)
{
	return Guarded(view, [&] {
		if (visible != 0)
		{
			ENCCommon::HIDDEN_VIEWING_GROUPS.erase(group);
		}
		else
		{
			ENCCommon::HIDDEN_VIEWING_GROUPS.insert(group);
		}
		return 1;
	});
}

int opens100_view_set_viewing_dates(opens100_view* view, const char* from, const char* to)
{
	return Guarded(view, [&] {
		const auto first = from != nullptr ? GISLibrary::ParseViewingDate(from) : std::optional(0);
		const auto last = to != nullptr ? GISLibrary::ParseViewingDate(to) : std::optional(0);
		if (!first || !last)
		{
			return Fail(view, "a date is YYYY-MM-DD");
		}
		ENCCommon::VIEWING_DATE_FROM = *first;
		ENCCommon::VIEWING_DATE_TO = *last;
		return 1;
	});
}

int opens100_view_set_interoperability(opens100_view* view, const char* catalogue, int level)
{
	return Guarded(view, [&] {
		auto& interoperability = view->interoperability;
		if (level < 0 || level > 2)
		{
			return Fail(view, "the level is 0, 1 or 2");
		}
		if (level > 0)
		{
			if (catalogue == nullptr || !interoperability.Open(Path(catalogue).wstring()))
			{
				return Fail(view, "cannot read the interoperability catalogue", OPENS100_ERROR_FORMAT);
			}
			std::set<std::string> products;
			for (Layer* layer : view->app.GetLayerManager()->layers)
			{
				if (layer->IsS100Layer())
				{
					products.insert(S100::S98Interoperability::ProductName(static_cast<S100Layer*>(layer)->GetProductNumber()));
				}
			}
			interoperability.SetProducts(products);
		}
		interoperability.SetLevel(level);
		// Datasets opened later are adjusted as they are portrayed.
		S100::S98Interoperability::SetActive(level > 0 ? &interoperability : nullptr);
		interoperability.ApplyToLayers(*view->app.GetLayerManager());
		return 1;
	});
}
