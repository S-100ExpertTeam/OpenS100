// Watching the ship against the route (Route/RouteMonitor.h) and the charts while she sails
// it (GISLibrary/RouteCheck.h). The first cases are those of opens100-web
// packages/core/test/route-monitor.test.ts.
#include <gtest/gtest.h>

#include "TestPaths.h"
#include "RouteTestSupport.h"

#include "AlertCatalogue.h"
#include "AlertDetection.h"
#include "RouteCheck.h"
#include "Route/RouteMonitor.h"

using namespace s100::alert;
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

	OwnShipFix Fix(Position position, double sog = 10.0, double time = 1'000'000.0)
	{
		OwnShipFix fix;
		fix.time = time;
		fix.position = position;
		fix.heading = 0.0;
		fix.sog = sog;
		return fix;
	}

	// North five miles, then east five: 0.3 to port and 0.5 to starboard.
	Route TheRoute()
	{
		return { route_test::StartAt(kOrigin), NewIntermediateWaypoint(Near(5, 0), 10.0, 0.3, 0.5, 0.5),
			NewEndWaypoint(Near(5, 5), 10.0, 0.3, 0.5) };
	}

	RouteMonitorState Watch(Position position, std::size_t target, std::optional<double> toWheelOver = std::nullopt, double sog = 10.0)
	{
		RouteMonitorInput input;
		input.fix = Fix(position, sog);
		input.targetIndex = target;
		input.distanceToWheelOver = toWheelOver;
		const Route route = TheRoute();
		const auto state = MonitorRoute(route, input);
		EXPECT_TRUE(state.has_value());
		return state.value_or(RouteMonitorState{});
	}

	const AlertCatalogue& Catalogue()
	{
		static const AlertCatalogue catalogue = [] {
			auto read = ReadAlertCatalogueOfPortrayal(testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal");
			EXPECT_TRUE(read.has_value());
			return read.value_or(AlertCatalogue{});
		}();
		return catalogue;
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

TEST(RouteMonitor, ReadsTheCrossTrackErrorInMetresPortNegativeAgainstTheLimitOfThatSide)
{
	const auto port = Watch(Near(2, -0.2), 1);
	EXPECT_NEAR(port.xte, -0.2 * 1852, 1.0);
	EXPECT_NEAR(port.xteLimit, 0.3 * 1852, 1e-6);
	EXPECT_TRUE(port.alarms.empty());
	const auto starboard = Watch(Near(2, 0.4), 1);
	EXPECT_NEAR(starboard.xte, 0.4 * 1852, 1.0);
	EXPECT_NEAR(starboard.xteLimit, 0.5 * 1852, 1e-6);
}

TEST(RouteMonitor, RaisesOffTrackPastTheLimit)
{
	EXPECT_EQ(Watch(Near(2, -0.35), 1).alarms, std::vector<RouteAlarm>{ RouteAlarm::OffTrack });
	EXPECT_TRUE(Watch(Near(2, 0.45), 1).alarms.empty());
}

TEST(RouteMonitor, GivesTheDistanceBearingTimeAndEtaToTheWaypointAndTheCourseOfTheLeg)
{
	const auto state = Watch(Near(2, 0), 1);
	EXPECT_EQ(state.activeLeg, 1u);
	EXPECT_NEAR(state.dtw, 3.0, 1e-6);
	EXPECT_NEAR(state.btw, 0.0, 1e-6);
	EXPECT_NEAR(state.course, 0.0, 1e-6);
	EXPECT_NEAR(*state.ttg, 1080.0, 1e-3);
	EXPECT_NEAR(*state.eta, 1'000'000.0 + 1080.0, 1e-3);
	const auto stopped = Watch(Near(2, 0), 1, std::nullopt, 0.0);
	EXPECT_FALSE(stopped.ttg.has_value());
	EXPECT_FALSE(stopped.eta.has_value());
}

TEST(RouteMonitor, AnnouncesATurnWhenTheWheelOverPointIsMinutesAwayAndTheEndOfTheRouteLikewise)
{
	// Three minutes at ten knots is half a mile.
	EXPECT_TRUE(Watch(Near(3, 0), 1, 0.6).alarms.empty());
	EXPECT_EQ(Watch(Near(3, 0), 1, 0.4).alarms, std::vector<RouteAlarm>{ RouteAlarm::WaypointApproach });
	EXPECT_TRUE(Watch(Near(5, 3), 2).alarms.empty());
	EXPECT_EQ(Watch(Near(5, 4.2), 2).alarms, std::vector<RouteAlarm>{ RouteAlarm::EndOfRoute });
}

TEST(RouteMonitor, HasNothingToReadWithNoLeg)
{
	const Route route = TheRoute();
	RouteMonitorInput input;
	input.fix = Fix(kOrigin);
	EXPECT_FALSE(MonitorRoute(route, input).has_value());
	input.targetIndex = 0;
	EXPECT_FALSE(MonitorRoute(route, input).has_value());
	input.targetIndex = 3;
	EXPECT_FALSE(MonitorRoute(route, input).has_value());
}

TEST(RouteMonitor, WatchesTheCorridorOfTheActiveLegAndOfTheNext)
{
	const Route route = { route_test::StartAt(kOrigin), route_test::MiddleAt(Near(5, 0), 0.5), route_test::MiddleAt(Near(5, 5), 0.5),
		route_test::EndAt(Near(8, 5)) };
	const auto legs = [&route](std::optional<std::size_t> active) {
		std::vector<std::size_t> indices;
		for (const LegCorridor& leg : RouteMonitorAreas(route, active))
		{
			indices.push_back(leg.legIndex);
		}
		return indices;
	};
	EXPECT_EQ(legs(1), (std::vector<std::size_t>{ 1, 2 }));
	EXPECT_EQ(legs(3), std::vector<std::size_t>{ 3 });
	EXPECT_TRUE(legs(std::nullopt).empty());
}

TEST(RouteMonitorCheck, TellsTheLegsAsWhenPlanningAndWhatIsAheadOfTheShipAsUnderWay)
{
	// Three legs: north five miles, east five, north three.
	const Route route = { route_test::StartAt(kOrigin), route_test::MiddleAt(Near(5, 0), 0.5), route_test::MiddleAt(Near(5, 5), 0.5),
		route_test::EndAt(Near(8, 5)) };
	const auto chart = Chart({
		// Across the track half a mile ahead of the ship: within six minutes at ten knots.
		{ "contour-ahead", "DepthArea", "SafetyContour", CurveGeometry({ { Near(1.5, -1), Near(1.5, 1) } }) },
		// On the first leg, far ahead, and off to the side of what the ship looks at.
		{ "on-active", "Wreck", "NavHazard", PointGeometry(Near(4, 0.3)) },
		{ "on-next", "Wreck", "NavHazard", PointGeometry(Near(4.7, 3)) },
		// On the third leg: not watched yet.
		{ "on-third", "Wreck", "NavHazard", PointGeometry(Near(7, 5)) },
	});
	OwnShipFix fix = Fix(Near(1, 0));
	fix.cog = 0.0;
	const auto monitor = CheckRouteMonitoring(route, 1, fix, chart);

	ASSERT_EQ(monitor.check.legs.size(), 2u);
	EXPECT_EQ(monitor.check.legs[0].legIndex, 1u);
	EXPECT_EQ(monitor.check.legs[1].legIndex, 2u);
	EXPECT_EQ(Features(monitor.check.legs[1].alerts), std::vector<std::string>{ "on-next" });
	EXPECT_FALSE(monitor.lookAhead.empty());
	EXPECT_EQ(Features(monitor.ahead), std::vector<std::string>{ "contour-ahead" });

	// The contour is met ahead and on the leg: once, as the alarm it is under way.
	ASSERT_EQ(monitor.check.alerts.size(), 3u);
	EXPECT_EQ(monitor.check.alerts[0].featureId, "contour-ahead");
	EXPECT_EQ(monitor.check.alerts[0].priority, AlertPriority::Alarm);
	EXPECT_EQ(monitor.check.highestPriority, AlertPriority::Alarm);
	// The wrecks on the legs are indications, as in the plan.
	EXPECT_EQ(monitor.check.alerts[1].priority, AlertPriority::Indication);
	EXPECT_EQ(monitor.check.alerts[2].priority, AlertPriority::Indication);
	// Range is from the ship.
	EXPECT_NEAR(*monitor.ahead[0].range, 0.5, 0.01);
}

TEST(RouteMonitorCheck, LooksOnlyAheadOfTheShipWithNoLeg)
{
	const Route route = TheRoute();
	const auto chart = Chart({ { "wreck", "Wreck", "NavHazard", PointGeometry(Near(2, 0)) } });
	const auto monitor = CheckRouteMonitoring(route, std::nullopt, Fix(Near(1.7, 0)), chart);
	EXPECT_TRUE(monitor.check.legs.empty());
	ASSERT_EQ(monitor.check.alerts.size(), 1u);
	// Under way a navigational hazard is a warning.
	EXPECT_EQ(monitor.check.alerts[0].priority, AlertPriority::Warning);
}
