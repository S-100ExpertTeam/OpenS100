#include "stdafx.h"
#include "RouteCheckSources.h"

#include "AlertDisplayList.h"
#include "Layer.h"
#include "LayerContainer.h"
#include "LayerManager.h"
#include "PCOutputSchemaManager.h"
#include "S100Layer.h"
#include "S100SpatialObject.h"
#include "ViewingDate.h"

#include "../PortrayalCatalogue/PortrayalCatalogue.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>

namespace GISLibrary
{
	std::vector<s100::sdb::BoundingBox> RouteGround(std::span<const s100::route::Waypoint> route, double corridor, double room)
	{
		std::vector<s100::sdb::BoundingBox> ground;
		for (std::size_t i = 1; i < route.size(); ++i)
		{
			const auto& from = route[i - 1].position;
			const auto& to = route[i].position;
			const double miles = (std::max)({ route[i].xtlPort, route[i].xtlStarboard, corridor }) + room;
			const double north = miles / 60.0;
			const double steepest = (std::min)(89.0, (std::max)(std::abs(from.lat), std::abs(to.lat)));
			const double east = north / std::cos(steepest * 3.14159265358979323846 / 180.0);
			ground.push_back({ (std::min)(from.lon, to.lon) - east, (std::min)(from.lat, to.lat) - north,
				(std::max)(from.lon, to.lon) + east, (std::max)(from.lat, to.lat) + north });
		}
		return ground;
	}

	RouteCheckSources CollectRouteCheckSources(LayerManager& layers, std::span<const s100::sdb::BoundingBox> ground,
		std::size_t most, std::map<std::string, std::optional<s100::alert::AlertCatalogue>> catalogues)
	{
		RouteCheckSources found;
		found.catalogues = std::move(catalogues);

		struct Cell
		{
			S100Layer* layer;
			S100SpatialObject* dataset;
			SENC_DisplayList* displayList;
		};
		std::vector<Cell> cells;
		// The flagged geometry is that in force on the viewing dates: other dates, other geometry.
		const ViewingDates dates = CurrentViewingDates();
		found.of.emplace_back(nullptr, static_cast<std::size_t>(dates.from) * 100000000u + static_cast<std::size_t>(dates.to));
		const auto take = [&](Layer* layer)
		{
			auto* chart = dynamic_cast<S100Layer*>(layer);
			auto* dataset = chart ? dynamic_cast<S100SpatialObject*>(chart->m_spatialObject) : nullptr;
			if (!dataset || !dataset->pcManager || !dataset->pcManager->displayListSENC)
			{
				return false;
			}
			const void* list = dataset->pcManager->displayListSENC;
			if (std::any_of(found.of.begin(), found.of.end(), [list](const auto& entry) { return entry.first == list; }))
			{
				return false;
			}
			cells.push_back({ chart, dataset, dataset->pcManager->displayListSENC });
			found.of.emplace_back(list, cells.size());
			return true;
		};
		// The cells opened one by one, and those a chart (of the System Database, of an exchange
		// set) shows now or has along the route.
		const std::function<void(LayerManager*)> collect = [&](LayerManager* manager)
		{
			if (!manager)
			{
				return;
			}
			for (Layer* layer : manager->layers)
			{
				if (!layer || !layer->IsOn())
				{
					continue;
				}
				if (auto* container = !layer->IsS100Layer() ? dynamic_cast<LayerContainer*>(layer->m_spatialObject) : nullptr)
				{
					collect(container->GetInnerLayers());
					if (!ground.empty())
					{
						const auto more = container->LayersWithin(ground, most);
						for (Layer* inner : more.layers)
						{
							found.beyondView += take(inner) ? 1 : 0;
						}
						found.leftOut += more.leftOut;
					}
					continue;
				}
				(void)take(layer);
			}
		};
		collect(&layers);

		for (const Cell& cell : cells)
		{
			const s100::alert::AlertCatalogue* catalogue = nullptr;
			if (auto* portrayal = cell.layer->GetPC())
			{
				if (!found.portrayal)
				{
					found.portrayal = portrayal;
				}
				const std::string folder = portrayal->GetRootPath();
				auto read = found.catalogues.find(folder);
				if (read == found.catalogues.end())
				{
					read = found.catalogues.emplace(folder,
						s100::alert::ReadAlertCatalogueOfPortrayal(std::filesystem::path(pugi::as_wide(folder)))).first;
				}
				if (read->second)
				{
					catalogue = &*read->second;
				}
			}
			const std::string name = pugi::as_utf8(cell.layer->GetLayerName());
			found.sources.push_back(s100::alert::AlertSourceOf(*cell.displayList, name, name, catalogue));
			found.datasets.push_back(cell.dataset);
			// Where a cell of a larger scale has data, what this one flags is left out.
			found.sources.back().coverage = s100::alert::AlertCoverageOf(*cell.dataset);
			// How far out its positions may be, for the Uncertainty selector.
			found.sources.back().uncertainty = s100::alert::UncertaintyAreasOf(*cell.dataset);
		}
		return found;
	}
}
