// The route model (Route/Route.h): validation, editing, legs and the schedule.
// The cases of opens100-web packages/core/test/route.test.ts.
#include <gtest/gtest.h>

#include "Route/Route.h"
#include "RouteTestSupport.h"

#include <chrono>
#include <regex>

using namespace s100::route;
using namespace route_test;
using namespace std::chrono_literals;

namespace
{
	using enum WaypointType;

	// Three waypoints a long way north-east across the South China Sea.
	const Waypoint kStart = NewStartWaypoint(At(10, 100));
	const Waypoint kMiddle = NewIntermediateWaypoint(At(20, 110), 10, 0.5, 0.5, 1);
	const Waypoint kEnd = NewEndWaypoint(At(30, 120), 5, 0.1, 0.1);

	std::vector<RoutePath> Paths(const std::vector<RouteIssue>& issues)
	{
		std::vector<RoutePath> paths;
		for (const auto& issue : issues)
		{
			paths.push_back(issue.path);
		}
		return paths;
	}

	RoutePath Path(std::initializer_list<RoutePathStep> steps)
	{
		return RoutePath(steps);
	}

	std::vector<int> Sequence(const Route& route)
	{
		std::vector<int> ids;
		for (const auto& waypoint : route)
		{
			ids.push_back(waypoint.routeWaypointID.value_or(0));
		}
		return ids;
	}

	TimePoint Utc(std::chrono::sys_days day, std::chrono::seconds time = 0s)
	{
		return TimePoint(day) + time;
	}
}

TEST(RouteValidate, PassesAStartIntermediatesAndAnEnd)
{
	EXPECT_TRUE(ValidateRoute(Route{ kStart, kMiddle, kEnd }).empty());
}

TEST(RouteValidate, WantsAtLeastTwoWaypoints)
{
	const auto issues = ValidateRoute(Route{});
	ASSERT_EQ(issues.size(), 1u);
	EXPECT_NE(issues[0].message.find("at least 2"), std::string::npos);
	EXPECT_NE(RouteIssueText(issues).find("at least 2"), std::string::npos);
}

TEST(RouteValidate, WantsAStartFirstAndAnEndLastWithIntermediatesBetween)
{
	EXPECT_EQ(Paths(ValidateRoute(Route{ kMiddle, kEnd })), (std::vector<RoutePath>{ Path({ std::size_t{ 0 }, std::string("type") }) }));
	EXPECT_EQ(Paths(ValidateRoute(Route{ kStart, kMiddle })), (std::vector<RoutePath>{ Path({ std::size_t{ 1 }, std::string("type") }) }));
	EXPECT_EQ(Paths(ValidateRoute(Route{ kStart, kEnd, kEnd })), (std::vector<RoutePath>{ Path({ std::size_t{ 1 }, std::string("type") }) }));
}

TEST(RouteValidate, LetsTheFirstWaypointDepartButNotArrive)
{
	Waypoint scheduled = kStart;
	scheduled.calculatedSchedule.emplace().routeScheduleElementETA = TimePoint{};
	scheduled.manualSchedule.emplace().routeScheduleElementETA = TimePoint{};
	EXPECT_EQ(Paths(ValidateRoute(Route{ scheduled, kEnd })),
		(std::vector<RoutePath>{ Path({ std::size_t{ 0 }, std::string("calculatedSchedule") }), Path({ std::size_t{ 0 } }) }));
}

TEST(RouteValidate, ChecksTheFieldsOfEveryWaypoint)
{
	const auto radius = ValidateWaypoint(NewIntermediateWaypoint(At(0, 0), 10, 0.5, 0.5, 6));
	ASSERT_EQ(radius.size(), 1u);
	EXPECT_EQ(RoutePathText(radius[0].path), "radius");

	const auto many = ValidateWaypoint(NewEndWaypoint(At(0, 200), -1, 0.5, 0.5));
	EXPECT_TRUE(std::regex_search(RouteIssueText(many), std::regex("position[\\s\\S]*speed")));
}

TEST(RouteValidate, ChecksAPlansNameAndActionPointsToo)
{
	RoutePlan plan = NewRoutePlan("", Route{ kStart, kEnd });
	ActionPoint point;
	point.position = At(15, 105);
	point.radius = 1;
	point.timeToAct = -5;
	plan.actionPoints.push_back(point);
	EXPECT_EQ(Paths(ValidateRoutePlan(plan)),
		(std::vector<RoutePath>{ Path({ std::string("name") }), Path({ std::string("actionPoints"), std::size_t{ 0 } }) }));
}

TEST(RouteId, IsAVersion4UuidAndFreshEveryTime)
{
	const std::string id = NewRouteId();
	EXPECT_TRUE(std::regex_match(id, std::regex("[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}"))) << id;
	EXPECT_NE(id, NewRouteId());
}

TEST(RouteEditing, AppendsAStartThenAnEndThenTurnsTheOldEndIntoAnIntermediate)
{
	const RouteDefaults defaults;
	const Position a = At(37, 126.5);
	const Position b = At(37.1, 126.6);
	const Position c = At(37.1, 126.7);

	Route route = *AppendWaypoint({}, a);
	EXPECT_EQ(Types(route), (std::vector{ Start }));
	route = *AppendWaypoint(route, b);
	EXPECT_EQ(Types(route), (std::vector{ Start, End }));
	EXPECT_EQ(route[1].speed, defaults.speed);
	EXPECT_EQ(route[1].xtlPort, defaults.xtl);
	const std::string endId = route[1].id;

	const Route two = route;
	route = *AppendWaypoint(route, c);
	EXPECT_EQ(Types(route), (std::vector{ Start, Intermediate, End }));
	// The old end keeps its id and leg, and gets the default turn; the new end sails on the same leg parameters.
	EXPECT_EQ(route[1].id, endId);
	EXPECT_EQ(route[1].radius, defaults.radius);
	EXPECT_EQ(route[1].speed, defaults.speed);
	EXPECT_EQ(route[2].speed, defaults.speed);
	EXPECT_EQ(route[2].xtlStarboard, defaults.xtl);
	EXPECT_EQ(Sequence(route), (std::vector{ 1, 2, 3 }));

	// The route it was given is left alone.
	EXPECT_EQ(two.size(), 2u);
	EXPECT_EQ(two[1].type, End);
}

TEST(RouteEditing, DoesNotAppendToARouteThatDoesNotEndInAnEnd)
{
	EXPECT_FALSE(AppendWaypoint(Route{ kStart, kMiddle }, At(0, 0)).has_value());
}

TEST(RouteEditing, InsertsOnALegTakingThatLegsParameters)
{
	Waypoint middle = kMiddle;
	middle.leg.emplace();
	middle.leg->id = "leg-2";
	middle.leg->routeWaypointLegNote = "narrow";
	const Route route{ kStart, middle, kEnd };

	const auto inserted = InsertWaypoint(route, 1, At(15, 105));
	ASSERT_TRUE(inserted.has_value());
	EXPECT_EQ(Types(*inserted), (std::vector{ Start, Intermediate, Intermediate, End }));
	const Waypoint& added = (*inserted)[1];
	EXPECT_EQ(added.speed, 10);
	EXPECT_EQ(added.xtlPort, 0.5);
	EXPECT_EQ(added.radius, RouteDefaults{}.radius);
	ASSERT_TRUE(added.leg.has_value());
	EXPECT_EQ(added.leg->routeWaypointLegNote, "narrow");
	EXPECT_FALSE(added.leg->id.has_value());
	EXPECT_EQ(Sequence(*inserted), (std::vector{ 1, 2, 3, 4 }));

	EXPECT_FALSE(InsertWaypoint(route, 0, At(0, 0)).has_value());
	EXPECT_FALSE(InsertWaypoint(route, 3, At(0, 0)).has_value());
}

TEST(RouteEditing, DeletesAndKeepsTheKindsRight)
{
	const Route route{ kStart, kMiddle, kEnd };
	EXPECT_EQ(Types(*DeleteWaypoint(route, 1)), (std::vector{ Start, End }));

	const Route noStart = *DeleteWaypoint(route, 0);
	EXPECT_EQ(Types(noStart), (std::vector{ Start, End }));
	EXPECT_EQ(noStart[0].id, kMiddle.id);

	const Route noEnd = *DeleteWaypoint(route, 2);
	EXPECT_EQ(Types(noEnd), (std::vector{ Start, End }));
	EXPECT_EQ(noEnd[1].id, kMiddle.id);
	EXPECT_EQ(noEnd[1].speed, 10);
	EXPECT_EQ(noEnd[1].xtlPort, 0.5);

	EXPECT_EQ(Types(*DeleteWaypoint(Route{ kStart, kEnd }, 1)), (std::vector{ Start }));
	EXPECT_TRUE(DeleteWaypoint(Route{ kStart }, 0)->empty());
	EXPECT_FALSE(DeleteWaypoint(route, 3).has_value());
}

TEST(RouteEditing, ReversesMovingEachLegsParametersToTheWaypointItNowReaches)
{
	const Route reversed = ReverseRoute(Route{ kStart, kMiddle, kEnd });
	ASSERT_EQ(reversed.size(), 3u);
	EXPECT_EQ(reversed[0].id, kEnd.id);
	EXPECT_EQ(reversed[1].id, kMiddle.id);
	EXPECT_EQ(reversed[2].id, kStart.id);
	EXPECT_EQ(Types(reversed), (std::vector{ Start, Intermediate, End }));
	// The leg end->middle was middle->end at 5 knots and 0.1 NM; middle keeps its turn.
	EXPECT_EQ(reversed[1].speed, 5);
	EXPECT_EQ(reversed[1].xtlPort, 0.1);
	EXPECT_EQ(reversed[1].radius, 1);
	// The leg middle->start was start->middle at 10 knots and 0.5 NM.
	EXPECT_EQ(reversed[2].speed, 10);
	EXPECT_EQ(reversed[2].xtlPort, 0.5);
	EXPECT_EQ(Sequence(reversed), (std::vector{ 1, 2, 3 }));
	EXPECT_TRUE(ValidateRoute(reversed).empty());
}

TEST(RouteEditing, RenumbersTheSchedulesWithTheWaypoints)
{
	Waypoint end = kEnd;
	end.manualSchedule.emplace();
	end.manualSchedule->routeWaypointID = 9;
	end.manualSchedule->routeScheduleElementETA = TimePoint{};
	const Route route = NormalizeRouteWaypointSequence(Route{ kStart, end });
	EXPECT_EQ(route[1].manualSchedule->routeWaypointID, 2);
}

namespace
{
	// Due north a mile a leg at 6 knots: ten minutes each.
	Route NorthRoute()
	{
		const auto north = [](double miles) { return RhumbDestination(At(37, 126.5), 0, miles); };
		return {
			NewStartWaypoint(north(0)),
			NewIntermediateWaypoint(north(1), 6, 0.2, 0.2, 0.1),
			NewEndWaypoint(north(2), 6, 0.2, 0.2),
		};
	}
}

TEST(RouteLegs, MeasuresEachLegAsARhumbLineAndAddsThemUp)
{
	const Route route = NorthRoute();
	const auto legs = RouteLegs(route);
	ASSERT_EQ(legs.size(), 2u);
	EXPECT_EQ(legs[0].index, 1u);
	EXPECT_EQ(legs[1].index, 2u);
	EXPECT_NEAR(legs[0].bearing, 0.0, 1e-9);
	EXPECT_NEAR(legs[0].distance, 1.0, 1e-8);
	EXPECT_NEAR(legs[1].cumulativeDistance, 2.0, 1e-8);
	EXPECT_NEAR(RouteDistance(route), 2.0, 1e-8);
	EXPECT_NEAR(RouteDistance(route, 1), 1.0, 1e-8);
}

TEST(RouteLegs, TimesALegAtItsSpeedAndHasNoTimeForTheStartOrALegWithNone)
{
	const Route route = NorthRoute();
	EXPECT_NEAR(*LegDuration(route, 1), 600.0, 1e-5);
	EXPECT_FALSE(LegDuration(route, 0).has_value());
	Waypoint still = kEnd;
	still.speed = 0;
	EXPECT_FALSE(LegDuration(Route{ kStart, still }, 1).has_value());
	EXPECT_NEAR(*RouteDuration(route), 1200.0, 1e-5);
	EXPECT_FALSE(RouteDuration(Route{ kStart, still }).has_value());
}

TEST(RouteLegs, CalculatesTheScheduleFromTheFirstWaypointsEtd)
{
	using namespace std::chrono;
	const Route route = NorthRoute();
	const TimePoint etd = Utc(2026y / October / 8);

	Route manual = route;
	manual[0].manualSchedule.emplace().routeScheduleElementETD = etd;
	const Route scheduled = RecalculateSchedule(manual);
	EXPECT_FALSE(scheduled[0].calculatedSchedule.has_value());
	EXPECT_EQ(scheduled[1].calculatedSchedule->routeScheduleElementETA, Utc(2026y / October / 8, 10min));
	EXPECT_EQ(scheduled[2].calculatedSchedule->routeScheduleElementETD, Utc(2026y / October / 8, 20min));
	EXPECT_EQ(scheduled[2].calculatedSchedule->routeWaypointID, route[2].routeWaypointID);

	// A recommended ETD serves when there is no manual one; without either the calculated times go.
	Route recommended = route;
	recommended[0].recommendedSchedule.emplace().routeScheduleElementETD = etd;
	EXPECT_EQ(RecalculateSchedule(recommended)[2].calculatedSchedule->routeScheduleElementETA, Utc(2026y / October / 8, 20min));

	const Route cleared = RecalculateSchedule(Route{ route[0], scheduled[1], scheduled[2] });
	ASSERT_TRUE(cleared[1].calculatedSchedule.has_value());
	EXPECT_FALSE(cleared[1].calculatedSchedule->routeScheduleElementETA.has_value());
}
