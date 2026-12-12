#include <gtest/gtest.h>
#include <pugixml.hpp>
#include "TestPaths.h"
#include "FeatureCatalogue.h"
#include "S10XGML.h"
#include "GF_FeatureType.h"
#include "GM_Point.h"
#include "SPoint.h"

// Phase 1 step 1-6: a GML dataset opens with a directly bound feature catalogue,
// no Layer and no renderer.
TEST(S10XGML, OpensKoreanS124WithoutRenderer)
{
	auto gmlPath = testpaths::korS124Gml();
	if (!std::filesystem::exists(gmlPath))
	{
		GTEST_SKIP() << "reference GML not found: " << gmlPath;
	}
	FeatureCatalogue fc;
	ASSERT_TRUE(fc.Read((testpaths::repoRoot() / "ProgramData" / "FC" / "S-124_FC.xml").string()));

	S10XGML gml;
	gml.SetFC(&fc);
	ASSERT_TRUE(gml.Open(gmlPath.wstring()));
	EXPECT_GT(gml.features.size(), 0u);
	EXPECT_GT(gml.geometries.size(), 0u);
}

TEST(S10XGML, MissingFileReturnsFalse)
{
	S10XGML gml;
	EXPECT_FALSE(gml.Open(std::wstring(LR"(Z:\does\not\exist.gml)")));
}

namespace
{
	// A point that counts when it is destroyed.
	struct CountedPoint : SPoint
	{
		explicit CountedPoint(int* destroyed) : destroyed(destroyed) {}
		~CountedPoint() override { ++*destroyed; }
		int* destroyed;
	};
}

// The geometry of a feature is the feature's own. Setting the geometries of a dataset a second
// time, or on features that were copied with their geometry, left the earlier ones to nobody.
TEST(S10XGML, SettingTheGeometriesFreesTheOnesTheyReplace)
{
	S10XGML gml;
	auto point = new GM::Point(127.0, 36.0);
	point->SetID("P1");
	gml.AddGeometry(point);   // the dataset owns it

	int replaced = 0;
	auto found = new GF::FeatureType();   // the dataset owns it
	found->SetGeometryID("P1");
	found->SetGeometry(new CountedPoint(&replaced));
	gml.features.push_back(found);

	// A feature whose geometry the dataset does not have keeps what it had.
	int kept = 0;
	auto missing = new GF::FeatureType();
	missing->SetGeometryID("P2");
	auto keptPoint = new CountedPoint(&kept);
	missing->SetGeometry(keptPoint);
	gml.features.push_back(missing);

	gml.SetGeometry();
	EXPECT_EQ(replaced, 1);
	EXPECT_NE(dynamic_cast<SPoint*>(found->GetGeometry()), nullptr);
	EXPECT_EQ(dynamic_cast<CountedPoint*>(found->GetGeometry()), nullptr);
	EXPECT_EQ(kept, 0);
	EXPECT_EQ(missing->GetGeometry(), keptPoint);

	// Again: the point of the first time is not left behind, and the feature still has one.
	SGeometry* first = found->GetGeometry();
	gml.SetGeometry();
	EXPECT_NE(found->GetGeometry(), nullptr);
	EXPECT_NE(found->GetGeometry(), first);
}
