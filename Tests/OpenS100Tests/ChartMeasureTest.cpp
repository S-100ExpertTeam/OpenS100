// Measuring on the chart (GISLibrary/ChartMeasure.h): the numbers and how they are written.
// Reference values: WGS 84 (a = 6378137 m, 1/f = 298.257223563).
#include <gtest/gtest.h>

#include "ChartMeasure.h"
#include "LatLonUtility/Geodesy.h"

#include <array>
#include <numbers>
#include <vector>

using s100::geodesy::LengthUnit;
using s100::geodesy::Position;

namespace
{
	// One degree of longitude on the equator: a * pi / 180.
	constexpr double kEquatorDegree = 111319.4907932736;
	// Meridian arc from the equator to 1 degree north.
	constexpr double kMeridianDegree = 110574.3885577987;
}

TEST(ChartMeasure, ALineOfOnePositionHasNoLeg)
{
	EXPECT_TRUE(GISLibrary::MeasureLine({}).empty());
	const std::array one{ Position{ 36.8, 132.2 } };
	EXPECT_TRUE(GISLibrary::MeasureLine(one).empty());
}

TEST(ChartMeasure, LegsAreRhumbLinesAndTheTotalRunsOn)
{
	const std::array line{ Position{ 0.0, 0.0 }, Position{ 0.0, 1.0 }, Position{ 1.0, 1.0 } };
	const auto legs = GISLibrary::MeasureLine(line);
	ASSERT_EQ(legs.size(), 2u);
	EXPECT_NEAR(legs[0].distance, kEquatorDegree, 1e-3);
	EXPECT_NEAR(legs[0].bearing, 90.0, 1e-9);
	EXPECT_NEAR(legs[0].total, kEquatorDegree, 1e-3);
	EXPECT_NEAR(legs[1].distance, kMeridianDegree, 1e-3);
	EXPECT_NEAR(legs[1].bearing, 0.0, 1e-9);
	EXPECT_NEAR(legs[1].total, kEquatorDegree + kMeridianDegree, 1e-3);
}

TEST(ChartMeasure, AreaOfFewerThanThreeCornersIsZero)
{
	const std::array two{ Position{ 0.0, 0.0 }, Position{ 0.0, 1.0 } };
	EXPECT_EQ(GISLibrary::MeasureArea(two), 0.0);
	EXPECT_EQ(s100::geodesy::PolygonArea({}), 0.0);
}

TEST(ChartMeasure, AreaOfASmallSquareIsItsSidesMultiplied)
{
	// A hundredth of a degree each way at the equator: about 1113 m by 1106 m.
	const std::array square{ Position{ 0.0, 0.0 }, Position{ 0.0, 0.01 }, Position{ 0.01, 0.01 }, Position{ 0.01, 0.0 } };
	const double expected = (kEquatorDegree * 0.01) * (kMeridianDegree * 0.01);
	EXPECT_NEAR(GISLibrary::MeasureArea(square), expected, expected * 1e-4);
}

TEST(ChartMeasure, AreaIsTheSameWhicheverWayTheRingRuns)
{
	const std::vector<Position> ring{ { 36.8, 132.0 }, { 36.8, 132.3 }, { 37.0, 132.3 }, { 37.0, 132.0 } };
	const std::vector<Position> reversed(ring.rbegin(), ring.rend());
	const double area = GISLibrary::MeasureArea(ring);
	EXPECT_GT(area, 0.0);
	EXPECT_NEAR(GISLibrary::MeasureArea(reversed), area, 1e-3);
}

TEST(ChartMeasure, AreaOfTheNorthernHemisphere)
{
	// The equator all the way round: half the ellipsoid. Its area is 255 032 810.8 km2
	// (authalic radius 6371007.181 m: 2 * pi * R * R).
	const std::vector<Position> equator{ { 0.0, 0.0 }, { 0.0, 90.0 }, { 0.0, 180.0 }, { 0.0, -90.0 } };
	const double authalic = 6371007.1809;
	const double expected = 2.0 * std::numbers::pi * authalic * authalic;
	EXPECT_NEAR(GISLibrary::MeasureArea(equator), expected, expected * 1e-9);
}

TEST(ChartMeasure, LengthsAreWrittenInTheUnitAsked)
{
	EXPECT_EQ(GISLibrary::FormatMeasuredLength(12340.0, LengthUnit::Kilometre), "12.34 km");
	EXPECT_EQ(GISLibrary::FormatMeasuredLength(18520.0, LengthUnit::NauticalMile), "10.00 NM");
	EXPECT_EQ(GISLibrary::FormatMeasuredLength(250.0, LengthUnit::Metre), "250.00 m");
}

TEST(ChartMeasure, AreasAreWrittenInSquareMetresBelowASquareKilometre)
{
	EXPECT_EQ(GISLibrary::FormatMeasuredArea(5234.0), "5234.00 m\u00b2");
	EXPECT_EQ(GISLibrary::FormatMeasuredArea(1'234'000.0), "1.234 km\u00b2");
	EXPECT_EQ(GISLibrary::FormatMeasuredArea(37'260'000.0), "37.26 km\u00b2");
}

TEST(ChartMeasure, BearingsAreWrittenWithThreeDigits)
{
	EXPECT_EQ(GISLibrary::FormatMeasuredBearing(45.2), "045\u00b0");
	EXPECT_EQ(GISLibrary::FormatMeasuredBearing(359.7), "000\u00b0");
	EXPECT_EQ(GISLibrary::FormatMeasuredBearing(-90.0), "270\u00b0");
}
