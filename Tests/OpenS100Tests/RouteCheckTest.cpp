// Checking a planned route against what the charts flag (GISLibrary/RouteCheck.h).
// The cases of opens100-web packages/core/test/route-check.test.ts.
#include <gtest/gtest.h>

#include "TestPaths.h"
#include "RouteTestSupport.h"

#include "AlertCatalogue.h"
#include "AlertDetection.h"
#include "RouteCheck.h"

#include <cmath>

using namespace s100::alert;
using namespace s100::route;
using route_test::At;

namespace
{
	const AlertCatalogue& Catalogue()
	{
		static const AlertCatalogue catalogue = [] {
			auto read = ReadAlertCatalogueOfPortrayal(testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal");
			EXPECT_TRUE(read.has_value());
			return read.value_or(AlertCatalogue{});
		}();
		return catalogue;
	}

	const Position kOrigin = At(37, 126.5);

	// Minutes of arc north and east of the origin, as a position.
	Position Near(double north, double east)
	{
		return route_test::Offset(kOrigin, north, east);
	}

	struct Flag
	{
		std::string feature;
		std::string code;
		std::string reference;
		Geometry geometry;
	};

	std::vector<AlertSource> Chart(const std::vector<Flag>& flags)
	{
		AlertSource source;
		source.id = "1";
		source.name = "cell";
		source.catalogue = &Catalogue();
		for (const Flag& flag : flags)
		{
			AddAlertGeometry(source, flag.feature, flag.code, flag.reference, std::nullopt, std::nullopt, flag.geometry);
		}
		return { source };
	}

	// North five miles, then east five, half a mile either side.
	Route TheRoute()
	{
		return { route_test::StartAt(kOrigin), route_test::MiddleAt(Near(5, 0), 0.5), route_test::EndAt(Near(5, 5)) };
	}

	std::vector<std::string> Features(const std::vector<DetectedAlert>& alerts)
	{
		std::vector<std::string> ids;
		for (const auto& alert : alerts)
		{
			ids.push_back(alert.featureId);
		}
		return ids;
	}
}

TEST(RouteCheck, FindsWhatLiesInALegsCorridorAtThePlanningPriorityAndSaysWhichLeg)
{
	const auto chart = Chart({
		{ "in-first", "Wreck", "NavHazard", PointGeometry(Near(2, 0.3)) },
		{ "in-second", "Wreck", "NavHazard", PointGeometry(Near(4.7, 3)) },
		{ "beside", "Wreck", "NavHazard", PointGeometry(Near(2, 0.8)) },
		{ "beyond", "Wreck", "NavHazard", PointGeometry(Near(5, 6)) },
	});
	const auto result = CheckRoute(TheRoute(), chart);
	ASSERT_EQ(result.legs.size(), 2u);
	EXPECT_EQ(result.legs[0].legIndex, 1u);
	EXPECT_EQ(Features(result.legs[0].alerts), std::vector<std::string>{ "in-first" });
	EXPECT_EQ(result.legs[1].legIndex, 2u);
	EXPECT_EQ(Features(result.legs[1].alerts), std::vector<std::string>{ "in-second" });
	EXPECT_EQ(Features(result.alerts), (std::vector<std::string>{ "in-first", "in-second" }));
	// Under way a navigational hazard is a warning; in planning the catalogue makes it an indication.
	EXPECT_EQ(result.alerts[0].priority, AlertPriority::Indication);
	EXPECT_EQ(result.highestPriority, AlertPriority::Indication);
	// Range and bearing are from the start of the leg.
	EXPECT_NEAR(*result.legs[0].alerts[0].range, std::hypot(2.0, 0.3), 0.01);
}

TEST(RouteCheck, ReportsAFeatureMetOnTwoLegsOnceAtItsMostUrgent)
{
	// Across the first leg, then across the second.
	const Geometry contour = CurveGeometry({ { Near(2.5, -1), Near(2.5, 1) }, { Near(4, 2.5), Near(6, 2.5) } });
	const auto result = CheckRoute(TheRoute(), Chart({ { "contour", "DepthArea", "SafetyContour", contour } }));
	ASSERT_EQ(result.legs.size(), 2u);
	EXPECT_EQ(result.legs[0].alerts.size(), 1u);
	EXPECT_EQ(result.legs[1].alerts.size(), 1u);
	ASSERT_EQ(result.alerts.size(), 1u);
	EXPECT_EQ(result.alerts[0].reference, "SafetyContour");
	EXPECT_EQ(result.alerts[0].priority, AlertPriority::Indication);
	EXPECT_EQ(result.alerts[0].message, "Crossing safety contour");
}

TEST(RouteCheck, IsClearWithNothingFlaggedAndTakesTheMarinersHiddenGroups)
{
	const auto clear = CheckRoute(TheRoute(), {});
	EXPECT_TRUE(clear.alerts.empty());
	EXPECT_FALSE(clear.highestPriority.has_value());

	RouteCheckOptions options;
	options.hiddenViewingGroups = { 53011 };
	const auto hidden = CheckRoute(TheRoute(), Chart({ { "wreck", "Wreck", "NavHazard", PointGeometry(Near(2, 0)) } }), options);
	ASSERT_EQ(hidden.alerts.size(), 1u);
	EXPECT_FALSE(hidden.alerts[0].highlighted);
}

TEST(RouteCheck, SummarisesALegForRouteWaypointLegIssue)
{
	const auto chart = Chart({
		{ "wreck", "Wreck", "NavHazard", PointGeometry(Near(2, 0)) },
		{ "rock", "UnderwaterRock", "NavHazard", PointGeometry(Near(3, 0)) },
		{ "contour", "DepthArea", "SafetyContour", CurveGeometry({ { Near(1, -1), Near(1, 1) } }) },
	});
	const auto result = CheckRoute(TheRoute(), chart);
	ASSERT_EQ(result.legs.size(), 2u);
	EXPECT_EQ(LegIssueSummary(result.legs[0]), "Indication 3: Crossing safety contour; Crossing navigational hazard");
	EXPECT_FALSE(LegIssueSummary(result.legs[1]).has_value());
}

namespace
{
	// A zone of confidence over the miles from `south` to `north` and `west` to `east` of the origin.
	UncertaintyArea Zone(double metres, double south, double north, double west, double east)
	{
		UncertaintyArea zone;
		zone.metres = metres;
		zone.area.exterior = { Near(south, west), Near(south, east), Near(north, east), Near(north, west), Near(south, west) };
		return zone;
	}

	OwnShipFix ShipAt(Position position)
	{
		OwnShipFix fix;
		fix.position = position;
		fix.cog = 0.0;
		fix.sog = 10.0;
		return fix;
	}
}

TEST(RouteCheckUncertainty, GivesTheExtensionOfEveryCategoryOfZoneOfConfidence)
{
	// S-98 11.9.10.1, table 3: A1, A2, B, C, D, U.
	EXPECT_EQ(ZoneOfConfidenceUncertainty(1), 5.0);
	EXPECT_EQ(ZoneOfConfidenceUncertainty(2), 20.0);
	EXPECT_EQ(ZoneOfConfidenceUncertainty(3), 50.0);
	EXPECT_EQ(ZoneOfConfidenceUncertainty(4), 500.0);
	EXPECT_EQ(ZoneOfConfidenceUncertainty(5), 500.0);
	EXPECT_EQ(ZoneOfConfidenceUncertainty(6), 500.0);
	EXPECT_FALSE(ZoneOfConfidenceUncertainty(0).has_value());
}

TEST(RouteCheckUncertainty, WidensTheCorridorWhereTheChartIsUncertainAndOnlyThere)
{
	// Both wrecks lie a tenth of a mile outside the limit of the first leg. The chart is out by
	// up to 500 m (0.27 miles) between a mile and a half and three and a half up the leg.
	auto chart = Chart({
		{ "beside-in-zone", "Wreck", "NavHazard", PointGeometry(Near(2.5, 0.6)) },
		{ "beside-out-of-zone", "Wreck", "NavHazard", PointGeometry(Near(0.7, 0.6)) },
	});
	chart[0].uncertainty = { Zone(500.0, 1.5, 3.5, -2, 2) };

	// The selector is off unless the mariner turns it on.
	const auto plain = CheckRoute(TheRoute(), chart);
	EXPECT_TRUE(plain.alerts.empty());
	EXPECT_TRUE(plain.legs[0].uncertainty.empty());
	EXPECT_TRUE(plain.legs[0].extended.empty());

	RouteCheckOptions options;
	options.uncertainty = true;
	const auto result = CheckRoute(TheRoute(), chart, options);
	ASSERT_EQ(result.legs.size(), 2u);
	EXPECT_EQ(Features(result.legs[0].alerts), std::vector<std::string>{ "beside-in-zone" });
	EXPECT_EQ(Features(result.alerts), std::vector<std::string>{ "beside-in-zone" });

	// The extension changes where the corridor crosses into the zone and out of it.
	const auto& stretches = result.legs[0].uncertainty;
	ASSERT_EQ(stretches.size(), 3u);
	EXPECT_EQ(stretches[0].metres, 0.0);
	EXPECT_NEAR(stretches[0].to, 1.5, 0.01);
	EXPECT_EQ(stretches[1].metres, 500.0);
	EXPECT_NEAR(stretches[1].from, 1.5, 0.01);
	EXPECT_NEAR(stretches[1].to, 3.5, 0.01);
	EXPECT_EQ(stretches[2].metres, 0.0);
	EXPECT_NEAR(stretches[2].to, 5.0, 0.01);
	EXPECT_EQ(result.legs[0].extended.size(), 3u);
	// The corridor of the leg is still the one of the route.
	EXPECT_EQ(result.legs[0].area, plain.legs[0].area);
	// Nothing is said about the second leg: it is searched as it is.
	EXPECT_TRUE(result.legs[1].uncertainty.empty());
	EXPECT_TRUE(result.legs[1].extended.empty());
}

TEST(RouteCheckUncertainty, TellsAFeatureMetInTwoStretchesOnce)
{
	// Along the leg, from the stretch nothing is said about into the uncertain one.
	auto chart = Chart({ { "contour", "DepthArea", "SafetyContour", CurveGeometry({ { Near(1, 0.2), Near(3, 0.2) } }) } });
	chart[0].uncertainty = { Zone(50.0, 2, 6, -2, 2) };
	RouteCheckOptions options;
	options.uncertainty = true;
	const auto result = CheckRoute(TheRoute(), chart, options);
	ASSERT_EQ(result.legs[0].alerts.size(), 1u);
	EXPECT_EQ(result.legs[0].alerts[0].withinArea.size(), 2u);
	EXPECT_EQ(result.legs[0].alerts[0].geometries.size(), 1u);
	EXPECT_EQ(result.alerts.size(), 1u);
}

TEST(RouteCheckUncertainty, TakesTheUncertaintyOfTheDatasetOfTheLargestScale)
{
	// An overview that is out by 500 m, and over it a harbour cell good to 5 m.
	auto chart = Chart({ { "beside", "Wreck", "NavHazard", PointGeometry(Near(2.5, 0.6)) } });
	chart[0].coverage = { { 90000, Zone(0, -10, 10, -10, 10).area } };
	chart[0].uncertainty = { Zone(500.0, -10, 10, -10, 10) };
	RouteCheckOptions options;
	options.uncertainty = true;
	EXPECT_EQ(CheckRoute(TheRoute(), chart, options).alerts.size(), 1u);

	AlertSource harbour;
	harbour.id = "2";
	harbour.name = "harbour";
	harbour.coverage = { { 22000, Zone(0, -1, 4, -3, 3).area } };
	harbour.uncertainty = { Zone(5.0, -1, 4, -3, 3) };
	chart.push_back(harbour);
	const auto result = CheckRoute(TheRoute(), chart, options);
	EXPECT_TRUE(result.legs[0].alerts.empty());
	// 5 m up to four miles, then the overview's 500 m.
	ASSERT_EQ(result.legs[0].uncertainty.size(), 2u);
	EXPECT_EQ(result.legs[0].uncertainty[0].metres, 5.0);
	EXPECT_EQ(result.legs[0].uncertainty[1].metres, 500.0);
}

TEST(RouteCheckUncertainty, WidensAndLengthensTheAreaAheadOfTheShip)
{
	// 130 m off the track, a quarter of a mile ahead: outside an area 200 m wide, inside one
	// made 50 m wider either side.
	auto chart = Chart({ { "wreck", "Wreck", "NavHazard", PointGeometry(Near(1.25, 130.0 / 1852.0)) } });
	chart[0].uncertainty = { Zone(50.0, -10, 10, -10, 10) };
	const Route route = TheRoute();

	const auto plain = CheckRouteMonitoring(route, std::nullopt, ShipAt(Near(1, 0)), chart);
	EXPECT_TRUE(plain.ahead.empty());
	EXPECT_EQ(plain.lookAheadUncertainty, 0.0);

	RouteMonitorCheckOptions options;
	options.uncertainty = true;
	const auto monitor = CheckRouteMonitoring(route, std::nullopt, ShipAt(Near(1, 0)), chart, options);
	EXPECT_EQ(Features(monitor.ahead), std::vector<std::string>{ "wreck" });
	EXPECT_EQ(monitor.lookAheadUncertainty, 50.0);
	// A mile in six minutes at ten knots, and 50 m more.
	double north = -90.0;
	for (const Position& position : monitor.lookAhead)
	{
		north = (std::max)(north, position.lat);
	}
	EXPECT_NEAR(north, Near(2.0 + 50.0 / 1852.0, 0).lat, 1e-6);
}
