// Manual updates (GISLibrary/ManualUpdates.h, S-98 11.11.1 and Appendix A).
#include <gtest/gtest.h>

#include "TestPaths.h"
#include "CatalogManager.h"
#include "ColorPalette.h"
#include "DisplayListJson.h"
#include "LayerManager.h"
#include "ManualUpdates.h"
#include "PCOutputSchemaManager.h"
#include "PortrayalCatalogue.h"
#include "S100Layer.h"
#include "S101Cell.h"
#include "Scaler.h"
#include "SENC_DisplayList.h"
#include "SENC_Instruction.h"

#include <filesystem>
#include <memory>
#include <string>

using namespace GISLibrary;

namespace
{
	std::filesystem::path CatalogueFolder()
	{
		return testpaths::repoRoot() / "ProgramData" / "ManualUpdates";
	}

	ManualUpdate Point(const char* feature, double lon, double lat)
	{
		ManualUpdate update;
		update.feature = feature;
		update.primitive = ManualUpdatePrimitive::Point;
		update.positions = { { lon, lat } };
		return update;
	}

	// The display list of the layer of the updates, as text.
	std::string Portrayed(const ManualUpdates& updates, CatalogManager& catalogues, const ManualUpdateCatalogues& opened)
	{
		auto* layer = NewManualUpdateLayer(updates, opened);
		if (layer == nullptr)
		{
			ADD_FAILURE() << "no layer";
			return {};
		}
		Scaler scaler;
		LayerManager layers(&scaler, &catalogues);
		EXPECT_GE(layers.AddLayer(layer), 0);     // the manager owns the layer now
		layers.BuildPortrayalCatalogue(layer);
		auto* dataset = dynamic_cast<S100SpatialObject*>(layer->GetSpatialObject());
		if (!dataset || !dataset->pcManager || !dataset->pcManager->displayListSENC)
		{
			ADD_FAILURE() << "no display list";
			return {};
		}
		return DisplayListToJson(*dataset->pcManager->displayListSENC);
	}
}

TEST(ManualUpdates, TheSymbolsAreThoseOfAppendixA)
{
	int points = 0, curves = 0, surfaces = 0;
	for (const auto& symbol : ManualUpdateSymbols())
	{
		points += symbol.primitive == ManualUpdatePrimitive::Point;
		curves += symbol.primitive == ManualUpdatePrimitive::Curve;
		surfaces += symbol.primitive == ManualUpdatePrimitive::Surface;
	}
	EXPECT_EQ(points, 9);
	EXPECT_EQ(curves, 3);
	EXPECT_EQ(surfaces, 3);
}

TEST(ManualUpdates, ARemovedUpdateIsKeptUntilTheNextVoyage)
{
	ManualUpdates updates;
	const int buoy = updates.Add(Point("Buoy", 129.0, 35.0), "2026-12-28T01:00:00Z");
	const int wreck = updates.Add(Point("Wreck", 129.1, 35.0), "2026-12-28T02:00:00Z");
	ASSERT_GT(buoy, 0);
	ASSERT_GT(wreck, buoy);
	EXPECT_EQ(updates.Add(ManualUpdate{}, "x"), 0) << "an update without a feature or a position";

	EXPECT_TRUE(updates.Remove(buoy, "2026-12-28T03:00:00Z"));
	EXPECT_FALSE(updates.Remove(buoy, "2026-12-28T04:00:00Z")) << "it is removed already";
	EXPECT_EQ(updates.DisplayedCount(), 1);
	ASSERT_NE(updates.Find(buoy), nullptr);
	EXPECT_EQ(updates.Find(buoy)->removed, "2026-12-28T03:00:00Z");

	EXPECT_TRUE(updates.Restore(buoy));
	EXPECT_EQ(updates.DisplayedCount(), 2);

	EXPECT_TRUE(updates.Remove(wreck, "2026-12-28T05:00:00Z"));
	EXPECT_EQ(updates.StartNewVoyage(), 1);
	EXPECT_EQ(updates.Find(wreck), nullptr);
	EXPECT_NE(updates.Find(buoy), nullptr);
}

TEST(ManualUpdates, TheListIsReadBackAsItWasSaved)
{
	ManualUpdates updates;
	auto area = Point("Restricted", 129.0, 35.0);
	area.primitive = ManualUpdatePrimitive::Surface;
	area.positions = { { 129.0, 35.0 }, { 129.1, 35.0 }, { 129.1, 35.1 } };
	area.name = L"Firing area \u2460";
	area.text = L"NAVAREA XI 123/26 <until further notice>";
	area.attributes = { { "restriction", L"7" } };
	const int id = updates.Add(area, "2026-12-28T01:00:00Z");
	const int gone = updates.Add(Point("Depth", 129.2, 35.2), "2026-12-28T02:00:00Z");
	updates.Remove(gone, "2026-12-28T03:00:00Z");

	const auto file = testpaths::tempDir() / "manual-updates-test.xml";
	ASSERT_TRUE(updates.Save(file));

	ManualUpdates read;
	ASSERT_TRUE(read.Load(file));
	ASSERT_EQ(read.All().size(), 2u);
	const auto* same = read.Find(id);
	ASSERT_NE(same, nullptr);
	EXPECT_EQ(same->feature, "Restricted");
	EXPECT_EQ(same->primitive, ManualUpdatePrimitive::Surface);
	ASSERT_EQ(same->positions.size(), 3u);
	EXPECT_NEAR(same->positions[2].second, 35.1, 1e-7);
	EXPECT_EQ(same->name, area.name);
	EXPECT_EQ(same->text, area.text);
	ASSERT_EQ(same->attributes.size(), 1u);
	EXPECT_EQ(same->attributes[0].first, "restriction");
	EXPECT_EQ(same->entered, "2026-12-28T01:00:00Z");
	EXPECT_EQ(read.Find(gone)->removed, "2026-12-28T03:00:00Z");
	// A new update does not take the identifier of one that is there.
	EXPECT_GT(read.Add(Point("Buoy", 1, 1), "t"), gone);

	ManualUpdates none;
	EXPECT_TRUE(none.Load(testpaths::tempDir() / "no-such-manual-updates.xml"));
	EXPECT_TRUE(none.All().empty());
	std::filesystem::remove(file);
}

TEST(ManualUpdates, TheCataloguesOfS98AreRead)
{
	CatalogManager catalogues;
	const auto opened = OpenManualUpdateCatalogues(catalogues, CatalogueFolder());
	ASSERT_TRUE(opened.Ready());
	ASSERT_NE(opened.pc->GetMainRuleFile(), nullptr);

	// The catalogue has no colour profile: its colours are those of the style sheets.
	s100::render::ColorPalette day;
	ASSERT_TRUE(day.Read(*opened.pc, "Day"));
	EXPECT_TRUE(day.Has(L"CHCOR"));
	EXPECT_TRUE(day.Has(L"DNGHL"));
	const auto orange = day.Color(L"CHCOR");     // #E38039
	EXPECT_NEAR(orange.r, 0xE3 / 255.0, 1e-3);
	EXPECT_NEAR(orange.g, 0x80 / 255.0, 1e-3);
	EXPECT_NEAR(orange.b, 0x39 / 255.0, 1e-3);
	s100::render::ColorPalette night;
	EXPECT_TRUE(night.Read(*opened.pc, "Night"));

	CatalogManager empty;
	EXPECT_FALSE(OpenManualUpdateCatalogues(empty, testpaths::tempDir() / "no-such-folder").Ready());
}

// Every symbol of Appendix A is drawn by the rules of the catalogue, not by the default rule.
TEST(ManualUpdates, EverySymbolIsDrawnByItsRule)
{
	CatalogManager catalogues;
	const auto opened = OpenManualUpdateCatalogues(catalogues, CatalogueFolder());
	ASSERT_TRUE(opened.Ready());

	ManualUpdates updates;
	double lon = 129.0;
	for (const auto& symbol : ManualUpdateSymbols())
	{
		ManualUpdate update;
		update.feature = symbol.feature;
		update.primitive = symbol.primitive;
		update.name = L"NAME" + std::to_wstring(updates.All().size());
		lon += 0.1;
		update.positions = { { lon, 35.0 } };
		if (symbol.primitive != ManualUpdatePrimitive::Point)
		{
			update.positions.push_back({ lon + 0.05, 35.0 });
		}
		if (symbol.primitive == ManualUpdatePrimitive::Surface)
		{
			update.positions.push_back({ lon + 0.05, 35.05 });
		}
		ASSERT_GT(updates.Add(update, "2026-12-28T01:00:00Z"), 0) << symbol.feature;
	}

	std::vector<int> ids;
	std::unique_ptr<S100Layer> counted(NewManualUpdateLayer(updates, opened, &ids));
	ASSERT_NE(counted, nullptr);
	EXPECT_EQ(ids.size(), ManualUpdateSymbols().size());
	counted.reset();

	const std::string json = Portrayed(updates, catalogues, opened);
	ASSERT_FALSE(json.empty());
	EXPECT_EQ(json.find("QUESMRK1"), std::string::npos) << "a feature fell to the default rule: " << json;
	for (const char* symbol : { "BCNGEN01", "BCNDEF13", "USRPNT01", "CHINFO08", "POSGEN05", "ISODGR01", "POSGEN04", "POSGEN01", "WRECKS04" })
	{
		EXPECT_NE(json.find(symbol), std::string::npos) << symbol;
	}
	EXPECT_NE(json.find("\"type\":\"line\""), std::string::npos) << json;
	EXPECT_NE(json.find("\"type\":\"area\""), std::string::npos) << json;
	EXPECT_NE(json.find("DNGHL"), std::string::npos);
	EXPECT_NE(json.find("NAME3"), std::string::npos) << "the name of a feature is written: " << json;
}

// A depth is a hazard when it is not deeper than the safety contour of the mariner.
TEST(ManualUpdates, ADepthAlertsAgainstTheSafetyContour)
{
	CatalogManager catalogues;
	const auto opened = OpenManualUpdateCatalogues(catalogues, CatalogueFolder());
	ASSERT_TRUE(opened.Ready());

	ManualUpdates updates;
	auto depth = Point("Depth", 129.0, 35.0);
	depth.attributes = { { "valueOfSounding", L"12" } };
	ASSERT_GT(updates.Add(depth, "2026-12-28T01:00:00Z"), 0);

	const auto alerts = [&](double safetyContour)
	{
		SetManualUpdateSafetyContour(opened.pc, safetyContour);
		auto* layer = NewManualUpdateLayer(updates, opened);
		Scaler scaler;
		LayerManager layers(&scaler, &catalogues);
		layers.AddLayer(layer);
		layers.BuildPortrayalCatalogue(layer);
		auto* dataset = dynamic_cast<S100SpatialObject*>(layer->GetSpatialObject());
		int count = 0, all = 0;
		for (const auto& [key, instruction] : dataset->pcManager->displayListSENC->displayInstructions)
		{
			all++;
			count += instruction->alertReference.has_value();
		}
		EXPECT_GT(all, 0);
		return count;
	};
	EXPECT_GT(alerts(20), 0) << "12 m is shoaler than a 20 m safety contour";
	EXPECT_EQ(alerts(10), 0) << "12 m is deeper than a 10 m safety contour";
}
