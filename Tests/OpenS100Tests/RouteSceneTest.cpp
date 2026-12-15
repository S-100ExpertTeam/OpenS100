// What is drawn of a route (Route/RouteScene.h) and what of it lies under a pixel
// (Route/RouteHitTest.h).
#include <gtest/gtest.h>

#include "Route/RouteHitTest.h"
#include "Route/RouteScene.h"
#include "RouteTestSupport.h"

#include <algorithm>
#include <array>
#include <limits>

using namespace s100::route;
using namespace route_test;

namespace
{
	// UTF-8, written as bytes: the tests do not depend on what the compiler takes the source for.
	const std::string kDegree = "\xC2\xB0";
	const std::string kPrime = "\xE2\x80\xB2";
	const std::string kDot = "\xC2\xB7";

	const Position kOrigin = At(37, 126.5);

	// North five miles, then east five, turning half a mile off the corner.
	Route Dogleg()
	{
		return { StartAt(kOrigin), MiddleAt(Offset(kOrigin, 5, 0), 0.5), EndAt(Offset(kOrigin, 5, 5)) };
	}

	std::vector<const RouteSceneItem*> Of(const std::vector<RouteSceneItem>& scene, RouteSceneKind kind)
	{
		std::vector<const RouteSceneItem*> items;
		for (const auto& item : scene)
		{
			if (item.kind == kind)
			{
				items.push_back(&item);
			}
		}
		return items;
	}

	// A hundred pixels to the minute of latitude, north up, the origin at (500, 500).
	std::optional<RoutePixel> Project(Position position)
	{
		return RoutePixel{ (position.lon - kOrigin.lon) * 6000.0 + 500.0, (kOrigin.lat - position.lat) * 6000.0 + 500.0 };
	}

	RoutePixel PixelOf(Position position)
	{
		return *Project(position);
	}
}

TEST(RouteScene, IsEmptyForNoRoute)
{
	EXPECT_TRUE(BuildRouteScene(Route{}).empty());
}

TEST(RouteScene, HasTheLimitsUnderTheLegsUnderTheWaypoints)
{
	const Route route = Dogleg();
	const auto scene = BuildRouteScene(route);
	using enum RouteSceneKind;
	EXPECT_EQ(Of(scene, Limit).size(), 5u);   // port: line, arc, line; starboard: two lines
	EXPECT_EQ(Of(scene, Leg).size(), 2u);
	EXPECT_EQ(Of(scene, LegLabel).size(), 2u);
	EXPECT_EQ(Of(scene, Turn).size(), 1u);
	EXPECT_EQ(Of(scene, Waypoint).size(), 3u);
	EXPECT_EQ(scene.front().kind, Limit);
	EXPECT_EQ(scene.back().kind, Waypoint);

	// The order of drawing: no limit after a leg, no leg after a waypoint.
	const auto rank = [](RouteSceneKind kind) { return kind == Limit ? 0 : kind == Waypoint ? 2 : 1; };
	EXPECT_TRUE(std::is_sorted(scene.begin(), scene.end(), [&](const auto& a, const auto& b) { return rank(a.kind) < rank(b.kind); }));
}

TEST(RouteScene, EndsTheLegsWhereTheTurnBeginsAndEnds)
{
	const Route route = Dogleg();
	const auto scene = BuildRouteScene(route);
	const auto legs = Of(scene, RouteSceneKind::Leg);
	const auto turns = Of(scene, RouteSceneKind::Turn);
	ASSERT_EQ(legs.size(), 2u);
	ASSERT_EQ(turns.size(), 1u);
	EXPECT_EQ(legs[0]->index, 1u);
	EXPECT_EQ(legs[1]->index, 2u);
	EXPECT_EQ(turns[0]->index, 1u);
	EXPECT_EQ(legs[0]->positions.front(), route[0].position);
	EXPECT_EQ(legs[0]->positions.back(), turns[0]->positions.front());
	EXPECT_EQ(legs[1]->positions.front(), turns[0]->positions.back());
	EXPECT_EQ(legs[1]->positions.back(), route[2].position);
	// A right angle on a half mile radius: the tangent is half a mile short of the waypoint.
	EXPECT_NEAR(RhumbLegBetween(legs[0]->positions.back(), route[1].position).distance, 0.5, 1e-3);
}

TEST(RouteScene, LabelsALegWithItsCourseOverItsLengthSpeedAndRateOfTurn)
{
	const auto scene = BuildRouteScene(Dogleg());
	const auto labels = Of(scene, RouteSceneKind::LegLabel);
	ASSERT_EQ(labels.size(), 2u);
	EXPECT_EQ(labels[0]->upper, "000" + kDegree);
	// Ten knots round half a mile: twenty radians an hour, 19.1 degrees a minute.
	EXPECT_EQ(labels[0]->lower, "5.00 NM " + kDot + " 10.0 kn " + kDot + " 19.1" + kDegree + "/min");
	EXPECT_NEAR(labels[0]->bearing, 0.0, 1e-6);
	ASSERT_EQ(labels[0]->positions.size(), 1u);
	EXPECT_NEAR(labels[0]->positions[0].lat, Offset(kOrigin, 2.5, 0).lat, 1e-6);

	EXPECT_EQ(labels[1]->upper, "090" + kDegree);
	EXPECT_TRUE(labels[1]->lower.ends_with(" " + kDot + " 10.0 kn")) << labels[1]->lower;
}

TEST(RouteScene, NamesTheWaypoints)
{
	Route route = Dogleg();
	route[1].name = "Pilot";
	const auto scene = BuildRouteScene(route);
	const auto waypoints = Of(scene, RouteSceneKind::Waypoint);
	ASSERT_EQ(waypoints.size(), 3u);
	EXPECT_EQ(waypoints[0]->name, "");
	EXPECT_EQ(waypoints[1]->name, "Pilot");
	EXPECT_EQ(waypoints[1]->index, 1u);
	EXPECT_EQ(waypoints[1]->positions, std::vector{ route[1].position });
}

TEST(RouteScene, DrawsAnActionPointWithTheRingItIsDueWithin)
{
	ActionPoint report;
	report.position = Offset(kOrigin, 2, 0);
	report.requiredAction = "Report";
	report.name = "VTS";
	report.radius = 1.0;
	ActionPoint bare;
	bare.position = Offset(kOrigin, 4, 0);

	const std::array points{ report, bare };
	const auto scene = BuildRouteScene(Dogleg(), points);
	const auto rings = Of(scene, RouteSceneKind::ActionRadius);
	const auto marks = Of(scene, RouteSceneKind::ActionPoint);
	ASSERT_EQ(rings.size(), 1u);
	EXPECT_EQ(rings[0]->index, 0u);
	EXPECT_EQ(rings[0]->positions.size(), 73u);
	for (const Position& point : rings[0]->positions)
	{
		EXPECT_NEAR(RhumbLegBetween(report.position, point).distance, 1.0, 1e-3);
	}
	ASSERT_EQ(marks.size(), 2u);
	EXPECT_EQ(marks[0]->action, "Report");
	EXPECT_EQ(marks[0]->name, "VTS");
	EXPECT_EQ(marks[1]->action, "Action");
	EXPECT_EQ(marks[1]->index, 1u);
	EXPECT_EQ(scene.back().kind, RouteSceneKind::ActionPoint);
}

TEST(RouteScene, WritesABearingInThreeDigits)
{
	EXPECT_EQ(FormatRouteBearing(45), "045" + kDegree);
	EXPECT_EQ(FormatRouteBearing(-90), "270" + kDegree);
	EXPECT_EQ(FormatRouteBearing(359.7), "000" + kDegree);
	EXPECT_EQ(FormatRouteBearing(45.46, 1), "045.5" + kDegree);
	EXPECT_EQ(FormatRouteBearing(std::numeric_limits<double>::quiet_NaN()), "000" + kDegree);
}

TEST(RouteScene, WritesADistanceInMilesAndAShortOneInMetres)
{
	EXPECT_EQ(FormatRouteDistance(12.34), "12.34 NM");
	EXPECT_EQ(FormatRouteDistance(0.1), "0.10 NM");
	EXPECT_EQ(FormatRouteDistance(0.05), "93 m");
	EXPECT_EQ(FormatRouteDistance(std::numeric_limits<double>::infinity()), "\xE2\x80\x94");
}

TEST(RouteScene, WritesAPositionInDegreesAndMinutes)
{
	EXPECT_EQ(FormatRoutePosition(At(37, 126.5)), "37" + kDegree + "00.000" + kPrime + "N  126" + kDegree + "30.000" + kPrime + "E");
	EXPECT_EQ(FormatRoutePosition(At(-5.5, -0.25), 1), "05" + kDegree + "30.0" + kPrime + "S  000" + kDegree + "15.0" + kPrime + "W");
	// Minutes that round up to sixty carry into the degrees.
	EXPECT_EQ(FormatRoutePosition(At(36.99999999, 126.5)), "37" + kDegree + "00.000" + kPrime + "N  126" + kDegree + "30.000" + kPrime + "E");
}

TEST(RouteScene, LabelsAWaypointWithItsNumberAndName)
{
	EXPECT_EQ(WaypointLabel(2, ""), "WP 3");
	EXPECT_EQ(WaypointLabel(0, "Pilot"), "WP 1\nPilot");
}

TEST(RouteHitTest, FindsTheWaypointUnderThePixel)
{
	const Route route = Dogleg();
	const auto scene = BuildRouteScene(route);
	const std::array kinds{ RouteSceneKind::Waypoint };
	RoutePixel pixel = PixelOf(route[1].position);
	pixel.x += 3;
	pixel.y -= 4;
	const auto hit = HitTestRoute(scene, pixel, Project, kinds);
	ASSERT_TRUE(hit.has_value());
	EXPECT_EQ(hit->kind, RouteSceneKind::Waypoint);
	EXPECT_EQ(hit->index, 1u);
	EXPECT_NEAR(hit->distance, 5.0, 1e-6);

	pixel.x += 10;
	EXPECT_FALSE(HitTestRoute(scene, pixel, Project, kinds).has_value());
	EXPECT_TRUE(HitTestRoute(scene, pixel, Project, kinds, 20.0).has_value());
}

TEST(RouteHitTest, FindsALegAlongItsLineAndOnlyTheKindsAskedFor)
{
	const Route route = Dogleg();
	const auto scene = BuildRouteScene(route);
	RoutePixel pixel = PixelOf(Offset(kOrigin, 2, 0));
	pixel.x += 4;

	const std::array legs{ RouteSceneKind::Leg };
	const auto hit = HitTestRoute(scene, pixel, Project, legs);
	ASSERT_TRUE(hit.has_value());
	EXPECT_EQ(hit->kind, RouteSceneKind::Leg);
	EXPECT_EQ(hit->index, 1u);
	EXPECT_NEAR(hit->distance, 4.0, 1e-6);

	const std::array waypoints{ RouteSceneKind::Waypoint };
	EXPECT_FALSE(HitTestRoute(scene, pixel, Project, waypoints).has_value());

	// Half a mile off the leg is its limit, not the leg.
	const RoutePixel onLimit = PixelOf(Offset(kOrigin, 2, 0.5));
	EXPECT_FALSE(HitTestRoute(scene, onLimit, Project, legs).has_value());
	const std::array either{ RouteSceneKind::Leg, RouteSceneKind::Limit };
	const auto limit = HitTestRoute(scene, onLimit, Project, either);
	ASSERT_TRUE(limit.has_value());
	EXPECT_EQ(limit->kind, RouteSceneKind::Limit);
	EXPECT_EQ(limit->index, 1u);
}

TEST(RouteHitTest, TakesTheNearestOfTheKinds)
{
	const Route route = Dogleg();
	const auto scene = BuildRouteScene(route);
	// At the first waypoint the leg begins too: the waypoint is no further, and is asked for first.
	const std::array kinds{ RouteSceneKind::Waypoint, RouteSceneKind::Leg };
	RoutePixel pixel = PixelOf(Offset(kOrigin, 1, 0));
	pixel.x += 2;
	const auto hit = HitTestRoute(scene, pixel, Project, kinds, 200.0);
	ASSERT_TRUE(hit.has_value());
	EXPECT_EQ(hit->kind, RouteSceneKind::Leg);
	EXPECT_NEAR(hit->distance, 2.0, 1e-6);
}

TEST(RouteHitTest, NeverHitsALabelOrWhatTheViewCannotShow)
{
	const Route route = Dogleg();
	const auto scene = BuildRouteScene(route);
	const std::array labels{ RouteSceneKind::LegLabel };
	EXPECT_FALSE(HitTestRoute(scene, PixelOf(Offset(kOrigin, 2.5, 0)), Project, labels, 50.0).has_value());

	const std::array waypoints{ RouteSceneKind::Waypoint };
	const auto nowhere = [](Position) -> std::optional<RoutePixel> { return std::nullopt; };
	EXPECT_FALSE(HitTestRoute(scene, PixelOf(route[0].position), nowhere, waypoints).has_value());
}
