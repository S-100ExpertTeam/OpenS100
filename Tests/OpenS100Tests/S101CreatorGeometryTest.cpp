// New features of a cell: their identifier, their geometry from positions, copies, another type,
// and a cell made from nothing (S101Creator).
#include <gtest/gtest.h>
#include <algorithm>
#include <filesystem>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <vector>
#include "TestPaths.h"
#include "FeatureCatalogue.h"
#include "FeatureType.h"
#include "AttributeBinding.h"
#include "SpatialPrimitiveType.h"
#include "S100Layer.h"
#include "S101Cell.h"
#include "S101Creator.h"
#include "S101VertexEditor.h"
#include "R_FeatureRecord.h"
#include "R_PointRecord.h"
#include "R_MultiPointRecord.h"
#include "R_CurveRecord.h"
#include "R_SurfaceRecord.h"
#include "ATTR.h"
#include "F_C2IT.h"
#include "F_C2IL.h"
#include "C2IL.h"
#include "F_C3IL.h"
#include "C3IL.h"
#include "F_PTAS.h"
#include "PTAS.h"
#include "F_RIAS.h"
#include "RIAS.h"
#include "F_SPAS.h"
#include "SPAS.h"
#include "F_FOID.h"
#include "RecordName.h"
#include "SPoint.h"
#include "SMultiPoint.h"
#include "SSurface.h"
#include "../../GeoMetryLibrary/GeoCommonFuc.h"

namespace
{
	using Position = S101Creator::Position;
}

class S101CreatorGeometry : public ::testing::Test
{
protected:
	void SetUp() override
	{
		cellPath = testpaths::korS101Cell();
		if (!std::filesystem::exists(cellPath))
		{
			GTEST_SKIP() << "reference cell not found: " << cellPath;
		}
		auto fcPath = testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml";
		ASSERT_TRUE(fc.Read(fcPath.string()));
		ASSERT_TRUE(cell.Open(cellPath.wstring()));
		creator.Set(&fc, &cell);
	}

	// A new feature of the first type that may have such a geometry.
	R_FeatureRecord* NewOf(SpatialPrimitiveType primitive)
	{
		const auto codes = creator.GetFeatureTypesOf(primitive);
		return codes.empty() ? nullptr : creator.AddFeature(codes.front());
	}

	size_t SpatialRecords()
	{
		return cell.GetVecPoint().size() + cell.GetVecMultiPoint().size() + cell.GetVecCurve().size()
			+ cell.GetVecComposite().size() + cell.GetVecSurface().size();
	}

	static std::tuple<int, int, int> Identifier(R_FeatureRecord* feature)
	{
		return { feature->m_foid.AGEN, feature->m_foid.FIDN, feature->m_foid.FIDS };
	}

	std::filesystem::path cellPath;
	FeatureCatalogue fc;
	S101Cell cell{ &fc };
	S101Creator creator;
};

TEST_F(S101CreatorGeometry, ANewFeatureHasAnIdentifierOfItsOwn)
{
	std::set<std::tuple<int, int, int>> identifiers;
	for (auto feature : cell.GetVecFeature())
	{
		identifiers.insert(Identifier(feature));
	}
	const int agency = cell.GetFeatureRecordByIndex(0)->m_foid.AGEN;

	auto first = NewOf(SpatialPrimitiveType::point);
	auto second = NewOf(SpatialPrimitiveType::point);
	ASSERT_NE(first, nullptr);
	ASSERT_NE(second, nullptr);

	EXPECT_EQ(first->m_foid.AGEN, agency);
	EXPECT_TRUE(identifiers.insert(Identifier(first)).second);
	EXPECT_TRUE(identifiers.insert(Identifier(second)).second);
	EXPECT_NE(first->GetRCID(), second->GetRCID());
}

TEST_F(S101CreatorGeometry, APointFeatureIsPutAtAPosition)
{
	auto feature = NewOf(SpatialPrimitiveType::point);
	ASSERT_NE(feature, nullptr);

	EXPECT_FALSE(creator.SetPointGeometry(feature, { 200, 0 }));
	EXPECT_EQ(feature->geometry, nullptr);

	ASSERT_TRUE(creator.SetPointGeometry(feature, { 131.5, 37.25 }));
	ASSERT_FALSE(feature->m_spas.empty());
	EXPECT_EQ(feature->GetSPASRCNM(), 110);

	double x = 131.5;
	double y = 37.25;
	projection(x, y);
	auto point = dynamic_cast<SPoint*>(feature->geometry);
	ASSERT_NE(point, nullptr);
	EXPECT_NEAR(point->x, x, 1e-6);
	EXPECT_NEAR(point->y, y, 1e-6);

	// Put somewhere else, the record it had goes.
	const auto records = SpatialRecords();
	ASSERT_TRUE(creator.SetPointGeometry(feature, { 131.6, 37.3 }));
	EXPECT_EQ(SpatialRecords(), records);
}

TEST_F(S101CreatorGeometry, TheCatalogueSaysWhatGeometryATypeMayHave)
{
	// A type that may be a surface and not a point.
	std::wstring surfaceOnly;
	for (const auto& code : creator.GetFeatureTypesOf(SpatialPrimitiveType::surface))
	{
		if (!creator.IsPrimitivePermitted(code, SpatialPrimitiveType::point))
		{
			surfaceOnly = code;
			break;
		}
	}
	ASSERT_FALSE(surfaceOnly.empty());

	auto feature = creator.AddFeature(surfaceOnly);
	ASSERT_NE(feature, nullptr);
	const auto records = SpatialRecords();
	EXPECT_FALSE(creator.SetPointGeometry(feature, { 131.5, 37.25 }));
	EXPECT_TRUE(feature->m_spas.empty());
	EXPECT_EQ(SpatialRecords(), records);

	EXPECT_FALSE(creator.IsPrimitivePermitted(L"NoSuchFeatureType", SpatialPrimitiveType::point));
}

TEST_F(S101CreatorGeometry, ACurveBeginsAndEndsAtPointRecords)
{
	auto feature = NewOf(SpatialPrimitiveType::curve);
	ASSERT_NE(feature, nullptr);

	EXPECT_FALSE(creator.SetCurveGeometry(feature, { { 131.0, 37.0 } }));
	EXPECT_FALSE(creator.SetCurveGeometry(feature, { { 131.0, 37.0 }, { 131.0, 37.0 } }));

	const auto points = cell.GetVecPoint().size();
	ASSERT_TRUE(creator.SetCurveGeometry(feature, { { 131.0, 37.0 }, { 131.1, 37.05 }, { 131.2, 37.0 } }));
	EXPECT_EQ(feature->GetSPASRCNM(), 120);
	EXPECT_EQ(cell.GetVecPoint().size(), points + 2);

	auto curve = cell.GetCurveRecord(feature->GetSPAS()->m_name.GetName());
	ASSERT_NE(curve, nullptr);
	ASSERT_EQ(curve->m_ptas->m_arr.size(), 2u);
	ASSERT_EQ(curve->m_c2il.size(), 1u);
	EXPECT_EQ(curve->m_c2il.front()->m_arr.size(), 1u);

	S101VertexEditor editor(&cell);
	const auto vertices = editor.Vertices(feature);
	ASSERT_EQ(vertices.size(), 3u);
	EXPECT_NEAR(vertices[0].lon, 131.0, 1e-7);
	EXPECT_NEAR(vertices[1].lon, 131.1, 1e-7);
	EXPECT_NEAR(vertices[1].lat, 37.05, 1e-7);
	EXPECT_NEAR(vertices[2].lon, 131.2, 1e-7);

	// A second curve from where the first ends uses the point record that is there.
	auto next = NewOf(SpatialPrimitiveType::curve);
	ASSERT_TRUE(creator.SetCurveGeometry(next, { { 131.2, 37.0 }, { 131.3, 37.1 } }));
	EXPECT_EQ(cell.GetVecPoint().size(), points + 3);
	auto nextCurve = cell.GetCurveRecord(next->GetSPAS()->m_name.GetName());
	EXPECT_EQ(nextCurve->m_ptas->m_arr.front()->m_name.GetName(), curve->m_ptas->m_arr.back()->m_name.GetName());
	EXPECT_TRUE(nextCurve->m_c2il.empty());

	// Drawn again, the curve it had goes; the shared point stays.
	const auto curves = cell.GetVecCurve().size();
	ASSERT_TRUE(creator.SetCurveGeometry(feature, { { 131.0, 37.0 }, { 131.2, 37.0 } }));
	EXPECT_EQ(cell.GetVecCurve().size(), curves);
	EXPECT_EQ(cell.GetVecPoint().size(), points + 3);
}

TEST_F(S101CreatorGeometry, ASurfaceHasItsRingsTurnedTheRightWay)
{
	auto feature = NewOf(SpatialPrimitiveType::surface);
	ASSERT_NE(feature, nullptr);

	const auto records = SpatialRecords();
	EXPECT_FALSE(creator.SetSurfaceGeometry(feature, { { 131.0, 37.0 }, { 131.2, 37.0 } }));
	// A hole that is no ring: nothing of the surface is left behind.
	EXPECT_FALSE(creator.SetSurfaceGeometry(feature,
		{ { 131.0, 37.0 }, { 131.4, 37.0 }, { 131.4, 37.4 }, { 131.0, 37.4 } },
		{ { { 131.1, 37.1 }, { 131.2, 37.1 } } }));
	EXPECT_EQ(SpatialRecords(), records);
	EXPECT_TRUE(feature->m_spas.empty());

	// Both rings given counter-clockwise.
	ASSERT_TRUE(creator.SetSurfaceGeometry(feature,
		{ { 131.0, 37.0 }, { 131.4, 37.0 }, { 131.4, 37.4 }, { 131.0, 37.4 } },
		{ { { 131.1, 37.1 }, { 131.2, 37.1 }, { 131.2, 37.2 }, { 131.1, 37.2 } } }));
	EXPECT_EQ(feature->GetSPASRCNM(), 130);

	auto surface = cell.GetSurfaceRecord(feature->GetSPAS()->m_name.GetName());
	ASSERT_NE(surface, nullptr);
	ASSERT_EQ(surface->m_rias.size(), 1u);
	auto& rings = surface->m_rias.front()->m_arr;
	ASSERT_EQ(rings.size(), 2u);
	EXPECT_EQ(rings.front()->m_usag, 1);
	EXPECT_EQ(rings.back()->m_usag, 2);

	// Twice the area of a ring as its record has it: negative when clockwise.
	auto area = [&](RIAS* ring)
	{
		auto curve = cell.GetCurveRecord(ring->m_name.GetName());
		auto begin = cell.GetPointRecord(curve->m_ptas->m_arr.front()->m_name.GetName());
		std::vector<std::pair<double, double>> line{ { begin->m_c2it->m_xcoo, begin->m_c2it->m_ycoo } };
		for (auto c : curve->m_c2il.front()->m_arr)
		{
			line.emplace_back(c->m_xcoo, c->m_ycoo);
		}
		double sum = 0;
		for (size_t i = 0; i < line.size(); i++)
		{
			const auto& a = line[i];
			const auto& b = line[(i + 1) % line.size()];
			sum += a.first * b.second - b.first * a.second;
		}
		return sum;
	};
	EXPECT_LT(area(rings.front()), 0);
	EXPECT_GT(area(rings.back()), 0);

	// A ring is one closed curve: it begins and ends at one point record.
	auto exterior = cell.GetCurveRecord(rings.front()->m_name.GetName());
	EXPECT_EQ(exterior->m_ptas->m_arr.size(), 1u);
	EXPECT_EQ(exterior->m_c2il.front()->m_arr.size(), 3u);

	auto geometry = dynamic_cast<SSurface*>(feature->geometry);
	ASSERT_NE(geometry, nullptr);
	EXPECT_EQ(geometry->GetRingCount(), 2);

	ASSERT_TRUE(creator.AddHole(feature, { { 131.25, 37.25 }, { 131.3, 37.25 }, { 131.3, 37.3 } }));
	EXPECT_EQ(rings.size(), 3u);
	EXPECT_EQ(dynamic_cast<SSurface*>(feature->geometry)->GetRingCount(), 3);
	EXPECT_FALSE(creator.AddHole(feature, { { 131.25, 37.25 }, { 131.3, 37.25 } }));

	auto point = NewOf(SpatialPrimitiveType::point);
	ASSERT_TRUE(creator.SetPointGeometry(point, { 131.5, 37.5 }));
	EXPECT_FALSE(creator.AddHole(point, { { 131.25, 37.25 }, { 131.3, 37.25 }, { 131.3, 37.3 } }));
}

TEST_F(S101CreatorGeometry, AMultiPointKeepsItsDepths)
{
	auto feature = NewOf(SpatialPrimitiveType::pointSet);
	if (feature == nullptr)
	{
		GTEST_SKIP() << "the catalogue has no type with a point set";
	}

	EXPECT_FALSE(creator.SetMultiPointGeometry(feature, {}));
	ASSERT_TRUE(creator.SetMultiPointGeometry(feature, { { 131.0, 37.0, 12.5 }, { 131.1, 37.1, 7.25 } }));
	EXPECT_EQ(feature->GetSPASRCNM(), 115);

	auto record = cell.GetMultiPointRecord(feature->GetSPAS()->m_name.GetName());
	ASSERT_NE(record, nullptr);
	ASSERT_EQ(record->m_c3il.size(), 1u);
	std::vector<int> depths;
	for (auto c : record->m_c3il.front()->m_arr)
	{
		depths.push_back(c->m_zcoo);
	}
	const int cmfz = cell.GetCMFZ();
	EXPECT_EQ(depths, (std::vector<int>{ (int)std::llround(12.5 * cmfz), (int)std::llround(7.25 * cmfz) }));

	auto geometry = dynamic_cast<SMultiPoint*>(feature->geometry);
	ASSERT_NE(geometry, nullptr);
	EXPECT_EQ(geometry->GetNumPoints(), 2);
}

TEST_F(S101CreatorGeometry, ACopyIsMadeOfTheSameRecords)
{
	auto feature = cell.GetFeatureRecordByIndex(0);
	ASSERT_NE(feature, nullptr);
	const auto features = cell.GetFeatureCount();

	auto copy = creator.CopyFeature(feature);
	ASSERT_NE(copy, nullptr);
	EXPECT_EQ(cell.GetFeatureCount(), features + 1);
	EXPECT_NE(copy->GetRCID(), feature->GetRCID());
	EXPECT_NE(Identifier(copy), Identifier(feature));
	EXPECT_EQ(copy->GetNumericCode(), feature->GetNumericCode());
	EXPECT_EQ(copy->GetSPAS()->m_name.GetName(), feature->GetSPAS()->m_name.GetName());
	ASSERT_NE(copy->geometry, nullptr);
	EXPECT_NE(copy->geometry, feature->geometry);

	const auto attributes = feature->GetAllAttributes();
	const auto copied = copy->GetAllAttributes();
	ASSERT_EQ(copied.size(), attributes.size());
	for (size_t i = 0; i < attributes.size(); i++)
	{
		EXPECT_NE(copied[i], attributes[i]);
		EXPECT_EQ(copied[i]->m_natc, attributes[i]->m_natc);
		EXPECT_EQ(copied[i]->m_atvl, attributes[i]->m_atvl);
	}
	EXPECT_EQ(copy->GetAttributeCount(), feature->GetAttributeCount());

	// The original deleted, the copy still has its geometry.
	const auto records = SpatialRecords();
	ASSERT_TRUE(creator.DeleteFeature(feature->GetRCID()));
	EXPECT_EQ(SpatialRecords(), records);
	EXPECT_EQ(creator.CopyFeature(nullptr), nullptr);
}

TEST_F(S101CreatorGeometry, AFeatureBecomesOneOfAnotherType)
{
	// Two types that may be points, the second not binding every attribute of the first.
	const auto codes = creator.GetFeatureTypesOf(SpatialPrimitiveType::point);
	ASSERT_GE(codes.size(), 2u);

	auto feature = creator.AddFeature(codes[0]);
	ASSERT_NE(feature, nullptr);
	ASSERT_TRUE(creator.SetPointGeometry(feature, { 131.5, 37.25 }));

	// An attribute of the first type only, and the type that does not bind it.
	std::wstring other;
	std::wstring own;
	for (auto binding : fc.GetFeatureType(codes[0])->GetAttributeBindingPointer())
	{
		if (fc.GetSimpleAttribute(binding->GetAttributeCodeW()) == nullptr)
		{
			continue;
		}
		for (size_t i = 1; i < codes.size() && other.empty(); i++)
		{
			bool bound = false;
			for (auto otherBinding : fc.GetFeatureType(codes[i])->GetAttributeBindingPointer())
			{
				bound = bound || otherBinding->GetAttributeCodeW() == binding->GetAttributeCodeW();
			}
			if (!bound)
			{
				other = codes[i];
				own = binding->GetAttributeCodeW();
			}
		}
		if (!other.empty())
		{
			break;
		}
	}
	if (other.empty())
	{
		GTEST_SKIP() << "every point type binds the attributes of the first";
	}

	const int ownCode = cell.m_dsgir.GetAttributeCode(own);
	if (feature->GetRootAttributes(ownCode).empty())
	{
		ASSERT_NE(creator.AddSimpleAttribute(feature, own, std::wstring(L"")), nullptr);
	}
	ASSERT_FALSE(feature->GetRootAttributes(ownCode).empty());

	ASSERT_TRUE(creator.ChangeFeatureType(feature, other));
	EXPECT_EQ(std::wstring(cell.m_dsgir.GetFeatureCode(feature->GetNumericCode())), other);
	EXPECT_TRUE(feature->GetRootAttributes(ownCode).empty());
	EXPECT_EQ(feature->GetSPASRCNM(), 110);

	// Not to a type that may not be a point, nor to one the catalogue has not.
	for (const auto& code : creator.GetFeatureTypesOf(SpatialPrimitiveType::surface))
	{
		if (!creator.IsPrimitivePermitted(code, SpatialPrimitiveType::point))
		{
			EXPECT_FALSE(creator.ChangeFeatureType(feature, code));
			break;
		}
	}
	EXPECT_FALSE(creator.ChangeFeatureType(feature, L"NoSuchFeatureType"));
	EXPECT_EQ(std::wstring(cell.m_dsgir.GetFeatureCode(feature->GetNumericCode())), other);
}

TEST_F(S101CreatorGeometry, NewFeaturesAreWrittenAndReadBack)
{
	auto point = NewOf(SpatialPrimitiveType::point);
	auto line = NewOf(SpatialPrimitiveType::curve);
	auto area = NewOf(SpatialPrimitiveType::surface);
	ASSERT_TRUE(creator.SetPointGeometry(point, { 131.5, 37.25 }));
	ASSERT_TRUE(creator.SetCurveGeometry(line, { { 131.0, 37.0 }, { 131.1, 37.05 }, { 131.2, 37.0 } }));
	ASSERT_TRUE(creator.SetSurfaceGeometry(area,
		{ { 131.0, 37.0 }, { 131.4, 37.0 }, { 131.4, 37.4 }, { 131.0, 37.4 } },
		{ { { 131.1, 37.1 }, { 131.2, 37.1 }, { 131.2, 37.2 }, { 131.1, 37.2 } } }));

	S101VertexEditor editor(&cell);
	auto out = testpaths::tempDir() / "created.000";
	ASSERT_TRUE(cell.SaveAsENC(out.wstring()));

	S101Cell again(&fc);
	ASSERT_TRUE(again.Open(out.wstring()));
	S101VertexEditor reader(&again);
	EXPECT_EQ(again.GetFeatureCount(), cell.GetFeatureCount());

	for (auto feature : { point, line, area })
	{
		auto read = again.GetFeatureRecord((std::int64_t)feature->GetRecordName().GetName());
		ASSERT_NE(read, nullptr);
		EXPECT_EQ(Identifier(read), Identifier(feature));
		EXPECT_EQ(read->GetNumericCode(), feature->GetNumericCode());
		ASSERT_NE(read->geometry, nullptr);

		const auto written = editor.Vertices(feature);
		const auto vertices = reader.Vertices(read);
		ASSERT_EQ(vertices.size(), written.size());
		for (size_t i = 0; i < written.size(); i++)
		{
			EXPECT_EQ(vertices[i].ref, written[i].ref);
			EXPECT_NEAR(vertices[i].lon, written[i].lon, 1e-9);
			EXPECT_NEAR(vertices[i].lat, written[i].lat, 1e-9);
		}
	}

	auto readArea = again.GetFeatureRecord((std::int64_t)area->GetRecordName().GetName());
	EXPECT_EQ(dynamic_cast<SSurface*>(readArea->geometry)->GetRingCount(), 2);
}

TEST(S101CreatorNewCell, ACellMadeFromNothingIsWrittenAndReadBack)
{
	auto fcPath = testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml";
	FeatureCatalogue fc;
	ASSERT_TRUE(fc.Read(fcPath.string()));

	S101Creator creator;
	std::unique_ptr<S100Layer> layer(creator.CreateLayer(std::wstring(L"101XX00NEW.000"), &fc, nullptr));
	ASSERT_NE(layer, nullptr);
	auto cell = dynamic_cast<S101Cell*>(layer->GetSpatialObject());
	ASSERT_NE(cell, nullptr);
	EXPECT_EQ(cell->GetFeatureCount(), 0);

	const auto points = creator.GetFeatureTypesOf(SpatialPrimitiveType::point);
	const auto surfaces = creator.GetFeatureTypesOf(SpatialPrimitiveType::surface);
	ASSERT_FALSE(points.empty());
	ASSERT_FALSE(surfaces.empty());

	auto point = creator.AddFeature(points.front());
	ASSERT_NE(point, nullptr);
	EXPECT_EQ(point->m_foid.FIDN, 1);
	ASSERT_TRUE(creator.SetPointGeometry(point, { 129.0, 35.0 }));

	auto area = creator.AddFeature(surfaces.front());
	ASSERT_NE(area, nullptr);
	EXPECT_EQ(area->m_foid.FIDN, 2);
	ASSERT_TRUE(creator.SetSurfaceGeometry(area, { { 128.9, 34.9 }, { 129.1, 34.9 }, { 129.1, 35.1 }, { 128.9, 35.1 } }));

	// The layer reaches as far as what was put into the cell: it is drawn where its features are.
	double west = 128.9, south = 34.9, east = 129.1, north = 35.1;
	projection(west, south);
	projection(east, north);
	const auto extent = layer->GetMBR();
	EXPECT_NEAR(extent.xmin, west, 1e-6);
	EXPECT_NEAR(extent.ymin, south, 1e-6);
	EXPECT_NEAR(extent.xmax, east, 1e-6);
	EXPECT_NEAR(extent.ymax, north, 1e-6);

	auto out = testpaths::tempDir() / "101XX00NEW.000";
	ASSERT_TRUE(cell->SaveAsENC(out.wstring()));

	S101Cell again(&fc);
	ASSERT_TRUE(again.Open(out.wstring()));
	ASSERT_EQ(again.GetFeatureCount(), 2);

	S101VertexEditor reader(&again);
	auto readPoint = again.GetFeatureRecord((std::int64_t)point->GetRecordName().GetName());
	ASSERT_NE(readPoint, nullptr);
	EXPECT_EQ(std::wstring(again.m_dsgir.GetFeatureCode(readPoint->GetNumericCode())), points.front());
	const auto vertices = reader.Vertices(readPoint);
	ASSERT_EQ(vertices.size(), 1u);
	EXPECT_NEAR(vertices[0].lon, 129.0, 1e-7);
	EXPECT_NEAR(vertices[0].lat, 35.0, 1e-7);

	auto readArea = again.GetFeatureRecord((std::int64_t)area->GetRecordName().GetName());
	ASSERT_NE(readArea, nullptr);
	EXPECT_EQ(reader.Vertices(readArea).size(), 4u);
}
