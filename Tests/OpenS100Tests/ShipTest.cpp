// Own ship and the AIS targets about it (Ship/Ship.h), and the scene of them (Ship/ShipScene.h).
#include <gtest/gtest.h>

#include "../LatLonUtility/Geodesy.h"
#include "../Ship/Ship.h"
#include "../Ship/ShipScene.h"

#include <cmath>

using namespace s100::ship;

namespace
{
	constexpr double kMile = 1852.0;

	Position Along(Position from, double bearing, double metres)
	{
		const auto to = s100::geodesy::RhumbDirect({ from.lat, from.lon }, bearing, metres);
		return { to.lon, to.lat };
	}

	double Metres(Position a, Position b)
	{
		return s100::geodesy::GeodesicInverse({ a.lat, a.lon }, { b.lat, b.lon }).distance;
	}

	OwnShip Own(double course, double speed)
	{
		OwnShip own;
		own.position = { 126.6, 37.4 };
		own.hasPosition = true;
		own.motion.heading = course;
		own.motion.course = course;
		own.motion.speed = speed;
		own.length = 120.0;
		own.beam = 20.0;
		return own;
	}

	TargetPosition Heard(std::uint32_t mmsi, Position position, double course, double speed)
	{
		TargetPosition report;
		report.mmsi = mmsi;
		report.position = position;
		report.hasPosition = true;
		report.motion.course = course;
		report.motion.speed = speed;
		return report;
	}
}

TEST(Ship, TwoShipsHeadOnMeetHalfWay)
{
	const OwnShip own = Own(0.0, 10.0);
	AisTarget target;
	target.position = Along(own.position, 0.0, kMile);
	target.hasPosition = true;
	target.motion.course = 180.0;
	target.motion.speed = 10.0;

	const auto approach = ApproachOf(own, target);
	ASSERT_TRUE(approach);
	EXPECT_NEAR(approach->range, kMile, 1.0);
	EXPECT_NEAR(approach->bearing, 0.0, 0.01);
	EXPECT_NEAR(approach->distance, 0.0, 1.0);
	// A mile at twenty knots.
	EXPECT_NEAR(approach->time, 180.0, 0.5);
}

TEST(Ship, ShipsOnTheSameCourseAndSpeedKeepTheirDistance)
{
	const OwnShip own = Own(45.0, 12.0);
	AisTarget target;
	target.position = Along(own.position, 90.0, 2.0 * kMile);
	target.hasPosition = true;
	target.motion.course = 45.0;
	target.motion.speed = 12.0;

	const auto approach = ApproachOf(own, target);
	ASSERT_TRUE(approach);
	EXPECT_NEAR(approach->distance, 2.0 * kMile, 2.0);
	EXPECT_DOUBLE_EQ(approach->time, 0.0);
}

TEST(Ship, ATargetThatWentByIsPast)
{
	const OwnShip own = Own(0.0, 10.0);
	AisTarget target;
	target.position = Along(own.position, 180.0, kMile);
	target.hasPosition = true;
	target.motion.course = 180.0;
	target.motion.speed = 10.0;

	const auto approach = ApproachOf(own, target);
	ASSERT_TRUE(approach);
	EXPECT_LT(approach->time, 0.0);
}

TEST(Ship, NoApproachWithoutCourseAndSpeed)
{
	const OwnShip own = Own(0.0, 10.0);
	AisTarget target;
	target.position = { 126.7, 37.4 };
	target.hasPosition = true;
	EXPECT_FALSE(ApproachOf(own, target));

	OwnShip nowhere = own;
	nowhere.hasPosition = false;
	target.motion.course = 10.0;
	target.motion.speed = 5.0;
	EXPECT_FALSE(ApproachOf(nowhere, target));
	EXPECT_TRUE(ApproachOf(own, target));
}

TEST(ShipTargets, AReportMakesATargetAndTheNextMovesIt)
{
	TargetTable table;
	table.Report(Heard(440123456, { 126.5, 37.3 }, 90.0, 8.0), 10.0);
	table.Report(Heard(440123456, { 126.6, 37.3 }, 95.0, 9.0), 20.0);
	table.Report(Heard(0, { 1.0, 1.0 }, 0.0, 0.0), 20.0);

	ASSERT_EQ(table.Size(), 1u);
	const AisTarget* target = table.Find(440123456);
	ASSERT_NE(target, nullptr);
	EXPECT_DOUBLE_EQ(target->position.lon, 126.6);
	EXPECT_DOUBLE_EQ(*target->motion.course, 95.0);
	EXPECT_DOUBLE_EQ(target->time, 20.0);
	EXPECT_TRUE(target->activated);
	EXPECT_FALSE(target->motion.heading);
}

TEST(ShipTargets, ParticularsAreKeptWhereAReportLeavesThemOut)
{
	TargetTable table;
	TargetParticulars first;
	first.mmsi = 440123456;
	first.name = "HANNARA";
	first.shipType = 70;
	first.hasDimensions = true;
	first.toBow = 80.0;
	first.toStern = 20.0;
	first.toPort = 6.0;
	first.toStarboard = 10.0;
	table.Report(first, 1.0);

	TargetParticulars second;
	second.mmsi = 440123456;
	second.callSign = "DSAB1";
	table.Report(second, 2.0);

	const AisTarget* target = table.Find(440123456);
	ASSERT_NE(target, nullptr);
	EXPECT_EQ(target->name, "HANNARA");
	EXPECT_EQ(target->callSign, "DSAB1");
	EXPECT_DOUBLE_EQ(target->Length(), 100.0);
	EXPECT_DOUBLE_EQ(target->Beam(), 16.0);
	// It was heard, but not where it is.
	EXPECT_FALSE(target->hasPosition);
	EXPECT_STREQ(ShipTypeName(target->shipType), "cargo");
}

TEST(ShipTargets, ATargetNotHeardIsLostAndThenTakenAway)
{
	TargetTable table;
	table.limits.lostAfter = 60.0;
	table.limits.removedAfter = 120.0;
	table.Report(Heard(1, { 126.5, 37.3 }, 0.0, 0.0), 0.0);
	table.Report(Heard(2, { 126.6, 37.3 }, 0.0, 0.0), 50.0);
	table.Select(1);

	EXPECT_FALSE(table.Update(30.0));
	EXPECT_TRUE(table.Update(70.0));
	EXPECT_TRUE(table.Find(1)->lost);
	EXPECT_FALSE(table.Find(2)->lost);

	// Heard again: not lost any more.
	table.Report(Heard(1, { 126.5, 37.3 }, 0.0, 0.0), 80.0);
	EXPECT_FALSE(table.Find(1)->lost);

	EXPECT_TRUE(table.Update(190.0));
	EXPECT_EQ(table.Find(2), nullptr);
	ASSERT_NE(table.Find(1), nullptr);
	EXPECT_TRUE(table.Find(1)->lost);
	EXPECT_EQ(table.Selected(), 1u);

	EXPECT_TRUE(table.Update(1000.0));
	EXPECT_EQ(table.Size(), 0u);
	EXPECT_FALSE(table.Selected());
}

TEST(ShipTargets, ATargetThatWillComeTooCloseIsDangerous)
{
	const OwnShip own = Own(0.0, 10.0);
	TargetTable table;
	// Head on, three miles off: nine minutes away.
	table.Report(Heard(1, Along(own.position, 0.0, 3.0 * kMile), 180.0, 10.0), 0.0);
	// Going the same way, a mile abeam.
	table.Report(Heard(2, Along(own.position, 90.0, kMile), 0.0, 10.0), 0.0);
	// Head on, but half an hour away.
	table.Report(Heard(3, Along(own.position, 0.0, 10.0 * kMile), 180.0, 10.0), 0.0);

	EXPECT_TRUE(table.Update(1.0, &own));
	EXPECT_TRUE(table.Find(1)->dangerous);
	EXPECT_FALSE(table.Find(2)->dangerous);
	EXPECT_FALSE(table.Find(3)->dangerous);

	// Without own ship nothing is dangerous.
	EXPECT_TRUE(table.Update(2.0));
	EXPECT_FALSE(table.Find(1)->dangerous);
}

TEST(ShipTargets, SelectsOnlyWhatIsThereAndSleepsWhenAsked)
{
	TargetTable table;
	table.Report(Heard(7, { 126.5, 37.3 }, 0.0, 0.0), 0.0);
	table.Select(8);
	EXPECT_FALSE(table.Selected());
	table.Select(7);
	EXPECT_EQ(table.Selected(), 7u);

	EXPECT_TRUE(table.Activate(7, false));
	EXPECT_FALSE(table.Activate(8, false));
	EXPECT_FALSE(table.Find(7)->activated);
	table.ActivateAll(true);
	EXPECT_TRUE(table.Find(7)->activated);

	table.limits.activateNew = false;
	table.Report(Heard(9, { 126.5, 37.3 }, 0.0, 0.0), 0.0);
	EXPECT_FALSE(table.Find(9)->activated);

	table.Remove(7);
	EXPECT_FALSE(table.Selected());
	EXPECT_EQ(table.Size(), 1u);
}

TEST(ShipNames, NameTheStatusAndTheType)
{
	EXPECT_STREQ(NavigationalStatusName(1), "at anchor");
	EXPECT_STREQ(NavigationalStatusName(99), "not defined");
	EXPECT_STREQ(ShipTypeName(84), "tanker");
	EXPECT_STREQ(ShipTypeName(52), "tug");
	EXPECT_STREQ(ShipTypeName(0), "");
}

TEST(ShipScene, TheHullIsAsLongAndAsWideAsTheShip)
{
	const Position at{ 126.6, 37.4 };
	const auto ring = HullOutline(at, 0.0, 60.0, 60.0, 10.0, 10.0);
	ASSERT_EQ(ring.size(), 6u);
	EXPECT_EQ(ring.front(), ring.back());
	// The stem dead ahead, the stern square behind.
	EXPECT_NEAR(Metres(at, ring[0]), 60.0, 0.05);
	EXPECT_GT(ring[0].lat, at.lat);
	EXPECT_NEAR(ring[0].lon, at.lon, 1e-9);
	EXPECT_NEAR(Metres(ring[2], ring[3]), 20.0, 0.05);
	EXPECT_NEAR(Metres(ring[1], ring[2]), 80.0, 0.05);
	EXPECT_GT(ring[1].lon, at.lon);
	EXPECT_LT(ring[4].lon, at.lon);

	// The antenna of a target is not in its middle.
	const auto aft = HullOutline(at, 90.0, 80.0, 20.0, 4.0, 12.0);
	EXPECT_NEAR(Metres(at, aft[0]), std::hypot(80.0, 4.0), 0.05);
	EXPECT_GT(aft[0].lon, at.lon);
	EXPECT_LT(aft[0].lat, at.lat);
}

TEST(ShipScene, AShipIsAMileOnAfterSixMinutesAtTenKnots)
{
	Motion motion;
	motion.course = 0.0;
	motion.speed = 10.0;
	const Position at{ 126.6, 37.4 };
	const auto there = PredictedPosition(at, motion, 6.0);
	ASSERT_TRUE(there);
	EXPECT_NEAR(Metres(at, *there), kMile, 0.5);
	EXPECT_NEAR(there->lon, at.lon, 1e-9);

	motion.speed.reset();
	EXPECT_FALSE(PredictedPosition(at, motion, 6.0));
}

TEST(ShipScene, OwnShipHasItsOutlineItsHeadingLineAndItsVector)
{
	const OwnShip own = Own(30.0, 12.0);
	const auto figure = OwnShipFigure(own);
	ASSERT_TRUE(figure);
	EXPECT_TRUE(figure->ownShip);
	EXPECT_TRUE(figure->hasHeading);
	EXPECT_DOUBLE_EQ(*figure->direction, 30.0);
	EXPECT_EQ(figure->outline.size(), 6u);
	ASSERT_TRUE(figure->ahead);
	EXPECT_NEAR(Metres(own.position, *figure->ahead), kMile, 0.5);
	ASSERT_TRUE(figure->vectorEnd);
	EXPECT_NEAR(Metres(own.position, *figure->vectorEnd), 1.2 * kMile, 1.0);
	EXPECT_EQ(figure->vectorMarks.size(), 6u);

	// Lying still: no vector. Without a heading: no outline and no heading line.
	OwnShip still = own;
	still.motion.speed = 0.0;
	still.motion.heading.reset();
	const auto quiet = OwnShipFigure(still);
	ASSERT_TRUE(quiet);
	EXPECT_FALSE(quiet->vectorEnd);
	EXPECT_TRUE(quiet->outline.empty());
	EXPECT_FALSE(quiet->hasHeading);
	EXPECT_DOUBLE_EQ(*quiet->direction, 30.0);

	OwnShip nowhere;
	EXPECT_FALSE(OwnShipFigure(nowhere));
}

TEST(ShipScene, ASleepingOrLostTargetIsOnlyItsSymbol)
{
	AisTarget target;
	target.mmsi = 440123456;
	target.name = "HANNARA";
	target.position = { 126.5, 37.3 };
	target.hasPosition = true;
	target.motion.heading = 100.0;
	target.motion.course = 98.0;
	target.motion.speed = 9.0;
	target.motion.rateOfTurn = -12.0;
	target.toBow = 80.0;
	target.toStern = 20.0;
	target.toPort = 8.0;
	target.toStarboard = 8.0;

	const auto awake = TargetFigure(target, false);
	ASSERT_TRUE(awake);
	EXPECT_EQ(awake->label, "HANNARA");
	EXPECT_EQ(awake->turn, -1);
	EXPECT_TRUE(awake->ahead);
	EXPECT_TRUE(awake->vectorEnd);
	EXPECT_EQ(awake->outline.size(), 6u);

	target.activated = false;
	const auto asleep = TargetFigure(target, false);
	ASSERT_TRUE(asleep);
	EXPECT_TRUE(asleep->sleeping);
	EXPECT_TRUE(asleep->label.empty());
	EXPECT_FALSE(asleep->ahead);
	EXPECT_FALSE(asleep->vectorEnd);
	EXPECT_TRUE(asleep->outline.empty());
	EXPECT_DOUBLE_EQ(*asleep->direction, 100.0);

	// The selected one is shown whole though it sleeps.
	const auto chosen = TargetFigure(target, true);
	ASSERT_TRUE(chosen);
	EXPECT_TRUE(chosen->vectorEnd);
	EXPECT_EQ(chosen->label, "HANNARA");

	target.activated = true;
	target.lost = true;
	target.name.clear();
	const auto lost = TargetFigure(target, false);
	ASSERT_TRUE(lost);
	EXPECT_TRUE(lost->lost);
	EXPECT_FALSE(lost->vectorEnd);
	EXPECT_EQ(lost->label, "440123456");
}

TEST(ShipScene, OwnShipIsLastAndTheDangerousTargetsAfterTheOthers)
{
	const OwnShip own = Own(0.0, 10.0);
	TargetTable table;
	table.Report(Heard(1, Along(own.position, 0.0, 3.0 * kMile), 180.0, 10.0), 0.0);
	table.Report(Heard(2, Along(own.position, 90.0, kMile), 0.0, 10.0), 0.0);
	TargetParticulars unseen;
	unseen.mmsi = 3;
	unseen.name = "NO POSITION";
	table.Report(unseen, 0.0);
	table.Update(1.0, &own);
	table.Select(2);

	const auto scene = BuildShipScene(&own, table.Targets(), table.Selected());
	ASSERT_EQ(scene.size(), 3u);
	EXPECT_EQ(scene[0].mmsi, 2u);
	EXPECT_TRUE(scene[0].selected);
	EXPECT_EQ(scene[1].mmsi, 1u);
	EXPECT_TRUE(scene[1].dangerous);
	EXPECT_TRUE(scene[2].ownShip);

	EXPECT_EQ(BuildShipScene(nullptr, table.Targets()).size(), 2u);
}
