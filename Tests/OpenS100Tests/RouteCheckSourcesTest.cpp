// What a route check searches, taken from the charts that are open (GISLibrary/RouteCheckSources.h).
#include <gtest/gtest.h>

#include "TestPaths.h"
#include "RouteTestSupport.h"

#include "../GISLibrary/CatalogManager.h"
#include "../GISLibrary/GISLibrary.h"
#include "../GISLibrary/Layer.h"
#include "../GISLibrary/LayerManager.h"
#include "../GISLibrary/RouteCheck.h"
#include "../GISLibrary/RouteCheckSources.h"
#include "../GISLibrary/S100SpatialObject.h"
#include "../GeoMetryLibrary/GeoCommonFuc.h"

#include <filesystem>

using namespace s100::route;
using route_test::At;

TEST(RouteCheckSources, GivesTheGroundOfEachLegWithItsCorridorAndRoom)
{
	const Route route{ route_test::StartAt(At(35.0, 129.0)), route_test::MiddleAt(At(35.5, 129.0), 0.5, 1.0),
		route_test::EndAt(At(35.5, 129.5), 0.2) };
	const auto ground = GISLibrary::RouteGround(route, 0.5, 0.3);
	ASSERT_EQ(ground.size(), 2u);
	// The first leg runs north: 1 mile of corridor and 0.3 of room either side, in minutes of arc.
	EXPECT_NEAR(ground[0].minY, 35.0 - 1.3 / 60.0, 1e-9);
	EXPECT_NEAR(ground[0].maxY, 35.5 + 1.3 / 60.0, 1e-9);
	EXPECT_LT(ground[0].minX, 129.0 - 1.3 / 60.0) << "a minute of longitude is shorter than a mile there";
	// The second: its own limit (0.2) is narrower than the corridor asked for (0.5).
	EXPECT_NEAR(ground[1].maxY, 35.5 + 0.8 / 60.0, 1e-9);
	EXPECT_TRUE(GISLibrary::RouteGround(Route{ route_test::StartAt(At(35.0, 129.0)) }).empty());
}

TEST(RouteCheckSources, TakesASourceFromEveryChartThatIsOnAndTheSameChartsGiveTheSameSources)
{
	const auto cell = testpaths::korS101Cell();
	if (!std::filesystem::exists(cell))
	{
		GTEST_SKIP() << "reference cell not available: " << cell.string();
	}
	CGISLibraryApp gis;
	auto* catalogues = gis.GetCatalogManager();
	ASSERT_NE(catalogues->addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()), nullptr);
	ASSERT_NE(catalogues->addPC((testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal" / "portrayal_catalogue.xml").wstring()), nullptr);
	ASSERT_TRUE(gis.AddLayer(cell.wstring()));

	auto found = GISLibrary::CollectRouteCheckSources(*gis.GetLayerManager());
	ASSERT_EQ(found.sources.size(), 1u);
	ASSERT_EQ(found.datasets.size(), 1u);
	EXPECT_EQ(static_cast<void*>(found.datasets[0]), static_cast<void*>(dynamic_cast<S100SpatialObject*>(gis.GetLayerManager()->layers.front()->m_spatialObject)));
	EXPECT_NE(found.portrayal, nullptr);
	EXPECT_NE(found.sources[0].catalogue, nullptr) << "the alert catalogue of the portrayal catalogue";
	EXPECT_EQ(found.catalogues.size(), 1u);
	EXPECT_EQ(found.beyondView, 0u);

	// A route across the cell is checked against it without a fault.
	const MBR extent = gis.GetLayerManager()->layers.front()->GetMBR();
	double west = extent.xmin, south = extent.ymin, east = extent.xmax, north = extent.ymax;
	inverseProjection(west, south);
	inverseProjection(east, north);
	const Route route{ route_test::StartAt(At(south, west)), route_test::EndAt(At(north, east)) };
	const auto result = CheckRoute(route, found.sources);
	EXPECT_EQ(result.legs.size(), 1u);

	// Asked again with nothing changed: the same sources, and the catalogue is not read twice.
	const auto again = GISLibrary::CollectRouteCheckSources(*gis.GetLayerManager(), {}, 24, std::move(found.catalogues));
	EXPECT_EQ(again.of, found.of);
	EXPECT_EQ(again.catalogues.size(), 1u);

	// A chart that is off is not searched.
	gis.GetLayerManager()->layers.front()->LayerOff();
	const auto off = GISLibrary::CollectRouteCheckSources(*gis.GetLayerManager());
	EXPECT_TRUE(off.sources.empty());
	EXPECT_NE(off.of, again.of);
}
