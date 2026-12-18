// Editing the attributes of the records of an S-101 cell (S101Creator), and whether an edited
// cell is written and read back as it was.
#include <gtest/gtest.h>
#include <pugixml.hpp>
#include <filesystem>
#include <string>
#include <tuple>
#include <utility>
#include <vector>
#include "TestPaths.h"
#include "FeatureCatalogue.h"
#include "SimpleAttribute.h"
#include "ListedValue.h"
#include "S101Cell.h"
#include "S101Creator.h"
#include "R_FeatureRecord.h"
#include "R_InformationRecord.h"
#include "ATTR.h"
#include "F_ATTR.h"
#include "F_SPAS.h"
#include "SPAS.h"
#include "RecordName.h"
#include "GF_AttributeType.h"

namespace
{
	using AttributeRow = std::tuple<int, int, int, std::wstring>;   // NATC, ATIX, PAIX, ATVL

	template <class RecordT>
	std::vector<AttributeRow> RowsOf(RecordT* record)
	{
		std::vector<AttributeRow> rows;
		for (auto attr : record->GetAllAttributes())
		{
			rows.emplace_back(attr->m_natc, attr->m_atix, attr->m_paix, attr->m_atvl);
		}
		return rows;
	}

	// Every attribute but the top ones points at a complex attribute before it.
	template <class RecordT>
	void ExpectParentsAreBefore(RecordT* record)
	{
		const auto all = record->GetAllAttributes();
		for (int i = 0; i < (int)all.size(); i++)
		{
			EXPECT_GE(all[i]->m_paix, 0);
			EXPECT_LE(all[i]->m_paix, i) << "attribute " << (i + 1) << " has its parent after it";
		}
	}
}

class S101CreatorKorTds : public ::testing::Test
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

	// The first top level attribute of the cell of a value type, with the feature that has it.
	std::pair<R_FeatureRecord*, ATTR*> FirstOf(FCD::S100_CD_AttributeValueType type)
	{
		for (int i = 0; i < cell.GetFeatureCount(); i++)
		{
			auto feature = cell.GetFeatureRecordByIndex(i);
			for (auto attr : feature->GetAllAttributes())
			{
				if (attr->m_paix != 0)
				{
					continue;
				}
				auto simple = fc.GetSimpleAttribute(std::wstring(cell.m_dsgir.GetAttributeCode(attr->m_natc)));
				if (simple && simple->GetValueType() == type)
				{
					return { feature, attr };
				}
			}
		}
		return { nullptr, nullptr };
	}

	SimpleAttribute* CatalogueEntryOf(ATTR* attr)
	{
		return fc.GetSimpleAttribute(std::wstring(cell.m_dsgir.GetAttributeCode(attr->m_natc)));
	}

	std::filesystem::path cellPath;
	FeatureCatalogue fc;
	S101Cell cell{ &fc };
	S101Creator creator;
};

TEST_F(S101CreatorKorTds, AnEnumerationTakesTheLabelOrTheCode)
{
	auto [feature, attr] = FirstOf(FCD::S100_CD_AttributeValueType::enumeration);
	ASSERT_NE(attr, nullptr);
	auto& listed = CatalogueEntryOf(attr)->GetListedValuePointer();
	ASSERT_GE(listed.size(), 2u);

	ASSERT_TRUE(creator.SetAttributeValue(attr, listed.back()->GetLabelW()));
	EXPECT_EQ(attr->m_atvl, std::to_wstring(listed.back()->GetCode()));

	ASSERT_TRUE(creator.SetAttributeValue(attr, L" " + std::to_wstring(listed.front()->GetCode()) + L" "));
	EXPECT_EQ(attr->m_atvl, std::to_wstring(listed.front()->GetCode()));

	const auto before = attr->m_atvl;
	EXPECT_FALSE(creator.SetAttributeValue(attr, L"no such listed value"));
	EXPECT_FALSE(creator.SetAttributeValue(attr, L"987654"));
	EXPECT_EQ(attr->m_atvl, before);
}

TEST_F(S101CreatorKorTds, ANumberMustBeANumber)
{
	auto [feature, attr] = FirstOf(FCD::S100_CD_AttributeValueType::real);
	ASSERT_NE(attr, nullptr);

	EXPECT_TRUE(creator.SetAttributeValue(attr, L"12.5"));
	EXPECT_EQ(attr->m_atvl, L"12.5");
	EXPECT_FALSE(creator.SetAttributeValue(attr, L"twelve"));
	EXPECT_FALSE(creator.SetAttributeValue(attr, L"12.5m"));
	EXPECT_EQ(attr->m_atvl, L"12.5");

	// An empty value is the unknown one.
	EXPECT_TRUE(creator.SetAttributeValue(attr, L"  "));
	EXPECT_EQ(attr->m_atvl, L"");

	auto [other, integer] = FirstOf(FCD::S100_CD_AttributeValueType::integer);
	if (integer)
	{
		EXPECT_TRUE(creator.SetAttributeValue(integer, L"7"));
		EXPECT_FALSE(creator.SetAttributeValue(integer, L"7.5"));
		EXPECT_EQ(integer->m_atvl, L"7");
	}
}

TEST_F(S101CreatorKorTds, ABooleanIsWrittenAsOneOrZero)
{
	auto [feature, attr] = FirstOf(FCD::S100_CD_AttributeValueType::boolean);
	if (attr == nullptr)
	{
		GTEST_SKIP() << "the cell has no boolean attribute";
	}

	EXPECT_TRUE(creator.SetAttributeValue(attr, L"true"));
	EXPECT_EQ(attr->m_atvl, L"1");
	EXPECT_TRUE(creator.SetAttributeValue(attr, L"0"));
	EXPECT_EQ(attr->m_atvl, L"0");
	EXPECT_FALSE(creator.SetAttributeValue(attr, L"maybe"));
	EXPECT_EQ(attr->m_atvl, L"0");
}

TEST_F(S101CreatorKorTds, AComplexAttributeHasNoValue)
{
	auto feature = cell.GetFeatureRecordByIndex(0);
	auto complex = creator.AddComplexAttribute(feature, std::wstring(L"featureName"));
	ASSERT_NE(complex, nullptr);

	EXPECT_FALSE(creator.SetAttributeValue(complex, L"a name"));
	EXPECT_EQ(complex->m_atvl, L"");
	EXPECT_FALSE(creator.SetAttributeValue(nullptr, L"1"));
}

TEST_F(S101CreatorKorTds, RefreshBringsTheModelUpToDate)
{
	auto [feature, attr] = FirstOf(FCD::S100_CD_AttributeValueType::real);
	ASSERT_NE(attr, nullptr);
	const auto code = pugi::as_utf8(std::wstring(cell.m_dsgir.GetAttributeCode(attr->m_natc)));
	const int attributesBefore = feature->GetAttributeCount();
	const int associationsBefore = feature->GetFeatureRelationCount();

	ASSERT_TRUE(creator.SetAttributeValue(attr, L"98.75"));
	creator.Refresh(feature);

	EXPECT_EQ(feature->GetAttributeCount(), attributesBefore);
	EXPECT_EQ(feature->GetFeatureRelationCount(), associationsBefore);

	bool found = false;
	for (int i = 0; i < feature->GetAttributeCount(); i++)
	{
		auto attribute = feature->GetAttribute(i);
		if (attribute && attribute->IsSimple() && attribute->GetCode() == code && attribute->GetValue() == "98.75")
		{
			found = true;
		}
	}
	EXPECT_TRUE(found);
}

TEST_F(S101CreatorKorTds, DeletingAComplexAttributeTakesItsChildren)
{
	auto feature = cell.GetFeatureRecordByIndex(0);
	const auto before = feature->GetAllAttributes().size();

	auto first = creator.AddComplexAttribute(feature, std::wstring(L"featureName"));
	ASSERT_NE(first, nullptr);
	ASSERT_NE(creator.AddSimpleAttribute(feature, first, std::wstring(L"language"), std::wstring(L"eng")), nullptr);
	ASSERT_NE(creator.AddSimpleAttribute(feature, first, std::wstring(L"name"), std::wstring(L"First")), nullptr);

	auto second = creator.AddComplexAttribute(feature, std::wstring(L"featureName"));
	ASSERT_NE(second, nullptr);
	auto nameOfSecond = creator.AddSimpleAttribute(feature, second, std::wstring(L"name"), std::wstring(L"Second"));
	ASSERT_NE(nameOfSecond, nullptr);

	const int indexOfFirst = first->m_atix;
	ASSERT_EQ(second->m_atix, indexOfFirst + 1);
	ASSERT_EQ(feature->GetAllAttributes().size(), before + 5);

	ASSERT_TRUE(creator.DeleteAttribute(feature, first));

	EXPECT_EQ(feature->GetAllAttributes().size(), before + 2);
	EXPECT_EQ(second->m_atix, indexOfFirst);
	EXPECT_EQ(nameOfSecond->m_paix, feature->GetAttributeIndex(second));
	EXPECT_EQ(nameOfSecond->m_atvl, L"Second");
	ExpectParentsAreBefore(feature);

	// A child alone: the parent stays.
	ASSERT_TRUE(creator.DeleteAttribute(feature, nameOfSecond));
	EXPECT_EQ(feature->GetAllAttributes().size(), before + 1);
	EXPECT_NE(feature->GetAttributeIndex(second), 0);

	// An attribute of another record is not this one's to delete.
	auto other = cell.GetFeatureRecordByIndex(1);
	ASSERT_FALSE(other->GetAllAttributes().empty());
	EXPECT_FALSE(creator.DeleteAttribute(feature, other->GetAllAttributes().front()));
	EXPECT_FALSE(creator.DeleteAttribute(feature, nullptr));
	EXPECT_EQ(feature->GetAllAttributes().size(), before + 1);
}

TEST_F(S101CreatorKorTds, DeletingAnAttributeOfTheCellKeepsTheOthersInPlace)
{
	// A feature of the cell with a complex attribute that has children after other attributes.
	R_FeatureRecord* feature = nullptr;
	for (int i = 0; i < cell.GetFeatureCount() && feature == nullptr; i++)
	{
		auto candidate = cell.GetFeatureRecordByIndex(i);
		const auto all = candidate->GetAllAttributes();
		if (all.size() >= 3 && all.front()->m_paix == 0 && all.back()->m_paix > 1)
		{
			feature = candidate;
		}
	}
	if (feature == nullptr)
	{
		GTEST_SKIP() << "the cell has no feature with a complex attribute after its first attribute";
	}

	auto before = RowsOf(feature);
	const auto firstAttribute = feature->GetAllAttributes().front();
	const bool firstHasChildren = !feature->GetChildAttributes(firstAttribute).empty();
	if (firstHasChildren)
	{
		GTEST_SKIP() << "the first attribute of the feature is a complex one";
	}

	ASSERT_TRUE(creator.DeleteAttribute(feature, firstAttribute));

	const auto after = RowsOf(feature);
	ASSERT_EQ(after.size(), before.size() - 1);
	for (size_t i = 0; i < after.size(); i++)
	{
		const auto& was = before[i + 1];
		EXPECT_EQ(std::get<0>(after[i]), std::get<0>(was));
		EXPECT_EQ(std::get<3>(after[i]), std::get<3>(was));
		// every parent was after the deleted attribute, so each moved up one
		EXPECT_EQ(std::get<2>(after[i]), std::get<2>(was) == 0 ? 0 : std::get<2>(was) - 1);
	}
	ExpectParentsAreBefore(feature);
}

TEST_F(S101CreatorKorTds, InformationRecordsTakeComplexAttributes)
{
	auto information = cell.GetInformationCount() > 0
		? cell.GetInformationRecordByIndex(0)
		: creator.AddInformation(std::wstring(L"SpatialQuality"));
	ASSERT_NE(information, nullptr);
	const auto before = information->GetAllAttributes().size();

	auto parent = creator.AddComplexAttribute(information, std::wstring(L"featureName"));
	ASSERT_NE(parent, nullptr);
	EXPECT_EQ(parent->m_paix, 0);

	// The narrow overload used to drop the parent.
	auto child = creator.AddSimpleAttribute(information, parent, std::string("name"), std::string("Somewhere"));
	ASSERT_NE(child, nullptr);
	EXPECT_EQ(child->m_paix, information->GetAttributeIndex(parent));

	auto inner = creator.AddComplexAttribute(information, parent, std::wstring(L"featureName"));
	ASSERT_NE(inner, nullptr);
	EXPECT_EQ(inner->m_paix, information->GetAttributeIndex(parent));

	// A simple attribute is not a complex one.
	EXPECT_EQ(creator.AddComplexAttribute(information, std::wstring(L"name")), nullptr);

	ASSERT_TRUE(creator.DeleteAttribute(information, parent));
	EXPECT_EQ(information->GetAllAttributes().size(), before);

	creator.Refresh(information);
	ExpectParentsAreBefore(information);
}

TEST_F(S101CreatorKorTds, AnEditedCellIsWrittenAndReadBack)
{
	auto [edited, attr] = FirstOf(FCD::S100_CD_AttributeValueType::real);
	ASSERT_NE(attr, nullptr);
	ASSERT_TRUE(creator.SetAttributeValue(attr, L"43.21"));

	auto named = cell.GetFeatureRecordByIndex(cell.GetFeatureCount() - 1);
	auto name = creator.AddComplexAttribute(named, std::wstring(L"featureName"));
	ASSERT_NE(name, nullptr);
	ASSERT_NE(creator.AddSimpleAttribute(named, name, std::wstring(L"name"), std::wstring(L"Written And Read")), nullptr);

	auto [trimmed, enumeration] = FirstOf(FCD::S100_CD_AttributeValueType::enumeration);
	ASSERT_NE(enumeration, nullptr);
	ASSERT_TRUE(creator.DeleteAttribute(trimmed, enumeration));

	auto out = testpaths::tempDir() / "edited.000";
	ASSERT_TRUE(cell.SaveAsENC(out.wstring()));

	S101Cell again(&fc);
	ASSERT_TRUE(again.Read8211(out.wstring()));

	ASSERT_EQ(again.GetFeatureCount(), cell.GetFeatureCount());
	ASSERT_EQ(again.GetInformationCount(), cell.GetInformationCount());
	EXPECT_EQ(again.GetCount_PointRecord(), cell.GetCount_PointRecord());
	EXPECT_EQ(again.GetCount_MultiPointRecord(), cell.GetCount_MultiPointRecord());
	EXPECT_EQ(again.GetCount_CurveRecord(), cell.GetCount_CurveRecord());
	EXPECT_EQ(again.GetCount_CompositeCurveRecord(), cell.GetCount_CompositeCurveRecord());
	EXPECT_EQ(again.GetCount_SurfaceRecord(), cell.GetCount_SurfaceRecord());

	for (int i = 0; i < cell.GetFeatureCount(); i++)
	{
		auto written = cell.GetFeatureRecordByIndex(i);
		auto read = again.GetFeatureRecord((std::int64_t)written->GetRecordName().GetName());
		ASSERT_NE(read, nullptr) << "feature " << written->GetRCID();

		EXPECT_EQ(read->m_frid.m_nftc, written->m_frid.m_nftc);
		EXPECT_EQ(read->m_foid.AGEN, written->m_foid.AGEN);
		EXPECT_EQ(read->m_foid.FIDN, written->m_foid.FIDN);
		EXPECT_EQ(read->m_foid.FIDS, written->m_foid.FIDS);
		EXPECT_EQ(RowsOf(read), RowsOf(written)) << "feature " << written->GetRCID();

		ASSERT_EQ(read->GetSPASCount(), written->GetSPASCount());
		if (auto spas = written->GetSPAS())
		{
			ASSERT_NE(read->GetSPAS(), nullptr);
			EXPECT_EQ(read->GetSPAS()->m_name.GetName(), spas->m_name.GetName());
			EXPECT_EQ(read->GetSPAS()->m_ornt, spas->m_ornt);
		}
		EXPECT_EQ(read->GetAllFeatureAssociations().size(), written->GetAllFeatureAssociations().size());
		EXPECT_EQ(read->GetAllInformationAssociations().size(), written->GetAllInformationAssociations().size());
	}

	for (int i = 0; i < cell.GetInformationCount(); i++)
	{
		auto written = cell.GetInformationRecordByIndex(i);
		auto read = again.GetInformationRecord((std::int64_t)written->GetRecordName().GetName());
		ASSERT_NE(read, nullptr);
		EXPECT_EQ(RowsOf(read), RowsOf(written));
	}

	// What was edited is in what was read.
	auto readEdited = again.GetFeatureRecord((std::int64_t)edited->GetRecordName().GetName());
	bool found = false;
	for (auto read : readEdited->GetAllAttributes())
	{
		found = found || (read->m_natc == attr->m_natc && read->m_atvl == L"43.21");
	}
	EXPECT_TRUE(found);
}

TEST_F(S101CreatorKorTds, AnEditedCellIsWrittenAsGml)
{
	auto named = cell.GetFeatureRecordByIndex(0);
	auto name = creator.AddComplexAttribute(named, std::wstring(L"featureName"));
	ASSERT_NE(name, nullptr);
	ASSERT_NE(creator.AddSimpleAttribute(named, name, std::wstring(L"name"), std::wstring(L"Written As Gml")), nullptr);
	creator.Refresh(named);

	auto out = testpaths::tempDir() / "edited.gml";
	ASSERT_TRUE(cell.SaveAsGML(out.wstring()));

	pugi::xml_document document;
	ASSERT_TRUE(document.load_file(out.c_str()));
	ASSERT_TRUE(document.document_element());

	// The name given is somewhere in the document.
	struct Finder : pugi::xml_tree_walker
	{
		bool found = false;
		bool for_each(pugi::xml_node& node) override
		{
			if (std::string(node.value()) == "Written As Gml")
			{
				found = true;
			}
			return !found;
		}
	} finder;
	document.traverse(finder);
	EXPECT_TRUE(finder.found);
}
