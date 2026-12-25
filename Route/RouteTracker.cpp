#include "RouteTracker.h"

#include "Turn.h"

#include <algorithm>
#include <utility>

namespace s100::route
{
	double WheelOverDistance(double speed, double radius, const ShipHandling& handling, Position from, Position at, Position to)
	{
		const double turn = TurnAngle(from, at, to);
		const double lag = (handling.turnTimeConstant * 0.35 * speed) / 3600.0;
		return lag + (turn == 0.0 ? 0.0 : TurnPointToWaypointDistance(radius, turn));
	}

	RouteTracker::RouteTracker(Route trackedRoute, ShipHandling shipHandling, RouteTrackerSettings trackerSettings, std::size_t startAt)
		: route(std::move(trackedRoute)), handling(shipHandling), settings(trackerSettings)
	{
		if (startAt > 0 && route.size() > startAt)
		{
			target = startAt;
		}
	}

	void RouteTracker::SetTargetIndex(std::size_t index)
	{
		if (index > 0 && index < route.size())
		{
			target = index;
			altering = false;
		}
	}

	RouteTrackingResult RouteTracker::Update(const OwnShipFix& fix)
	{
		RouteTrackingResult result;
		result.targetIndex = target;
		result.alteringCourse = altering;
		if (!target)
		{
			return result;
		}
		const std::size_t index = *target;
		const Waypoint& waypoint = route[index];
		if (waypoint.type == WaypointType::Start)
		{
			return result;
		}
		result.commandedSpeed = waypoint.speed;
		const double distance = RhumbLegBetween(fix.position, waypoint.position).distance;
		const Waypoint& previous = route[index - 1];

		if (waypoint.type == WaypointType::End)
		{
			if (distance <= settings.arrivalRadius)
			{
				target.reset();
				result.targetIndex.reset();
				result.arrived = true;
				return result;
			}
		}
		else if (index + 1 < route.size())
		{
			const Waypoint& next = route[index + 1];
			const double wheelOver = WheelOverDistance(waypoint.speed, waypoint.radius, handling, previous.position, waypoint.position, next.position);
			result.distanceToWheelOver = (std::max)(0.0, distance - wheelOver);
			if (!altering && distance <= wheelOver)
			{
				// At the wheel-over point: the course of the next leg, no faster than the planned radius allows.
				altering = true;
				result.alteringCourse = true;
				result.commandedHeading = RhumbLegBetween(waypoint.position, next.position).bearing;
				result.commandedRateOfTurnLimit = (std::min)(RateOfTurnForRadius(fix.sog, waypoint.radius), handling.maxRateOfTurn);
			}
		}

		if (altering)
		{
			const std::size_t nextIndex = index + 1;
			if (nextIndex < route.size() && waypoint.type == WaypointType::Intermediate)
			{
				const Waypoint& next = route[nextIndex];
				const double wheelOver = WheelOverDistance(waypoint.speed, waypoint.radius, handling, previous.position, waypoint.position, next.position);
				bool finished = distance > wheelOver;
				// Already inside the wheel-over distance of the next turn: that turn is next.
				if (!finished && next.type == WaypointType::Intermediate && nextIndex + 1 < route.size())
				{
					const Waypoint& afterNext = route[nextIndex + 1];
					const double nextWheelOver = WheelOverDistance(next.speed, next.radius, handling, waypoint.position, next.position, afterNext.position);
					if (RhumbLegBetween(fix.position, next.position).distance <= nextWheelOver)
					{
						finished = true;
					}
				}
				if (finished)
				{
					altering = false;
					result.alteringCourse = false;
					target = nextIndex;
					result.targetIndex = nextIndex;
					result.commandedRateOfTurnLimit = handling.maxRateOfTurn;
				}
				else
				{
					result.commandedHeading = RhumbLegBetween(waypoint.position, next.position).bearing;
					result.commandedRateOfTurnLimit = (std::min)(RateOfTurnForRadius(fix.sog, waypoint.radius), handling.maxRateOfTurn);
				}
			}
			else
			{
				altering = false;
				result.alteringCourse = false;
			}
		}
		else
		{
			// On the leg: straight at the waypoint, which brings her back onto the line after any set.
			result.commandedHeading = RhumbLegBetween(fix.position, waypoint.position).bearing;
		}
		return result;
	}
}
