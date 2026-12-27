// Sun illumination of a grid of depths (Coverage/SunIllumination.h, S-98 Appendix D, D-1.1).
#include <gtest/gtest.h>

#include "Coverage/CoverageRaster.h"
#include "Coverage/SunIllumination.h"
#include "CoverageDataset.h"
#include "../GeoMetryLibrary/ENCCommon.h"

#include <vector>

using namespace s100::coverage;

namespace
{
	constexpr double fill = 1000000.0;

	// Five columns going east and five rows going north, about 10 m apart.
	RegularGrid Grid()
	{
		RegularGrid grid;
		grid.originLon = 129.0;
		grid.originLat = 35.0;
		grid.spacingLon = 0.00011;
		grid.spacingLat = 0.00009;
		grid.cols = 5;
		grid.rows = 5;
		return grid;
	}

	// Depths by the column and the row of a node.
	template <typename DepthOf>
	std::vector<float> Depths(const RegularGrid& grid, DepthOf depthOf)
	{
		std::vector<float> depths;
		for (int row = 0; row < grid.rows; ++row)
		{
			for (int col = 0; col < grid.cols; ++col)
			{
				depths.push_back(static_cast<float>(depthOf(col, row)));
			}
		}
		return depths;
	}

	float At(const std::vector<float>& shade, const RegularGrid& grid, int col, int row)
	{
		return shade[static_cast<std::size_t>(row) * static_cast<std::size_t>(grid.cols) + static_cast<std::size_t>(col)];
	}
}

TEST(SunIllumination, ALevelSeabedIsAsBrightAsItWas)
{
	const RegularGrid grid = Grid();
	const auto shade = sunShade(grid, Depths(grid, [](int, int) { return 20.0; }), fill, SunPosition{});
	ASSERT_EQ(shade.size(), grid.nodeCount());
	for (const float brightness : shade)
	{
		EXPECT_FLOAT_EQ(brightness, 1.0f);
	}
}

TEST(SunIllumination, ASlopeFacingTheSunIsBrighterAndOneFacingAwayDarker)
{
	const RegularGrid grid = Grid();
	// Deeper to the east: the seabed falls to the east and faces east.
	const auto fallsEast = Depths(grid, [](int col, int) { return 10.0 + col; });
	const auto fromEast = sunShade(grid, fallsEast, fill, SunPosition{ 90, 45 });
	const auto fromWest = sunShade(grid, fallsEast, fill, SunPosition{ 270, 45 });
	EXPECT_GT(At(fromEast, grid, 2, 2), 1.0f);
	EXPECT_LT(At(fromWest, grid, 2, 2), 1.0f);
	// From the north or the south it is lit nearly as a level seabed is.
	EXPECT_NEAR(At(sunShade(grid, fallsEast, fill, SunPosition{ 0, 45 }), grid, 2, 2),
		At(sunShade(grid, fallsEast, fill, SunPosition{ 180, 45 }), grid, 2, 2), 1e-4);

	// Deeper to the north: it faces north.
	const auto fallsNorth = Depths(grid, [](int, int row) { return 10.0 + row; });
	EXPECT_GT(At(sunShade(grid, fallsNorth, fill, SunPosition{ 0, 45 }), grid, 2, 2), 1.0f);
	EXPECT_LT(At(sunShade(grid, fallsNorth, fill, SunPosition{ 180, 45 }), grid, 2, 2), 1.0f);
}

TEST(SunIllumination, RowsGoingSouthTurnTheSlopeAbout)
{
	RegularGrid grid = Grid();
	grid.spacingLat = -grid.spacingLat;
	// Deeper with the row is deeper to the south now.
	const auto depths = Depths(grid, [](int, int row) { return 10.0 + row; });
	EXPECT_GT(At(sunShade(grid, depths, fill, SunPosition{ 180, 45 }), grid, 2, 2), 1.0f);
	EXPECT_LT(At(sunShade(grid, depths, fill, SunPosition{ 0, 45 }), grid, 2, 2), 1.0f);
}

TEST(SunIllumination, StaysWithinItsLimitsAndLeavesNoDataAlone)
{
	const RegularGrid grid = Grid();
	// A wall, and a node without a depth.
	auto depths = Depths(grid, [](int col, int) { return col < 2 ? 5.0 : 500.0; });
	depths[12] = static_cast<float>(fill);
	for (const double azimuth : { 0.0, 90.0, 180.0, 270.0 })
	{
		const auto shade = sunShade(grid, depths, fill, SunPosition{ azimuth, 30 });
		for (const float brightness : shade)
		{
			EXPECT_GE(brightness, 0.4f);
			EXPECT_LE(brightness, 1.5f);
		}
		EXPECT_FLOAT_EQ(shade[12], 1.0f);
	}
	// Too small a grid to have a slope.
	RegularGrid line = grid;
	line.rows = 1;
	EXPECT_EQ(sunShade(line, depths, fill, SunPosition{}), std::vector<float>(5, 1.0f));
}

TEST(SunIllumination, TheRasterTakesTheBrightnessOfEachNode)
{
	const RegularGrid grid = Grid();
	const auto depths = Depths(grid, [](int, int) { return 20.0; });
	const CellColor grey = [](double) -> std::optional<Rgba> { return Rgba{ 100, 200, 240, 255 }; };
	std::vector<float> shade(grid.nodeCount(), 1.0f);
	shade[0] = 0.5f;   // the south-west node
	shade[1] = 1.5f;

	const CoverageRaster raster(grid, depths, fill, grey, RasterProjection::Geographic, shade);
	ASSERT_EQ(raster.width(), 5);
	ASSERT_EQ(raster.height(), 5);
	const auto pixels = raster.pixels();
	// Row 0 of the image is the north: the south-west node is the first pixel of the last row.
	const std::uint32_t dark = pixels[20];
	EXPECT_EQ(dark & 255, 50u);
	EXPECT_EQ((dark >> 8) & 255, 100u);
	EXPECT_EQ((dark >> 16) & 255, 120u);
	EXPECT_EQ(dark >> 24, 255u);
	const std::uint32_t bright = pixels[21];
	EXPECT_EQ(bright & 255, 150u);
	EXPECT_EQ((bright >> 8) & 255, 255u);   // no brighter than white
	EXPECT_EQ((bright >> 16) & 255, 255u);
	// A node of brightness 1 keeps its colour.
	EXPECT_EQ(pixels[22] & 0xFFFFFF, 100u | (200u << 8) | (240u << 16));
}

// The mariner selects it, and Base or Standard Display puts it off (D-1.1).
TEST(SunIllumination, IsOffInBaseAndStandardDisplay)
{
	struct Scope
	{
		GISLibrary::CoverageDataset::DepthSettings settings = GISLibrary::CoverageDataset::GetDepthSettings();
		GeoMetryLibrary::DisplayModeTable mode = ENCCommon::DISPLAY_MODE;
		~Scope()
		{
			GISLibrary::CoverageDataset::SetDepthSettings(settings);
			ENCCommon::DISPLAY_MODE = mode;
		}
	} scope;

	auto settings = scope.settings;
	settings.sunIllumination = false;
	GISLibrary::CoverageDataset::SetDepthSettings(settings);
	ENCCommon::DISPLAY_MODE = GeoMetryLibrary::DisplayModeTable::all;
	EXPECT_FALSE(GISLibrary::CoverageDataset::SunIlluminationActive());

	settings.sunIllumination = true;
	GISLibrary::CoverageDataset::SetDepthSettings(settings);
	EXPECT_TRUE(GISLibrary::CoverageDataset::SunIlluminationActive());
	ENCCommon::DISPLAY_MODE = GeoMetryLibrary::DisplayModeTable::standard;
	EXPECT_FALSE(GISLibrary::CoverageDataset::SunIlluminationActive());
	ENCCommon::DISPLAY_MODE = GeoMetryLibrary::DisplayModeTable::base;
	EXPECT_FALSE(GISLibrary::CoverageDataset::SunIlluminationActive());
}
