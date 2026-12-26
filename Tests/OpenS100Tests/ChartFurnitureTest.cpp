// The scale bar and the north arrow of a chart display (GISLibrary/ChartFurniture.h, S-98 11.9.1 and 11.9.2).
#include <gtest/gtest.h>

#include "../GISLibrary/ChartFurniture.h"
#include "../GISLibrary/ColorPalette.h"

namespace
{
	constexpr double kPixelsPerMillimetre = 4.0;
}

TEST(ChartFurniture, ScaleBarIsOneMileAtScalesLargerThanEightyThousand)
{
	// S-98 11.9.1 example 1: 1:50,000. A mile is 1852 m / 50,000 = 37.04 mm.
	const auto layout = GISLibrary::ScaleBarOf(50000.0, kPixelsPerMillimetre, 1000.0);
	EXPECT_FALSE(layout.latitudeScale);
	EXPECT_DOUBLE_EQ(layout.miles, 1.0);
	EXPECT_EQ(layout.parts, 10);
	EXPECT_NEAR(layout.length, 37.04f * 4.0f, 0.01f);
	// 3 mm in from the border, bottom justified; as wide as the symbol's stroke.
	EXPECT_NEAR(layout.x, (3.0f + 0.64f) * 4.0f, 0.001f);
	EXPECT_NEAR(layout.bottom, 1000.0f - 12.0f, 0.001f);
	EXPECT_NEAR(layout.width, 1.28f * 4.0f, 0.001f);

	EXPECT_FALSE(GISLibrary::ScaleBarOf(79999.0, kPixelsPerMillimetre, 1000.0).latitudeScale);
}

TEST(ChartFurniture, LatitudeScaleIsTenMilesAtEightyThousandAndSmaller)
{
	// S-98 11.9.1 example 2: 1:250,000. Ten miles are 18,520 m / 250,000 = 74.08 mm.
	const auto layout = GISLibrary::ScaleBarOf(250000.0, kPixelsPerMillimetre, 1000.0);
	EXPECT_TRUE(layout.latitudeScale);
	EXPECT_DOUBLE_EQ(layout.miles, 10.0);
	EXPECT_EQ(layout.parts, 5);
	EXPECT_NEAR(layout.length, 74.08f * 4.0f, 0.01f);

	EXPECT_TRUE(GISLibrary::ScaleBarOf(80000.0, kPixelsPerMillimetre, 1000.0).latitudeScale);
}

TEST(ChartFurniture, AViewWithoutAScaleHasNoBar)
{
	EXPECT_FLOAT_EQ(GISLibrary::ScaleBarOf(0.0, kPixelsPerMillimetre, 1000.0).length, 0.0f);
}

TEST(ChartFurniture, NorthArrowStandsClearOfTheScaleBarAtTheTopLeft)
{
	const auto bar = GISLibrary::ScaleBarOf(50000.0, kPixelsPerMillimetre, 1000.0);
	const auto arrow = GISLibrary::NorthArrowPlaceOf(kPixelsPerMillimetre);
	// The left edge of the symbol (1.93 mm left of its pivot) is to the right of the bar.
	EXPECT_GT(arrow.x - 1.93f * 4.0f, bar.x + bar.width / 2.0f);
	// Its head (8.25 mm above the pivot) is 3 mm down from the top.
	EXPECT_NEAR(arrow.y - 8.25f * 4.0f, 12.0f, 0.001f);
}

TEST(ChartFurniture, APaletteWithoutTheTokensKeepsTheDayColours)
{
	const s100::render::ColorPalette empty;
	const auto style = GISLibrary::ChartFurnitureStyleOf(empty);
	const GISLibrary::ChartFurnitureStyle day;
	EXPECT_FLOAT_EQ(style.scaleBarLight.r, day.scaleBarLight.r);
	EXPECT_FLOAT_EQ(style.latitudeDark.g, day.latitudeDark.g);
	EXPECT_TRUE(style.northArrowSymbol.empty());
}
