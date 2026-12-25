// Following a route (Route/RouteTracker.h).
// The cases of opens100-web packages/core/test/route-tracker.test.ts.
#include <gtest/gtest.h>

#include "RouteTestSupport.h"

#include "Route/RouteTracker.h"
#include "Route/Turn.h"

#include <numbers>

using namespace s100::route;
using route_test::At;

namespace
{
	const Position kOrigin = At(37, 126.5);

	// Minutes of arc north and east of the origin, as a position.
	Position Near(double north, double east)
	{
		return route_test::Offset(kOrigin, north, east);
	}

	OwnShipFix Fix(Position position, double cog = 0.0, double sog = 10.0)
	{
		OwnShipFix fix;
		fix.position = position;
		fix.heading = cog;
		fix.cog = cog;
		fix.sog = sog;
		fix.rot = 0.0;
		return fix;
	}

	// North five miles, east five miles, then north again three: two turns of 90 degrees.
	Route TheRoute()
	{
		return { route_test::StartAt(kOrigin), route_test::MiddleAt(Near(5, 0), 0.5), route_test::MiddleAt(Near(5, 5), 0.5),
			route_test::EndAt(Near(8, 5)) };
	}

	const ShipHandling kHandling;
}

TEST(RouteTracker, WheelOverIsTheTangentOfTheTurnPlusTheRunWhileTheHeadAnswers)
{
	const double distance = WheelOverDistance(10, 0.5, kHandling, kOrigin, Near(5, 0), Near(5, 5));
	const double lag = (kHandling.turnTimeConstant * 0.35 * 10) / 3600;
	EXPECT_NEAR(distance, lag + TurnPointToWaypointDistance(0.5, 90), 1e-3);
	EXPECT_NEAR(WheelOverDistance(10, 0.5, kHandling, kOrigin, Near(5, 0), Near(10, 0)), lag, 1e-6);
}

TEST(RouteTracker, MakesForTheSecondWaypointFirstAimingTheShipAtItAtThePlannedSpeed)
{
	RouteTracker tracker(TheRoute());
	EXPECT_EQ(tracker.TargetIndex(), 1u);
	const auto result = tracker.Update(Fix(Near(1, 0.2)));
	EXPECT_EQ(result.targetIndex, 1u);
	EXPECT_FALSE(result.alteringCourse);
	EXPECT_EQ(result.commandedSpeed, 10.0);
	// The waypoint lies a little to port of a ship east of the line.
	EXPECT_GT(*result.commandedHeading, 355.0);
	EXPECT_GT(*result.distanceToWheelOver, 3.0);
	EXPECT_FALSE(result.arrived);
}

TEST(RouteTracker, PutsTheWheelOverAtTheWheelOverPointOntoTheNextCourseWithinThePlannedRateOfTurn)
{
	RouteTracker tracker(TheRoute());
	const double wheelOver = WheelOverDistance(10, 0.5, kHandling, kOrigin, Near(5, 0), Near(5, 5));
	const auto before = tracker.Update(Fix(Near(5 - wheelOver - 0.05, 0)));
	EXPECT_FALSE(before.alteringCourse);
	const auto turning = tracker.Update(Fix(Near(5 - wheelOver + 0.01, 0)));
	EXPECT_TRUE(turning.alteringCourse);
	EXPECT_NEAR(*turning.commandedHeading, 90.0, 0.05);
	EXPECT_NEAR(*turning.commandedRateOfTurnLimit, (10 / 0.5) * (180 / std::numbers::pi) / 60, 1e-3);
	EXPECT_EQ(turning.targetIndex, 1u);
}

TEST(RouteTracker, MovesOnToTheNextWaypointOnceTheTurnIsBehindHer)
{
	RouteTracker tracker(TheRoute());
	const double wheelOver = WheelOverDistance(10, 0.5, kHandling, kOrigin, Near(5, 0), Near(5, 5));
	tracker.Update(Fix(Near(5 - wheelOver + 0.01, 0)));
	// Round the corner and off down the second leg, past the wheel-over distance from the first waypoint.
	const auto after = tracker.Update(Fix(Near(5, wheelOver + 0.1), 90));
	EXPECT_FALSE(after.alteringCourse);
	EXPECT_EQ(after.targetIndex, 2u);
	EXPECT_EQ(after.commandedRateOfTurnLimit, kHandling.maxRateOfTurn);
	EXPECT_NEAR(*tracker.Update(Fix(Near(5, 2), 90)).commandedHeading, 90.0, 0.05);
}

TEST(RouteTracker, ArrivesWithinTheArrivalRadiusOfTheLastWaypointAndHasNothingToSayAfter)
{
	RouteTracker tracker(TheRoute(), kHandling, RouteTrackerSettings{ 0.3 }, 3);
	EXPECT_FALSE(tracker.Update(Fix(Near(7.5, 5))).arrived);
	const auto done = tracker.Update(Fix(Near(7.8, 5)));
	EXPECT_TRUE(done.arrived);
	EXPECT_FALSE(done.targetIndex.has_value());
	const auto after = tracker.Update(Fix(Near(7.9, 5)));
	EXPECT_FALSE(after.targetIndex.has_value());
	EXPECT_FALSE(after.commandedHeading.has_value());
	EXPECT_FALSE(after.arrived);
}

TEST(RouteTracker, CanBeToldWhichWaypointToMakeFor)
{
	RouteTracker tracker(TheRoute());
	tracker.SetTargetIndex(2);
	EXPECT_EQ(tracker.TargetIndex(), 2u);
	tracker.SetTargetIndex(0);
	EXPECT_EQ(tracker.TargetIndex(), 2u);
	tracker.SetTargetIndex(9);
	EXPECT_EQ(tracker.TargetIndex(), 2u);
}

TEST(RouteTracker, HasNoTargetForARouteTooShortToSail)
{
	EXPECT_FALSE(RouteTracker(Route{ route_test::StartAt(kOrigin) }).TargetIndex().has_value());
}
