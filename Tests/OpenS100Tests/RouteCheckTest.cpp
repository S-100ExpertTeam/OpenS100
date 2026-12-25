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
