// ECDIS Chart 1 and the colour test diagram (GISLibrary/Chart1.h, S-98 18.5 and 18.6).
#include <gtest/gtest.h>

#include "TestPaths.h"
#include "../GISLibrary/Chart1.h"

#include <filesystem>
#include <fstream>
#include <iostream>

TEST(Chart1, TellsAPageOfChart1ByTheNameOfItsDataset)
{
	EXPECT_EQ(GISLibrary::Chart1PageCode("101AA005C1AB1"), "AB1");
	EXPECT_EQ(GISLibrary::Chart1PageCode("101AA005C1WOO"), "WOO");
	EXPECT_EQ(GISLibrary::Chart1PageCode("101aa005c1qo2"), "");
	// Other datasets of the test data, and charts.
	EXPECT_EQ(GISLibrary::Chart1PageCode("101AA000DS032"), "");
	EXPECT_EQ(GISLibrary::Chart1PageCode("101KR004G3A40"), "");
	EXPECT_EQ(GISLibrary::Chart1PageCode("10100AA_X01SE"), "");
	EXPECT_EQ(GISLibrary::Chart1PageCode(""), "");
}

TEST(Chart1, NamesAPageByTheGroupsOfInt1ItShows)
{
	EXPECT_EQ(GISLibrary::Chart1TitleOf("AB1"), "A, B  General; Positions, Distances, Directions, Compass (1)");
	EXPECT_EQ(GISLibrary::Chart1TitleOf("FOO"), "F  Ports");
	EXPECT_EQ(GISLibrary::Chart1TitleOf("QO2"), "Q  Buoys, Beacons (2)");
	EXPECT_EQ(GISLibrary::Chart1TitleOf("JKL"), "J, K, L  Nature of the Seabed; Rocks, Wrecks, Obstructions; Offshore Installations");
	EXPECT_EQ(GISLibrary::Chart1TitleOf("WOO"), "Colour test diagram");
	// A code with a letter that is no group of INT1 is left as it is.
	EXPECT_EQ(GISLibrary::Chart1TitleOf("XMS"), "XMS");
	EXPECT_EQ(GISLibrary::Chart1TitleOf(""), "");
}

TEST(Chart1, ListsThePagesOfAFolderWithTheColourTestLast)
{
	const auto folder = std::filesystem::temp_directory_path() / "opens100-chart1-test";
	std::filesystem::remove_all(folder);
	std::filesystem::create_directories(folder);
	for (const char* name : { "101AA005C1WOO.000", "101AA005C1QO1.000", "101AA005C1AB1.000", "101AA000DS032.000", "101AA005C1FOO.001", "CATALOG.XML" })
	{
		std::ofstream(folder / name) << "x";
	}
	const auto pages = GISLibrary::Chart1PagesIn(folder);
	ASSERT_EQ(pages.size(), 3u);
	EXPECT_EQ(pages[0].name, "101AA005C1AB1");
	EXPECT_EQ(pages[1].name, "101AA005C1QO1");
	EXPECT_EQ(pages[2].name, "101AA005C1WOO");
	EXPECT_TRUE(pages[2].colourTest);
	EXPECT_FALSE(pages[0].colourTest);
	EXPECT_EQ(pages[1].path, folder / "101AA005C1QO1.000");
	std::filesystem::remove_all(folder);

	EXPECT_TRUE(GISLibrary::Chart1PagesIn(folder / "none").empty());
}

// The datasets of S-164, where they have been copied to SampleData.
TEST(Chart1, FindsThePagesOfTheTestData)
{
	const auto folder = testpaths::repoRoot() / "SampleData" / "chart1";
	if (!std::filesystem::exists(folder))
	{
		GTEST_SKIP() << "Chart 1 datasets not found: " << folder;
	}
	const auto pages = GISLibrary::Chart1PagesIn(folder);
	for (const auto& page : pages)
	{
		std::cout << "  " << page.name << "  " << page.title << "\n";
	}
	ASSERT_FALSE(pages.empty());
	EXPECT_TRUE(pages.back().colourTest);
}
