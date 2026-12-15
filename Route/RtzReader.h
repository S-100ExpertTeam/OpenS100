#pragma once
// Reads an RTZ route (IEC 61174 Annex S, editions 1.0 and 1.2) into a RoutePlan.
//
// An RTZ waypoint carries the leg that reaches it, as an S-421 waypoint does, so the mapping is
// direct: speedMax (or the speed of the manual schedule) is the speed, starboardXTD and portsideXTD
// the cross-track limits, radius the turn radius, with <defaultWaypoint> standing in for what a
// waypoint leaves out. What RTZ has and the route model has no field for - the attributes of
// routeInfo, legs and schedule elements, the revisions, the extensions - is kept in RoutePlan::rtz
// as it came, so that the writer can put it back.
//
// The plan gets a fresh id (RTZ has none for a route) and its waypoints the ids of the file.
// The manual and calculated elements of the first <schedule> become the schedules of the waypoints.
//
// Ported from web-ecdis frontend/src/domain/route/RtzConverter.ts (convertRtzToRoutePlan).
#include "RouteFile.h"

namespace s100::route
{
	// An RTZ route of either edition, told apart by route@version.
	[[nodiscard]] RouteReadResult ReadRtz(std::string_view xml);
	[[nodiscard]] RouteReadResult ReadRtzFile(const std::filesystem::path& path);

	// An RTZ route that has to be of the edition named: an error when it is the other.
	[[nodiscard]] RouteReadResult ReadRtzV1_0(std::string_view xml);
	[[nodiscard]] RouteReadResult ReadRtzV1_2(std::string_view xml);
}
