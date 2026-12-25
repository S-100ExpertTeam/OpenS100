#include "RouteMonitor.h"

#include <cmath>

namespace s100::route
{
	namespace
	{
		constexpr double kMetresPerNauticalMile = 1852.0;
	}

	const char* RouteAlarmName(RouteAlarm alarm)
	{
		switch (alarm)
		{
		case RouteAlarm::OffTrack: return "Off track";
		case RouteAlarm::WaypointApproach: return "Waypoint approach";
		case RouteAlarm::EndOfRoute: return "End of route";
		}
		return "";
	}

	std::optional<RouteMonitorState> MonitorRoute(std::span<const Waypoint> route, const RouteMonitorInput& input)
	{
		if (!input.targetIndex || *input.targetIndex == 0 || *input.targetIndex >= route.size())
		{
			return std::nullopt;
		}
		const std::size_t index = *input.targetIndex;
		const Waypoint& target = route[index];
		const Waypoint& from = route[index - 1];
		if (target.type == WaypointType::Start)
		{
			return std::nullopt;
		}
		const OwnShipFix& fix = input.fix;
		double xteMiles = CrossTrackDistance(from.position, target.position, fix.position);
		double limitMiles = xteMiles < 0.0 ? target.xtlPort : target.xtlStarboard;
		// Rounding the waypoint she leaves one line for the other; her error is against the one she is closer to.
		if (input.alteringCourse && index + 1 < route.size() && route[index + 1].type != WaypointType::Start)
		{
			const Waypoint& next = route[index + 1];
			const double nextXte = CrossTrackDistance(target.position, next.position, fix.position);
			if (std::abs(nextXte) < std::abs(xteMiles))
			{
				xteMiles = nextXte;
				limitMiles = nextXte < 0.0 ? next.xtlPort : next.xtlStarboard;
			}
		}

		RouteMonitorState state;
		state.activeLeg = index;
		state.xte = xteMiles * kMetresPerNauticalMile;
		state.xteLimit = limitMiles * kMetresPerNauticalMile;
		const RhumbLeg toWaypoint = RhumbLegBetween(fix.position, target.position);
		state.dtw = toWaypoint.distance;
		state.btw = toWaypoint.bearing;
		state.course = RhumbLegBetween(from.position, target.position).bearing;
		if (fix.sog > 0.05)
		{
			state.ttg = (state.dtw / fix.sog) * 3600.0;
			state.eta = fix.time + *state.ttg;
		}
		state.distanceToWheelOver = input.distanceToWheelOver;

		const auto runMiles = [&fix](double minutes) { return (fix.sog * minutes) / 60.0; };
		if (limitMiles > 0.0 && std::abs(xteMiles) > limitMiles)
		{
			state.alarms.push_back(RouteAlarm::OffTrack);
		}
		if (input.distanceToWheelOver && target.type == WaypointType::Intermediate
			&& *input.distanceToWheelOver <= runMiles(input.settings.approachMinutes))
		{
			state.alarms.push_back(RouteAlarm::WaypointApproach);
		}
		if (target.type == WaypointType::End && state.dtw <= runMiles(input.settings.endOfRouteMinutes))
		{
			state.alarms.push_back(RouteAlarm::EndOfRoute);
		}
		return state;
	}

	std::vector<LegCorridor> RouteMonitorAreas(std::span<const Waypoint> route, std::optional<std::size_t> activeLeg)
	{
		std::vector<LegCorridor> areas;
		if (!activeLeg)
		{
			return areas;
		}
		RouteCorridor corridor = RouteCorridorOf(route);
		for (LegCorridor& leg : corridor.legs)
		{
			if (leg.legIndex == *activeLeg || leg.legIndex == *activeLeg + 1)
			{
				areas.push_back(std::move(leg));
			}
		}
		return areas;
	}
}
