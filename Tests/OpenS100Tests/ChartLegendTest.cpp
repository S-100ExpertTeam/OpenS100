// The legend of a chart display at a position (GISLibrary/ChartLegend.h, S-98 11.10).
#include <gtest/gtest.h>

#include "TestPaths.h"
#include "ChartLegend.h"
#include "FeatureCatalogue.h"
#include "Layer.h"
#include "S100Layer.h"
#include "S101Cell.h"

#include "../GeoMetryLibrary/GeoCommonFuc.h"

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <memory>

namespace
{
	std::string ValueOf(const std::vector<GISLibrary::LegendItem>& legend, const std::string& name)
	{
		const auto found = std::find_if(legend.begin(), legend.end(), [&](const GISLibrary::LegendItem& item) { return item.name == name; });
		return found == legend.end() ? std::string("<absent>") : found->value;
	}
}

TEST(ChartLegend, WritesTheMagneticVariationAsTheSpecificationShowsIt)
{
	// S-98 Table 4: 4°15W 1990 (8'E).
	EXPECT_EQ(GISLibrary::MagneticVariationText(-4.25, 1990, 8.0), "4\xC2\xB0" "15'W 1990 (8'E)");
	EXPECT_EQ(GISLibrary::MagneticVariationText(7.5, std::nullopt, std::nullopt), "7\xC2\xB0" "30'E");
	EXPECT_EQ(GISLibrary::MagneticVariationText(-8.0, 2020, -2.5), "8\xC2\xB0" "00'W 2020 (2.5'W)");
	// Minutes that round up to sixty are the next degree.
	EXPECT_EQ(GISLibrary::MagneticVariationText(2.9999, std::nullopt, std::nullopt), "3\xC2\xB0" "00'E");
}

TEST(ChartLegend, WritesAPositionInDegreesAndMinutes)
{
	EXPECT_EQ(GISLibrary::LegendPositionText(128.752, 34.955), "34\xC2\xB0" "57.300'N 128\xC2\xB0" "45.120'E");
	EXPECT_EQ(GISLibrary::LegendPositionText(-0.5, -10.25), "10\xC2\xB0" "15.000'S 0\xC2\xB0" "30.000'W");
}

TEST(ChartLegend, WithoutAChartHasWhatTheDisplayKnows)
{
	GISLibrary::LegendDisplay display;
	display.scale = 50000.0;
	display.safetyContour = 10.0;
	display.projection = GISLibrary::ProjectionNameOf(MapProjection::Mercator);
	const auto legend = GISLibrary::ChartLegendOf(nullptr, 128.0, 35.0, display);

	EXPECT_EQ(ValueOf(legend, "Chart"), "no ENC at this position");
	EXPECT_EQ(ValueOf(legend, "Units for depth"), "metres");
	EXPECT_EQ(ValueOf(legend, "Units for height"), "metres");
	EXPECT_EQ(ValueOf(legend, "Scale of display"), "1:50000");
	EXPECT_EQ(ValueOf(legend, "Horizontal datum"), "WGS 84");
	EXPECT_EQ(ValueOf(legend, "Safety depth"), "30 m (default of the portrayal catalogue)");
	EXPECT_EQ(ValueOf(legend, "Safety contour"), "10 m selected");
	EXPECT_EQ(ValueOf(legend, "Display projection"), "Mercator");
	// What only a chart says is left out.
	EXPECT_EQ(ValueOf(legend, "Data quality"), "<absent>");
	EXPECT_EQ(ValueOf(legend, "Magnetic variation"), "<absent>");

	display.safetyDepth = 12.5;
	EXPECT_EQ(ValueOf(GISLibrary::ChartLegendOf(nullptr, 128.0, 35.0, display), "Safety depth"), "12.5 m");
}

TEST(ChartLegend, ReadsTheMetaFeaturesOfACellAtThePosition)
{
	const auto cellPath = testpaths::repoRoot() / "SampleData" / "10100AA_X01NE.000";
	if (!std::filesystem::exists(cellPath))
	{
		GTEST_SKIP() << "sample cell not found: " << cellPath;
	}
	FeatureCatalogue fc;
	ASSERT_TRUE(fc.Read((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()));
	auto layer = std::make_unique<S100Layer>(101, &fc, nullptr);
	auto* cell = new S101Cell(&fc);
	layer->m_spatialObject = cell;
	cell->SetLayer(layer.get());
	ASSERT_TRUE(cell->Open(cellPath.wstring()));

	// The middle of the cell.
	MBR box = layer->GetMBR();
	double lon = (box.xmin + box.xmax) / 2.0;
	double lat = (box.ymin + box.ymax) / 2.0;
	inverseProjection(lon, lat);

	GISLibrary::LegendDisplay display;
	display.scale = 20000.0;
	display.safetyContour = 30.0;
	const auto legend = GISLibrary::ChartLegendOf(cell, lon, lat, display);
	for (const auto& item : legend)
	{
		std::cout << "  " << item.name << ": " << item.value << "\n";
	}

	EXPECT_EQ(ValueOf(legend, "Chart"), "10100AA_X01NE.000");
	EXPECT_NE(ValueOf(legend, "Data quality"), "<absent>");
	EXPECT_NE(ValueOf(legend, "Sounding datum"), "<absent>");
	EXPECT_NE(ValueOf(legend, "Vertical datum"), "<absent>");
	EXPECT_NE(ValueOf(legend, "Magnetic variation"), "<absent>");
	EXPECT_NE(ValueOf(legend, "Edition"), "<absent>");
	EXPECT_NE(ValueOf(legend, "Last update"), "<absent>");
	EXPECT_EQ(ValueOf(legend, "Safety contour").rfind("30 m selected", 0), 0u);
}
