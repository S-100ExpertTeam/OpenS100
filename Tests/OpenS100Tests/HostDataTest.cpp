// The data the portrayal rules ask the host for (host_data): what a dataset answers about its
// features, without a rule being run.
#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "TestPaths.h"
#include "FeatureCatalogue.h"
#include "SpatialPrimitiveType.h"
#include "GF_FeatureType.h"
#include "R_FeatureRecord.h"
#include "S100Layer.h"
#include "S100SpatialObject.h"
#include "S101Cell.h"
#include "S101Creator.h"
#include "host_data.h"
#include "host_functions.h"
#include "LuaScriptingReference/lua_session.h"

namespace
{
	// A dataset of one feature.
	class OneFeature : public S100SpatialObject
	{
	public:
		GF::FeatureType feature;

		bool Open(const std::wstring&) override { return true; }
		bool OpenMetadata(const std::wstring&) override { return true; }

		int GetFeatureCount() override { return 1; }
		GF::FeatureType* GetFeatureTypeByIndex(int index) override { return index == 0 ? &feature : nullptr; }
	};
}

// The rules make a spatial association of each one the host gives, and one with no spatial type
// is an error of the rule file ("nil" not of type "SpatialType"): the feature was left with no
// portrayal at all. With an empty list the rules take it for a feature of primitive type None.
TEST(HostData, AFeatureWithNoGeometryHasNoSpatialAssociation)
{
	OneFeature dataset;
	dataset.feature.id = "7";

	hd_init(static_cast<S100SpatialObject*>(&dataset));
	const auto associations = hd_get_feature_spatial_associations("7");
	hd_delete();

	EXPECT_TRUE(associations.empty());
}

// The spatials of a cell and the relations between them (S-100 Part 13, HostGetSpatialIDs and
// HostSpatialRelate): a cell made from nothing, with a square surface that has a hole.
class HostDataSpatial : public ::testing::Test
{
protected:
	using Position = S101Creator::Position;

	void SetUp() override
	{
		auto fcPath = testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml";
		ASSERT_TRUE(fc.Read(fcPath.string()));
		layer.reset(creator.CreateLayer(std::wstring(L"101XX00REL.000"), &fc, nullptr));
		ASSERT_NE(layer, nullptr);
		cell = dynamic_cast<S101Cell*>(layer->GetSpatialObject());
		ASSERT_NE(cell, nullptr);

		// The square from 129.0 to 129.4 east and 35.0 to 35.4 north, with a hole in its middle.
		square = NewOf(SpatialPrimitiveType::surface);
		ASSERT_NE(square, nullptr);
		ASSERT_TRUE(creator.SetSurfaceGeometry(square,
			{ { 129.0, 35.0 }, { 129.4, 35.0 }, { 129.4, 35.4 }, { 129.0, 35.4 } },
			{ { { 129.15, 35.15 }, { 129.25, 35.15 }, { 129.25, 35.25 }, { 129.15, 35.25 } } }));
	}

	void TearDown() override
	{
		hd_delete();
	}

	R_FeatureRecord* NewOf(SpatialPrimitiveType primitive)
	{
		const auto codes = creator.GetFeatureTypesOf(primitive);
		return codes.empty() ? nullptr : creator.AddFeature(codes.front());
	}

	R_FeatureRecord* NewPoint(const Position& position)
	{
		auto feature = NewOf(SpatialPrimitiveType::point);
		return feature && creator.SetPointGeometry(feature, position) ? feature : nullptr;
	}

	R_FeatureRecord* NewCurve(const std::vector<Position>& positions)
	{
		auto feature = NewOf(SpatialPrimitiveType::curve);
		return feature && creator.SetCurveGeometry(feature, positions) ? feature : nullptr;
	}

	R_FeatureRecord* NewSurface(const std::vector<Position>& exterior)
	{
		auto feature = NewOf(SpatialPrimitiveType::surface);
		return feature && creator.SetSurfaceGeometry(feature, exterior) ? feature : nullptr;
	}

	// The spatial of a feature, as the rules are given it. The host data is read again: the
	// cell has the records made since.
	std::string Spatial(R_FeatureRecord* feature)
	{
		if (!feature)
		{
			return "";
		}
		hd_init(cell);
		const auto associations = hd_get_feature_spatial_associations(std::to_string(feature->GetRCID()));
		return associations.empty() ? "" : associations.front().spatial_id;
	}

	FeatureCatalogue fc;
	S101Creator creator;
	std::unique_ptr<S100Layer> layer;
	S101Cell* cell = nullptr;
	R_FeatureRecord* square = nullptr;
};

namespace
{
	// The DE-9IM patterns of the named relations.
	const char* const kWithin = "T*F**F***";
	const char* const kContains = "T*****FF*";
	const char* const kDisjoint = "FF*FF****";
	const char* const kOverlapsSurfaces = "T*T***T**";
	const char* const kCrosses = "T*T******";
}

TEST_F(HostDataSpatial, EverySpatialOfACellIsListedOnce)
{
	const auto point = Spatial(NewPoint({ 129.05, 35.05 }));
	const auto surface = Spatial(square);
	ASSERT_FALSE(point.empty());
	ASSERT_FALSE(surface.empty());

	const auto ids = hd_get_spatial_ids();

	EXPECT_EQ(ids.size(), cell->GetVecPoint().size() + cell->GetVecMultiPoint().size() + cell->GetVecCurve().size()
		+ cell->GetVecComposite().size() + cell->GetVecSurface().size());
	EXPECT_EQ(std::count(ids.begin(), ids.end(), point), 1);
	EXPECT_EQ(std::count(ids.begin(), ids.end(), surface), 1);
	// The rings of the surface are spatials of the cell as well.
	EXPECT_TRUE(std::any_of(ids.begin(), ids.end(), [](const std::string& id) { return id.rfind("Curve|", 0) == 0; }));
	for (const auto& id : ids)
	{
		EXPECT_NE(hd_get_spatial_type(id), spatial_type::unknown) << id;
	}
}

TEST_F(HostDataSpatial, APointIsWithinTheSurfaceAroundIt)
{
	const auto inside = Spatial(NewPoint({ 129.05, 35.05 }));
	const auto outside = Spatial(NewPoint({ 129.6, 35.6 }));
	const auto surface = Spatial(square);
	ASSERT_FALSE(inside.empty());
	ASSERT_FALSE(outside.empty());

	EXPECT_TRUE(hd_spatial_relate(inside, surface, kWithin));
	EXPECT_TRUE(hd_spatial_relate(surface, inside, kContains));
	EXPECT_FALSE(hd_spatial_relate(inside, surface, kDisjoint));

	EXPECT_FALSE(hd_spatial_relate(outside, surface, kWithin));
	EXPECT_TRUE(hd_spatial_relate(outside, surface, kDisjoint));
}

TEST_F(HostDataSpatial, APointInAHoleIsNotWithinTheSurface)
{
	const auto inHole = Spatial(NewPoint({ 129.2, 35.2 }));
	const auto surface = Spatial(square);
	ASSERT_FALSE(inHole.empty());

	EXPECT_FALSE(hd_spatial_relate(inHole, surface, kWithin));
	EXPECT_TRUE(hd_spatial_relate(inHole, surface, kDisjoint));
}

TEST_F(HostDataSpatial, ACurveCrossesTheSurfaceItGoesThrough)
{
	const auto through = Spatial(NewCurve({ { 128.9, 35.05 }, { 129.5, 35.05 } }));
	const auto within = Spatial(NewCurve({ { 129.02, 35.05 }, { 129.1, 35.05 }, { 129.1, 35.1 } }));
	const auto away = Spatial(NewCurve({ { 130.0, 36.0 }, { 130.1, 36.1 } }));
	const auto surface = Spatial(square);
	ASSERT_FALSE(through.empty());
	ASSERT_FALSE(within.empty());
	ASSERT_FALSE(away.empty());

	EXPECT_TRUE(hd_spatial_relate(through, surface, kCrosses));
	EXPECT_FALSE(hd_spatial_relate(through, surface, kWithin));

	EXPECT_TRUE(hd_spatial_relate(within, surface, kWithin));
	EXPECT_FALSE(hd_spatial_relate(within, surface, kCrosses));

	EXPECT_TRUE(hd_spatial_relate(away, surface, kDisjoint));
	// The two curves meet nowhere.
	EXPECT_TRUE(hd_spatial_relate(within, away, kDisjoint));
}

TEST_F(HostDataSpatial, TwoSurfacesOverlapWhereEachHasAPartOfTheOther)
{
	const auto overlapping = Spatial(NewSurface({ { 129.3, 35.3 }, { 129.6, 35.3 }, { 129.6, 35.6 }, { 129.3, 35.6 } }));
	const auto inside = Spatial(NewSurface({ { 129.02, 35.02 }, { 129.1, 35.02 }, { 129.1, 35.1 }, { 129.02, 35.1 } }));
	const auto surface = Spatial(square);
	ASSERT_FALSE(overlapping.empty());
	ASSERT_FALSE(inside.empty());

	EXPECT_TRUE(hd_spatial_relate(overlapping, surface, kOverlapsSurfaces));
	EXPECT_FALSE(hd_spatial_relate(overlapping, surface, kWithin));

	EXPECT_TRUE(hd_spatial_relate(inside, surface, kWithin));
	EXPECT_FALSE(hd_spatial_relate(inside, surface, kOverlapsSurfaces));
	// A surface is related to itself as equal ones are.
	EXPECT_TRUE(hd_spatial_relate(surface, surface, "T*F**FFF*"));
}

TEST_F(HostDataSpatial, WhatIsNotASpatialOrNotAPatternIsNotRelated)
{
	const auto inside = Spatial(NewPoint({ 129.05, 35.05 }));
	const auto surface = Spatial(square);
	ASSERT_FALSE(inside.empty());

	EXPECT_FALSE(hd_spatial_relate(inside, "Surface|999999", kWithin));
	EXPECT_FALSE(hd_spatial_relate("Nothing|1", surface, kWithin));
	EXPECT_FALSE(hd_spatial_relate(inside, surface, ""));
	EXPECT_FALSE(hd_spatial_relate(inside, surface, "T*F**F**"));
	EXPECT_FALSE(hd_spatial_relate(inside, surface, "T*F**F**X"));
	// The letters of a pattern are read in either case.
	EXPECT_TRUE(hd_spatial_relate(inside, surface, "t*f**f***"));
}

TEST_F(HostDataSpatial, ARuleAsksTheHostForTheSpatialsAndTheirRelation)
{
	const auto inside = Spatial(NewPoint({ 129.05, 35.05 }));
	const auto surface = Spatial(square);
	ASSERT_FALSE(inside.empty());

	lua_session session;
	session.register_function("HostGetSpatialIDs", HostGetSpatialIDs);
	session.register_function("HostSpatialRelate", HostSpatialRelate);

	session.load_string("count = #HostGetSpatialIDs()");
	session.load_string("within = HostSpatialRelate('" + inside + "', '" + surface + "', 'T*F**F***') == true or nil");
	session.load_string("reversed = HostSpatialRelate('" + surface + "', '" + inside + "', 'T*F**F***') == false or nil");

	EXPECT_EQ(session.get_global_type("count"), LUA_TNUMBER);
	EXPECT_EQ(session.get_global_type("within"), LUA_TBOOLEAN);
	// The arguments are taken in the order the rule gives them: the surface is not within the point.
	EXPECT_EQ(session.get_global_type("reversed"), LUA_TBOOLEAN);
}
