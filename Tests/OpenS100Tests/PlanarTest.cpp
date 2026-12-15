// s100::planar (LatLonUtility/Planar.h): the Mercator plane about a position and the plane
// geometry on it.
#include <gtest/gtest.h>

#include "LatLonUtility/Geodesy.h"
#include "LatLonUtility/Planar.h"

#include <array>

using s100::geodesy::Position;
using namespace s100::planar;

TEST(Planar, ProjectAndUnprojectAreEachOthersInverse)
{
	const MercatorAbout plane(Position{ .lat = 37.0, .lon = 126.5 });
	for (const Position position : { Position{ 37.0, 126.5 }, Position{ 37.4, 127.25 }, Position{ -12.5, 125.0 }, Position{ 72.0, 128.0 } })
	{
		const Position back = plane.Unproject(plane.Project(position));
		EXPECT_NEAR(back.lat, position.lat, 1e-10);
		EXPECT_NEAR(back.lon, position.lon, 1e-10);
	}
	// The reference is the origin of longitudes; the equator of northings.
	EXPECT_DOUBLE_EQ(plane.Project(Position{ 37.0, 126.5 }).x, 0.0);
	EXPECT_NEAR(plane.Project(Position{ 0.0, 126.5 }).y, 0.0, 1e-12);
}

TEST(Planar, LongitudesAreTakenTheShortWayRoundAcrossTheDateLine)
{
	const MercatorAbout plane(Position{ .lat = 0.0, .lon = 179.9 });
	EXPECT_NEAR(plane.Project(Position{ 0.0, -179.9 }).x, 0.2, 1e-12);
	EXPECT_NEAR(plane.Project(Position{ 0.0, 179.5 }).x, -0.4, 1e-12);
	const Position back = plane.Unproject({ 0.2, 0.0 });
	EXPECT_NEAR(back.lon, -179.9, 1e-12);
}

TEST(Planar, ARhumbLineIsStraight)
{
	// The middle of a rhumb line lies on the chord of its ends.
	const Position from{ .lat = 35.0, .lon = 129.0 };
	const auto course = s100::geodesy::RhumbInverse(from, Position{ 38.0, 133.0 });
	const Position middle = s100::geodesy::RhumbDirect(from, course.bearing, course.distance / 2.0);
	const MercatorAbout plane(from);
	const Point a = plane.Project(from);
	const Point b = plane.Project(Position{ 38.0, 133.0 });
	const Point m = plane.Project(middle);
	EXPECT_NEAR(Cross(a, b, m), 0.0, 1e-9);
}

TEST(Planar, ALengthOnThePlaneGrowsWithLatitude)
{
	// A degree of longitude on the equator is a * pi / 180 metres.
	EXPECT_NEAR(PlanarLength(111319.4907932736, 0.0), 1.0, 1e-12);
	// At 60 degrees a parallel is about half as long, so the same metres are twice the degrees.
	EXPECT_NEAR(PlanarLength(111319.4907932736, 60.0), 1.0 / 0.50126, 1e-4);
	EXPECT_DOUBLE_EQ(PlanarLength(1000.0, 37.0), PlanarLength(1000.0, -37.0));
}

TEST(Planar, InRingIsEvenOdd)
{
	const std::array<Point, 4> square{ Point{ 0, 0 }, Point{ 2, 0 }, Point{ 2, 2 }, Point{ 0, 2 } };
	EXPECT_TRUE(InRing({ 1, 1 }, square));
	EXPECT_FALSE(InRing({ 3, 1 }, square));
	EXPECT_FALSE(InRing({ 1, -0.1 }, square));
	// Closed or open, the same.
	const std::array<Point, 5> closed{ Point{ 0, 0 }, Point{ 2, 0 }, Point{ 2, 2 }, Point{ 0, 2 }, Point{ 0, 0 } };
	EXPECT_TRUE(InRing({ 1, 1 }, closed));
	EXPECT_FALSE(InRing({ 1, 1 }, std::span<const Point>{}));
}

TEST(Planar, SegmentsMeetWhereTheyCrossOrTouch)
{
	EXPECT_TRUE(SegmentsMeet({ 0, 0 }, { 2, 2 }, { 0, 2 }, { 2, 0 }));
	EXPECT_FALSE(SegmentsMeet({ 0, 0 }, { 1, 1 }, { 2, 0 }, { 3, 1 }));
	// An end on the other segment counts.
	EXPECT_TRUE(SegmentsMeet({ 0, 0 }, { 2, 0 }, { 1, 0 }, { 1, 5 }));
	// Along the same line, apart.
	EXPECT_FALSE(SegmentsMeet({ 0, 0 }, { 1, 0 }, { 2, 0 }, { 3, 0 }));
}

TEST(Planar, SegmentIntersectionGivesThePoint)
{
	const auto crossing = SegmentIntersection({ 0, 0 }, { 2, 2 }, { 0, 2 }, { 2, 0 });
	ASSERT_TRUE(crossing.has_value());
	EXPECT_DOUBLE_EQ(crossing->x, 1.0);
	EXPECT_DOUBLE_EQ(crossing->y, 1.0);
	EXPECT_FALSE(SegmentIntersection({ 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 }).has_value());   // parallel
	EXPECT_FALSE(SegmentIntersection({ 0, 0 }, { 1, 1 }, { 3, 0 }, { 3, 5 }).has_value());   // short of it
}

TEST(Planar, NormalsAreOnTheSideAsked)
{
	// Going up the plane (north), left is west.
	const auto left = NormalVector({ 0, 0 }, { 0, 5 }, Side::Left);
	const auto right = NormalVector({ 0, 0 }, { 0, 5 }, Side::Right);
	ASSERT_TRUE(left && right);
	EXPECT_DOUBLE_EQ(left->x, -1.0);
	EXPECT_DOUBLE_EQ(right->x, 1.0);
	EXPECT_FALSE(NormalVector({ 1, 1 }, { 1, 1 }, Side::Left).has_value());
	EXPECT_FALSE(Normalize({ 0, 0 }).has_value());
	EXPECT_DOUBLE_EQ(Length(*Normalize({ 3, 4 })), 1.0);
}
