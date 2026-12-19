// Update datasets (S-100 Part 10a, application profile 2) put into their base cell:
// S101Cell::ApplyUpdate, ApplyUpdateFile and FindUpdateFiles.
#include <gtest/gtest.h>
#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>
#include "TestPaths.h"
#include "FeatureCatalogue.h"
#include "S101Cell.h"
#include "R_FeatureRecord.h"
#include "R_CurveRecord.h"
#include "R_CompositeRecord.h"
#include "R_MultiPointRecord.h"
#include "R_SurfaceRecord.h"
#include "ATTR.h"
#include "F_ATTR.h"
#include "F_SPAS.h"
#include "SPAS.h"
#include "F_COCC.h"
#include "F_CCOC.h"
#include "F_C2IL.h"
#include "C2IL.h"
#include "F_CUCO.h"
#include "CUCO.h"

namespace
{
	std::filesystem::path CanadianFolder()
	{
		return testpaths::tdsRoot() / "CAN_TDS" / "CAN_S100_ROOT" / "S100_ROOT" / "S-101" / "DATASET_FILES" / "CA00" / "101CA00P468N0712W" / "2";
	}

	ATTR* RootAttribute(S101Cell& cell, R_FeatureRecord* feature, const wchar_t* code)
	{
		for (auto attr : feature->GetRootAttributes())
		{
			if (std::wstring(cell.m_dsgir.GetAttributeCode(attr->m_natc)) == code)
			{
				return attr;
			}
		}
		return nullptr;
	}

	// The value of the attribute `code` at the top of a feature, "<none>" when it is not there.
	std::wstring RootValue(S101Cell& cell, R_FeatureRecord* feature, const wchar_t* code)
	{
		auto attr = RootAttribute(cell, feature, code);
		return attr ? attr->m_atvl : std::wstring(L"<none>");
	}

	R_FeatureRecord* Feature(S101Cell& cell, int rcid)
	{
		return cell.GetFeatureRecord((std::int64_t)RecordName(100, rcid).GetName());
	}

	class S101UpdateCanada : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			basePath = CanadianFolder() / "101CA00P468N0712W.000";
			updatePath = CanadianFolder() / "101CA00P468N0712W.001";
			if (!std::filesystem::exists(basePath) || !std::filesystem::exists(updatePath))
			{
				GTEST_SKIP() << "the Canadian test dataset with its update is not there";
			}
			ASSERT_TRUE(fc.Read((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()));
			cell = std::make_unique<S101Cell>(&fc);
			ASSERT_TRUE(cell->Open(basePath.wstring()));
		}

		FeatureCatalogue fc;
		std::unique_ptr<S101Cell> cell;
		std::filesystem::path basePath;
		std::filesystem::path updatePath;
	};
}

TEST_F(S101UpdateCanada, UpdateFilesAreFoundNextToTheBase)
{
	auto files = S101Cell::FindUpdateFiles(basePath.wstring());
	ASSERT_EQ(files.size(), 1u);
	EXPECT_EQ(std::filesystem::path(files[0]).filename(), "101CA00P468N0712W.001");

	EXPECT_TRUE(S101Cell::FindUpdateFiles(testpaths::korS101Cell().wstring()).empty());
}

TEST_F(S101UpdateCanada, RecordsAreInsertedDeletedAndModified)
{
	ASSERT_EQ(cell->GetCount_FeatureTypeRecord(), 1195);

	auto report = cell->ApplyUpdateFile(updatePath.wstring());
	ASSERT_TRUE(report.applied) << report.message;
	EXPECT_EQ(report.edition, 2);
	EXPECT_EQ(report.updateNumber, 1);
	EXPECT_EQ(report.skipped, 0);
	EXPECT_EQ(report.missedParts, 0);
	// 59 + 44 + 13 + 52 + 50 + 45 records come new, 19 + 16 + 14 + 49 + 44 + 41 go, 87 change.
	EXPECT_EQ(report.inserted, 263);
	EXPECT_EQ(report.deleted, 183);
	EXPECT_EQ(report.modified, 87);

	EXPECT_EQ(cell->GetCount_FeatureTypeRecord(), 1195 + 59 - 19);
	EXPECT_EQ(cell->GetCount_PointRecord(), 912 + 44 - 16);
	EXPECT_EQ(cell->GetCount_CurveRecord(), 844 + 52 - 49);
	EXPECT_EQ(cell->GetCount_SurfaceRecord(), 205 + 45 - 41);
	EXPECT_EQ(cell->GetMetaCount_FeatureTypeRecord(), cell->GetCount_FeatureTypeRecord());

	EXPECT_EQ(std::wstring(cell->m_dsgir.m_dsid.m_dsed), L"2.1");
	EXPECT_EQ(std::wstring(cell->m_dsgir.m_dsid.m_dsrd), L"20251021");
	EXPECT_EQ(std::wstring(cell->m_dsgir.m_dsid.m_dsnm), L"101CA00P468N0712W.000");
	EXPECT_FALSE(cell->isUpdate());
}

TEST_F(S101UpdateCanada, AttributesFollowTheirInstructions)
{
	// Before: 23 has minimumDisplayScale 22000, 25 a rhythmOfLight, 114 a featureName without
	// nameUsage.
	EXPECT_EQ(RootValue(*cell, Feature(*cell, 23), L"minimumDisplayScale"), L"22000");
	ASSERT_NE(RootAttribute(*cell, Feature(*cell, 25), L"rhythmOfLight"), nullptr);
	const auto typeBefore = std::wstring(cell->m_dsgir.GetFeatureCode(Feature(*cell, 25)->GetNumericCode()));

	ASSERT_TRUE(cell->ApplyUpdateFile(updatePath.wstring()).applied);

	// Modify: the value changes, the others stay.
	auto scaled = Feature(*cell, 23);
	EXPECT_EQ(RootValue(*cell, scaled, L"minimumDisplayScale"), L"45000");
	EXPECT_EQ(RootValue(*cell, scaled, L"maximumDisplayScale"), L"6000");
	EXPECT_EQ(scaled->m_frid.m_rver, 2);

	// Delete: a complex attribute goes with what is under it. The numeric code of the type in the
	// update (18) is another than in the base (7): the type itself stays.
	auto light = Feature(*cell, 25);
	EXPECT_EQ(RootAttribute(*cell, light, L"rhythmOfLight"), nullptr);
	EXPECT_EQ(RootValue(*cell, light, L"colour"), L"3");
	EXPECT_EQ(light->GetAllAttributes().size(), 1u);
	EXPECT_EQ(std::wstring(cell->m_dsgir.GetFeatureCode(light->GetNumericCode())), typeBefore);

	// Insert under a complex attribute that is there: featureName gets a nameUsage and keeps its
	// language and name.
	auto named = Feature(*cell, 114);
	auto featureName = RootAttribute(*cell, named, L"featureName");
	ASSERT_NE(featureName, nullptr);
	std::vector<std::wstring> under;
	const auto all = named->GetAllAttributes();
	const int place = (int)(std::find(all.begin(), all.end(), featureName) - all.begin()) + 1;
	for (auto child : all)
	{
		if (child->m_paix == place)
		{
			under.push_back(std::wstring(cell->m_dsgir.GetAttributeCode(child->m_natc)) + L"=" + child->m_atvl);
		}
	}
	ASSERT_EQ(under.size(), 3u);
	EXPECT_NE(std::find(under.begin(), under.end(), L"nameUsage=1"), under.end());
	EXPECT_NE(std::find(under.begin(), under.end(), L"language=eng"), under.end());
}

TEST_F(S101UpdateCanada, GeometryFollowsTheSpatialAssociations)
{
	ASSERT_NE(Feature(*cell, 1194), nullptr);
	ASSERT_EQ(Feature(*cell, 1)->m_spas.front()->m_arr.front()->m_name.RCID, 7);

	ASSERT_TRUE(cell->ApplyUpdateFile(updatePath.wstring()).applied);

	// Deleted features are gone.
	EXPECT_EQ(Feature(*cell, 1194), nullptr);
	EXPECT_EQ(Feature(*cell, 90), nullptr);

	// Feature 1 changes its surface 7 for the new surface 215.
	auto moved = Feature(*cell, 1);
	ASSERT_EQ(moved->m_spas.size(), 1u);
	ASSERT_EQ(moved->m_spas.front()->m_arr.size(), 1u);
	EXPECT_EQ(moved->m_spas.front()->m_arr.front()->m_name.RCNM, 130);
	EXPECT_EQ(moved->m_spas.front()->m_arr.front()->m_name.RCID, 215);
	EXPECT_EQ(cell->GetSurfaceRecord((std::int64_t)RecordName(130, 7).GetName()), nullptr);
	ASSERT_NE(cell->GetSurfaceRecord((std::int64_t)RecordName(130, 215).GetName()), nullptr);

	// Every feature that has a spatial association has a geometry.
	int without = 0;
	for (auto feature : cell->GetVecFeature())
	{
		if (!feature->m_spas.empty() && feature->geometry == nullptr)
		{
			without++;
		}
	}
	EXPECT_EQ(without, 0);
}

TEST_F(S101UpdateCanada, OnlyTheNextUpdateIsTaken)
{
	// A base is not an update.
	S101Cell other(&fc);
	ASSERT_TRUE(other.Open(basePath.wstring()));
	auto report = cell->ApplyUpdate(other);
	EXPECT_FALSE(report.applied);
	EXPECT_FALSE(report.message.empty());

	ASSERT_TRUE(cell->ApplyUpdateFile(updatePath.wstring()).applied);
	const auto features = cell->GetCount_FeatureTypeRecord();

	// Update 1 a second time: the cell waits for update 2.
	report = cell->ApplyUpdateFile(updatePath.wstring());
	EXPECT_FALSE(report.applied);
	EXPECT_NE(report.message.find("update 2"), std::string::npos) << report.message;
	EXPECT_EQ(cell->GetCount_FeatureTypeRecord(), features);

	// The update of another cell.
	S101Cell korean(&fc);
	ASSERT_TRUE(korean.Open(testpaths::korS101Cell().wstring()));
	report = korean.ApplyUpdateFile(updatePath.wstring());
	EXPECT_FALSE(report.applied);

	EXPECT_FALSE(cell->ApplyUpdateFile((testpaths::tempDir() / "none.001").wstring()).applied);
}

TEST_F(S101UpdateCanada, TheUpdatedCellIsWrittenAndReadAgain)
{
	ASSERT_TRUE(cell->ApplyUpdateFile(updatePath.wstring()).applied);

	auto out = testpaths::tempDir() / "updated" / "101CA00P468N0712W.000";
	std::filesystem::create_directories(out.parent_path());
	ASSERT_TRUE(cell->SaveAsENC(out.wstring()));

	S101Cell again(&fc);
	ASSERT_TRUE(again.Open(out.wstring()));
	EXPECT_EQ(again.GetCount_FeatureTypeRecord(), cell->GetCount_FeatureTypeRecord());
	EXPECT_EQ(again.GetCount_CurveRecord(), cell->GetCount_CurveRecord());
	EXPECT_EQ(again.GetCount_SurfaceRecord(), cell->GetCount_SurfaceRecord());
	EXPECT_EQ(again.GetMetaCount_FeatureTypeRecord(), cell->GetCount_FeatureTypeRecord());
	EXPECT_EQ(std::wstring(again.m_dsgir.m_dsid.m_dsed), L"2.1");
	EXPECT_FALSE(again.isUpdate());

	EXPECT_EQ(RootValue(again, Feature(again, 23), L"minimumDisplayScale"), L"45000");
	ASSERT_NE(Feature(again, 1)->geometry, nullptr);

	// The next update of the written cell would be number 2.
	EXPECT_FALSE(again.ApplyUpdateFile(updatePath.wstring()).applied);
}

// ---- the control fields of coordinates and curve components, which the Canadian update does
// not use: updates made by hand.

namespace
{
	class S101UpdateByHand : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			auto path = testpaths::korS101Cell().parent_path().parent_path() / "101KR005G3E12" / "101KR005G3E12.000";
			if (!std::filesystem::exists(path))
			{
				GTEST_SKIP() << "the test cell is not there";
			}
			ASSERT_TRUE(fc.Read((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()));
			cell = std::make_unique<S101Cell>(&fc);
			ASSERT_TRUE(cell->Open(path.wstring()));

			update = std::make_unique<S101Cell>(&fc);
			auto& id = update->m_dsgir.m_dsid;
			id = cell->m_dsgir.m_dsid;
			id.m_prof = L"2";
			// The next update of the cell: "1.4" is followed by "1.5".
			const std::wstring edition = cell->m_dsgir.m_dsid.m_dsed;
			const auto dot = edition.find(L'.');
			const int number = dot == std::wstring::npos ? 0 : std::stoi(edition.substr(dot + 1));
			id.m_dsed = edition.substr(0, dot) + L"." + std::to_wstring(number + 1);
		}

		static std::vector<std::pair<int, int>> Coordinates(R_CurveRecord* curve)
		{
			std::vector<std::pair<int, int>> out;
			for (auto field : curve->m_c2il)
			{
				for (auto c : field->m_arr)
				{
					out.emplace_back(c->m_xcoo, c->m_ycoo);
				}
			}
			return out;
		}

		// A curve of the cell with at least four coordinates.
		R_CurveRecord* LongCurve()
		{
			for (auto curve : cell->GetVecCurve())
			{
				if (Coordinates(curve).size() >= 4)
				{
					return curve;
				}
			}
			return nullptr;
		}

		// The update record of `curve` that does `instruction` at `index` with `points`.
		void ChangeCurve(R_CurveRecord* curve, int instruction, int index, int count, std::vector<std::pair<int, int>> points)
		{
			auto record = new R_CurveRecord();
			record->m_crid = curve->m_crid;
			record->m_crid.m_ruin = 3;
			record->m_crid.m_rver = curve->m_crid.m_rver + 1;
			record->m_cocc = new F_COCC();
			record->m_cocc->m_coui = instruction;
			record->m_cocc->m_coix = index;
			record->m_cocc->m_ncor = count;
			if (!points.empty())
			{
				auto field = new F_C2IL();
				for (auto& p : points)
				{
					field->m_arr.push_back(new C2IL(p.second, p.first));
				}
				record->m_c2il.push_back(field);
			}
			update->InsertCurveRecord((std::int64_t)curve->m_crid.m_name.GetName(), record);
		}

		FeatureCatalogue fc;
		std::unique_ptr<S101Cell> cell;
		std::unique_ptr<S101Cell> update;
	};
}

TEST_F(S101UpdateByHand, CoordinatesAreInserted)
{
	auto curve = LongCurve();
	ASSERT_NE(curve, nullptr);
	auto expected = Coordinates(curve);
	expected.insert(expected.begin() + 1, { { 11, 12 }, { 21, 22 } });

	ChangeCurve(curve, 1, 2, 2, { { 11, 12 }, { 21, 22 } });
	auto report = cell->ApplyUpdate(*update);
	ASSERT_TRUE(report.applied) << report.message;
	EXPECT_EQ(report.modified, 1);
	EXPECT_EQ(Coordinates(curve), expected);
	EXPECT_EQ(curve->m_c2il.size(), 1u);
}

TEST_F(S101UpdateByHand, CoordinatesAreDeleted)
{
	auto curve = LongCurve();
	ASSERT_NE(curve, nullptr);
	auto expected = Coordinates(curve);
	expected.erase(expected.begin() + 1, expected.begin() + 3);

	ChangeCurve(curve, 2, 2, 2, {});
	ASSERT_TRUE(cell->ApplyUpdate(*update).applied);
	EXPECT_EQ(Coordinates(curve), expected);
}

TEST_F(S101UpdateByHand, CoordinatesAreModified)
{
	auto curve = LongCurve();
	ASSERT_NE(curve, nullptr);
	auto expected = Coordinates(curve);
	const int rver = curve->m_crid.m_rver;
	expected[expected.size() - 2] = { 31, 32 };
	expected[expected.size() - 1] = { 41, 42 };

	ChangeCurve(curve, 3, (int)expected.size() - 1, 2, { { 31, 32 }, { 41, 42 } });
	ASSERT_TRUE(cell->ApplyUpdate(*update).applied);
	EXPECT_EQ(Coordinates(curve), expected);
	EXPECT_EQ(curve->m_crid.m_rver, rver + 1);
}

TEST_F(S101UpdateByHand, CurveComponentsOfACompositeAreChanged)
{
	R_CompositeRecord* composite = nullptr;
	for (auto record : cell->GetVecComposite())
	{
		size_t count = 0;
		for (auto field : record->m_cuco)
		{
			count += field->m_arr.size();
		}
		if (count >= 2)
		{
			composite = record;
			break;
		}
	}
	if (composite == nullptr)
	{
		GTEST_SKIP() << "the cell has no composite curve of two curves";
	}

	std::vector<int> expected;
	for (auto field : composite->m_cuco)
	{
		for (auto c : field->m_arr)
		{
			expected.push_back(c->m_name.RCID);
		}
	}
	expected.erase(expected.begin());

	auto record = new R_CompositeRecord();
	record->m_ccid = composite->m_ccid;
	record->m_ccid.m_ruin = 3;
	record->m_ccoc = new F_CCOC();
	record->m_ccoc->m_ccui = 2;
	record->m_ccoc->m_ccix = 1;
	record->m_ccoc->m_ncco = 1;
	update->InsertCompositeCurveRecord((std::int64_t)composite->m_ccid.m_name.GetName(), record);

	ASSERT_TRUE(cell->ApplyUpdate(*update).applied);

	std::vector<int> now;
	for (auto field : composite->m_cuco)
	{
		for (auto c : field->m_arr)
		{
			now.push_back(c->m_name.RCID);
		}
	}
	EXPECT_EQ(now, expected);
}

TEST_F(S101UpdateByHand, WhatIsNotThereIsCounted)
{
	// Delete of a feature that is not in the cell, insert of one that is.
	auto missing = new R_FeatureRecord();
	missing->m_frid.m_name = RecordName(100, 99999999);
	missing->m_frid.m_ruin = 2;
	update->InsertFeatureRecord((std::int64_t)missing->m_frid.m_name.GetName(), missing);

	auto existing = cell->GetVecFeature().front();
	auto twice = new R_FeatureRecord();
	twice->m_frid = existing->m_frid;
	twice->m_frid.m_ruin = 1;
	update->InsertFeatureRecord((std::int64_t)twice->m_frid.m_name.GetName(), twice);

	const auto features = cell->GetCount_FeatureTypeRecord();
	auto report = cell->ApplyUpdate(*update);
	ASSERT_TRUE(report.applied) << report.message;
	EXPECT_EQ(report.skipped, 2);
	EXPECT_EQ(report.inserted + report.deleted + report.modified, 0);
	EXPECT_EQ(cell->GetCount_FeatureTypeRecord(), features);
}

// A cell without topic categories in its DSID (the Canadian one) is written with none: two were
// always written, which made the record longer than its directory says and the file unreadable.
TEST_F(S101UpdateCanada, TheBaseIsWrittenAndReadAgain)
{
	auto out = testpaths::tempDir() / "rewritten" / "101CA00P468N0712W.000";
	std::filesystem::create_directories(out.parent_path());
	ASSERT_TRUE(cell->SaveAsENC(out.wstring()));

	S101Cell again(&fc);
	ASSERT_TRUE(again.Open(out.wstring()));
	EXPECT_EQ(again.GetCount_FeatureTypeRecord(), 1195);
	EXPECT_EQ(again.GetCount_CurveRecord(), cell->GetCount_CurveRecord());
	ASSERT_NE(Feature(again, 1), nullptr);
	EXPECT_NE(Feature(again, 1)->geometry, nullptr);
}
