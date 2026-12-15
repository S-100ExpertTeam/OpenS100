#pragma once
// What an RTZ file (IEC 61174) carries that the route model has no field for: raw attributes
// and extensions by waypoint, leg and schedule, kept so that a route read from RTZ can be
// written back as it came.
//
// Ported from opens100-web packages/core/src/route/rtz-model.ts.
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace s100::route
{
	// The attributes of an element, in the order the file has them.
	using RtzAttributeMap = std::vector<std::pair<std::string, std::string>>;

	struct RtzExtension
	{
		RtzAttributeMap attributes;
		// What the extension element holds, as XML text.
		std::string content;

		friend bool operator==(const RtzExtension&, const RtzExtension&) = default;
	};

	struct RtzLegMetadata
	{
		RtzAttributeMap attributes;
		std::vector<RtzExtension> extensions;

		friend bool operator==(const RtzLegMetadata&, const RtzLegMetadata&) = default;
	};

	struct RtzRouteInfoMetadata
	{
		RtzAttributeMap attributes;
		std::vector<RtzExtension> extensions;

		friend bool operator==(const RtzRouteInfoMetadata&, const RtzRouteInfoMetadata&) = default;
	};

	struct RtzDefaultWaypointMetadata
	{
		std::optional<double> radius;
		std::optional<RtzLegMetadata> leg;
		std::vector<RtzExtension> extensions;

		friend bool operator==(const RtzDefaultWaypointMetadata&, const RtzDefaultWaypointMetadata&) = default;
	};

	struct RtzWaypointMetadata
	{
		std::string waypointId;
		std::optional<std::string> revision;
		std::optional<double> radius;
		std::optional<RtzLegMetadata> leg;
		std::vector<RtzExtension> extensions;

		friend bool operator==(const RtzWaypointMetadata&, const RtzWaypointMetadata&) = default;
	};

	struct RtzScheduleElementMetadata
	{
		std::string waypointId;
		RtzAttributeMap attributes;

		friend bool operator==(const RtzScheduleElementMetadata&, const RtzScheduleElementMetadata&) = default;
	};

	struct RtzScheduleMetadata
	{
		std::optional<std::string> id;
		std::optional<std::string> name;
		std::vector<RtzScheduleElementMetadata> manual;
		std::vector<RtzScheduleElementMetadata> calculated;
		std::vector<RtzExtension> extensions;

		friend bool operator==(const RtzScheduleMetadata&, const RtzScheduleMetadata&) = default;
	};

	struct RtzRouteMetadata
	{
		std::string version = "1.2";   // "1.0" or "1.2"
		std::optional<RtzRouteInfoMetadata> routeInfo;
		std::optional<RtzDefaultWaypointMetadata> defaultWaypoint;
		std::vector<RtzWaypointMetadata> waypointMetadata;
		std::vector<RtzExtension> waypointCollectionExtensions;
		std::vector<RtzScheduleMetadata> schedules;
		std::vector<RtzExtension> extensions;

		friend bool operator==(const RtzRouteMetadata&, const RtzRouteMetadata&) = default;
	};
}
