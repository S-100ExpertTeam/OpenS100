// Date-dependent features and the viewing date (GISLibrary/ViewingDate.h, S-98 11.7).
#include <gtest/gtest.h>

#include "TestPaths.h"
#include "../GISLibrary/ViewingDate.h"
#include "FeatureCatalogue.h"
#include "PCOutputSchemaManager.h"
#include "S100Layer.h"
#include "S101Cell.h"
#include "SENC_DisplayList.h"
#include "SENC_Instruction.h"
#include "DrawingOrder.h"
#include "DrawingSet.h"
#include "../GeoMetryLibrary/ENCCommon.h"
#include "../GeoMetryLibrary/Scaler.h"
#include "../PortrayalCatalogue/PortrayalCatalogue.h"

#include <filesystem>
#include <iostream>
#include <map>
#include <set>
#include <variant>
#include <vector>

using GISLibrary::ViewingDates;

namespace
{
	S100_TM_Period Period(const char* begin, const char* end)
	{
		S100_TM_Period period;
		if (begin)
		{
			period.begin = std::string(begin);
		}
		if (end)
		{
			period.end = std::string(end);
		}
		return period;
	}

	bool Valid(const S100_TM_Period& period, int from, int to)
	{
		const std::vector<S100_TM_Period> periods{ period };
		return GISLibrary::ValidWithin(periods, ViewingDates{ from, to });
	}
}

TEST(ViewingDate, ReadsADateAsItIsWritten)
{
	EXPECT_EQ(GISLibrary::ParseViewingDate("20130102"), 20130102);
	EXPECT_EQ(GISLibrary::ParseViewingDate("2013-01-02"), 20130102);
	EXPECT_EQ(GISLibrary::ParseViewingDate(" 2013.01.02 "), 20130102);
	EXPECT_EQ(GISLibrary::ParseViewingDate("20240229"), 20240229);
	EXPECT_FALSE(GISLibrary::ParseViewingDate("20230229"));
	EXPECT_FALSE(GISLibrary::ParseViewingDate("20131301"));
	EXPECT_FALSE(GISLibrary::ParseViewingDate("2013"));
	EXPECT_FALSE(GISLibrary::ParseViewingDate("tomorrow"));
	EXPECT_FALSE(GISLibrary::ParseViewingDate(""));
}

TEST(ViewingDate, WithoutASelectionLooksAtToday)
{
	EXPECT_EQ(GISLibrary::ViewingDatesOf(0, 0, 20121212), (ViewingDates{ 20121212, 20121212 }));
	// One date selected is that date alone, whichever box it was written in.
	EXPECT_EQ(GISLibrary::ViewingDatesOf(20130102, 0, 20121212), (ViewingDates{ 20130102, 20130102 }));
	EXPECT_EQ(GISLibrary::ViewingDatesOf(0, 20130102, 20121212), (ViewingDates{ 20130102, 20130102 }));
	// A range is put the right way round.
	EXPECT_EQ(GISLibrary::ViewingDatesOf(20130110, 20130102, 20121212), (ViewingDates{ 20130102, 20130110 }));
}

TEST(ViewingDate, WhatHasNoPeriodIsAlwaysInForce)
{
	EXPECT_TRUE(GISLibrary::ValidWithin({}, ViewingDates{ 20121212, 20121212 }));
}

// S-98 11.7.1: a traffic separation scheme comes into effect on 01.01.2013; on 12.12.2012 it is
// not shown, with the date set to 02.01.2013 it is.
TEST(ViewingDate, AFeatureIsShownFromTheDateItStarts)
{
	const auto scheme = Period("20130101", nullptr);
	EXPECT_FALSE(Valid(scheme, 20121212, 20121212));
	EXPECT_TRUE(Valid(scheme, 20130101, 20130101));
	EXPECT_TRUE(Valid(scheme, 20130102, 20130102));
	// A range that reaches the start shows it.
	EXPECT_TRUE(Valid(scheme, 20121212, 20130105));
}

TEST(ViewingDate, AFeatureIsShownUntilTheDateItEnds)
{
	const auto old = Period(nullptr, "20121231");
	EXPECT_TRUE(Valid(old, 20121212, 20121212));
	EXPECT_TRUE(Valid(old, 20121231, 20121231));
	EXPECT_FALSE(Valid(old, 20130102, 20130102));

	const auto works = Period("20130301", "20130630");
	EXPECT_FALSE(Valid(works, 20130228, 20130228));
	EXPECT_TRUE(Valid(works, 20130401, 20130401));
	EXPECT_FALSE(Valid(works, 20130701, 20130801));
	EXPECT_TRUE(Valid(works, 20130101, 20131231));
}

TEST(ViewingDate, ASeasonalFeatureIsShownInItsSeasonEveryYear)
{
	// Racing buoys from the first of April to the end of September.
	for (const auto& season : { Period("--0401", "--0930"), Period("----0401", "----0930") })
	{
		EXPECT_FALSE(Valid(season, 20130315, 20130315));
		EXPECT_TRUE(Valid(season, 20130401, 20130401));
		EXPECT_TRUE(Valid(season, 20250715, 20250715));
		EXPECT_FALSE(Valid(season, 20251001, 20251231));
		EXPECT_TRUE(Valid(season, 20250301, 20250410));
		// A range of a year or more meets every season.
		EXPECT_TRUE(Valid(season, 20251001, 20261001));
	}
	// A season over the new year: ice buoys from November to March.
	const auto winter = Period("--1101", "--0331");
	EXPECT_TRUE(Valid(winter, 20251215, 20251215));
	EXPECT_TRUE(Valid(winter, 20260210, 20260210));
	EXPECT_FALSE(Valid(winter, 20260601, 20260901));
	EXPECT_TRUE(Valid(winter, 20261020, 20261105));
	// A range over the new year.
	EXPECT_TRUE(Valid(Period("--0105", "--0110"), 20251220, 20260107));
	EXPECT_FALSE(Valid(Period("--0601", "--0610"), 20251220, 20260107));
}

TEST(ViewingDate, SeveralPeriodsAreInForceWhenAnyIs)
{
	const std::vector<S100_TM_Period> periods{ Period("--0401", "--0430"), Period("--0901", "--0930") };
	EXPECT_TRUE(GISLibrary::ValidWithin(periods, ViewingDates{ 20250915, 20250915 }));
	EXPECT_FALSE(GISLibrary::ValidWithin(periods, ViewingDates{ 20250615, 20250615 }));
}

TEST(ViewingDate, APeriodThatCannotBeReadHidesNothing)
{
	EXPECT_TRUE(Valid(Period("soon", "later"), 20250615, 20250615));
	EXPECT_TRUE(Valid(Period("2025", "2026"), 20300101, 20300101));
}

TEST(ViewingDate, SaysWhenTheDisplayIsNotOfToday)
{
	EXPECT_EQ(GISLibrary::ViewingDateIndication(ViewingDates{ 20121212, 20121212 }, 20121212), "");
	EXPECT_EQ(GISLibrary::ViewingDateIndication(ViewingDates{ 20121201, 20130105 }, 20121212), "");
	EXPECT_EQ(GISLibrary::ViewingDateIndication(ViewingDates{ 20130102, 20130102 }, 20121212),
		"Display Not Current Time - Display is based on date 02 Jan 2013");
	EXPECT_EQ(GISLibrary::ViewingDateIndication(ViewingDates{ 20130102, 20130110 }, 20121212),
		"Display Not Current Time - Display is based on viewing date range from 02 Jan 2013 to 10 Jan 2013");
}

// The periods the rules give reach the display list: a sample cell with date-dependent
// features, portrayed with the catalogues in ProgramData.
TEST(ViewingDate, ThePeriodsOfTheRulesReachTheDisplayList)
{
	const auto root = testpaths::repoRoot();
	const auto cellPath = root / "SampleData" / "10100AA_X01NW.000";
	if (!std::filesystem::exists(cellPath))
	{
		GTEST_SKIP() << "sample cell not found: " << cellPath;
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

	// What is date-dependent, and of that what is in force on a day of each season.
	int dependent = 0;
	int january = 0;
	int july = 0;
	std::map<std::string, int> periods;
	for (const auto& entry : cell->pcManager->displayListSENC->displayInstructions)
	{
		const auto& valid = entry.second->timeValid;
		if (valid.empty())
		{
			continue;
		}
		dependent++;
		january += GISLibrary::ValidWithin(valid, ViewingDates{ 20260115, 20260115 }) ? 1 : 0;
		july += GISLibrary::ValidWithin(valid, ViewingDates{ 20260715, 20260715 }) ? 1 : 0;
		for (const auto& period : valid)
		{
			const auto text = [](const std::optional<S100_TM_Instant>& instant) {
				const auto* string = instant ? std::get_if<std::string>(&*instant) : nullptr;
				return string ? *string : std::string("*");
			};
			periods[text(period.begin) + " to " + text(period.end)]++;
		}
	}
	for (const auto& [period, count] : periods)
	{
		std::cout << "  " << period << ": " << count << " instructions\n";
	}
	std::cout << "  in force on 15 Jan 2026: " << january << ", on 15 Jul 2026: " << july << " of " << dependent << "\n";
	EXPECT_GT(dependent, 0);
	// Some of them are out of force on one of the two days.
	EXPECT_TRUE(january < dependent || july < dependent);

	// A view shows fewer instructions on a date when some are out of force.
	Scaler scaler;
	scaler.SetScreen(0, 0, 1600, 1000);
	scaler.SetMap(layer.m_mbr);
	const auto shownOn = [&](int date) {
		ENCCommon::VIEWING_DATE_FROM = date;
		ENCCommon::VIEWING_DATE_TO = 0;
		DrawingSet set;
		std::set<int> priorities;
		s100::render::CollectInstructions(*cell->pcManager->displayListSENC, 1, scaler, nullptr, set, priorities);
		std::size_t collected = 0;
		for (const int priority : priorities)
		{
			collected += set.GetAreaList(priority)->size() + set.GetLineList(priority)->size() + set.GetPointList(priority)->size()
				+ set.GetTextList(priority)->size() + set.GetAugmentedRayList(priority)->size() + set.GetAugmentedPathList(priority)->size();
		}
		return collected;
	};
	const std::size_t in2021 = shownOn(20210615);
	const std::size_t in2026 = shownOn(20260115);
	ENCCommon::VIEWING_DATE_FROM = 0;
	std::cout << "  shown on 15 Jun 2021: " << in2021 << ", on 15 Jan 2026: " << in2026 << "\n";
	EXPECT_EQ(in2021 - in2026, static_cast<std::size_t>(dependent - january));
}
