// The corridor of a route (Route/Corridor.h).
// The cases of opens100-web packages/core/test/route-corridor.test.ts.
#include <gtest/gtest.h>

#include "LatLonUtility/Planar.h"
#include "Route/Corridor.h"
#include "RouteTestSupport.h"

#include <cmath>
#include <numbers>

using namespace s100::route;
using namespace route_test;

namespace
{
	using enum CorridorSide;
	using enum CorridorLineKind;

	const Position kOrigin = At(37, 126.5);

	Position Near(double north, double east, Position origin = kOrigin)
	{
		return Offset(origin, north, east);
	}

	double Distance(Position from, Position to)
	{
		return RhumbLegBetween(from, to).distance;
	}

	double Bearing(Position from, Position to)
	{
		return RhumbLegBetween(from, to).bearing;
	}

	bool Contains(const std::vector<Position>& ring, Position position)
	{
		const s100::planar::MercatorAbout plane(ring.front());
		std::vector<s100::planar::Point> points;
		for (const Position& corner : ring)
		{
			points.push_back(plane.Project(corner));
		}
		return s100::planar::InRing(plane.Project(position), points);
	}

	std::vector<CorridorLineKind> Kinds(const RouteCorridor& corridor, CorridorSide side)
	{
		std::vector<CorridorLineKind> kinds;
		for (const auto& line : corridor.lines)
		{
			if (line.side == side)
			{
				kinds.push_back(line.kind);
			}
		}
		return kinds;
	}

	std::vector<const CorridorLine*> Lines(const RouteCorridor& corridor, CorridorSide side, CorridorLineKind kind)
	{
		std::vector<const CorridorLine*> lines;
		for (const auto& line : corridor.lines)
		{
			if (line.side == side && line.kind == kind)
			{
				lines.push_back(&line);
			}
		}
		return lines;
	}
}

TEST(RouteCorridor, RunsALimitLineEitherSideOfAStraightLeg)
{
	const Route route{ StartAt(kOrigin), EndAt(Near(5, 0)) };
	const auto corridor = RouteCorridorOf(route);
	ASSERT_EQ(corridor.lines.size(), 2u);
	EXPECT_EQ(corridor.lines[0].side, Port);
	EXPECT_EQ(corridor.lines[0].kind, Limit);
	EXPECT_EQ(corridor.lines[1].side, Starboard);
	EXPECT_EQ(corridor.lines[1].kind, Limit);

	const auto& port = corridor.lines[0].positions;
	const auto& starboard = corridor.lines[1].positions;
	EXPECT_NEAR(Bearing(kOrigin, port[0]), 270.0, 1e-3);
	EXPECT_NEAR(Distance(kOrigin, port[0]), 0.5, 1e-4);
	EXPECT_NEAR(Bearing(kOrigin, starboard[0]), 90.0, 1e-3);
	EXPECT_NEAR(Distance(port[1], starboard[1]), 1.0, 1e-4);

	ASSERT_EQ(corridor.legs.size(), 1u);
	const auto& ring = corridor.legs[0].ring;
	ASSERT_EQ(ring.size(), 5u);
	EXPECT_EQ(ring.back(), ring.front());
	EXPECT_TRUE(Contains(ring, Near(2.5, 0.3)));
	EXPECT_FALSE(Contains(ring, Near(2.5, 0.7)));
	EXPECT_FALSE(Contains(ring, Near(-0.2, 0)));
}

TEST(RouteCorridor, CutsTheInsideLinesWhereTheyCrossAndClosesTheOutsideWithAnArc)
{
	// North five miles, then east five: a starboard turn, so port is outside.
	const Route route{ StartAt(kOrigin), MiddleAt(Near(5, 0), 0.5), EndAt(Near(5, 5)) };
	const auto corridor = RouteCorridorOf(route);
	EXPECT_EQ(Kinds(corridor, Port), (std::vector{ Limit, Arc, Limit }));
	EXPECT_EQ(Kinds(corridor, Starboard), (std::vector{ Limit, Limit }));

	// Starboard: both legs' lines end at the one corner, half a mile inside the waypoint each way.
	const auto starboard = Lines(corridor, Starboard, Limit);
	ASSERT_EQ(starboard.size(), 2u);
	EXPECT_EQ(starboard[0]->positions[1], starboard[1]->positions[0]);
	EXPECT_NEAR(Distance(Near(5, 0), starboard[0]->positions[1]), std::numbers::sqrt2 / 2.0, 1e-3);

	// Port: the arc runs from the first line's end round to the second's start, half a mile from
	// the waypoint throughout.
	const auto arcs = Lines(corridor, Port, Arc);
	ASSERT_EQ(arcs.size(), 1u);
	const auto& arc = arcs[0]->positions;
	const auto port = Lines(corridor, Port, Limit);
	ASSERT_EQ(port.size(), 2u);
	EXPECT_NEAR(arc.front().lon, port[0]->positions[1].lon, 1e-6);
	EXPECT_NEAR(arc.back().lat, port[1]->positions[0].lat, 1e-6);
	for (const Position& point : arc)
	{
		EXPECT_NEAR(Distance(Near(5, 0), point), 0.5, 1e-3);
	}

	ASSERT_EQ(corridor.legs.size(), 2u);
	EXPECT_EQ(corridor.legs[0].legIndex, 1u);
	EXPECT_EQ(corridor.legs[1].legIndex, 2u);
	// The second leg's ring holds the arc: a point north-west of the waypoint is in it; beyond the
	// limit north of the leg is not.
	EXPECT_TRUE(Contains(corridor.legs[1].ring, Near(5.3, -0.3)));
	EXPECT_FALSE(Contains(corridor.legs[1].ring, Near(5.7, 1)));
	EXPECT_FALSE(Contains(corridor.legs[0].ring, Near(5.3, -0.3)));
	EXPECT_TRUE(Contains(corridor.legs[1].ring, Near(4.8, 3)));
}

TEST(RouteCorridor, StepsAcrossWhereTheLimitChangesOnAStraightCourse)
{
	const Route route{ StartAt(kOrigin), MiddleAt(Near(5, 0), 0.2, 0.5), EndAt(Near(10, 0), 0.25) };
	const auto corridor = RouteCorridorOf(route);
	const auto portConnectors = Lines(corridor, Port, Connector);
	EXPECT_EQ(portConnectors.size(), 1u);
	EXPECT_EQ(Lines(corridor, Starboard, Connector).size(), 1u);
	ASSERT_FALSE(portConnectors.empty());
	const auto& connector = portConnectors[0]->positions;
	EXPECT_NEAR(Distance(Near(5, 0), connector[0]), 0.5, 1e-3);
	EXPECT_NEAR(Distance(Near(5, 0), connector[1]), 0.25, 1e-3);
	ASSERT_EQ(corridor.legs.size(), 2u);
	EXPECT_TRUE(Contains(corridor.legs[0].ring, Near(2.5, -0.4)));
	EXPECT_FALSE(Contains(corridor.legs[1].ring, Near(7.5, -0.4)));
	EXPECT_TRUE(Contains(corridor.legs[1].ring, Near(7.5, -0.2)));
}

TEST(RouteCorridor, StaysWholeAcrossTheDateLine)
{
	const Position origin = At(0, 179.9);
	const Route route{ StartAt(origin), EndAt(Near(0, 24, origin)) };
	const auto corridor = RouteCorridorOf(route);
	ASSERT_FALSE(corridor.lines.empty());
	const auto& port = corridor.lines[0].positions;
	EXPECT_NEAR(port[0].lon, 179.9, 1e-6);
	// 24 miles east along the equator: a shade under 24 minutes of longitude on the ellipsoid.
	EXPECT_NEAR(port[1].lon, Near(0, 24, origin).lon, 1e-6);
	const auto north = [](double miles) { return Near(miles, 0, At(0, 0)).lat; };
	EXPECT_NEAR(port[0].lat, north(0.5), 1e-6);
	ASSERT_EQ(corridor.legs.size(), 1u);
	EXPECT_TRUE(Contains(corridor.legs[0].ring, At(north(0.3), 180)));
	EXPECT_FALSE(Contains(corridor.legs[0].ring, At(north(0.7), -179.9)));
}

TEST(RouteCorridor, HasNothingForALegOfNoLengthAndNothingForOneWaypoint)
{
	const auto lone = RouteCorridorOf(Route{ StartAt(kOrigin) });
	EXPECT_TRUE(lone.lines.empty());
	EXPECT_TRUE(lone.legs.empty());
	EXPECT_TRUE(RouteCorridorOf(Route{ StartAt(kOrigin), EndAt(kOrigin) }).legs.empty());
}

TEST(RouteCorridor, CrossTrackDistanceIsNegativeToPortAndPositiveToStarboard)
{
	EXPECT_NEAR(CrossTrackDistance(kOrigin, Near(5, 0), Near(2, -0.3)), -0.3, 1e-3);
	EXPECT_NEAR(CrossTrackDistance(kOrigin, Near(5, 0), Near(2, 0.3)), 0.3, 1e-3);
	EXPECT_NEAR(CrossTrackDistance(kOrigin, Near(5, 0), Near(2, 0)), 0.0, 1e-6);
	// Heading east, north is port.
	EXPECT_NEAR(CrossTrackDistance(kOrigin, Near(0, 5), Near(0.3, 2)), -0.3, 1e-3);
}

TEST(RouteCorridor, WidthIsBothLimitsTogether)
{
	EXPECT_NEAR(CorridorWidth(NewEndWaypoint(kOrigin, 1, 0.2, 0.3)), 0.5, 1e-9);
}
