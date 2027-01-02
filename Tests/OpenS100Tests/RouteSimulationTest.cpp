// A route sailed as planned, for a simulated own ship (Route/RouteSimulation.h).
#include <gtest/gtest.h>

#include "RouteTestSupport.h"

#include "Route/RouteSimulation.h"

using namespace s100::route;
using route_test::At;
using route_test::Offset;

namespace
{
	// Ten miles north at 10 knots, then five miles east at 5 knots.
	Route TwoLegs()
	{
		const Position start = At(35.0, 129.0);
		const Position turn = Offset(start, 10.0, 0.0);
		return { route_test::StartAt(start), route_test::MiddleAt(turn, 0.2, 0.5, 10.0), route_test::EndAt(Offset(turn, 0.0, 5.0), 0.5, 5.0) };
	}
}

TEST(RouteSimulation, PutsTheShipOnTheLegItHasReached)
{
	const Route route = TwoLegs();

	const auto atStart = RouteProgressAt(route, -3.0);
	ASSERT_TRUE(atStart);
	EXPECT_EQ(atStart->position, route[0].position);
	EXPECT_EQ(atStart->toIndex, 1u);
	EXPECT_FALSE(atStart->finished);

	const auto onFirst = RouteProgressAt(route, 4.0);
	ASSERT_TRUE(onFirst);
	EXPECT_NEAR(onFirst->course, 0.0, 1e-6);
	EXPECT_NEAR(onFirst->position.lat, Offset(route[0].position, 4.0, 0.0).lat, 1e-9);
	EXPECT_NEAR(onFirst->position.lon, 129.0, 1e-9);
	EXPECT_DOUBLE_EQ(onFirst->speed, 10.0);

	const auto onSecond = RouteProgressAt(route, 12.0);
	ASSERT_TRUE(onSecond);
	EXPECT_EQ(onSecond->toIndex, 2u);
	EXPECT_NEAR(onSecond->course, 90.0, 1e-3);
	EXPECT_NEAR(onSecond->position.lat, route[1].position.lat, 1e-6);
	EXPECT_GT(onSecond->position.lon, route[1].position.lon);
	EXPECT_LT(onSecond->position.lon, route[2].position.lon);
	EXPECT_DOUBLE_EQ(onSecond->speed, 5.0);

	const auto past = RouteProgressAt(route, 99.0);
	ASSERT_TRUE(past);
	EXPECT_TRUE(past->finished);
	EXPECT_EQ(past->position, route[2].position);

	EXPECT_FALSE(RouteProgressAt(Route{ route[0] }, 1.0)) << "one waypoint is no route to sail";
}

TEST(RouteSimulation, AdvancesAtThePlannedSpeedOfEachLeg)
{
	const Route route = TwoLegs();
	const double length = RouteDistance(route);
	ASSERT_NEAR(length, 15.0, 1e-6);

	// Half an hour at 10 knots.
	EXPECT_NEAR(AdvanceAlongRoute(route, 0.0, 1800.0, 12.0), 5.0, 1e-9);
	// From a mile before the turn: six minutes to it at 10 knots, then twelve at 5 knots.
	EXPECT_NEAR(AdvanceAlongRoute(route, 9.0, 18.0 * 60.0, 12.0), 11.0, 1e-6);
	// Not past the end.
	EXPECT_NEAR(AdvanceAlongRoute(route, 14.0, 36000.0, 12.0), length, 1e-9);
	EXPECT_NEAR(AdvanceAlongRoute(route, 3.0, 0.0, 12.0), 3.0, 1e-12);

	// A leg without a speed is sailed at the speed given.
	Route unplanned = route;
	unplanned[1].speed = 0.0;
	EXPECT_NEAR(AdvanceAlongRoute(unplanned, 0.0, 1800.0, 12.0), 6.0, 1e-9);
	EXPECT_NEAR(AdvanceAlongRoute(unplanned, 0.0, 1800.0, 0.0), 0.0, 1e-12) << "and not at all when none is";
}
