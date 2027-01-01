#include "RouteSimulation.h"

#include <algorithm>

namespace s100::route
{
	std::optional<RouteProgress> RouteProgressAt(std::span<const Waypoint> route, double distance)
	{
		const auto legs = RouteLegs(route);
		if (legs.empty())
		{
			return std::nullopt;
		}

		const double sailed = std::max(distance, 0.0);
		for (const RouteLeg& leg : legs)
		{
			if (sailed < leg.cumulativeDistance)
			{
				const double onLeg = sailed - (leg.cumulativeDistance - leg.distance);
				RouteProgress progress;
				// At the waypoint itself: its position, not one a hair off it.
				progress.position = onLeg > 0.0 ? RhumbDestination(route[leg.index - 1].position, leg.bearing, onLeg)
					: route[leg.index - 1].position;
				progress.course = leg.bearing;
				progress.toIndex = leg.index;
				progress.speed = route[leg.index].speed;
				return progress;
			}
		}

		const RouteLeg& last = legs.back();
		RouteProgress progress;
		progress.position = route[last.index].position;
		progress.course = last.bearing;
		progress.toIndex = last.index;
		progress.speed = route[last.index].speed;
		progress.finished = true;
		return progress;
	}

	double AdvanceAlongRoute(std::span<const Waypoint> route, double distance, double seconds, double defaultSpeed)
	{
		double sailed = std::max(distance, 0.0);
		double left = seconds;
		for (const RouteLeg& leg : RouteLegs(route))
		{
			if (!(left > 0.0))
			{
				break;
			}
			if (sailed >= leg.cumulativeDistance)
			{
				continue;
			}
			const double planned = route[leg.index].speed;
			const double speed = planned > 0.0 ? planned : defaultSpeed;
			if (!(speed > 0.0))
			{
				break;   // the ship does not move on a leg without a speed
			}
			const double toEnd = leg.cumulativeDistance - sailed;
			const double within = speed * left / 3600.0;
			if (within < toEnd)
			{
				return sailed + within;
			}
			sailed = leg.cumulativeDistance;
			left -= toEnd / speed * 3600.0;
		}
		return std::min(sailed, std::max(RouteDistance(route), 0.0));
	}
}
