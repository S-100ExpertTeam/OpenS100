// The pick report of vector datasets (GISLibrary/FeaturePick.h): the features at a point of a
// dataset, of a layer and of a layer of layers, without a window.
#include <gtest/gtest.h>
#include <pugixml.hpp>

#include "TestPaths.h"
#include "FeatureCatalogue.h"
#include "FeaturePick.h"
#include "GF_FeatureType.h"
#include "Layer.h"
#include "LayerContainer.h"
#include "LayerManager.h"
#include "S100Layer.h"
#include "S101Cell.h"
#include "SGeometricFuc.h"
#include "SMultiPoint.h"
#include "SPoint.h"
#include "SSurface.h"
#include "../GeoMetryLibrary/GeoCommonFuc.h"
#include "../GeoMetryLibrary/Scaler.h"

#include <algorithm>
#include <filesystem>
#include <memory>

namespace
{
	using GISLibrary::PickArea;
	using GISLibrary::PickedFeature;

	// A small box about a point of the chart. The chart's coordinates are those of a sphere of
	// radius one, so this is some centimetres on every side.
	PickArea areaAt(double x, double y)
	{
		const double half = 1e-8;
		return { .box = MBR(x - half, y - half, x + half, y + half), .x = x, .y = y };
	}

	bool has(const std::vector<PickedFeature>& features, const std::wstring& id)
	{
		return std::any_of(features.begin(), features.end(), [&](const PickedFeature& feature) { return feature.id == id; });
	}

	// A layer of layers, as the System Database chart is.
	class Chart : public SpatialObject, public GISLibrary::LayerContainer
	{
	public:
		bool Open(const std::wstring&) override { return true; }
		bool OpenMetadata(const std::wstring&) override { return true; }
		LayerManager* GetInnerLayers() override { return &inner; }
		void DropCachedLayers() override {}
		bool ReloadLayers() override { return false; }

		LayerManager inner;
	};

	class FeaturePick : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			cellPath = testpaths::repoRoot() / "SampleData" / "10100AA_X01NE.000";
			if (!std::filesystem::exists(cellPath))
			{
				GTEST_SKIP() << "sample cell not found: " << cellPath;
			}
			ASSERT_TRUE(fc.Read((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()));
		}

		// A layer of the sample cell, which the layer owns.
		std::unique_ptr<S100Layer> OpenLayer()
		{
			auto layer = std::make_unique<S100Layer>(101, &fc, nullptr);
			auto* cell = new S101Cell(&fc);
			layer->m_spatialObject = cell;
			cell->SetLayer(layer.get());
			EXPECT_TRUE(cell->Open(cellPath.wstring()));
			return layer;
		}

		// The first feature of a geometry type, and a point of the chart that picks it.
		GF::FeatureType* FirstOf(S100SpatialObject& cell, SGeometryType type, double& x, double& y)
		{
			for (int i = 0; i < cell.GetFeatureCount(); i++)
			{
				auto feature = cell.GetFeatureTypeByIndex(i);
				if (!feature->geometry || feature->geometry->GetType() != type)
				{
					continue;
				}
				if (type == SGeometryType::Point)
				{
					x = static_cast<SPoint*>(feature->geometry)->x;
					y = static_cast<SPoint*>(feature->geometry)->y;
					return feature;
				}
				if (type == SGeometryType::Surface)
				{
					// The middle of its box, where that is inside it.
					const MBR& box = feature->geometry->m_mbr;
					x = (box.xmin + box.xmax) / 2;
					y = (box.ymin + box.ymax) / 2;
					if (SGeometricFuc::inside(x, y, static_cast<SSurface*>(feature->geometry)) == 1)
					{
						return feature;
					}
				}
			}
			return nullptr;
		}

		std::filesystem::path cellPath;
		FeatureCatalogue fc;
	};
}

TEST_F(FeaturePick, APointFeatureIsPickedWhereItIsAndNowhereElse)
{
	auto layer = OpenLayer();
	auto& cell = *layer->GetS100SpatialObject();
	double x = 0;
	double y = 0;
	auto point = FirstOf(cell, SGeometryType::Point, x, y);
	ASSERT_NE(point, nullptr);

	const auto features = GISLibrary::PickFeatures(cell, areaAt(x, y));
	const auto found = std::find_if(features.begin(), features.end(), [&](const PickedFeature& feature) { return feature.id == point->GetIDAsWString(); });
	ASSERT_NE(found, features.end());
	EXPECT_EQ(found->geometry, SGeometryType::Point);
	EXPECT_EQ(found->code, cell.GetFeatureTypeCodeByID(point->GetID()));
	EXPECT_FALSE(found->code.empty());
	EXPECT_EQ(found->relations, point->GetFeatureRelationCount() + point->GetInformationRelationCount());

	// Its place in degrees, the longitude first.
	double lon = x;
	double lat = y;
	inverseProjection(lon, lat);
	EXPECT_DOUBLE_EQ(found->lon, lon);
	EXPECT_DOUBLE_EQ(found->lat, lat);
	EXPECT_LE(std::abs(found->lat), 90.0);

	const MBR extent = layer->GetMBR();
	const double away = extent.xmax + (extent.xmax - extent.xmin);
	EXPECT_TRUE(GISLibrary::PickFeatures(cell, areaAt(away, y)).empty());
}

TEST_F(FeaturePick, TheSurfacesAPointIsInComeBeforeTheLinesAndThePoints)
{
	auto layer = OpenLayer();
	auto& cell = *layer->GetS100SpatialObject();
	double x = 0;
	double y = 0;
	auto surface = FirstOf(cell, SGeometryType::Surface, x, y);
	ASSERT_NE(surface, nullptr);

	const auto features = GISLibrary::PickFeatures(cell, areaAt(x, y));
	EXPECT_TRUE(has(features, surface->GetIDAsWString()));

	const auto rank = [](SGeometryType type)
	{
		switch (type)
		{
		case SGeometryType::Surface: return 0;
		case SGeometryType::CompositeCurve: return 1;
		case SGeometryType::Curve: return 2;
		default: return 3;
		}
	};
	EXPECT_TRUE(std::is_sorted(features.begin(), features.end(),
		[&](const PickedFeature& a, const PickedFeature& b) { return rank(a.geometry) < rank(b.geometry); }));
	for (const auto& feature : features)
	{
		if (feature.geometry != SGeometryType::Surface) continue;
		auto picked = cell.GetFeatureType(pugi::as_utf8(feature.id));
		ASSERT_NE(picked, nullptr);
		EXPECT_EQ(SGeometricFuc::inside(x, y, static_cast<SSurface*>(picked->geometry)), 1);
	}
}

TEST_F(FeaturePick, ALayerOfOneDatasetGivesThatDatasetEvenWithNothingThere)
{
	auto layer = OpenLayer();
	double x = 0;
	double y = 0;
	ASSERT_NE(FirstOf(*layer->GetS100SpatialObject(), SGeometryType::Surface, x, y), nullptr);

	const auto at = GISLibrary::PickFeatures(layer.get(), areaAt(x, y));
	ASSERT_EQ(at.size(), 1u);
	EXPECT_EQ(at[0].dataset, layer->GetS100SpatialObject());
	EXPECT_FALSE(at[0].features.empty());

	// The list of the selection is emptied by a dataset with no features.
	const MBR extent = layer->GetMBR();
	const auto away = GISLibrary::PickFeatures(layer.get(), areaAt(extent.xmax + (extent.xmax - extent.xmin), y));
	ASSERT_EQ(away.size(), 1u);
	EXPECT_TRUE(away[0].features.empty());

	EXPECT_TRUE(GISLibrary::PickFeatures(static_cast<Layer*>(nullptr), areaAt(x, y)).empty());
}

TEST_F(FeaturePick, OfTheChartsOfALayerOfLayersOnlyTheTopmostIsPicked)
{
	Layer outer;
	auto* chart = new Chart();   // the layer owns it
	outer.m_spatialObject = chart;
	chart->inner.layers.push_back(OpenLayer().release());
	chart->inner.layers.push_back(OpenLayer().release());
	auto* top = static_cast<S100Layer*>(chart->inner.layers.back());

	double x = 0;
	double y = 0;
	ASSERT_NE(FirstOf(*top->GetS100SpatialObject(), SGeometryType::Surface, x, y), nullptr);

	const auto at = GISLibrary::PickFeatures(&outer, areaAt(x, y));
	ASSERT_EQ(at.size(), 1u);
	EXPECT_EQ(at[0].dataset, top->GetS100SpatialObject());
	EXPECT_FALSE(at[0].features.empty());

	// Outside every layer nothing is asked.
	const MBR extent = top->GetMBR();
	EXPECT_TRUE(GISLibrary::PickFeatures(&outer, areaAt(extent.xmax + (extent.xmax - extent.xmin), y)).empty());
}

TEST_F(FeaturePick, ARowOfTheSelectionHasTheCataloguesNameAndTheNameOfTheGeometry)
{
	auto layer = OpenLayer();
	auto& cell = *layer->GetS100SpatialObject();
	double x = 0;
	double y = 0;
	auto point = FirstOf(cell, SGeometryType::Point, x, y);
	ASSERT_NE(point, nullptr);
	const auto code = cell.GetFeatureTypeCodeByID(point->GetID());
	auto type = fc.GetFeatureType(code);
	ASSERT_NE(type, nullptr);

	const auto features = GISLibrary::PickFeatures(cell, areaAt(x, y));
	const auto found = std::find_if(features.begin(), features.end(), [&](const PickedFeature& feature) { return feature.id == point->GetIDAsWString(); });
	ASSERT_NE(found, features.end());

	const auto picked = GISLibrary::SelectionRowOf(cell, *found);
	EXPECT_EQ(picked.id, point->GetIDAsWString());
	EXPECT_EQ(picked.name, type->GetNameW());
	EXPECT_EQ(picked.geometry, L"Point");
	EXPECT_EQ(picked.lat, std::to_wstring(found->lat));
	EXPECT_EQ(picked.lon, std::to_wstring(found->lon));
	EXPECT_EQ(picked.relations, std::to_wstring(found->relations));
	EXPECT_FALSE(picked.information);

	// Chosen by its identifier it has no place.
	const auto chosen = GISLibrary::FeatureSelectionRow(cell, point->GetIDAsWString());
	ASSERT_TRUE(chosen.has_value());
	EXPECT_EQ(chosen->name, picked.name);
	EXPECT_EQ(chosen->geometry, L"Point");
	EXPECT_EQ(chosen->lat, L"-");
	EXPECT_EQ(chosen->lon, L"-");
	EXPECT_EQ(chosen->relations, picked.relations);

	EXPECT_FALSE(GISLibrary::FeatureSelectionRow(cell, L"no such record").has_value());
	EXPECT_FALSE(GISLibrary::InformationSelectionRow(cell, L"no such record").has_value());

	// A code the catalogue does not know is shown as it is.
	PickedFeature unknown = *found;
	unknown.code = L"NotInTheCatalogue";
	EXPECT_EQ(GISLibrary::SelectionRowOf(cell, unknown).name, L"NotInTheCatalogue");
}

TEST_F(FeaturePick, ARowOfAFeatureWithoutGeometryAndOfAnInformationTypeSaysSo)
{
	auto layer = OpenLayer();
	auto& cell = *layer->GetS100SpatialObject();

	int withoutGeometry = 0;
	for (int i = 0; i < cell.GetFeatureCount() && withoutGeometry == 0; i++)
	{
		auto feature = cell.GetFeatureTypeByIndex(i);
		if (feature->geometry) continue;
		const auto row = GISLibrary::FeatureSelectionRow(cell, feature->GetIDAsWString());
		ASSERT_TRUE(row.has_value());
		EXPECT_EQ(row->geometry, L"No Geometry");
		EXPECT_EQ(row->lat, L"-");
		EXPECT_FALSE(row->information);
		withoutGeometry++;
	}

	int information = 0;
	for (int i = 0; i < cell.GetInformationCount() && information == 0; i++)
	{
		auto type = cell.GetInformationTypeByIndex(i);
		if (!type) continue;
		const auto row = GISLibrary::InformationSelectionRow(cell, type->GetIDAsWString());
		ASSERT_TRUE(row.has_value());
		EXPECT_TRUE(row->information);
		EXPECT_EQ(row->geometry, L"-");
		EXPECT_EQ(row->lat, L"-");
		EXPECT_EQ(row->relations, std::to_wstring(type->GetInformationRelationCount()));
		EXPECT_FALSE(row->name.empty());
		information++;
	}
	if (withoutGeometry == 0 && information == 0)
	{
		GTEST_SKIP() << "the sample cell has no feature without geometry and no information type";
	}
	std::cout << "[ selection ] features without geometry tried " << withoutGeometry << ", information types tried " << information << std::endl;
}

TEST(FeaturePickGeometryName, ACurveAndACompositeCurveAreBothACurve)
{
	EXPECT_STREQ(GISLibrary::GeometryTypeName(SGeometryType::Point), L"Point");
	EXPECT_STREQ(GISLibrary::GeometryTypeName(SGeometryType::Curve), L"Curve");
	EXPECT_STREQ(GISLibrary::GeometryTypeName(SGeometryType::CompositeCurve), L"Curve");
	EXPECT_STREQ(GISLibrary::GeometryTypeName(SGeometryType::Surface), L"Surface");
	EXPECT_STREQ(GISLibrary::GeometryTypeName(SGeometryType::MultiPoint), L"Multi Point");
	EXPECT_STREQ(GISLibrary::GeometryTypeName(SGeometryType::none), L"-");
}

TEST(FeaturePickArea, IsTenPixelsAboutThePixelAlsoWhenTheViewIsTurned)
{
	Scaler scaler;
	scaler.SetScreen(0, 0, 1000, 500);
	scaler.SetMap(0, 0, 2000, 1000);

	double x = 0;
	double y = 0;
	scaler.DeviceToWorld(300, 200, &x, &y);
	double x0 = 0;
	double y0 = 0;
	double x1 = 0;
	double y1 = 0;
	scaler.DeviceToWorld(295, 205, &x0, &y0);
	scaler.DeviceToWorld(305, 195, &x1, &y1);

	const auto area = GISLibrary::pickArea(scaler, 300, 200);
	EXPECT_DOUBLE_EQ(area.x, x);
	EXPECT_DOUBLE_EQ(area.y, y);
	EXPECT_NEAR(area.box.xmin, x0, 1e-9);
	EXPECT_NEAR(area.box.ymin, y0, 1e-9);
	EXPECT_NEAR(area.box.xmax, x1, 1e-9);
	EXPECT_NEAR(area.box.ymax, y1, 1e-9);
	EXPECT_GT(area.box.xmax, area.box.xmin);
	EXPECT_GT(area.box.ymax, area.box.ymin);

	scaler.SetRotationDegree(90);
	double turnedX = 0;
	double turnedY = 0;
	scaler.DeviceToWorld(300, 200, &turnedX, &turnedY);
	const auto turned = GISLibrary::pickArea(scaler, 300, 200);
	EXPECT_DOUBLE_EQ(turned.x, turnedX);
	EXPECT_DOUBLE_EQ(turned.y, turnedY);
	EXPECT_NE(turned.x, area.x);
	EXPECT_NEAR(turned.box.xmax - turned.box.xmin, area.box.xmax - area.box.xmin, 1e-9);
	EXPECT_NEAR(turned.box.ymax - turned.box.ymin, area.box.ymax - area.box.ymin, 1e-9);
	EXPECT_NEAR((turned.box.xmin + turned.box.xmax) / 2, turned.x, 1e-9);
	EXPECT_NEAR((turned.box.ymin + turned.box.ymax) / 2, turned.y, 1e-9);
}
