#include "stdafx.h"
#include "FeaturePick.h"

#include "GF_FeatureType.h"
#include "GF_InformationType.h"
#include "Layer.h"
#include "LayerContainer.h"
#include "LayerManager.h"
#include "S100Layer.h"
#include "S100SpatialObject.h"
#include "SCompositeCurve.h"
#include "SCurve.h"
#include "SGeometricFuc.h"
#include "SGeometry.h"
#include "SMultiPoint.h"
#include "SPoint.h"
#include "SSurface.h"

#include "../FeatureCatalog/FeatureCatalogue.h"
#include "../FeatureCatalog/FeatureType.h"
#include "../FeatureCatalog/InformationType.h"
#include "../GeoMetryLibrary/GeoCommonFuc.h"
#include "../GeoMetryLibrary/Scaler.h"

#include <pugixml.hpp>

namespace
{
	// Whether the geometry is picked at the area, and the place it is reported at (projected).
	bool picked(SGeometry& geometry, const GISLibrary::PickArea& area, double& x, double& y)
	{
		MBR box = area.box;
		if (!MBR::CheckOverlap(box, geometry.m_mbr))
		{
			return false;
		}

		switch (geometry.GetType())
		{
		case SGeometryType::Surface:
		{
			auto& surface = static_cast<SSurface&>(geometry);
			if (SGeometricFuc::inside(area.x, area.y, &surface) != 1)
			{
				return false;
			}
			x = surface.GetX();
			y = surface.GetY();
			return true;
		}
		case SGeometryType::CompositeCurve:
		{
			auto& curve = static_cast<SCompositeCurve&>(geometry);
			SSurface boxArea(&box);
			if (SGeometricFuc::overlap(&curve, &boxArea) != 1)
			{
				return false;
			}
			x = curve.GetX();
			y = curve.GetY();
			return true;
		}
		case SGeometryType::Curve:
		{
			auto& curve = static_cast<SCurve&>(geometry);
			SSurface boxArea(&box);
			if (SGeometricFuc::overlap(&curve, &boxArea) != 1)
			{
				return false;
			}
			x = curve.GetX();
			y = curve.GetY();
			return true;
		}
		case SGeometryType::MultiPoint:
		{
			auto& points = static_cast<SMultiPoint&>(geometry);
			for (int i = 0; i < points.GetNumPoints(); i++)
			{
				if (box.PtInMBR(points.GetX(i), points.GetY(i)))
				{
					x = points.GetX(i);
					y = points.GetY(i);
					return true;
				}
			}
			return false;
		}
		case SGeometryType::Point:
		{
			auto& point = static_cast<SPoint&>(geometry);
			if (!box.PtInMBR(point.x, point.y))
			{
				return false;
			}
			x = point.x;
			y = point.y;
			return true;
		}
		default:
			return false;
		}
	}

	// The name of a feature type or of an information type in the dataset's feature catalogue.
	// A code the catalogue does not know is shown as it is.
	std::wstring typeName(S100SpatialObject& dataset, const std::wstring& code, bool information)
	{
		if (auto catalogue = dataset.GetFC())
		{
			if (information)
			{
				if (auto type = catalogue->GetInformationType(code))
				{
					return type->GetNameW();
				}
			}
			else if (auto type = catalogue->GetFeatureType(code))
			{
				return type->GetNameW();
			}
		}
		return code;
	}

	// A record of a dataset by its identifier. A dataset whose identifiers are numbers (an S-101
	// cell) throws on one that is not a number: it has no such record.
	template <typename Find>
	auto byIdentifier(const std::wstring& id, Find find) -> decltype(find(std::string()))
	{
		try
		{
			return find(pugi::as_utf8(id));
		}
		catch (const std::logic_error&)
		{
			return nullptr;
		}
	}
}

namespace GISLibrary
{
	PickArea pickArea(Scaler& scaler, long deviceX, long deviceY, long halfSize)
	{
		double xmin = 0;
		double ymin = 0;
		double xmax = 0;
		double ymax = 0;
		scaler.DeviceToWorld(deviceX - halfSize, deviceY + halfSize, &xmin, &ymin, false);
		scaler.DeviceToWorld(deviceX + halfSize, deviceY - halfSize, &xmax, &ymax, false);

		PickArea area;
		scaler.DeviceToWorld(deviceX, deviceY, &area.x, &area.y);
		const double halfWidth = (xmax - xmin) / 2;
		const double halfHeight = (ymax - ymin) / 2;
		area.box = MBR(area.x - halfWidth, area.y - halfHeight, area.x + halfWidth, area.y + halfHeight);
		return area;
	}

	std::vector<PickedFeature> PickFeatures(S100SpatialObject& dataset, const PickArea& area)
	{
		// The order the report lists them in: areas, lines, then points.
		static constexpr SGeometryType passes[][2] = {
			{ SGeometryType::Surface, SGeometryType::Surface },
			{ SGeometryType::CompositeCurve, SGeometryType::CompositeCurve },
			{ SGeometryType::Curve, SGeometryType::Curve },
			{ SGeometryType::Point, SGeometryType::MultiPoint },
		};

		std::vector<PickedFeature> features;
		const int count = dataset.GetFeatureCount();
		for (const auto& pass : passes)
		{
			for (int i = 0; i < count; i++)
			{
				auto feature = dataset.GetFeatureTypeByIndex(i);
				if (!feature || !feature->geometry)
				{
					continue;
				}
				const auto type = feature->geometry->GetType();
				if (type != pass[0] && type != pass[1])
				{
					continue;
				}

				double x = 0;
				double y = 0;
				if (!picked(*feature->geometry, area, x, y))
				{
					continue;
				}
				inverseProjection(x, y);

				features.push_back({
					.id = feature->GetIDAsWString(),
					.code = dataset.GetFeatureTypeCodeByID(feature->GetID()),
					.geometry = type,
					.lon = x,
					.lat = y,
					.relations = feature->GetFeatureRelationCount() + feature->GetInformationRelationCount(),
				});
			}
		}
		return features;
	}

	std::vector<PickedDataset> PickFeatures(Layer* layer, const PickArea& area)
	{
		std::vector<PickedDataset> datasets;
		// True when the layer's dataset has a feature at the area.
		const auto pick = [&](Layer* from)
		{
			if (!from || !from->IsS100Layer())
			{
				return false;
			}
			auto dataset = static_cast<S100Layer*>(from)->GetS100SpatialObject();
			if (!dataset)
			{
				return false;
			}
			datasets.push_back({ .dataset = dataset, .features = PickFeatures(*dataset, area) });
			return !datasets.back().features.empty();
		};

		auto container = layer && !layer->IsS100Layer() ? dynamic_cast<LayerContainer*>(layer->m_spatialObject) : nullptr;
		if (!container)
		{
			pick(layer);
			return datasets;
		}

		auto inner = container->GetInnerLayers();
		if (!inner)
		{
			return datasets;
		}
		bool chartPicked = false;
		for (auto candidate = inner->layers.rbegin(); candidate != inner->layers.rend(); ++candidate)
		{
			// Grids (S-102, S-104, S-111) have no features to list: their values are in the
			// coverage pick report.
			if (!(*candidate)->IsS100Layer() || (*candidate)->GetFileType() != S100_FileType::FILE_S_100_VECTOR
				|| !(*candidate)->GetMBR().PtInMBR(area.x, area.y))
			{
				continue;
			}
			auto dataset = static_cast<S100Layer*>(*candidate)->GetS100SpatialObject();
			const bool chart = dataset && dataset->GetProductNumber() == 101;
			if (chart && chartPicked)
			{
				continue;
			}
			const bool found = pick(*candidate);
			chartPicked = chartPicked || (chart && found);
		}
		return datasets;
	}

	const wchar_t* GeometryTypeName(SGeometryType type)
	{
		switch (type)
		{
		case SGeometryType::Point: return L"Point";
		case SGeometryType::CompositeCurve:
		case SGeometryType::Curve: return L"Curve";
		case SGeometryType::Surface: return L"Surface";
		case SGeometryType::MultiPoint: return L"Multi Point";
		default: return L"-";
		}
	}

	SelectionRow SelectionRowOf(S100SpatialObject& dataset, const PickedFeature& feature)
	{
		return {
			.id = feature.id,
			.name = typeName(dataset, feature.code, false),
			.geometry = GeometryTypeName(feature.geometry),
			.lat = std::to_wstring(feature.lat),
			.lon = std::to_wstring(feature.lon),
			.relations = std::to_wstring(feature.relations),
		};
	}

	std::optional<SelectionRow> FeatureSelectionRow(S100SpatialObject& dataset, const std::wstring& id)
	{
		auto feature = byIdentifier(id, [&](const std::string& key) { return dataset.GetFeatureType(key); });
		if (!feature)
		{
			return std::nullopt;
		}
		return SelectionRow{
			.id = id,
			.name = typeName(dataset, dataset.GetFeatureTypeCodeByID(feature->GetID()), false),
			.geometry = feature->geometry ? GeometryTypeName(feature->geometry->GetType()) : L"No Geometry",
			.lat = L"-",
			.lon = L"-",
			.relations = std::to_wstring(feature->GetFeatureRelationCount() + feature->GetInformationRelationCount()),
		};
	}

	std::optional<SelectionRow> InformationSelectionRow(S100SpatialObject& dataset, const std::wstring& id)
	{
		auto information = byIdentifier(id, [&](const std::string& key) { return dataset.GetInformationType(key); });
		if (!information)
		{
			return std::nullopt;
		}
		return SelectionRow{
			.id = id,
			.name = typeName(dataset, dataset.GetInformationTypeCodeByID(information->GetID()), true),
			.geometry = L"-",
			.lat = L"-",
			.lon = L"-",
			.relations = std::to_wstring(information->GetInformationRelationCount()),
			.information = true,
		};
	}
}
