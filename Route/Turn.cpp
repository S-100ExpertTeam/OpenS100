#include "Turn.h"

#include "Route.h"

#include "../LatLonUtility/Planar.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace s100::route
{
	using namespace s100::planar;

	double TurnAngle(Position from, Position at, Position to)
	{
		double turn = RhumbLegBetween(at, to).bearing - RhumbLegBetween(from, at).bearing;
		if (turn > 180.0)
		{
			turn -= 360.0;
		}
		if (turn <= -180.0)
		{
			turn += 360.0;
		}
		return turn;
	}

	double TurnPointToWaypointDistance(double radius, double turnAngleDegrees)
	{
		return radius * std::tan((std::abs(turnAngleDegrees) * std::numbers::pi) / 180.0 / 2.0);
	}

	double RateOfTurnForRadius(double speed, double radius)
	{
		if (!(radius > 0.0))
		{
			return std::numeric_limits<double>::infinity();
		}
		return (speed / radius) * (180.0 / std::numbers::pi) / 60.0;
	}

	std::optional<TurnGeometry> TurnGeometryAt(Position from, Position at, Position to, double radius, int steps)
	{
		if (!(radius > 0.0) || steps < 1)
		{
			return std::nullopt;
		}
		const MercatorAbout plane(at);
		const Point p1 = plane.Project(from);
		const Point p2 = plane.Project(at);
		const Point p3 = plane.Project(to);
		const auto v1 = Normalize(p1 - p2);
		const auto v2 = Normalize(p3 - p2);
		if (!v1 || !v2)
		{
			return std::nullopt;
		}
		const double theta = std::acos(std::clamp(Dot(*v1, *v2), -1.0, 1.0));
		// Straight on, or back the way she came: no arc.
		if (std::abs(std::numbers::pi - theta) <= 0.01 || theta <= 0.01)
		{
			return std::nullopt;
		}
		const double r = PlanarLength(radius * s100::geodesy::kMetresPerNauticalMile, at.lat);
		const double d = r / std::tan(theta / 2.0);
		const double tangentDistance = radius / std::tan(theta / 2.0);
		if (tangentDistance > RhumbLegBetween(from, at).distance || tangentDistance > RhumbLegBetween(at, to).distance)
		{
			return std::nullopt;
		}
		const auto bisector = Normalize(*v1 + *v2);
		if (!bisector)
		{
			return std::nullopt;
		}
		const Point start = p2 + *v1 * d;
		const Point end = p2 + *v2 * d;
		const Point centre = p2 + *bisector * (r / std::sin(theta / 2.0));
		const Point toStart = start - centre;
		const Point toEnd = end - centre;
		const double startAngle = std::atan2(toStart.y, toStart.x);
		double sweep = std::atan2(toEnd.y, toEnd.x) - startAngle;
		while (sweep > std::numbers::pi)
		{
			sweep -= 2.0 * std::numbers::pi;
		}
		while (sweep < -std::numbers::pi)
		{
			sweep += 2.0 * std::numbers::pi;
		}

		TurnGeometry turn;
		turn.start = plane.Unproject(start);
		turn.end = plane.Unproject(end);
		turn.centre = plane.Unproject(centre);
		turn.tangentDistance = tangentDistance;
		turn.arc.reserve(static_cast<std::size_t>(steps) + 1);
		for (int step = 0; step <= steps; step++)
		{
			const double angle = startAngle + (sweep * step) / steps;
			turn.arc.push_back(plane.Unproject({ centre.x + r * std::cos(angle), centre.y + r * std::sin(angle) }));
		}
		// The arc begins and ends where the turn does, to the last bit.
		turn.arc.front() = turn.start;
		turn.arc.back() = turn.end;
		return turn;
	}
}
