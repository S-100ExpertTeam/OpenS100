// The vertices of a cell are moved, inserted and deleted on its spatial records, and the geometry
// of every feature that uses the record follows (S101VertexEditor).
#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <vector>
#include "TestPaths.h"
#include "FeatureCatalogue.h"
#include "S101Cell.h"
#include "S101Creator.h"
#include "S101VertexEditor.h"
#include "R_FeatureRecord.h"
#include "R_PointRecord.h"
#include "R_MultiPointRecord.h"
#include "R_CurveRecord.h"
#include "F_C2IT.h"
#include "F_C2IL.h"
#include "F_C3IL.h"
#include "C3IL.h"
#include "F_PTAS.h"
#include "PTAS.h"
#include "RecordName.h"
#include "SPoint.h"
#include "SMultiPoint.h"
#include "SCurve.h"
#include "../../GeoMetryLibrary/GeoCommonFuc.h"

namespace
{
	using Vertex = S101VertexEditor::Vertex;
	using VertexRef = S101VertexEditor::VertexRef;
}

class S101VertexEditorKorTds : public ::testing::Test
{
protected:
	void SetUp() override
	{
		// A cell with every kind of geometry (the smallest one of the set has surfaces only).
		cellPath = testpaths::korS101Cell().parent_path().parent_path() / "101KR005G3E12" / "101KR005G3E12.000";
		if (!std::filesystem::exists(cellPath))
		{
			GTEST_SKIP() << "reference cell not found: " << cellPath;
		}
		auto fcPath = testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml";
		ASSERT_TRUE(fc.Read(fcPath.string()));
		ASSERT_TRUE(cell.Open(cellPath.wstring()));
	}

	// The first feature whose geometry is a record of the kind (110 point, 115 multi point, 120 curve, 130 surface).
	R_FeatureRecord* FirstOf(int rcnm)
	{
		for (int i = 0; i < cell.GetFeatureCount(); i++)
		{
			auto feature = cell.GetFeatureRecordByIndex(i);
			if (!feature->m_spas.empty() && feature->GetSPASRCNM() == rcnm && feature->geometry)
			{
				return feature;
			}
		}
		return nullptr;
	}

	// A vertex within a curve of the feature, not one of its ends.
	static const Vertex* Within(const std::vector<Vertex>& vertices)
	{
		for (const auto& vertex : vertices)
		{
			if (vertex.ref.rcnm == 120)
			{
				return &vertex;
			}
		}
		return nullptr;
	}

	static void Project(double& x, double& y)
	{
		projection(x, y);
	}

	std::filesystem::path cellPath;
	FeatureCatalogue fc;
	S101Cell cell{ &fc };
};

TEST_F(S101VertexEditorKorTds, APointFeatureIsMovedAndPutBack)
{
	auto feature = FirstOf(110);
	ASSERT_NE(feature, nullptr);
	S101VertexEditor editor(&cell);

	const auto vertices = editor.Vertices(feature);
	ASSERT_EQ(vertices.size(), 1u);
	const auto was = vertices[0];
	EXPECT_EQ(was.ref.rcnm, 110);

	const double lon = was.lon + 0.001;
	const double lat = was.lat - 0.002;
	ASSERT_TRUE(editor.Move(was.ref, lon, lat));

	auto now = editor.Get(was.ref);
	ASSERT_TRUE(now.has_value());
	EXPECT_NEAR(now->lon, lon, 1e-7);
	EXPECT_NEAR(now->lat, lat, 1e-7);

	// The geometry of the feature is where the record is.
	double x = now->lon;
	double y = now->lat;
	Project(x, y);
	auto point = dynamic_cast<SPoint*>(feature->geometry);
	ASSERT_NE(point, nullptr);
	EXPECT_NEAR(point->x, x, 1e-6);
	EXPECT_NEAR(point->y, y, 1e-6);

	const auto& affected = editor.AffectedFeatures();
	EXPECT_NE(std::find(affected.begin(), affected.end(), feature), affected.end());

	ASSERT_TRUE(editor.CanUndo());
	ASSERT_TRUE(editor.Undo());
	EXPECT_NEAR(editor.Get(was.ref)->lon, was.lon, 1e-9);
	EXPECT_NEAR(editor.Get(was.ref)->lat, was.lat, 1e-9);
	EXPECT_FALSE(editor.CanUndo());

	ASSERT_TRUE(editor.Redo());
	EXPECT_NEAR(editor.Get(was.ref)->lon, lon, 1e-7);
	EXPECT_FALSE(editor.CanRedo());
}

TEST_F(S101VertexEditorKorTds, WhatIsNotAPositionIsRefused)
{
	auto feature = FirstOf(110);
	ASSERT_NE(feature, nullptr);
	S101VertexEditor editor(&cell);
	const auto was = editor.Vertices(feature)[0];

	EXPECT_FALSE(editor.Move(was.ref, 181, 0));
	EXPECT_FALSE(editor.Move(was.ref, 0, -91));
	EXPECT_FALSE(editor.Move(was.ref, std::nan(""), 0));
	EXPECT_FALSE(editor.Move({ 110, 0x7fffffff, 0 }, 0, 0));
	EXPECT_FALSE(editor.Move({ was.ref.rcnm, was.ref.rcid, 1 }, 0, 0));
	EXPECT_FALSE(editor.CanDelete(was.ref));
	EXPECT_FALSE(editor.Delete(was.ref));
	EXPECT_FALSE(editor.CanUndo());
	EXPECT_NEAR(editor.Get(was.ref)->lon, was.lon, 1e-9);
}

TEST_F(S101VertexEditorKorTds, AVertexIsInsertedIntoACurveAndDeleted)
{
	auto feature = FirstOf(120);
	ASSERT_NE(feature, nullptr);
	S101VertexEditor editor(&cell);

	const auto before = editor.Vertices(feature);
	ASSERT_GE(before.size(), 2u);
	auto curve = dynamic_cast<SCurve*>(feature->geometry);
	ASSERT_NE(curve, nullptr);
	const int pointsBefore = curve->GetNumPoints();

	// The middle of the first segment of the geometry is on the curve.
	const double x = (curve->GetX(0) + curve->GetX(1)) / 2;
	const double y = (curve->GetY(0) + curve->GetY(1)) / 2;
	const double reach = std::hypot(curve->GetX(1) - curve->GetX(0), curve->GetY(1) - curve->GetY(0)) / 4 + 1e-9;
	auto segment = editor.FindSegment(feature, x, y, reach);
	ASSERT_TRUE(segment.has_value());

	auto inserted = editor.Insert(*segment);
	ASSERT_TRUE(inserted.has_value());
	EXPECT_EQ(inserted->rcnm, 120);
	EXPECT_EQ(editor.Vertices(feature).size(), before.size() + 1);

	curve = dynamic_cast<SCurve*>(feature->geometry);
	ASSERT_NE(curve, nullptr);
	EXPECT_EQ(curve->GetNumPoints(), pointsBefore + 1);

	// The new vertex is found where it was put.
	auto found = editor.FindVertex(feature, x, y, reach);
	ASSERT_TRUE(found.has_value());
	EXPECT_EQ(found->ref, *inserted);

	ASSERT_TRUE(editor.CanDelete(*inserted));
	ASSERT_TRUE(editor.Delete(*inserted));
	EXPECT_EQ(editor.Vertices(feature).size(), before.size());
	EXPECT_EQ(dynamic_cast<SCurve*>(feature->geometry)->GetNumPoints(), pointsBefore);

	// Two steps back and two forward.
	ASSERT_TRUE(editor.Undo());
	EXPECT_EQ(editor.Vertices(feature).size(), before.size() + 1);
	ASSERT_TRUE(editor.Undo());
	EXPECT_EQ(editor.Vertices(feature).size(), before.size());
	EXPECT_FALSE(editor.Undo());
	ASSERT_TRUE(editor.Redo());
	ASSERT_TRUE(editor.Redo());
	EXPECT_EQ(editor.Vertices(feature).size(), before.size());
	EXPECT_FALSE(editor.Redo());

	// A new edit forgets what was undone.
	ASSERT_TRUE(editor.Undo());
	ASSERT_TRUE(editor.Move(*inserted, segment->lon, segment->lat + 0.0001));
	EXPECT_FALSE(editor.CanRedo());
}

TEST_F(S101VertexEditorKorTds, ARecordMovesEveryFeatureThatUsesIt)
{
	S101VertexEditor editor(&cell);

	// A curve that more than one feature is made of.
	R_CurveRecord* shared = nullptr;
	std::vector<R_FeatureRecord*> users;
	for (auto curve : cell.GetVecCurve())
	{
		if (curve->m_c2il.empty())
		{
			continue;
		}
		users = editor.FeaturesUsing(120, curve->GetRCID());
		if (users.size() >= 2)
		{
			shared = curve;
			break;
		}
	}
	if (shared == nullptr)
	{
		GTEST_SKIP() << "the cell has no curve two features share";
	}

	const VertexRef ref{ 120, shared->GetRCID(), 0 };
	auto was = editor.Get(ref);
	ASSERT_TRUE(was.has_value());

	std::vector<SGeometry*> geometriesBefore;
	for (auto user : users)
	{
		geometriesBefore.push_back(user->geometry);
	}

	ASSERT_TRUE(editor.Move(ref, was->lon + 0.0005, was->lat + 0.0005));
	auto affected = editor.AffectedFeatures();
	std::sort(affected.begin(), affected.end());
	std::sort(users.begin(), users.end());
	EXPECT_EQ(affected, users);

	// Each of them has the vertex where it was moved to.
	auto now = editor.Get(ref);
	double x = now->lon;
	double y = now->lat;
	Project(x, y);
	for (auto user : users)
	{
		ASSERT_NE(user->geometry, nullptr);
		auto found = editor.FindVertex(user, x, y, 1e-9);
		ASSERT_TRUE(found.has_value());
		EXPECT_EQ(found->ref, ref);
	}

	// The point a curve begins at moves the curve.
	ASSERT_NE(shared->m_ptas, nullptr);
	const int begin = shared->m_ptas->m_arr.front()->m_name.RCID;
	const auto usersOfPoint = editor.FeaturesUsing(110, begin);
	for (auto user : users)
	{
		EXPECT_NE(std::find(usersOfPoint.begin(), usersOfPoint.end(), user), usersOfPoint.end());
	}
}

TEST_F(S101VertexEditorKorTds, ASoundingIsTakenOutOfAMultiPointWithItsDepth)
{
	auto feature = FirstOf(115);
	if (feature == nullptr)
	{
		GTEST_SKIP() << "the cell has no multi point feature";
	}
	S101VertexEditor editor(&cell);

	const auto before = editor.Vertices(feature);
	ASSERT_GE(before.size(), 2u);
	auto record = cell.GetMultiPointRecord(RecordName(115, before[0].ref.rcid).GetName());
	ASSERT_NE(record, nullptr);
	ASSERT_EQ(record->m_c3il.size(), 1u);
	std::vector<int> depths;
	for (auto c : record->m_c3il.front()->m_arr)
	{
		depths.push_back(c->m_zcoo);
	}

	ASSERT_TRUE(editor.Move(before[1].ref, before[1].lon + 0.0001, before[1].lat));
	ASSERT_TRUE(editor.Delete(before[0].ref));

	const auto after = editor.Vertices(feature);
	ASSERT_EQ(after.size(), before.size() - 1);
	EXPECT_NEAR(after[0].lon, before[1].lon + 0.0001, 1e-7);

	ASSERT_EQ(record->m_c3il.size(), 1u);
	std::vector<int> depthsAfter;
	for (auto c : record->m_c3il.front()->m_arr)
	{
		depthsAfter.push_back(c->m_zcoo);
	}
	depths.erase(depths.begin());
	EXPECT_EQ(depthsAfter, depths);

	auto multiPoint = dynamic_cast<SMultiPoint*>(feature->geometry);
	ASSERT_NE(multiPoint, nullptr);
	EXPECT_EQ(multiPoint->GetNumPoints(), (int)after.size());

	// The last one stays.
	while (editor.Vertices(feature).size() > 1)
	{
		ASSERT_TRUE(editor.Delete(editor.Vertices(feature)[0].ref));
	}
	EXPECT_FALSE(editor.CanDelete(editor.Vertices(feature)[0].ref));
}

TEST_F(S101VertexEditorKorTds, AVertexSnapsToTheNearestOfTheCell)
{
	auto feature = FirstOf(120);
	ASSERT_NE(feature, nullptr);
	S101VertexEditor editor(&cell);

	const auto vertices = editor.Vertices(feature);
	ASSERT_GE(vertices.size(), 2u);
	const auto& moving = vertices[0];
	const auto& target = vertices[1];

	double x = target.lon;
	double y = target.lat;
	Project(x, y);

	// Right on the target: that vertex, whatever else is near.
	auto snapped = editor.Snap(x, y, 1e-9, moving.ref);
	ASSERT_TRUE(snapped.has_value());
	EXPECT_NEAR(snapped->lon, target.lon, 1e-9);
	EXPECT_NEAR(snapped->lat, target.lat, 1e-9);

	// The vertex that is moved is not what it snaps to.
	double ownX = moving.lon;
	double ownY = moving.lat;
	Project(ownX, ownY);
	auto own = editor.Snap(ownX, ownY, 1e-12, moving.ref);
	if (own.has_value())
	{
		EXPECT_FALSE(own->ref == moving.ref);
	}

	// Nothing within reach: no snap.
	double farX = 0;
	double farY = 0;
	Project(farX, farY);
	EXPECT_FALSE(editor.Snap(farX, farY, 1e-9, moving.ref).has_value());
}

TEST_F(S101VertexEditorKorTds, EditedVerticesAreWrittenAndReadBack)
{
	auto line = FirstOf(120);
	auto point = FirstOf(110);
	ASSERT_NE(line, nullptr);
	ASSERT_NE(point, nullptr);
	S101VertexEditor editor(&cell);

	const auto pointWas = editor.Vertices(point)[0];
	ASSERT_TRUE(editor.Move(pointWas.ref, pointWas.lon + 0.001, pointWas.lat + 0.001));

	auto curve = dynamic_cast<SCurve*>(line->geometry);
	ASSERT_NE(curve, nullptr);
	const double x = (curve->GetX(0) + curve->GetX(1)) / 2;
	const double y = (curve->GetY(0) + curve->GetY(1)) / 2;
	auto segment = editor.FindSegment(line, x, y, std::hypot(curve->GetX(1) - curve->GetX(0), curve->GetY(1) - curve->GetY(0)));
	ASSERT_TRUE(segment.has_value());
	ASSERT_TRUE(editor.Insert(*segment).has_value());

	const auto lineVertices = editor.Vertices(line);
	const auto lineName = line->GetRecordName().GetName();
	const auto pointName = point->GetRecordName().GetName();

	auto out = testpaths::tempDir() / "vertices.000";
	ASSERT_TRUE(cell.SaveAsENC(out.wstring()));

	S101Cell again(&fc);
	ASSERT_TRUE(again.Open(out.wstring()));
	S101VertexEditor reader(&again);

	auto readPoint = again.GetFeatureRecord((std::int64_t)pointName);
	auto readLine = again.GetFeatureRecord((std::int64_t)lineName);
	ASSERT_NE(readPoint, nullptr);
	ASSERT_NE(readLine, nullptr);

	const auto readPointVertices = reader.Vertices(readPoint);
	ASSERT_EQ(readPointVertices.size(), 1u);
	EXPECT_NEAR(readPointVertices[0].lon, pointWas.lon + 0.001, 1e-7);
	EXPECT_NEAR(readPointVertices[0].lat, pointWas.lat + 0.001, 1e-7);

	const auto readLineVertices = reader.Vertices(readLine);
	ASSERT_EQ(readLineVertices.size(), lineVertices.size());
	for (size_t i = 0; i < lineVertices.size(); i++)
	{
		EXPECT_EQ(readLineVertices[i].ref, lineVertices[i].ref);
		EXPECT_NEAR(readLineVertices[i].lon, lineVertices[i].lon, 1e-9);
		EXPECT_NEAR(readLineVertices[i].lat, lineVertices[i].lat, 1e-9);
	}
}

TEST_F(S101VertexEditorKorTds, ADeletedFeatureTakesTheSpatialRecordsOnlyItUsed)
{
	S101VertexEditor editor(&cell);
	S101Creator creator(&fc, &cell);

	// A feature with records of its own; some may be shared with others.
	R_FeatureRecord* feature = nullptr;
	std::vector<std::int64_t> own;
	std::vector<std::int64_t> shared;
	for (int i = 0; i < cell.GetFeatureCount() && own.empty(); i++)
	{
		feature = cell.GetFeatureRecordByIndex(i);
		own.clear();
		shared.clear();
		for (auto name : cell.SpatialRecordsOf(feature))
		{
			const RecordName record(name);
			const auto users = editor.FeaturesUsing(record.RCNM, record.RCID);
			(users.size() == 1 ? own : shared).push_back(name);
		}
	}
	ASSERT_FALSE(own.empty());

	auto count = [&]
	{
		return cell.GetVecPoint().size() + cell.GetVecMultiPoint().size() + cell.GetVecCurve().size()
			+ cell.GetVecComposite().size() + cell.GetVecSurface().size();
	};
	const auto before = count();
	ASSERT_TRUE(creator.DeleteFeature(feature->GetRCID()));

	auto there = [&](std::int64_t name) -> bool
	{
		switch (RecordName(name).RCNM)
		{
		case 110: return cell.GetPointRecord(name) != nullptr;
		case 115: return cell.GetMultiPointRecord(name) != nullptr;
		case 120: return cell.GetCurveRecord(name) != nullptr;
		case 125: return cell.GetCompositeCurveRecord(name) != nullptr;
		case 130: return cell.GetSurfaceRecord(name) != nullptr;
		}
		return false;
	};
	for (auto name : own)
	{
		EXPECT_FALSE(there(name));
	}
	for (auto name : shared)
	{
		EXPECT_TRUE(there(name));
	}
	EXPECT_EQ(count() + own.size(), before);

	// What is left is written and read.
	auto out = testpaths::tempDir() / "deleted.000";
	ASSERT_TRUE(cell.SaveAsENC(out.wstring()));
	S101Cell again(&fc);
	ASSERT_TRUE(again.Open(out.wstring()));
	EXPECT_EQ(again.GetFeatureCount(), cell.GetFeatureCount());
	EXPECT_EQ(again.GetVecPoint().size(), cell.GetVecPoint().size());
	EXPECT_EQ(again.GetVecCurve().size(), cell.GetVecCurve().size());
	EXPECT_EQ(again.GetVecSurface().size(), cell.GetVecSurface().size());
}
