// The alert catalogue, the look-ahead area, the detection of alerts and the clipping of what was
// found to the area (GISLibrary/AlertCatalogue.h, AlertDetection.h, AreaClip.h).
// The cases of opens100-web packages/core/test/look-ahead.test.ts and area-clip.test.ts, but the
// one of geometry valid on a date, which is not ported. The last tests take the flags out of a
// portrayed cell (AlertDisplayList.h).
#include <gtest/gtest.h>

#include "TestPaths.h"
#include "RouteTestSupport.h"

#include "AlertCatalogue.h"
#include "AlertDetection.h"
#include "AlertDisplayList.h"
#include "AreaClip.h"
#include "RouteCheck.h"

#include "FeatureCatalogue.h"
#include "PCOutputSchemaManager.h"
#include "S100Layer.h"
#include "S101Cell.h"
#include "SENC_DisplayList.h"
#include "SENC_Instruction.h"
#include "../PortrayalCatalogue/PortrayalCatalogue.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <map>
#include <numbers>

using namespace s100::alert;
// The dataset model has a Geometry of its own.
using AlertGeometry = s100::alert::Geometry;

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

	const Position kShip = route_test::At(37, 126.5);

	// Minutes of arc north and east of the ship, as a position: a mile of northing is a minute.
	Position Near(double north, double east)
	{
		return route_test::Offset(kShip, north, east);
	}

	Position LonLat(double lon, double lat)
	{
		return route_test::At(lat, lon);
	}

	Path Square(double north, double east, double size)
	{
		return { Near(north, east), Near(north, east + size), Near(north + size, east + size), Near(north + size, east), Near(north, east) };
	}

	AlertGeometry SurfaceOf(Path exterior, std::vector<Path> interiors = {})
	{
		Patch patch;
		patch.exterior = std::move(exterior);
		patch.interiors = std::move(interiors);
		return SurfaceGeometry({ patch });
	}

	struct Flag
	{
		std::string feature;
		std::string code;
		std::string reference;
		AlertGeometry geometry;
		std::optional<int> group;
	};

	AlertSource Source(const std::vector<Flag>& flags, bool withCatalogue = true)
	{
		AlertSource source;
		source.id = "1";
		source.name = "cell";
		source.catalogue = withCatalogue ? &Catalogue() : nullptr;
		for (const Flag& flag : flags)
		{
			AddAlertGeometry(source, flag.feature, flag.code, flag.reference, flag.group, flag.group, flag.geometry);
		}
		return source;
	}

	// Heading north at 10 knots: a rectangle a mile long and 200 m wide.
	std::vector<Position> AheadOfShip()
	{
		return LookAheadArea(kShip, 0.0, 10.0);
	}

	std::vector<DetectedAlert> Detect(const AlertSource& chart, AlertDetectionOptions options = {})
	{
		options.from = kShip;
		const auto area = AheadOfShip();
		return DetectAlerts(area, std::span<const AlertSource>(&chart, 1), options);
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

	struct Extent
	{
		double west = std::numeric_limits<double>::infinity();
		double east = -std::numeric_limits<double>::infinity();
		double south = std::numeric_limits<double>::infinity();
		double north = -std::numeric_limits<double>::infinity();
	};

	Extent ExtentOf(const std::vector<AlertGeometry>& geometries)
	{
		Extent extent;
		for (const AlertGeometry& geometry : geometries)
		{
			ForEachPosition(geometry, [&](const Position& position) {
				extent.west = std::min(extent.west, position.lon);
				extent.east = std::max(extent.east, position.lon);
				extent.south = std::min(extent.south, position.lat);
				extent.north = std::max(extent.north, position.lat);
			});
		}
		return extent;
	}

	// On the equator a degree is a degree both ways, so the numbers below can be read off a sketch.
	Path Box(double west, double south, double east, double north)
	{
		return { LonLat(west, south), LonLat(east, south), LonLat(east, north), LonLat(west, north), LonLat(west, south) };
	}

	const Path kArea = Box(0, 0, 2, 1);

	AlertGeometry Curve(std::vector<std::vector<std::pair<double, double>>> segments)
	{
		std::vector<Path> paths;
		for (const auto& segment : segments)
		{
			Path path;
			for (const auto& [lon, lat] : segment)
			{
				path.push_back(LonLat(lon, lat));
			}
			paths.push_back(std::move(path));
		}
		return CurveGeometry(std::move(paths));
	}

	void ExpectClose(Position actual, double lon, double lat)
	{
		EXPECT_NEAR(actual.lon, lon, 1e-9);
		EXPECT_NEAR(actual.lat, lat, 1e-6);
	}
}

TEST(AlertCatalogue, FixesTheSafetyContourAtAnAlarmUnderWayAndAnIndicationInPlanning)
{
	const auto& alert = Catalogue().alerts.at("SafetyContour");
	ASSERT_TRUE(alert.routeMonitor.has_value());
	EXPECT_EQ(alert.routeMonitor->priorities, std::vector<AlertPriority>{ AlertPriority::Alarm });
	EXPECT_EQ(alert.routeMonitor->defaultPriority, AlertPriority::Alarm);
	EXPECT_FALSE(alert.routeMonitor->label.has_value());
	EXPECT_EQ(alert.routeMonitor->highlight, "SafetyContourHighlight");
	ASSERT_TRUE(alert.routePlan.has_value());
	EXPECT_EQ(alert.routePlan->defaultPriority, AlertPriority::Indication);
	EXPECT_EQ(Catalogue().messages.at(*alert.routeMonitor->message).text, "Crossing safety contour");
}

TEST(AlertCatalogue, OffersTheMarinerAChoiceWhereTheCatalogueDoesWithItsDefault)
{
	const auto& hazard = *Catalogue().alerts.at("NavHazard").routeMonitor;
	EXPECT_EQ(hazard.priorities, (std::vector<AlertPriority>{ AlertPriority::Warning, AlertPriority::Caution, AlertPriority::Indication }));
	EXPECT_EQ(hazard.defaultPriority, AlertPriority::Warning);
	EXPECT_EQ(Catalogue().messages.at(*hazard.label).text, "Nav Hazards Alert Priority");
	EXPECT_EQ(Catalogue().alerts.at("ProhAre").routeMonitor->defaultPriority, AlertPriority::Caution);
}

TEST(AlertCatalogue, ReadsTheHighlightsTheirStylesAndTheGroupsThatSwitchThem)
{
	const auto& contour = Catalogue().highlights.at("SafetyContourHighlight");
	EXPECT_EQ(contour.style, "AlarmHighlight");
	EXPECT_TRUE(contour.optional);
	EXPECT_EQ(contour.viewingGroups, std::vector<int>{ 53010 });
	const auto& areas = Catalogue().highlights.at("ProhAreHighlight");
	EXPECT_FALSE(areas.optional);
	EXPECT_EQ(areas.viewingGroups.size(), 13u);
}

TEST(LookAhead, ReachesAsFarAsTheShipRunsInTheTimeAndNeverLessThanTheMinimum)
{
	EXPECT_NEAR(LookAheadLength(12.0), 1.2, 1e-9);
	EXPECT_EQ(LookAheadLength(0.0), LookAheadSettings{}.minimumLength);
}

TEST(LookAhead, LaysARectangleFromTheShipAlongHerCourse)
{
	LookAheadSettings settings;
	settings.width = 370.4;
	const auto ring = LookAheadArea(kShip, 0.0, 10.0, settings);
	ASSERT_EQ(ring.size(), 5u);
	EXPECT_EQ(ring.back(), ring.front());
	EXPECT_NEAR(ring[0].lat, kShip.lat, 1e-9);
	EXPECT_NEAR(ring[0].lon, Near(0, -0.1).lon, 1e-6);
	EXPECT_NEAR(ring[1].lat, Near(1, 0).lat, 1e-9);
	EXPECT_NEAR(ring[2].lon, Near(0, 0.1).lon, 1e-6);
}

TEST(LookAhead, FansASectorOutFromTheShip)
{
	LookAheadSettings settings;
	settings.shape = LookAheadShape::Sector;
	settings.halfAngle = 30;
	const auto ring = LookAheadArea(kShip, 90.0, 10.0, settings);
	EXPECT_EQ(ring.front(), kShip);
	EXPECT_EQ(ring.back(), kShip);
	// 60 degrees of arc in 5 degree chords: 13 points on it, all a mile off and all to the east.
	ASSERT_EQ(ring.size(), 1u + 13u + 1u);
	for (std::size_t i = 1; i + 1 < ring.size(); i++)
	{
		EXPECT_GT(ring[i].lon, kShip.lon);
	}
	EXPECT_GT(ring[1].lat, kShip.lat);
	EXPECT_LT(ring[13].lat, kShip.lat);
}

TEST(LookAhead, LooksWhereSheIsGoingWhichWithSternwayIsAstern)
{
	// Sternway on a heading of north is a course made good of south.
	const auto ring = LookAheadArea(kShip, 180.0, 5.0);
	const auto [south, north] = std::minmax_element(ring.begin(), ring.end(), [](auto a, auto b) { return a.lat < b.lat; });
	EXPECT_LT(south->lat, kShip.lat);
	EXPECT_NEAR(north->lat, kShip.lat, 1e-9);
}

TEST(DetectAlerts, RaisesWhatIsFlaggedAndAheadAndNothingThatIsAbeamAsternOrBeyond)
{
	const auto chart = Source({
		{ "ahead", "Wreck", "NavHazard", PointGeometry(Near(0.5, 0)) },
		{ "abeam", "Wreck", "NavHazard", PointGeometry(Near(0.5, 0.5)) },
		{ "astern", "Wreck", "NavHazard", PointGeometry(Near(-0.2, 0)) },
		{ "beyond", "Wreck", "NavHazard", PointGeometry(Near(1.5, 0)) },
	});
	const auto alerts = Detect(chart);
	ASSERT_EQ(Features(alerts), std::vector<std::string>{ "ahead" });
	EXPECT_EQ(alerts[0].priority, AlertPriority::Warning);
	EXPECT_EQ(alerts[0].message, "Crossing navigational hazard");
	EXPECT_EQ(alerts[0].highlightStyle, "CautionHighlight");
	EXPECT_EQ(alerts[0].featureCode, "Wreck");
	EXPECT_NEAR(*alerts[0].range, 0.5, 1e-3);
	EXPECT_NEAR(*alerts[0].bearing, 0.0, 1e-6);
}

TEST(DetectAlerts, ReportsAFeatureOnceHoweverManyInstructionsDrawIt)
{
	const Flag buoy{ "buoy", "CardinalBuoy", "NavHazard", PointGeometry(Near(0.3, 0)) };
	const auto chart = Source({ buoy, buoy, buoy });
	ASSERT_EQ(chart.candidates.size(), 1u);
	EXPECT_EQ(chart.candidates[0].parts.size(), 1u);
	EXPECT_EQ(Detect(chart).size(), 1u);
}

TEST(DetectAlerts, MeetsALineThatCrossesTheAreaWithoutAVertexInIt)
{
	const auto chart = Source({ { "cable", "CableOverhead", "NavHazard", CurveGeometry({ { Near(0.5, -2), Near(0.5, 2) } }) } });
	EXPECT_EQ(Features(Detect(chart)), std::vector<std::string>{ "cable" });
}

TEST(DetectAlerts, MeetsAnAreaTheShipIsAlreadyInsideButNotOneSheIsInAHoleOf)
{
	const auto chart = Source({
		{ "around", "RestrictedArea", "ProhAre", SurfaceOf(Square(-5, -5, 10)) },
		{ "holed", "CautionArea", "ProhAre", SurfaceOf(Square(-5, -5, 10), { Square(-2, -2, 4) }) },
	});
	const auto alerts = Detect(chart);
	ASSERT_EQ(Features(alerts), std::vector<std::string>{ "around" });
	EXPECT_EQ(alerts[0].priority, AlertPriority::Caution);
	EXPECT_EQ(*alerts[0].range, 0.0);
}

TEST(DetectAlerts, TakesAnAreaAlertedByItsBoundaryOnlyWhereTheLookAheadCrossesThatBoundary)
{
	// The look-ahead reaches a mile north; the second area's southern edge is half a mile ahead.
	const auto chart = Source({
		{ "around", "CautionArea", "ProhAre", SurfaceOf(Square(-5, -5, 10)) },
		{ "ahead", "RestrictedArea", "ProhAre", SurfaceOf(Square(0.5, -5, 10)) },
	});
	AlertDetectionOptions options;
	options.boundaryAlerts = { "ProhAre" };
	const auto alerts = Detect(chart, options);
	ASSERT_EQ(Features(alerts), std::vector<std::string>{ "ahead" });
	EXPECT_NEAR(*alerts[0].range, 0.5, 1e-3);
	// The highlight is the stretch of boundary inside the look-ahead, not the area filled.
	ASSERT_EQ(alerts[0].withinArea.size(), 1u);
	EXPECT_EQ(alerts[0].withinArea[0].type, GeometryType::Curve);
}

TEST(DetectAlerts, RaisesNothingInACategoryTheMarinerHasDeselected)
{
	const AlertGeometry area = SurfaceOf(Square(0.5, -5, 10));
	const auto chart = Source({
		{ "caution", "CautionArea", "ProhAre", area, 53017 },
		{ "restricted", "RestrictedArea", "ProhAre", area, 53014 },
	});
	AlertDetectionOptions options;
	options.excludedAlertGroups = { 53017 };
	EXPECT_EQ(Features(Detect(chart, options)), std::vector<std::string>{ "restricted" });
}

TEST(DetectAlerts, TakesOnlyTheGeometryThatWasFlaggedTheUnsafeEdgeOfADepthArea)
{
	const AlertGeometry farEdge = CurveGeometry({ { Near(5, -5), Near(5, 5) } });
	const AlertGeometry nearEdge = CurveGeometry({ { Near(0.8, -5), Near(0.8, 5) } });
	EXPECT_TRUE(Detect(Source({ { "depare", "DepthArea", "SafetyContour", farEdge } })).empty());

	const auto alerts = Detect(Source({
		{ "depare", "DepthArea", "SafetyContour", farEdge }, { "depare", "DepthArea", "SafetyContour", nearEdge } }));
	ASSERT_EQ(alerts.size(), 1u);
	EXPECT_EQ(alerts[0].priority, AlertPriority::Alarm);
	EXPECT_EQ(alerts[0].message, "Crossing safety contour");
	EXPECT_EQ(alerts[0].highlightStyle, "AlarmHighlight");
	EXPECT_EQ(alerts[0].geometries, std::vector<AlertGeometry>{ nearEdge });
	EXPECT_NEAR(*alerts[0].range, 0.8, 1e-3);
}

TEST(DetectAlerts, SortsTheMostUrgentFirstThenTheNearest)
{
	const auto chart = Source({
		{ "far", "Wreck", "NavHazard", PointGeometry(Near(0.9, 0)) },
		{ "near", "Wreck", "NavHazard", PointGeometry(Near(0.2, 0)) },
		{ "contour", "DepthArea", "SafetyContour", CurveGeometry({ { Near(0.95, -1), Near(0.95, 1) } }) },
	});
	const auto alerts = Detect(chart);
	EXPECT_EQ(Features(alerts), (std::vector<std::string>{ "contour", "near", "far" }));
	EXPECT_EQ(HighestAlertPriority(alerts), AlertPriority::Alarm);
	EXPECT_FALSE(HighestAlertPriority({}).has_value());
}

TEST(DetectAlerts, TakesTheMarinersPriorityOnlyWhereTheCatalogueOffersIt)
{
	const auto chart = Source({
		{ "wreck", "Wreck", "NavHazard", PointGeometry(Near(0.5, 0)) },
		{ "contour", "DepthArea", "SafetyContour", CurveGeometry({ { Near(0.9, -1), Near(0.9, 1) } }) },
	});
	AlertDetectionOptions options;
	options.priorities = { { "NavHazard", AlertPriority::Caution }, { "SafetyContour", AlertPriority::Indication } };
	const auto alerts = Detect(chart, options);
	ASSERT_EQ(alerts.size(), 2u);
	EXPECT_EQ(alerts[0].reference, "SafetyContour");
	EXPECT_EQ(alerts[0].priority, AlertPriority::Alarm);
	EXPECT_EQ(alerts[1].reference, "NavHazard");
	EXPECT_EQ(alerts[1].priority, AlertPriority::Caution);
}

TEST(DetectAlerts, UsesThePlanningPrioritiesWhenPlanning)
{
	const auto chart = Source({ { "wreck", "Wreck", "NavHazard", PointGeometry(Near(0.5, 0)) } });
	AlertDetectionOptions options;
	options.mode = AlertMode::RoutePlan;
	const auto alerts = Detect(chart, options);
	ASSERT_EQ(alerts.size(), 1u);
	EXPECT_EQ(alerts[0].priority, AlertPriority::Indication);
}

TEST(DetectAlerts, StillRaisesAnAlertWhoseOptionalHighlightIsSwitchedOffAndSaysSo)
{
	const auto chart = Source({ { "wreck", "Wreck", "NavHazard", PointGeometry(Near(0.5, 0)) } });
	AlertDetectionOptions hidden;
	hidden.hiddenViewingGroups = { 53011 };
	const auto alerts = Detect(chart, hidden);
	ASSERT_EQ(alerts.size(), 1u);
	EXPECT_FALSE(alerts[0].highlighted);
	EXPECT_EQ(alerts[0].highlightOffMessage, "Indication of navigational hazards is Off");

	// Prohibited area highlights are not optional: their groups being off changes nothing.
	const auto area51 = Source({ { "area", "CautionArea", "ProhAre", SurfaceOf(Square(-5, -5, 10)), 53017 } });
	AlertDetectionOptions off;
	off.hiddenViewingGroups = { 53017 };
	const auto raised = Detect(area51, off);
	ASSERT_EQ(raised.size(), 1u);
	EXPECT_TRUE(raised[0].highlighted);
}

TEST(DetectAlerts, ReportsAFlagNoCatalogueExplainsAsACautionUnderItsOwnName)
{
	const auto chart = Source({ { "wreck", "Wreck", "NavHazard", PointGeometry(Near(0.5, 0)) } }, false);
	const auto alerts = Detect(chart);
	ASSERT_EQ(alerts.size(), 1u);
	EXPECT_EQ(alerts[0].priority, AlertPriority::Caution);
	EXPECT_EQ(alerts[0].message, "NavHazard");
	EXPECT_TRUE(alerts[0].highlighted);
}

TEST(DetectAlerts, FindsAHazardAcrossTheDateLine)
{
	const auto chart = Source({ { "rock", "UnderwaterAwashRock", "NavHazard", PointGeometry(LonLat(-179.995, 0)) } });
	const auto area = LookAheadArea(LonLat(179.995, 0), 90.0, 10.0);
	EXPECT_EQ(DetectAlerts(area, std::span<const AlertSource>(&chart, 1)).size(), 1u);
}

TEST(DetectAlerts, HighlightsTheStretchOfTheFeatureInsideTheLookAheadNotTheFeature)
{
	// A contour forty miles long, crossing half a mile ahead.
	const AlertGeometry contour = Curve({ { { 126, 37 + 0.5 / 60 }, { 127, 37 + 0.5 / 60 } } });
	const auto chart = Source({ { "c", "DepthContour", "SafetyContour", contour } }, false);
	const auto area = AheadOfShip();
	const auto alerts = DetectAlerts(area, std::span<const AlertSource>(&chart, 1));
	ASSERT_EQ(alerts.size(), 1u);
	EXPECT_EQ(alerts[0].geometries, std::vector<AlertGeometry>{ contour });
	const Extent within = ExtentOf(alerts[0].withinArea);
	const Extent whole = ExtentOf({ CurveGeometry({ area }) });
	EXPECT_NEAR(within.west, whole.west, 1e-9);
	EXPECT_NEAR(within.east, whole.east, 1e-9);
	// 200 m of it, out of forty miles.
	const double metres = s100::geodesy::RhumbInverse(route_test::At(37, within.west), route_test::At(37, within.east)).distance;
	EXPECT_NEAR(metres, 200.0, 0.5);
}

TEST(AreaClip, KeepsThePointsInsideAndDropsTheRest)
{
	const AlertGeometry inside = PointGeometry(LonLat(1, 0.5));
	EXPECT_EQ(ClipGeometryToArea(inside, kArea), std::vector<AlertGeometry>{ inside });
	EXPECT_TRUE(ClipGeometryToArea(PointGeometry(LonLat(3, 0.5)), kArea).empty());
	EXPECT_EQ(ClipGeometryToArea(MultiPointGeometry({ LonLat(1, 0.5), LonLat(3, 0.5), LonLat(0.5, 0.2) }), kArea),
		std::vector<AlertGeometry>{ MultiPointGeometry({ LonLat(1, 0.5), LonLat(0.5, 0.2) }) });
}

TEST(AreaClip, CutsALineThatRunsThroughTheAreaAtItsEdges)
{
	const auto clipped = ClipGeometryToArea(Curve({ { { -5, 0.5 }, { 7, 0.5 } } }), kArea);
	ASSERT_EQ(clipped.size(), 1u);
	ASSERT_EQ(clipped[0].segments.size(), 1u);
	ExpectClose(clipped[0].segments[0][0], 0, 0.5);
	ExpectClose(clipped[0].segments[0][1], 2, 0.5);
}

TEST(AreaClip, KeepsTheVerticesInsideAndALineThroughSeveralLegsInOnePiece)
{
	const auto clipped = ClipGeometryToArea(Curve({ { { -1, 0.5 }, { 0.5, 0.5 }, { 1, 0.8 }, { 1.5, 0.5 }, { 3, 0.5 } } }), kArea);
	ASSERT_EQ(clipped.size(), 1u);
	ASSERT_EQ(clipped[0].segments.size(), 1u);
	const Path& piece = clipped[0].segments[0];
	ASSERT_EQ(piece.size(), 5u);
	ExpectClose(piece[0], 0, 0.5);
	ExpectClose(piece[2], 1, 0.8);
	ExpectClose(piece[4], 2, 0.5);
}

TEST(AreaClip, GivesALineThatLeavesAndComesBackAsTwoPieces)
{
	const auto clipped = ClipGeometryToArea(Curve({ { { 0.5, 0.5 }, { 0.5, 2 }, { 1.5, 2 }, { 1.5, 0.5 } } }), kArea);
	ASSERT_EQ(clipped.size(), 1u);
	ASSERT_EQ(clipped[0].segments.size(), 2u);
	ExpectClose(clipped[0].segments[0].back(), 0.5, 1);
	ExpectClose(clipped[0].segments[1].front(), 1.5, 1);
}

TEST(AreaClip, GivesNothingForALineThatStaysOutside)
{
	EXPECT_TRUE(ClipGeometryToArea(Curve({ { { -5, 3 }, { 7, 3 } } }), kArea).empty());
}

TEST(AreaClip, GivesASurfaceAsWhatItSharesWithTheAreaAndTheStretchOfItsOwnBoundaryInside)
{
	// A big square whose south-west corner pokes into the area from the north-east.
	const auto clipped = ClipGeometryToArea(SurfaceOf(Box(1, 0.5, 9, 9)), kArea);
	ASSERT_EQ(clipped.size(), 2u);
	EXPECT_EQ(clipped[0].type, GeometryType::Surface);
	EXPECT_EQ(clipped[1].type, GeometryType::Curve);
	const Extent shared = ExtentOf({ clipped[0] });
	EXPECT_NEAR(shared.west, 1, 1e-9);
	EXPECT_NEAR(shared.east, 2, 1e-9);
	EXPECT_NEAR(shared.south, 0.5, 1e-6);
	EXPECT_NEAR(shared.north, 1, 1e-6);
	// Its own edges inside the area: the south edge from (1, .5) to (2, .5), the west edge from
	// (1, .5) to (1, 1) - not the area's.
	ForEachPosition(clipped[1], [](const Position& position) {
		EXPECT_TRUE(std::abs(position.lon - 1) < 1e-9 || std::abs(position.lat - 0.5) < 1e-6);
	});
	const Extent boundary = ExtentOf({ clipped[1] });
	EXPECT_NEAR(boundary.west, 1, 1e-9);
	EXPECT_NEAR(boundary.east, 2, 1e-9);
}

TEST(AreaClip, GivesTheWholeAreaAndNoBoundaryForASurfaceThatSurroundsIt)
{
	const auto clipped = ClipGeometryToArea(SurfaceOf(Box(-5, -5, 5, 5)), kArea);
	ASSERT_EQ(clipped.size(), 1u);
	EXPECT_EQ(clipped[0].type, GeometryType::Surface);
	const Extent extent = ExtentOf(clipped);
	EXPECT_NEAR(extent.west, 0, 1e-9);
	EXPECT_NEAR(extent.east, 2, 1e-9);
	EXPECT_NEAR(extent.south, 0, 1e-9);
	EXPECT_NEAR(extent.north, 1, 1e-6);
}

TEST(AreaClip, KeepsAHoleAHole)
{
	const auto clipped = ClipGeometryToArea(SurfaceOf(Box(-5, -5, 5, 5), { Box(0.5, 0.25, 1, 0.75) }), kArea);
	ASSERT_EQ(clipped.size(), 2u);
	ASSERT_EQ(clipped[0].patches.size(), 1u);
	ASSERT_EQ(clipped[0].patches[0].interiors.size(), 1u);
	const Extent hole = ExtentOf({ CurveGeometry(clipped[0].patches[0].interiors) });
	EXPECT_NEAR(hole.west, 0.5, 1e-9);
	EXPECT_NEAR(hole.east, 1, 1e-9);
	// The hole's edge is a real edge of the feature, and is inside: it is what gets stroked.
	const Extent boundary = ExtentOf({ clipped[1] });
	EXPECT_NEAR(boundary.west, 0.5, 1e-9);
	EXPECT_NEAR(boundary.east, 1, 1e-9);
}

TEST(AreaClip, ClipsToASectorWiderThanAHalfCircleWhichIsNotConvex)
{
	LookAheadSettings settings;
	settings.shape = LookAheadShape::Sector;
	settings.minutes = 60;
	settings.halfAngle = 135;
	const auto sector = LookAheadArea(LonLat(0, 0), 0.0, 60.0, settings);
	const auto clipped = ClipGeometryToArea(SurfaceOf(Box(-5, -5, 5, 5)), sector);
	// The sector reaches a degree out in every direction but astern, where the wedge between
	// 135 and 225 degrees is left out.
	const Extent extent = ExtentOf(clipped);
	EXPECT_NEAR(extent.west, -1, 0.01);
	EXPECT_NEAR(extent.east, 1, 0.01);
	EXPECT_NEAR(extent.north, 1, 0.01);
	EXPECT_NEAR(extent.south, -std::numbers::sqrt2 / 2.0, 0.01);
	EXPECT_TRUE(ClipGeometryToArea(PointGeometry(LonLat(0, -0.5)), sector).empty());
	EXPECT_TRUE(ClipGeometryToArea(SurfaceOf(Box(-0.1, -0.9, 0.1, -0.3)), sector).empty());
}

// The flags of the rules reach the display list, and the geometry they flag comes out of it in
// degrees: the S-101 cell that ships in SampleData, portrayed with the catalogues in ProgramData.
TEST(AlertDisplayList, TakesTheFlaggedGeometryOutOfAPortrayedCell)
{
	const auto root = testpaths::repoRoot();
	const auto cellPath = root / "SampleData" / "10100AA_X01SE.000";
	if (!std::filesystem::exists(cellPath))
	{
		GTEST_SKIP() << "sample data not available: " << cellPath.string();
	}

	FeatureCatalogue fc;
	ASSERT_TRUE(fc.Read((root / "ProgramData" / "FC" / "S-101_FC.xml").string()));
	PortrayalCatalogue pc;
	ASSERT_TRUE(pc.Open((root / "ProgramData" / "PC" / "S101_Portrayal" / "portrayal_catalogue.xml").string()));
	S100Layer layer(&fc, &pc);
	auto* cell = new S101Cell(&fc);   // the layer owns its dataset
	layer.m_spatialObject = cell;
	cell->SetLayer(&layer);
	ASSERT_TRUE(cell->Open(cellPath.wstring()));
	layer.BuildPortrayalCatalogue();
	ASSERT_TRUE(cell->pcManager && cell->pcManager->displayListSENC);
	auto& displayList = *cell->pcManager->displayListSENC;

	std::map<std::string, int> flagged;
	for (const auto& entry : displayList.displayInstructions)
	{
		if (entry.second->alertReference)
		{
			flagged[entry.second->alertReference->reference]++;
		}
	}
	EXPECT_GT(flagged["SafetyContour"], 0);
	EXPECT_GT(flagged["NavHazard"], 0);

	const AlertSource source = AlertSourceOf(displayList, "cell", "10100AA_X01SE", &Catalogue());
	ASSERT_FALSE(source.candidates.empty());

	// Everything is in degrees, in one small part of the world.
	Extent extent;
	std::map<std::string, int> candidates;
	std::size_t parts = 0;
	for (const AlertCandidate& candidate : source.candidates)
	{
		candidates[candidate.reference]++;
		EXPECT_FALSE(candidate.featureCode.empty());
		for (const AlertPart& part : candidate.parts)
		{
			parts++;
			extent.west = std::min(extent.west, part.box.minLon);
			extent.east = std::max(extent.east, part.box.maxLon);
			extent.south = std::min(extent.south, part.box.minLat);
			extent.north = std::max(extent.north, part.box.maxLat);
		}
	}
	EXPECT_GT(parts, 0u);
	EXPECT_GE(extent.west, -180.0);
	EXPECT_LE(extent.east, 180.0);
	EXPECT_GE(extent.south, -90.0);
	EXPECT_LE(extent.north, 90.0);
	EXPECT_LT(extent.east - extent.west, 5.0);
	EXPECT_LT(extent.north - extent.south, 5.0);
	std::cout << "[alerts] instructions flagged:";
	for (const auto& [reference, count] : flagged) std::cout << ' ' << reference << '=' << count;
	std::cout << "; candidates:";
	for (const auto& [reference, count] : candidates) std::cout << ' ' << reference << '=' << count;
	std::cout << "; box " << extent.west << ' ' << extent.south << ' ' << extent.east << ' ' << extent.north << '\n';

	// An area over the whole cell meets what is flagged in it; one far from it meets nothing.
	const std::vector<Position> whole{
		route_test::At(extent.south - 0.01, extent.west - 0.01), route_test::At(extent.south - 0.01, extent.east + 0.01),
		route_test::At(extent.north + 0.01, extent.east + 0.01), route_test::At(extent.north + 0.01, extent.west - 0.01),
		route_test::At(extent.south - 0.01, extent.west - 0.01) };
	AlertDetectionOptions planning;
	planning.mode = AlertMode::RoutePlan;
	const auto everything = DetectAlerts(whole, std::span<const AlertSource>(&source, 1), planning);
	EXPECT_GT(everything.size(), source.candidates.size() / 2);
	EXPECT_LE(everything.size(), source.candidates.size());
	std::cout << "[alerts] met by an area over the cell: " << everything.size() << " of " << source.candidates.size() << '\n';
	const auto away = LookAheadArea(route_test::At(extent.north + 10.0 > 80.0 ? extent.south - 10.0 : extent.north + 10.0, extent.west), 0.0, 10.0);
	EXPECT_TRUE(DetectAlerts(away, std::span<const AlertSource>(&source, 1), planning).empty());
}

// A route laid across a cell of the Korean test data is checked against what the cell flags:
// the whole way from the rules to the legs of the route, on real data.
TEST(AlertDisplayList, ChecksARouteAcrossACellOfTheReferenceData)
{
	// A harbour cell of Busan.
	const auto cellPath = testpaths::tdsRoot() / L"KOR_TDS" / L"S100_ROOT" / L"S-101" / L"DATASET_FILES" / L"101KR005G3B33" / L"101KR005G3B33.000";
	if (!std::filesystem::exists(cellPath))
	{
		GTEST_SKIP() << "reference cell not available: " << cellPath.string();
	}
	const auto root = testpaths::repoRoot();
	FeatureCatalogue fc;
	ASSERT_TRUE(fc.Read((root / "ProgramData" / "FC" / "S-101_FC.xml").string()));
	PortrayalCatalogue pc;
	ASSERT_TRUE(pc.Open((root / "ProgramData" / "PC" / "S101_Portrayal" / "portrayal_catalogue.xml").string()));
	S100Layer layer(&fc, &pc);
	auto* cell = new S101Cell(&fc);   // the layer owns its dataset
	layer.m_spatialObject = cell;
	cell->SetLayer(&layer);
	ASSERT_TRUE(cell->Open(cellPath.wstring()));
	layer.BuildPortrayalCatalogue();
	ASSERT_TRUE(cell->pcManager && cell->pcManager->displayListSENC);

	const auto before = std::chrono::steady_clock::now();
	const std::vector<AlertSource> sources{
		AlertSourceOf(*cell->pcManager->displayListSENC, "cell", cellPath.stem().string(), &Catalogue()) };
	const auto taken = std::chrono::steady_clock::now();
	ASSERT_FALSE(sources[0].candidates.empty()) << cell->pcManager->displayListSENC->displayInstructions.size() << " instructions";

	Extent extent;
	std::size_t parts = 0;
	std::map<std::string, int> candidates;
	for (const AlertCandidate& candidate : sources[0].candidates)
	{
		candidates[candidate.reference]++;
		for (const AlertPart& part : candidate.parts)
		{
			parts++;
			extent.west = std::min(extent.west, part.box.minLon);
			extent.east = std::max(extent.east, part.box.maxLon);
			extent.south = std::min(extent.south, part.box.minLat);
			extent.north = std::max(extent.north, part.box.maxLat);
		}
	}

	// From one corner of what is flagged to the other by way of the middle, a cable either side.
	const Position southWest = route_test::At(extent.south, extent.west);
	const Position middle = route_test::At((extent.south + extent.north) / 2.0, (extent.west + extent.east) / 2.0);
	const Position northEast = route_test::At(extent.north, extent.east);
	const s100::route::Route route{ route_test::StartAt(southWest), route_test::MiddleAt(middle, 0.1, 0.1), route_test::EndAt(northEast, 0.1) };
	const auto result = s100::route::CheckRoute(route, sources);
	const auto checked = std::chrono::steady_clock::now();

	EXPECT_EQ(result.legs.size(), 2u);
	EXPECT_FALSE(result.alerts.empty());
	EXPECT_LT(result.alerts.size(), sources[0].candidates.size());
	for (const auto& found : result.alerts)
	{
		EXPECT_FALSE(found.withinArea.empty()) << found.featureId << ' ' << found.reference;
		EXPECT_FALSE(found.message.empty());
	}

	const auto ms = [](auto from, auto to) { return std::chrono::duration_cast<std::chrono::milliseconds>(to - from).count(); };
	std::cout << "[alerts] " << cellPath.stem().string() << ": candidates";
	for (const auto& [reference, count] : candidates) std::cout << ' ' << reference << '=' << count;
	std::cout << ", parts " << parts << ", taken in " << ms(before, taken) << " ms; route check " << ms(taken, checked) << " ms, alerts "
		<< result.alerts.size() << '\n';
	for (const auto& leg : result.legs)
	{
		std::cout << "[alerts] leg " << leg.legIndex << ": " << s100::route::LegIssueSummary(leg).value_or("clear") << '\n';
	}
}

// S-98 D-3.4: alerts are worked out from the data of the largest scale.
TEST(DetectAlerts, LeavesOutWhatACellOfALargerScaleCovers)
{
	// A general cell flags a wreck ahead that the harbour cell, compiled later and larger, does
	// not have; the harbour cell covers the water ahead.
	auto general = Source({ { "old wreck", "Wreck", "NavHazard", PointGeometry(Near(0.5, 0)) } });
	general.id = "general";
	general.coverage = { { 90000, { Square(-30, -30, 60), {} } } };
	auto harbour = Source({ { "rock", "UnderwaterAwashRock", "NavHazard", PointGeometry(Near(0.7, 0)) } });
	harbour.id = "harbour";
	harbour.coverage = { { 22000, { Square(-2, -2, 4), {} } } };

	const auto area = AheadOfShip();
	const std::vector<AlertSource> both{ general, harbour };
	EXPECT_EQ(Features(DetectAlerts(area, both)), std::vector<std::string>{ "rock" });

	// Alone, the general cell is what there is.
	EXPECT_EQ(Features(DetectAlerts(area, std::span<const AlertSource>(&general, 1))), std::vector<std::string>{ "old wreck" });

	// A harbour cell that does not reach the wreck leaves it.
	harbour.coverage = { { 22000, { Square(0.6, -2, 4), {} } } };
	const std::vector<AlertSource> apart{ general, harbour };
	EXPECT_EQ(Features(DetectAlerts(area, apart)).size(), 2u);

	// A hole in the coverage of the harbour cell is not covered.
	harbour.coverage = { { 22000, { Square(-2, -2, 4), { Square(0.4, -0.1, 0.2) } } } };
	const std::vector<AlertSource> holed{ general, harbour };
	EXPECT_EQ(Features(DetectAlerts(area, holed)).size(), 2u);

	// A cell that says no scale is never left out, and leaves nothing out.
	general.coverage.clear();
	harbour.coverage = { { 22000, { Square(-2, -2, 4), {} } } };
	const std::vector<AlertSource> unknown{ general, harbour };
	EXPECT_EQ(Features(DetectAlerts(area, unknown)).size(), 2u);
}

TEST(DetectAlerts, KeepsAnAreaThatReachesOutOfTheCoverageOfTheLargerScale)
{
	// The depth area of the general cell runs on past the harbour cell inside the area searched.
	auto general = Source({ { "shoal", "DepthArea", "SafetyContour", SurfaceOf(Square(0.2, -5, 10)) } });
	general.coverage = { { 90000, { Square(-30, -30, 60), {} } } };
	auto harbour = Source({});
	harbour.coverage = { { 22000, { Square(-2, -2, 2.5), {} } } };
	const auto area = AheadOfShip();
	const std::vector<AlertSource> both{ general, harbour };
	EXPECT_EQ(Features(DetectAlerts(area, both)), std::vector<std::string>{ "shoal" });

	// Covered all the way, it is the harbour cell's to flag.
	harbour.coverage = { { 22000, { Square(-2, -2, 4), {} } } };
	const std::vector<AlertSource> covered{ general, harbour };
	EXPECT_TRUE(DetectAlerts(area, covered).empty());
}
