#pragma once
// Writes a RoutePlan as an S-421 route plan (IEC 63173-1, a GML dataset).
//
// Edition 2.0 is written in full: the route, its information, the schedules, the waypoints with
// the leg that reaches each, the action points and the manufacturer extensions, with gml:ids of
// the Annex D shape (RTE, RTE.INFO, RTE.WPT.1, RTE.WPT.LEG.1 ...) whatever ids the plan has. What
// a plan read from S-421 carried is written back; what it lacks is filled in from the route: a
// leg's cross-track limits (whole metres) and its routeWaypointLegSOGMax from the waypoint it reaches.
//
// Edition 1.0 is the subset its consumers read: Route, RouteInfo, RouteWaypoints, RouteWaypoint,
// RouteWaypointLeg, and the schedules and action points when there are any. As the files of that
// edition do, it wraps each feature in <member> or <imember>, writes the leg geometry type as a
// code and writes positions as longitude latitude. The edition 1.0 reader tells that order from
// the values, which it can only when the longitude is beyond 90 degrees: see ReadS421V1.
//
// Ported from web-ecdis frontend/src/domain/route/S421Converter.ts (convertRoutePlanToS421Gml)
// and S421V1Writer.ts.
#include "Route.h"

#include <string>

namespace s100::route
{
	enum class S421Version { V1, V2 };

	// The plan as an S-421 GML dataset of the edition asked for.
	[[nodiscard]] std::string WriteS421(const RoutePlan& plan, S421Version version = S421Version::V2);

	// The plan as an S-421 edition 2.0 dataset.
	[[nodiscard]] std::string WriteS421V2(const RoutePlan& plan);
	// The plan as an S-421 edition 1.0 dataset.
	[[nodiscard]] std::string WriteS421V1(const RoutePlan& plan);
}
