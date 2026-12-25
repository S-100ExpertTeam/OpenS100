#pragma once
// Following a route: which waypoint is next, when to put the wheel over for the turn at it,
// and what course and rate of turn to ask of whoever steers.
//
// On a leg the tracker aims the ship at the next waypoint. At the wheel-over point - the
// tangent of the planned turn, plus the distance the ship runs before her head answers - it
// orders the course of the next leg and caps the rate of turn at what the planned radius
// calls for. The turn is over when the ship is past the wheel-over distance again, or already
// within that of the next waypoint. At the last waypoint, within the arrival radius, the
// route is done.
//
// Ported from opens100-web packages/core/src/route/route-tracker.ts.
#include "OwnShipFix.h"
#include "Route.h"

#include <optional>

namespace s100::route
{
	// What of the ship's handling the tracker reckons with.
	struct ShipHandling
	{
		double maxRateOfTurn = 90.0;      // degrees a minute
		double turnTimeConstant = 6.0;    // seconds her rate of turn takes to build
	};

	struct RouteTrackerSettings
	{
		// Nautical miles from the last waypoint within which the route is done.
		double arrivalRadius = 0.3;
	};

	struct RouteTrackingResult
	{
		// Index of the waypoint being made for; none once the route is done or when there is none.
		std::optional<std::size_t> targetIndex;
		bool alteringCourse = false;
		// Degrees true to steer; none to leave the course as it is.
		std::optional<double> commandedHeading;
		// Degrees a minute the turn may use; none to leave the limit as it is.
		std::optional<double> commandedRateOfTurnLimit;
		// Knots the leg is planned at; none on no leg.
		std::optional<double> commandedSpeed;
		// Nautical miles to the wheel-over point of the turn at the target; none without a turn to make.
		std::optional<double> distanceToWheelOver;
		bool arrived = false;
	};

	// Nautical miles before the waypoint at which the wheel goes over: the tangent distance of
	// the turn for the planned radius, plus what the ship runs while her rate of turn builds.
	[[nodiscard]] double WheelOverDistance(double speed, double radius, const ShipHandling& handling, Position from, Position at, Position to);

	class RouteTracker
	{
	public:
		// The route is copied: the tracker follows it as it was when the watch began.
		explicit RouteTracker(Route route, ShipHandling handling = {}, RouteTrackerSettings settings = {}, std::size_t startAt = 1);

		[[nodiscard]] std::optional<std::size_t> TargetIndex() const { return target; }
		[[nodiscard]] bool AlteringCourse() const { return altering; }
		[[nodiscard]] const Route& TrackedRoute() const { return route; }

		// Makes for another waypoint; the turn in hand, if any, is forgotten.
		void SetTargetIndex(std::size_t index);

		RouteTrackingResult Update(const OwnShipFix& fix);

	private:
		Route route;
		ShipHandling handling;
		RouteTrackerSettings settings;
		std::optional<std::size_t> target;
		bool altering = false;
	};
}
