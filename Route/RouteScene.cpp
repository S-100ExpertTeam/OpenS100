#include "RouteScene.h"

#include "Turn.h"

#include <cmath>
#include <cstdio>
#include <map>

// The text is UTF-8 whatever the compiler takes the source for: the signs are written as bytes.
#define DEG "\xC2\xB0"          // degree sign
#define PRIME "\xE2\x80\xB2"    // prime, the minutes of an angle
#define DOT "\xC2\xB7"          // middle dot
#define DASH "\xE2\x80\x94"     // em dash

namespace s100::route
{
	namespace
	{
		std::string fixed(double value, int digits)
		{
			char text[64];
			std::snprintf(text, sizeof(text), "%.*f", digits, value);
			return text;
		}

		double wrapDegrees(double degrees)
		{
			if (!std::isfinite(degrees))
			{
				return 0.0;
			}
			return std::fmod(std::fmod(degrees, 360.0) + 360.0, 360.0);
		}

		// An angle as degrees and minutes: the minutes are rounded first, so that 59.9996' carries
		// into the degrees and is not written as 60.000'.
		std::string angle(double value, int decimals, int degreeWidth, char positive, char negative)
		{
			const double scale = std::pow(10.0, decimals);
			const double totalMinutes = std::round(std::abs(value) * 60.0 * scale) / scale;
			const int degrees = static_cast<int>(std::floor(totalMinutes / 60.0));
			const double minutes = totalMinutes - degrees * 60.0;
			char text[64];
			std::snprintf(text, sizeof(text), "%0*d" DEG "%0*.*f" PRIME "%c", degreeWidth, degrees, decimals + 3, decimals, minutes, value < 0.0 ? negative : positive);
			return text;
		}
	}

	std::string FormatRouteBearing(double degrees, int fractionDigits)
	{
		const double factor = std::pow(10.0, fractionDigits);
		// Rounding first keeps 359.7 from being shown as 360.
		const double rounded = wrapDegrees(std::round(wrapDegrees(degrees) * factor) / factor);
		char text[64];
		std::snprintf(text, sizeof(text), "%0*.*f" DEG, fractionDigits > 0 ? fractionDigits + 4 : 3, fractionDigits, rounded);
		return text;
	}

	std::string FormatRouteDistance(double nauticalMiles)
	{
		if (!std::isfinite(nauticalMiles))
		{
			return DASH;
		}
		if (nauticalMiles < 0.1)
		{
			return fixed(std::round(nauticalMiles * s100::geodesy::kMetresPerNauticalMile), 0) + " m";
		}
		return fixed(nauticalMiles, 2) + " NM";
	}

	std::string FormatRoutePosition(Position position, int decimals)
	{
		const double lon = std::fmod(std::fmod(position.lon + 180.0, 360.0) + 360.0, 360.0) - 180.0;
		return angle(position.lat, decimals, 2, 'N', 'S') + "  " + angle(lon, decimals, 3, 'E', 'W');
	}

	std::string WaypointLabel(std::size_t index, const std::string& name)
	{
		std::string label = "WP " + std::to_string(index + 1);
		if (!name.empty())
		{
			label += "\n" + name;
		}
		return label;
	}

	std::vector<RouteSceneItem> BuildRouteScene(std::span<const Waypoint> route, std::span<const ActionPoint> actionPoints)
	{
		std::vector<RouteSceneItem> scene;
		if (route.empty())
		{
			return scene;
		}

		// The corridor, under the route.
		for (auto& line : RouteCorridorOf(route).lines)
		{
			RouteSceneItem item;
			item.kind = RouteSceneKind::Limit;
			item.index = line.legIndex;
			item.side = line.side;
			item.positions = std::move(line.positions);
			scene.push_back(std::move(item));
		}

		// Legs and the turns at the waypoints; a turn with an arc has the leg ends trimmed to it.
		std::map<std::size_t, TurnGeometry> turns;
		for (std::size_t i = 1; i + 1 < route.size(); i++)
		{
			const Waypoint& waypoint = route[i];
			if (waypoint.type != WaypointType::Intermediate || !(waypoint.radius > 0.0))
			{
				continue;
			}
			if (auto turn = TurnGeometryAt(route[i - 1].position, waypoint.position, route[i + 1].position, waypoint.radius))
			{
				turns.emplace(i, std::move(*turn));
			}
		}
		for (std::size_t i = 1; i < route.size(); i++)
		{
			const Waypoint& from = route[i - 1];
			const Waypoint& to = route[i];
			if (!to.HasLeg())
			{
				continue;
			}
			const auto before = turns.find(i - 1);
			const auto after = turns.find(i);

			RouteSceneItem leg;
			leg.kind = RouteSceneKind::Leg;
			leg.index = i;
			leg.positions = { before != turns.end() ? before->second.end : from.position, after != turns.end() ? after->second.start : to.position };
			scene.push_back(std::move(leg));

			const auto course = RhumbLegBetween(from.position, to.position);
			RouteSceneItem label;
			label.kind = RouteSceneKind::LegLabel;
			label.index = i;
			label.positions = { RhumbDestination(from.position, course.bearing, course.distance / 2.0) };
			label.bearing = course.bearing;
			label.upper = FormatRouteBearing(course.bearing);
			label.lower = FormatRouteDistance(course.distance) + " " DOT " " + fixed(to.speed, 1) + " kn";
			if (to.type == WaypointType::Intermediate && to.radius > 0.0)
			{
				label.lower += " " DOT " " + fixed(RateOfTurnForRadius(to.speed, to.radius), 1) + DEG "/min";
			}
			scene.push_back(std::move(label));
		}
		for (auto& [index, turn] : turns)
		{
			RouteSceneItem item;
			item.kind = RouteSceneKind::Turn;
			item.index = index;
			item.positions = std::move(turn.arc);
			scene.push_back(std::move(item));
		}
		for (std::size_t i = 0; i < route.size(); i++)
		{
			RouteSceneItem item;
			item.kind = RouteSceneKind::Waypoint;
			item.index = i;
			item.positions = { route[i].position };
			item.name = route[i].name.value_or("");
			scene.push_back(std::move(item));
		}
		for (std::size_t i = 0; i < actionPoints.size(); i++)
		{
			const ActionPoint& point = actionPoints[i];
			if (point.radius && *point.radius > 0.0)
			{
				RouteSceneItem ring;
				ring.kind = RouteSceneKind::ActionRadius;
				ring.index = i;
				for (int step = 0; step <= 72; step++)
				{
					ring.positions.push_back(RhumbDestination(point.position, step * 5.0, *point.radius));
				}
				scene.push_back(std::move(ring));
			}
			RouteSceneItem item;
			item.kind = RouteSceneKind::ActionPoint;
			item.index = i;
			item.positions = { point.position };
			item.name = point.name.value_or("");
			item.action = point.requiredAction.value_or("Action");
			scene.push_back(std::move(item));
		}
		return scene;
	}
}
