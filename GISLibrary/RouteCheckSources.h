#pragma once
// What a route check searches (RouteCheck.h), taken from the charts that are open: the alert
// source of every S-100 layer that is on, of the layers a layer container (the System Database
// chart, an exchange set viewed) shows now, and of those it has along the route but does not
// show. Each source has the alert catalogue of its portrayal catalogue, where its datasets have
// data (so that the dataset of the larger scale is the one asked) and how far out its positions
// may be.
//
// The same charts give the same sources: an application asks again when its charts or its
// viewing dates may have changed and compares `of` to know whether a route must be checked again.

#include "AlertCatalogue.h"
#include "AlertDetection.h"

#include "../Route/Route.h"
#include "../SystemDatabase/Records.h"

#include <cstddef>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

class LayerManager;
class PortrayalCatalogue;
class S100SpatialObject;

namespace GISLibrary
{
	struct RouteCheckSources
	{
		std::vector<s100::alert::AlertSource> sources;
		// The dataset each source was taken from, in the same order.
		std::vector<S100SpatialObject*> datasets;
		// The portrayal catalogue of the first chart: the highlights are drawn with its symbols.
		PortrayalCatalogue* portrayal = nullptr;
		// Charts a container gave along the route that it does not show now, and datasets along
		// the route it did not open because there were more than the limit.
		std::size_t beyondView = 0;
		std::size_t leftOut = 0;
		// What the sources were taken from: the display lists and the viewing dates.
		std::vector<std::pair<const void*, std::size_t>> of;

		// The alert catalogues the sources point into, by the folder of the portrayal catalogue.
		// Give the catalogues of an earlier call to CollectRouteCheckSources to read none twice.
		std::map<std::string, std::optional<s100::alert::AlertCatalogue>> catalogues;
	};

	// Where a route goes: the box of each leg with its corridor (the wider of its cross-track
	// limits and `corridor`, nautical miles) and `room` nautical miles about it.
	[[nodiscard]] std::vector<s100::sdb::BoundingBox> RouteGround(std::span<const s100::route::Waypoint> route,
		double corridor = 0.0, double room = 0.3);

	// The sources of the charts in `layers`. `ground` and `most` are what a layer container is
	// asked for (LayerContainer::LayersWithin): no ground, and only what is shown is searched.
	[[nodiscard]] RouteCheckSources CollectRouteCheckSources(LayerManager& layers,
		std::span<const s100::sdb::BoundingBox> ground = {}, std::size_t most = 24,
		std::map<std::string, std::optional<s100::alert::AlertCatalogue>> catalogues = {});
}
