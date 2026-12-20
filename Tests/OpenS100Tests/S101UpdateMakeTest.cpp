// Update datasets made from two states of a cell (S101Cell::MakeUpdate, MakeUpdateFile): what
// is made is applied to the cell as it was, and must give the cell as it is.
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
#include "R_PointRecord.h"
#include "R_SurfaceRecord.h"
#include "ATTR.h"
#include "F_ATTR.h"
#include "F_SPAS.h"
#include "SPAS.h"
#include "F_COCC.h"
#include "F_CCOC.h"
#include "F_C2IL.h"
#include "F_C2IT.h"
#include "F_C3IL.h"
#include "C2IL.h"
#include "C3IL.h"
#include "F_CUCO.h"
#include "CUCO.h"

namespace
{
	class S101UpdateMake : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			const auto folder = testpaths::tdsRoot() / "CAN_TDS" / "CAN_S100_ROOT" / "S100_ROOT" / "S-101" / "DATASET_FILES" / "CA00" / "101CA00P468N0712W" / "2";
			basePath = folder / "101CA00P468N0712W.000";
			updatePath = folder / "101CA00P468N0712W.001";
			if (!std::filesystem::exists(basePath) || !std::filesystem::exists(updatePath))
			{
				GTEST_SKIP() << "the Canadian test dataset with its update is not there";
			}
			ASSERT_TRUE(fc.Read((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()));
			now = Base();
			ASSERT_TRUE(now);
		}

		std::unique_ptr<S101Cell> Base()
		{
			auto cell = std::make_unique<S101Cell>(&fc);
			if (!cell->Open(basePath.wstring()))
			{
				return nullptr;
			}
			return cell;
		}

		std::filesystem::path Out(const char* folder)
		{
			const auto directory = testpaths::tempDir() / folder;
			std::filesystem::create_directories(directory);
			return directory / "101CA00P468N0712W.001";
		}

		// Whether the two cells hold the same records: an update from one to the other has
		// nothing in it.
		::testing::AssertionResult Same(S101Cell& a, S101Cell& b)
		{
			const auto edition = a.m_dsgir.m_dsid.m_dsed;
			a.m_dsgir.m_dsid.m_dsed = b.m_dsgir.m_dsid.m_dsed;
			S101Cell difference(&fc);
			const auto made = a.MakeUpdate(b, difference);
			a.m_dsgir.m_dsid.m_dsed = edition;
			if (made.made)
			{
				return ::testing::AssertionFailure() << made.inserted << " record(s) only in the first, " << made.deleted
					<< " only in the second, " << made.modified << " that differ";
			}
			if (made.message.find("nothing to put in an update") == std::string::npos)
			{
				return ::testing::AssertionFailure() << made.message;
			}
			return ::testing::AssertionSuccess();
		}

		FeatureCatalogue fc;
		std::unique_ptr<S101Cell> now;
		std::filesystem::path basePath;
		std::filesystem::path updatePath;
	};

	template <class RecordT, class IdT>
	int CountOf(const std::vector<RecordT*>& records, IdT RecordT::* id, int rcid)
	{
		return static_cast<int>(std::count_if(records.begin(), records.end(), [&](RecordT* record) { return (record->*id).m_name.RCID == rcid; }));
	}
}

TEST_F(S101UpdateMake, TheRealUpdateIsMadeAgain)
{
	// The cell as the real update leaves it, still called the edition it was.
	const auto edition = now->m_dsgir.m_dsid.m_dsed;
	ASSERT_TRUE(now->ApplyUpdateFile(updatePath.wstring()).applied);
	now->m_dsgir.m_dsid.m_dsed = edition;

	const auto out = Out("made-real");
	const auto made = now->MakeUpdateFile(basePath.wstring(), out.wstring(), L"20261221");
	ASSERT_TRUE(made.made) << made.message;
	EXPECT_EQ(made.edition, 2);
	EXPECT_EQ(made.updateNumber, 1);
	// What the real update puts in and takes out; it names some records that it leaves as
	// they are, so it changes no fewer than the made one.
	EXPECT_EQ(made.inserted, 263);
	EXPECT_EQ(made.deleted, 183);
	EXPECT_GT(made.modified, 0);
	EXPECT_LE(made.modified, 87);

	// The file is an update dataset of the cell.
	S101Cell read(&fc);
	ASSERT_TRUE(read.Open(out.wstring()));
	EXPECT_TRUE(read.isUpdate());
	EXPECT_EQ(read.m_dsgir.m_dsid.m_dsed, L"2.1");
	EXPECT_EQ(read.m_dsgir.m_dsid.m_dsrd, L"20261221");
	EXPECT_EQ(read.m_dsgir.m_dsid.m_dsnm, L"101CA00P468N0712W.001");
	EXPECT_EQ(static_cast<int>(read.GetVecFeature().size()), read.m_dsgir.m_dssi.m_nofr);

	// Applied to the base it gives the cell the real update gives.
	auto applied = Base();
	ASSERT_TRUE(applied);
	const auto report = applied->ApplyUpdateFile(out.wstring());
	ASSERT_TRUE(report.applied) << report.message;
	EXPECT_EQ(report.skipped, 0);
	EXPECT_EQ(report.missedParts, 0);
	EXPECT_EQ(report.inserted, made.inserted);
	EXPECT_EQ(report.deleted, made.deleted);
	EXPECT_EQ(applied->GetCount_FeatureTypeRecord(), now->GetCount_FeatureTypeRecord());
	EXPECT_TRUE(Same(*now, *applied));
	EXPECT_TRUE(Same(*applied, *now));
}

TEST_F(S101UpdateMake, EditsOfEveryKindAreCarried)
{
	// ---- attributes ----
	// A value under a complex attribute: the attribute is named with the ones above it.
	R_FeatureRecord* nested = nullptr;
	for (auto feature : now->GetVecFeature())
	{
		if (!feature->m_attr.empty() && std::any_of(feature->m_attr.front()->m_arr.begin(), feature->m_attr.front()->m_arr.end(),
			[](ATTR* attr) { return attr->m_paix >= 1 && !attr->m_atvl.empty(); }))
		{
			nested = feature;
			break;
		}
	}
	ASSERT_NE(nested, nullptr);
	for (auto attr : nested->m_attr.front()->m_arr)
	{
		if (attr->m_paix >= 1 && !attr->m_atvl.empty())
		{
			attr->m_atvl = L"changed by the test";
			break;
		}
	}

	// An attribute taken away: the list is not of the same shape any more.
	R_FeatureRecord* shorter = nullptr;
	for (auto feature : now->GetVecFeature())
	{
		if (feature != nested && !feature->m_attr.empty() && feature->m_attr.front()->m_arr.size() >= 2
			&& feature->m_attr.front()->m_arr.back()->m_paix == 0)
		{
			shorter = feature;
			break;
		}
	}
	ASSERT_NE(shorter, nullptr);
	delete shorter->m_attr.front()->m_arr.back();
	shorter->m_attr.front()->m_arr.pop_back();

	// ---- a point ----
	R_PointRecord* point = nullptr;
	for (auto record : now->GetVecPoint())
	{
		if (record->m_c2it)
		{
			point = record;
			break;
		}
	}
	ASSERT_NE(point, nullptr);
	point->m_c2it->m_xcoo += 25;

	// ---- curves ----
	std::vector<R_CurveRecord*> curves;
	for (auto record : now->GetVecCurve())
	{
		if (record->m_c2il.size() == 1 && record->m_c2il.front()->m_arr.size() >= 4)
		{
			curves.push_back(record);
		}
	}
	ASSERT_GE(curves.size(), 4u);
	auto middle = [](R_CurveRecord* curve) { return std::next(curve->m_c2il.front()->m_arr.begin(), 2); };
	// A vertex put in.
	{
		auto at = middle(curves[0]);
		auto vertex = new C2IL(**at);
		vertex->m_xcoo += 3;
		curves[0]->m_c2il.front()->m_arr.insert(at, vertex);
	}
	// A vertex taken out.
	{
		auto at = middle(curves[1]);
		delete *at;
		curves[1]->m_c2il.front()->m_arr.erase(at);
	}
	// A vertex moved.
	(*middle(curves[2]))->m_ycoo += 4;
	// A vertex moved and another put in behind it (two steps).
	{
		auto at = middle(curves[3]);
		(*at)->m_ycoo += 5;
		auto vertex = new C2IL(**at);
		vertex->m_xcoo += 6;
		curves[3]->m_c2il.front()->m_arr.insert(std::next(at), vertex);
	}

	// ---- a composite curve: its first curve the other way ----
	R_CompositeRecord* composite = nullptr;
	for (auto record : now->GetVecComposite())
	{
		if (!record->m_cuco.empty() && record->m_cuco.front()->m_arr.size() >= 2)
		{
			composite = record;
			break;
		}
	}
	ASSERT_NE(composite, nullptr);
	composite->m_cuco.front()->m_arr.front()->m_ornt = composite->m_cuco.front()->m_arr.front()->m_ornt == 1 ? 2 : 1;

	// ---- a spatial association: the scale it is drawn up to ----
	R_FeatureRecord* scaled = nullptr;
	for (auto feature : now->GetVecFeature())
	{
		if (feature != nested && feature != shorter && !feature->m_spas.empty() && !feature->m_spas.front()->m_arr.empty())
		{
			scaled = feature;
			break;
		}
	}
	ASSERT_NE(scaled, nullptr);
	scaled->m_spas.front()->m_arr.front()->m_smin = 12345;

	// ---- a feature taken out, and one put in ----
	R_FeatureRecord* gone = nullptr;
	for (auto i = now->GetVecFeature().rbegin(); i != now->GetVecFeature().rend(); ++i)
	{
		if (*i != nested && *i != shorter && *i != scaled && (*i)->m_fasc.empty())
		{
			gone = *i;
			break;
		}
	}
	ASSERT_NE(gone, nullptr);
	const int goneId = gone->m_frid.m_name.RCID;
	now->RemoveFeatureRecord(static_cast<std::int64_t>(gone->m_frid.m_name.GetName()));

	int newId = 0;
	for (auto feature : now->GetVecFeature())
	{
		newId = (std::max)(newId, feature->m_frid.m_name.RCID);
	}
	newId++;
	{
		auto feature = new R_FeatureRecord();
		feature->m_frid = scaled->m_frid;
		feature->m_frid.m_name.RCID = newId;
		feature->m_frid.m_rver = 1;
		feature->m_foid = scaled->m_foid;
		feature->m_foid.FIDN = 987654321;
		for (auto field : scaled->m_attr) { feature->m_attr.push_back(new F_ATTR(*field)); }
		for (auto field : scaled->m_spas) { feature->m_spas.push_back(new F_SPAS(*field)); }
		now->InsertFeatureRecord(static_cast<std::int64_t>(feature->m_frid.m_name.GetName()), feature);
	}

	// ---- the update ----
	const auto out = Out("made-by-hand");
	const auto made = now->MakeUpdateFile(basePath.wstring(), out.wstring());
	ASSERT_TRUE(made.made) << made.message;
	EXPECT_EQ(made.inserted, 1);
	EXPECT_EQ(made.deleted, 1);
	// Three features, a point, four curves and a composite curve.
	EXPECT_EQ(made.modified, 9);

	S101Cell read(&fc);
	ASSERT_TRUE(read.Open(out.wstring()));
	EXPECT_TRUE(read.isUpdate());
	EXPECT_EQ(read.m_dsgir.m_dsid.m_dsed, L"2.1");
	EXPECT_EQ(read.m_dsgir.m_dsid.m_dsrd.size(), 8u);
	// What changed its length is two records of one name, one after the other.
	EXPECT_EQ(CountOf(read.GetVecCurve(), &R_CurveRecord::m_crid, curves[3]->m_crid.m_name.RCID), 2);
	EXPECT_EQ(CountOf(read.GetVecCurve(), &R_CurveRecord::m_crid, curves[0]->m_crid.m_name.RCID), 1);
	EXPECT_EQ(static_cast<int>(read.GetVecCurve().size()), 5);
	EXPECT_EQ(static_cast<int>(read.GetVecFeature().size()), 5);
	EXPECT_EQ(static_cast<int>(read.GetVecPoint().size()), 1);
	EXPECT_EQ(static_cast<int>(read.GetVecComposite().size()), 1);
	EXPECT_EQ(static_cast<int>(read.GetVecSurface().size()), 0);
	for (auto record : read.GetVecCurve())
	{
		ASSERT_NE(record->m_cocc, nullptr);
		EXPECT_EQ(record->m_crid.m_ruin, 3);
	}
	ASSERT_NE(read.GetVecComposite().front()->m_ccoc, nullptr);
	EXPECT_EQ(read.GetVecComposite().front()->m_ccoc->m_ccui, 3);
	EXPECT_EQ(read.GetVecComposite().front()->m_ccoc->m_ccix, 1);
	EXPECT_EQ(read.GetVecComposite().front()->m_ccoc->m_ncco, 1);

	// ---- applied to the cell as it was ----
	auto applied = Base();
	ASSERT_TRUE(applied);
	const auto report = applied->ApplyUpdateFile(out.wstring());
	ASSERT_TRUE(report.applied) << report.message;
	EXPECT_EQ(report.skipped, 0);
	EXPECT_EQ(report.missedParts, 0);
	EXPECT_EQ(report.inserted, 1);
	EXPECT_EQ(report.deleted, 1);

	EXPECT_EQ(applied->GetFeatureRecord(static_cast<std::int64_t>(RecordName(100, goneId).GetName())), nullptr);
	ASSERT_NE(applied->GetFeatureRecord(static_cast<std::int64_t>(RecordName(100, newId).GetName())), nullptr);
	auto movedPoint = applied->GetPointRecord(static_cast<std::int64_t>(point->m_prid.m_name.GetName()));
	ASSERT_NE(movedPoint, nullptr);
	EXPECT_EQ(movedPoint->m_c2it->m_xcoo, point->m_c2it->m_xcoo);

	EXPECT_TRUE(Same(*now, *applied));
	EXPECT_TRUE(Same(*applied, *now));

	// The cell with its update in it is written and read as any other.
	const auto saved = testpaths::tempDir() / "made-by-hand" / "saved" / "101CA00P468N0712W.000";
	std::filesystem::create_directories(saved.parent_path());
	ASSERT_TRUE(applied->Save(saved.wstring()));
	S101Cell again(&fc);
	ASSERT_TRUE(again.Open(saved.wstring()));
	EXPECT_EQ(again.GetCount_FeatureTypeRecord(), applied->GetCount_FeatureTypeRecord());
}

TEST_F(S101UpdateMake, NothingIsMadeOfNoDifferenceOrOfAnotherCell)
{
	const auto out = Out("made-nothing");
	std::filesystem::remove(out);

	// The cell as it was.
	auto made = now->MakeUpdateFile(basePath.wstring(), out.wstring());
	EXPECT_FALSE(made.made);
	EXPECT_NE(made.message.find("nothing to put in an update"), std::string::npos) << made.message;
	EXPECT_FALSE(std::filesystem::exists(out));

	// A file that is not there.
	made = now->MakeUpdateFile((testpaths::tempDir() / "none.000").wstring(), out.wstring());
	EXPECT_FALSE(made.made);

	// Another cell.
	if (std::filesystem::exists(testpaths::korS101Cell()))
	{
		made = now->MakeUpdateFile(testpaths::korS101Cell().wstring(), out.wstring());
		EXPECT_FALSE(made.made);
		EXPECT_NE(made.message.find("not the same dataset"), std::string::npos) << made.message;
	}

	// A cell that has taken an update since is of another update number.
	auto later = Base();
	ASSERT_TRUE(later->ApplyUpdateFile(updatePath.wstring()).applied);
	S101Cell update(&fc);
	made = later->MakeUpdate(*now, update);
	EXPECT_FALSE(made.made);
	EXPECT_NE(made.message.find("same edition and update"), std::string::npos) << made.message;

	// An update is made of base cells.
	S101Cell real(&fc);
	ASSERT_TRUE(real.Open(updatePath.wstring()));
	S101Cell other(&fc);
	made = now->MakeUpdate(real, other);
	EXPECT_FALSE(made.made);

	EXPECT_EQ(std::filesystem::path(S101Cell::UpdateFilePath(L"C:\\cells\\101AB.000", 1)).filename(), "101AB.001");
	EXPECT_EQ(std::filesystem::path(S101Cell::UpdateFilePath(L"C:\\cells\\101AB.000", 12)).filename(), "101AB.012");
}

// The Canadian cell has no multi point: the soundings of a Korean cell.
TEST(S101UpdateMakeSoundings, TheSoundingsOfAMultiPointAreChanged)
{
	const auto basePath = testpaths::korS101Cell();
	if (!std::filesystem::exists(basePath))
	{
		GTEST_SKIP() << "the Korean test dataset is not there";
	}
	FeatureCatalogue fc;
	ASSERT_TRUE(fc.Read((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()));
	S101Cell now(&fc);
	ASSERT_TRUE(now.Open(basePath.wstring()));

	R_MultiPointRecord* soundings = nullptr;
	for (auto record : now.GetVecMultiPoint())
	{
		if (!record->m_c3il.empty() && record->m_c3il.front()->m_arr.size() >= 3)
		{
			soundings = record;
			break;
		}
	}
	if (soundings == nullptr)
	{
		GTEST_SKIP() << "the cell has no multi point of three soundings";
	}
	// The first sounding goes and the last is deeper: a stretch that changed its length.
	{
		auto& items = soundings->m_c3il.front()->m_arr;
		delete items.front();
		items.erase(items.begin());
		items.back()->m_zcoo += 7;
	}

	const auto directory = testpaths::tempDir() / "made-soundings";
	std::filesystem::create_directories(directory);
	auto out = directory / basePath.filename();
	out.replace_extension(".001");
	const auto made = now.MakeUpdateFile(basePath.wstring(), out.wstring());
	ASSERT_TRUE(made.made) << made.message;
	EXPECT_EQ(made.inserted, 0);
	EXPECT_EQ(made.deleted, 0);
	EXPECT_EQ(made.modified, 1);

	// Two records of one name, one after the other.
	S101Cell read(&fc);
	ASSERT_TRUE(read.Open(out.wstring()));
	ASSERT_EQ(read.GetVecMultiPoint().size(), 2u);
	EXPECT_EQ(read.GetVecMultiPoint()[1]->m_mrid.m_rver, read.GetVecMultiPoint()[0]->m_mrid.m_rver + 1);
	ASSERT_NE(read.GetVecMultiPoint()[0]->m_cocc, nullptr);
	ASSERT_NE(read.GetVecMultiPoint()[1]->m_cocc, nullptr);

	S101Cell applied(&fc);
	ASSERT_TRUE(applied.Open(basePath.wstring()));
	const auto report = applied.ApplyUpdateFile(out.wstring());
	ASSERT_TRUE(report.applied) << report.message;
	EXPECT_EQ(report.skipped, 0);
	EXPECT_EQ(report.missedParts, 0);

	auto changed = applied.GetMultiPointRecord(static_cast<std::int64_t>(soundings->m_mrid.m_name.GetName()));
	ASSERT_NE(changed, nullptr);
	const auto& expected = soundings->m_c3il.front()->m_arr;
	std::vector<C3IL*> got;
	for (auto field : changed->m_c3il)
	{
		got.insert(got.end(), field->m_arr.begin(), field->m_arr.end());
	}
	ASSERT_EQ(got.size(), expected.size());
	size_t at = 0;
	for (auto item : expected)
	{
		EXPECT_EQ(got[at]->m_xcoo, item->m_xcoo);
		EXPECT_EQ(got[at]->m_ycoo, item->m_ycoo);
		EXPECT_EQ(got[at]->m_zcoo, item->m_zcoo);
		at++;
	}
}
