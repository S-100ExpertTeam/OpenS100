// The turn at a waypoint (Route/Turn.h).
// The cases of opens100-web packages/core/test/route-turn.test.ts.
#include <gtest/gtest.h>

#include "Route/Turn.h"
#include "RouteTestSupport.h"

#include <cmath>
#include <numbers>

using namespace s100::route;
using namespace route_test;

namespace
{
	const Position kAt = At(37, 126.5);

	// Minutes of arc north and east of kAt, as a position.
	Position Near(double north, double east)
	{
		return Offset(kAt, north, east);
	}

	double Distance(Position from, Position to)
	{
		return RhumbLegBetween(from, to).distance;
	}

	double Bearing(Position from, Position to)
	{
		return RhumbLegBetween(from, to).bearing;
	}
}

TEST(RouteTurn, AngleIsPositiveToStarboardAndNegativeToPort)
{
	EXPECT_NEAR(TurnAngle(Near(-5, 0), kAt, Near(0, 5)), 90.0, 1e-6);
	EXPECT_NEAR(TurnAngle(Near(-5, 0), kAt, Near(0, -5)), -90.0, 1e-6);
	EXPECT_NEAR(TurnAngle(Near(-5, 0), kAt, Near(5, 0)), 0.0, 1e-6);
}

TEST(RouteTurn, AngleTakesTheShortWayRound)
{
	// North, then south-south-west: 200 degrees to starboard is 160 to port.
	EXPECT_NEAR(TurnAngle(Near(-5, 0), kAt, Near(-5, -1.82)), -160.0, 0.5);
}

TEST(RouteTurn, PutsTheTangentRTanHalfTheAngleFromTheWaypoint)
{
	EXPECT_NEAR(TurnPointToWaypointDistance(1, 90), 1.0, 1e-9);
	EXPECT_NEAR(TurnPointToWaypointDistance(2, 60), 2.0 / std::sqrt(3.0), 1e-9);
	EXPECT_NEAR(TurnPointToWaypointDistance(1, -90), 1.0, 1e-9);
}

TEST(RouteTurn, GivesTheRateOfTurnARadiusCallsForAtASpeed)
{
	// A mile radius at 12 knots: 2 pi miles of circle in 2 pi / 12 hours, 360 degrees in 31.4 minutes.
	EXPECT_NEAR(RateOfTurnForRadius(12, 1), 360.0 / ((2.0 * std::numbers::pi) / 12.0 * 60.0), 1e-6);
	EXPECT_TRUE(std::isinf(RateOfTurnForRadius(12, 0)));
}

TEST(RouteTurn, LaysTheArcTangentToBothLegsAtTheTangentDistance)
{
	const auto turn = TurnGeometryAt(Near(-5, 0), kAt, Near(0, 5), 1);
	ASSERT_TRUE(turn.has_value());
	EXPECT_NEAR(turn->tangentDistance, 1.0, 1e-6);
	EXPECT_NEAR(Distance(turn->start, kAt), 1.0, 1e-3);
	EXPECT_NEAR(Distance(turn->end, kAt), 1.0, 1e-3);
	EXPECT_NEAR(Bearing(kAt, turn->start), 180.0, 0.05);
	EXPECT_NEAR(Bearing(kAt, turn->end), 90.0, 0.05);
	ASSERT_EQ(turn->arc.size(), 33u);
	EXPECT_EQ(turn->arc.front(), turn->start);
	EXPECT_EQ(turn->arc.back(), turn->end);
	for (const Position& point : turn->arc)
	{
		EXPECT_NEAR(Distance(point, turn->centre), 1.0, 1e-3);
	}
	// The centre is inside the turn, to starboard of the course.
	EXPECT_LT(turn->centre.lat, kAt.lat);
	EXPECT_GT(turn->centre.lon, kAt.lon);
}

TEST(RouteTurn, HasNoArcForAStraightCourseNoRadiusOrALegTooShortForTheTangent)
{
	EXPECT_FALSE(TurnGeometryAt(Near(-5, 0), kAt, Near(5, 0), 1).has_value());
	EXPECT_FALSE(TurnGeometryAt(Near(-5, 0), kAt, Near(0, 5), 0).has_value());
	EXPECT_FALSE(TurnGeometryAt(Near(-0.5, 0), kAt, Near(0, 5), 1).has_value());
}
