#include <gtest/gtest.h>
#include <pugixml.hpp>
#include "TestPaths.h"
#include "FeatureCatalogue.h"
#include "S10XGML.h"
#include "GF_FeatureType.h"
#include "GM_Point.h"
#include "GM_Surface.h"
#include "SSurface.h"
#include "SCurve.h"
#include <list>
#include "GM_Ring.h"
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

namespace
{
	// A dataset of bare geometries: a point, a curve and a surface with the same first position.
	std::string GeometriesAt(const std::string& first, const std::string& second, const std::string& srsName)
	{
		const std::string srs = srsName.empty() ? "" : " srsName=\"" + srsName + "\"";
		const std::string a = first + " " + second;
		return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
			"<Dataset xmlns:S100=\"http://www.iho.int/s100gml/5.0\" xmlns:gml=\"http://www.opengis.net/gml/3.2\""
			" xmlns:xlink=\"http://www.w3.org/1999/xlink\" gml:id=\"DS\">"
			"<gml:Point gml:id=\"P\"" + srs + "><gml:pos>" + a + "</gml:pos></gml:Point>"
			"<gml:Curve gml:id=\"C\"" + srs + "><gml:segments><gml:LineStringSegment><gml:posList>" + a + " " + a +
			"</gml:posList></gml:LineStringSegment></gml:segments></gml:Curve>"
			"<gml:Surface gml:id=\"S\"" + srs + "><gml:patches><gml:PolygonPatch><gml:exterior><gml:LinearRing><gml:posList>" +
			a + " " + a + " " + a + " " + a +
			"</gml:posList></gml:LinearRing></gml:exterior></gml:PolygonPatch></gml:patches></gml:Surface>"
			"</Dataset>";
	}

	// Where the first position of each geometry of the dataset was put: x is the longitude.
	void ExpectEveryGeometryAt(S10XGML& gml, double longitude, double latitude)
	{
		ASSERT_EQ(gml.geometries.size(), 3u);
		for (auto* geometry : gml.geometries)
		{
			double x = 0;
			double y = 0;
			if (auto* point = dynamic_cast<GM::Point*>(geometry))
			{
				x = point->position.GetX();
				y = point->position.GetY();
			}
			else
			{
				auto* surface = dynamic_cast<GM::Surface*>(geometry);
				GM::OrientableCurve* curve = surface ? surface->getExteriorRing() : dynamic_cast<GM::OrientableCurve*>(geometry);
				ASSERT_NE(curve, nullptr) << geometry->GetID();
				ASSERT_GT(curve->getPointCount(), 0) << geometry->GetID();
				x = curve->getX(0);
				y = curve->getY(0);
			}
			EXPECT_DOUBLE_EQ(x, longitude) << geometry->GetID();
			EXPECT_DOUBLE_EQ(y, latitude) << geometry->GetID();
		}
	}
}

// Positions that are valid both ways (the S-164 samples at 60.9, -32.5) are latitude first for
// every geometry. A point used to follow the srsName and a surface the numbers, which put the
// points and the surfaces of one dataset in two places.
TEST(S10XGML, PositionsValidBothWaysAreLatitudeFirstForEveryGeometry)
{
	for (const std::string srsName : { "", "http://www.opengis.net/def/crs/EPSG/0/4326", "urn:ogc:def:crs:OGC:1.3:CRS84" })
	{
		S10XGML gml;
		ASSERT_TRUE(gml.Open(GeometriesAt("60.9", "-32.5", srsName))) << srsName;
		ExpectEveryGeometryAt(gml, -32.5, 60.9);
	}
}

// Positions that can only be longitude first are read that way, whatever the srsName says.
TEST(S10XGML, PositionsThatCanOnlyBeLongitudeFirstAreReadThatWay)
{
	for (const std::string srsName : { "", "http://www.opengis.net/def/crs/EPSG/0/4326" })
	{
		S10XGML gml;
		ASSERT_TRUE(gml.Open(GeometriesAt("129.1", "35.1", srsName))) << srsName;
		ExpectEveryGeometryAt(gml, 129.1, 35.1);
	}
}

TEST(S10XGML, PositionsThatCanOnlyBeLatitudeFirstAreReadThatWay)
{
	S10XGML gml;
	ASSERT_TRUE(gml.Open(GeometriesAt("35.1", "129.1", "")));
	ExpectEveryGeometryAt(gml, 129.1, 35.1);
}

// S-128 2.0 puts the gml:Surface directly in the geometry property. Every product of the
// Korean catalogue has a surface to draw.
TEST(S10XGML, KoreanS128ProductsHaveTheirSurfaces)
{
	const auto gmlPath = testpaths::tdsRoot() / "KOR_TDS" / "KOR_S-128" / "S-128" / "128AA0020260522150149.gml";
	if (!std::filesystem::exists(gmlPath))
	{
		GTEST_SKIP() << "reference GML not found: " << gmlPath;
	}
	FeatureCatalogue fc;
	ASSERT_TRUE(fc.Read((testpaths::repoRoot() / "ProgramData" / "FC" / "S-128_FC.xml").string()));

	S10XGML gml;
	gml.SetFC(&fc);
	ASSERT_TRUE(gml.Open(gmlPath.wstring()));
	ASSERT_EQ(gml.features.size(), 23u);
	gml.SetGeometry();
	int toDraw = 0;
	for (auto* feature : gml.features)
	{
		toDraw += feature->GetGeometry() != nullptr;
		// The boundary is drawn from the curves of the surface.
		auto* surface = dynamic_cast<SSurface*>(feature->GetGeometry());
		ASSERT_NE(surface, nullptr) << feature->GetID();
		std::list<SCurve*> curves;
		surface->GetCurveList(curves);
		ASSERT_FALSE(curves.empty()) << feature->GetID();
		EXPECT_GT(curves.front()->GetNumPoints(), 3) << feature->GetID();
		EXPECT_TRUE(curves.front()->isDraw()) << feature->GetID();
		// What the portrayal rules ask for: ElectronicProduct draws only a Surface.
		EXPECT_EQ(feature->getLuaSpatialAssociation().spatial_type, "Surface") << feature->GetID();
	}
	EXPECT_EQ(toDraw, 23);
	EXPECT_EQ(gml.geometries.size(), 23u);
}
