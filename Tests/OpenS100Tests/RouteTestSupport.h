#pragma once
// For the tests of the route module: routes laid out in miles about a point.
#include "Route/Route.h"

namespace route_test
{
	using s100::route::Position;
	using s100::route::Waypoint;

	inline Position At(double lat, double lon)
	{
		Position position;
		position.lat = lat;
		position.lon = lon;
		return position;
	}

	// The position `north` nautical miles up the meridian of `origin` and `east` along its
	// parallel, on the ellipsoid the library measures on.
	inline Position Offset(Position origin, double north, double east)
	{
		Position position;
		position.lon = s100::route::RhumbDestination(origin, 90.0, east).lon;
		position.lat = s100::route::RhumbDestination(origin, 0.0, north).lat;
		return position;
	}

	inline Waypoint StartAt(Position position)
	{
		return s100::route::NewStartWaypoint(position);
	}

	inline Waypoint MiddleAt(Position position, double radius, double xtl = 0.5, double speed = 10.0)
	{
		return s100::route::NewIntermediateWaypoint(position, speed, xtl, xtl, radius);
	}

	inline Waypoint EndAt(Position position, double xtl = 0.5, double speed = 10.0)
	{
		return s100::route::NewEndWaypoint(position, speed, xtl, xtl);
	}

	inline std::vector<s100::route::WaypointType> Types(const s100::route::Route& route)
	{
		std::vector<s100::route::WaypointType> types;
		for (const auto& waypoint : route)
		{
			types.push_back(waypoint.type);
		}
		return types;
	}
}
