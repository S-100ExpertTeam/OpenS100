#pragma once
// Where own ship is, as whatever watches her against a route needs it: a fix with a time, a
// position, a heading if there is a gyro, and the course and speed made good. The route
// tracker and the route monitor read nothing else of the ship, so they read the same from a
// simulated ship and from a sensor feed.
//
// Ported from opens100-web packages/core/src/own-ship-fix.ts. The time is in seconds on any
// clock that only goes forward, not epoch milliseconds.
#include "S421Model.h"

#include <optional>

namespace s100::route
{
	struct OwnShipFix
	{
		double time = 0.0;                  // seconds
		Position position;
		std::optional<double> heading;      // degrees true; none without a heading sensor
		double cog = 0.0;                   // course over the ground, degrees true
		double sog = 0.0;                   // speed over the ground, knots
		std::optional<double> rot;          // degrees a minute, to starboard positive; none when not sensed
	};
}
