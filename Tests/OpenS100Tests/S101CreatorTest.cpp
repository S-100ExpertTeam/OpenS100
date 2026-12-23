// Editing the attributes of the records of an S-101 cell (S101Creator), and whether an edited
// cell is written and read back as it was.
#include <gtest/gtest.h>
#include <pugixml.hpp>
#include <cstdlib>
#include <filesystem>
#include <iostream>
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
#include "S10XGML.h"
#include "CatalogManager.h"
#include "LayerManager.h"
#include "Scaler.h"
#include "PortrayalCatalogue.h"
#include "PCOutputSchemaManager.h"
#include "SENC_DisplayList.h"
#include "../PortrayalCatalogue/S100_Symbol.h"
#include "S100Layer.h"
#include <memory>
#include "R_FeatureRecord.h"
#include "R_InformationRecord.h"
#include "ATTR.h"
#include "F_ATTR.h"
#include "F_SPAS.h"
#include "SPAS.h"
#include "RecordName.h"
#include "GF_AttributeType.h"
#include "F_FASC.h"
#include "F_INAS.h"
#include "FeatureType.h"
#include "InformationType.h"
#include <algorithm>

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

// ---- associations ----

namespace
{
	// A pair of feature types the catalogue binds to each other, both ways, in one association.
	struct BoundPair
	{
		std::wstring from;
		std::wstring to;
		S101Creator::AssociationChoice choice;
	};
}

class S101CreatorAssociations : public S101CreatorKorTds
{
protected:
	// Two new features of types the catalogue lets be associated, with the choice from the first.
	bool MakePair(R_FeatureRecord*& from, R_FeatureRecord*& to, S101Creator::AssociationChoice& choice)
	{
		for (auto type : fc.GetFeatureTypes()->GetVecFeatureType())
		{
			for (auto binding : type->GetFeatureBindingPointer())
			{
				if (binding->GetFeatureTypeCount() == 0 || type->GetIsAbstract())
				{
					continue;
				}
				auto other = fc.GetFeatureType(binding->GetFeatureType(0));
				if (other == nullptr || other->GetIsAbstract() || other == type)
				{
					continue;
				}

				from = creator.AddFeature(type->GetCodeAsWString());
				to = creator.AddFeature(other->GetCodeAsWString());
				choice = { binding->GetAssociationW(), binding->GetRoleW() };
				return from != nullptr && to != nullptr;
			}
		}
		return false;
	}

	// A new feature and a new information record its type may be associated with.
	bool MakeInformationPair(R_FeatureRecord*& from, R_InformationRecord*& to, S101Creator::AssociationChoice& choice)
	{
		for (auto type : fc.GetFeatureTypes()->GetVecFeatureType())
		{
			for (auto binding : type->GetInformationBindingPointer())
			{
				if (binding->GetInformationTypeCount() == 0 || type->GetIsAbstract())
				{
					continue;
				}
				auto other = fc.GetInformationType(binding->GetInformationType(0));
				if (other == nullptr || other->GetIsAbstract())
				{
					continue;
				}

				from = creator.AddFeature(type->GetCodeAsWString());
				to = creator.AddInformation(other->GetCodeAsWString());
				choice = { binding->GetAssociationW(), binding->GetRoleW() };
				return from != nullptr && to != nullptr;
			}
		}
		return false;
	}
};

// --- a layer of another product ------------------------------------------------------------------

// The creator takes any feature catalogue. A layer made with the catalogue of a GML product is
// written with the names of that product, and the GML reader reads it back.
TEST(S101CreatorOtherProducts, ALayerOfAGmlProductIsWrittenAndReadBack)
{
	FeatureCatalogue fc;
	ASSERT_TRUE(fc.Read((testpaths::repoRoot() / "ProgramData" / "FC" / "S-124_FC.xml").string()));

	S101Creator creator;
	std::unique_ptr<S100Layer> layer(creator.CreateLayer(std::wstring(L"124XX00NEW.gml"), &fc, nullptr));
	ASSERT_NE(layer, nullptr);
	auto* cell = static_cast<S101Cell*>(layer->GetSpatialObject());

	auto part = creator.AddFeature(std::wstring(L"NavwarnPart"));
	ASSERT_NE(part, nullptr);
	ASSERT_TRUE(creator.SetPointGeometry(part, S101Creator::Position{ 129.5, 35.25 }));
	auto area = creator.AddFeature(std::wstring(L"NavwarnPart"));
	ASSERT_NE(area, nullptr);
	ASSERT_TRUE(creator.SetSurfaceGeometry(area, { { 129.0, 35.0 }, { 129.2, 35.0 }, { 129.2, 35.2 }, { 129.0, 35.2 } }, {}));

	const auto out = testpaths::tempDir() / "124XX00NEW.gml";
	ASSERT_TRUE(cell->Save(out.wstring()));

	pugi::xml_document document;
	ASSERT_TRUE(document.load_file(out.c_str()));
	EXPECT_STREQ(document.document_element().name(), "S124:Dataset");
	EXPECT_STREQ(document.document_element().attribute("xmlns:S124").value(), "http://www.iho.int/S124/2.0");
	// Every element has a name with a prefix that is declared, or none.
	EXPECT_TRUE(document.document_element().child("S100:DatasetIdentificationInformation"));
	for (auto child : document.document_element().children())
	{
		EXPECT_NE(child.name()[0], ':') << child.name();
	}

	S10XGML read;
	read.SetFC(&fc);
	ASSERT_TRUE(read.Open(out.wstring()));
	ASSERT_EQ(read.GetFeatureCount(), 2);
	for (int index = 0; index < 2; ++index)
	{
		auto* feature = read.GetFeatureTypeByIndex(index);
		ASSERT_NE(feature, nullptr);
		EXPECT_EQ(feature->GetCode(), "NavwarnPart");
		EXPECT_NE(read.GetGeometry(feature->GetGeometryID()), nullptr) << index;
	}
}

// Every product there are catalogues for: a layer with one feature of every type in every
// primitive it can be given gets its portrayal built without the process ending. A feature made
// by hand has no attributes yet, which is what the rules meet in the editor.
TEST(S101CreatorOtherProducts, ANewFeatureOfAnyTypeOfAnyProductIsPortrayed)
{
	// The catalogues of this repository, or those of an application: OPENS100_TEST_FC_DIR and
	// OPENS100_TEST_PC_DIR name its folders (S-124_FC.xml, S124_Portrayal/).
	auto fcDirectory = testpaths::repoRoot() / "ProgramData" / "FC";
	auto pcDirectory = testpaths::repoRoot() / "ProgramData" / "PC";
#pragma warning(push)
#pragma warning(disable : 4996)
	const char* fcOf = std::getenv("OPENS100_TEST_FC_DIR");
	const char* pcOf = std::getenv("OPENS100_TEST_PC_DIR");
#pragma warning(pop)
	if (fcOf && pcOf)
	{
		fcDirectory = fcOf;
		pcDirectory = pcOf;
	}
	int products = 0;
	for (const auto& entry : std::filesystem::directory_iterator(fcDirectory))
	{
		// S-124_FC.xml -> S124_Portrayal
		const auto stem = entry.path().stem().string();
		if (stem.rfind("S-", 0) != 0 || stem.find("_FC") == std::string::npos)
		{
			continue;
		}
		const auto number = stem.substr(2, stem.find('_') - 2);
		const auto pcFile = pcDirectory / ("S" + number + "_Portrayal") / "portrayal_catalogue.xml";
		if (number == "102" || number == "104" || number == "111" || !std::filesystem::exists(pcFile))
		{
			continue;
		}
		SCOPED_TRACE("S-" + number);

		CatalogManager catalogues;
		auto* fc = catalogues.addFC(entry.path().string());
		auto* pc = catalogues.addPC(pcFile.string());
		if (fc == nullptr || pc == nullptr || pc->GetMainRuleFile() == nullptr)
		{
			continue;
		}

		S101Creator creator;
		const std::string name = number + "XX00NEW.gml";
		auto* layer = creator.CreateLayer(std::wstring(name.begin(), name.end()), fc, pc);
		ASSERT_NE(layer, nullptr);

		int made = 0;
		double lon = 100.0;
		for (auto* type : fc->GetFeatureTypes()->GetVecFeatureType())
		{
			for (int primitive = 0; primitive < 3; primitive++)
			{
				auto* feature = creator.AddFeature(type->GetCodeAsWString());
				if (feature == nullptr)
				{
					break;
				}
				lon += 0.01;
				bool set = false;
				if (primitive == 0)
				{
					set = creator.SetPointGeometry(feature, { lon, 30.0 });
				}
				else if (primitive == 1)
				{
					set = creator.SetCurveGeometry(feature, { { lon, 30.0 }, { lon + 0.005, 30.01 } });
				}
				else
				{
					set = creator.SetSurfaceGeometry(feature, { { lon, 30.0 }, { lon + 0.005, 30.0 }, { lon + 0.005, 30.01 }, { lon, 30.01 } }, {});
				}
				if (set)
				{
					creator.Refresh(feature);
					made++;
				}
			}
		}

		Scaler scaler;
		LayerManager layers(&scaler, &catalogues);
		ASSERT_GE(layers.AddLayer(layer), 0);
		EXPECT_NO_THROW(layers.BuildPortrayalCatalogue(layer)) << made << " features";
		std::cout << "S-" << number << ": " << made << " features" << std::endl;
		products++;
	}
	EXPECT_GT(products, 5);
}

// A symbol of the portrayal output that names how it is placed in an area or along a line is
// read; reading it used to end the process (the placement was taken before it was made).
TEST(PortrayalOutputSymbol, ASymbolWithAPlacementIsRead)
{
	pugi::xml_document document;
	ASSERT_TRUE(document.load_string(
		"<symbol reference=\"NAVWARN\"><areaPlacement placementMode=\"VisibleParts\"/></symbol>"));
	auto area = document.child("symbol");
	S100_Symbol inArea;
	EXPECT_NO_THROW(inArea.GetContents(area));
	EXPECT_TRUE(inArea.GetAreaPlacement().has_value());
	EXPECT_FALSE(inArea.GetLinePlacement().has_value());

	ASSERT_TRUE(document.load_string(
		"<symbol reference=\"NAVWARN\"><linePlacement placementMode=\"Relative\"><offset>0.5</offset></linePlacement></symbol>"));
	auto line = document.child("symbol");
	S100_Symbol alongLine;
	EXPECT_NO_THROW(alongLine.GetContents(line));
	EXPECT_TRUE(alongLine.GetLinePlacement().has_value());
}

// The rules of S-124 are XSLT. A layer made here is in the record model: it writes the input of
// the rules itself, and a feature put into it gets its drawing instructions at once.
TEST(S101CreatorOtherProducts, ALayerOfAProductWithXsltRulesIsPortrayed)
{
	CatalogManager catalogues;
	auto* fc = catalogues.addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-124_FC.xml").string());
	auto* pc = catalogues.addPC((testpaths::repoRoot() / "ProgramData" / "PC" / "S124_Portrayal" / "portrayal_catalogue.xml").string());
	ASSERT_NE(fc, nullptr);
	ASSERT_NE(pc, nullptr);
	ASSERT_EQ(pc->GetRuleFileFormat(), Portrayal::FileFormat::XSLT);

	S101Creator creator;
	auto* layer = creator.CreateLayer(std::wstring(L"124XX00NEW.gml"), fc, pc);
	ASSERT_NE(layer, nullptr);
	auto part = creator.AddFeature(std::wstring(L"NavwarnPart"));
	ASSERT_NE(part, nullptr);
	ASSERT_TRUE(creator.SetSurfaceGeometry(part, { { 129.0, 35.0 }, { 129.2, 35.0 }, { 129.2, 35.2 }, { 129.0, 35.2 } }, {}));
	creator.Refresh(part);
	// Every feature type of the product that takes a surface, drawn by its own rule.
	auto affected = creator.AddFeature(std::wstring(L"NavwarnAreaAffected"));
	ASSERT_NE(affected, nullptr);
	ASSERT_TRUE(creator.SetSurfaceGeometry(affected, { { 129.3, 35.0 }, { 129.5, 35.0 }, { 129.5, 35.2 }, { 129.3, 35.2 } }, {}));
	creator.Refresh(affected);

	Scaler scaler;
	LayerManager layers(&scaler, &catalogues);
	ASSERT_GE(layers.AddLayer(layer), 0);

	// The input names the feature by its code, with its primitive.
	auto* cell = static_cast<S101Cell*>(layer->GetSpatialObject());
	const auto input = testpaths::tempDir() / "124_input.xml";
	ASSERT_TRUE(cell->SaveToInputXML(input.string()));
	pugi::xml_document document;
	ASSERT_TRUE(document.load_file(input.c_str()));
	const auto written = document.child("Dataset").child("Features").child("NavwarnPart");
	ASSERT_TRUE(written);
	EXPECT_STREQ(written.attribute("primitive").value(), "Surface");

	layers.BuildPortrayalCatalogue(layer);
	ASSERT_NE(cell->pcManager, nullptr);
	ASSERT_NE(cell->pcManager->displayListSENC, nullptr);
	EXPECT_FALSE(cell->pcManager->displayListSENC->displayInstructions.empty());
}

TEST_F(S101CreatorAssociations, AFeatureAssociationIsOneTheCatalogueBinds)
{
	R_FeatureRecord* from = nullptr;
	R_FeatureRecord* to = nullptr;
	S101Creator::AssociationChoice choice;
	ASSERT_TRUE(MakePair(from, to, choice));

	const auto choices = creator.GetAssociationChoices(from, to);
	ASSERT_NE(std::find(choices.begin(), choices.end(), choice), choices.end());

	// Not one of the catalogue: nothing is added.
	EXPECT_EQ(creator.AddFeatureAssociation(from, to, { L"NoSuchAssociation", choice.role }), nullptr);
	EXPECT_EQ(creator.AddFeatureAssociation(from, to, { choice.association, L"noSuchRole" }), nullptr);
	EXPECT_EQ(creator.AddFeatureAssociation(from, from, choice), nullptr);
	EXPECT_EQ(creator.AddFeatureAssociation(from, nullptr, choice), nullptr);
	EXPECT_TRUE(from->m_fasc.empty());

	auto fasc = creator.AddFeatureAssociation(from, to, choice);
	ASSERT_NE(fasc, nullptr);
	EXPECT_EQ(fasc->m_name.GetName(), to->GetRecordName().GetName());
	EXPECT_EQ(std::wstring(cell.m_dsgir.GetFeatureAssociationCode(fasc->m_nfac)), choice.association);
	EXPECT_EQ(std::wstring(cell.m_dsgir.GetAssociationRoleCode(fasc->m_narc)), choice.role);
	EXPECT_EQ(creator.FindFeatureAssociation(from, to, choice), fasc);

	// The same association to the same record a second time is not a choice any more.
	EXPECT_EQ(creator.AddFeatureAssociation(from, to, choice), nullptr);
	EXPECT_EQ(from->m_fasc.size(), 1u);

	// The model follows after Refresh, and is not doubled by a second one.
	creator.Refresh(from);
	creator.Refresh(from);
	ASSERT_EQ(from->GetFeatureRelationCount(), 1);
	EXPECT_EQ(from->GetAssociatedFeatureID(0), to->GetID());

	ASSERT_TRUE(creator.DeleteFeatureAssociation(from, fasc));
	EXPECT_TRUE(from->m_fasc.empty());
	EXPECT_FALSE(creator.DeleteFeatureAssociation(from, fasc));
	creator.Refresh(from);
	EXPECT_EQ(from->GetFeatureRelationCount(), 0);
}

TEST_F(S101CreatorAssociations, TheOtherEndHasItsOwnRole)
{
	R_FeatureRecord* from = nullptr;
	R_FeatureRecord* to = nullptr;
	S101Creator::AssociationChoice choice;
	ASSERT_TRUE(MakePair(from, to, choice));

	S101Creator::AssociationChoice back;
	if (!creator.GetReturnChoice(from, to, choice, back))
	{
		GTEST_SKIP() << "the catalogue binds this pair one way only";
	}
	EXPECT_EQ(back.association, choice.association);

	ASSERT_NE(creator.AddFeatureAssociation(from, to, choice), nullptr);
	auto returned = creator.AddFeatureAssociation(to, from, back);
	ASSERT_NE(returned, nullptr);
	EXPECT_EQ(returned->m_name.GetName(), from->GetRecordName().GetName());
}

TEST_F(S101CreatorAssociations, DeletingAFeatureTakesTheAssociationsToIt)
{
	R_FeatureRecord* from = nullptr;
	R_FeatureRecord* to = nullptr;
	S101Creator::AssociationChoice choice;
	ASSERT_TRUE(MakePair(from, to, choice));
	ASSERT_NE(creator.AddFeatureAssociation(from, to, choice), nullptr);
	creator.Refresh(from);
	ASSERT_EQ(from->GetFeatureRelationCount(), 1);

	ASSERT_TRUE(creator.DeleteFeature(to->GetRCID()));
	EXPECT_TRUE(from->m_fasc.empty());
	EXPECT_EQ(from->GetFeatureRelationCount(), 0);
}

TEST_F(S101CreatorAssociations, AnInformationAssociationIsOneTheCatalogueBinds)
{
	R_FeatureRecord* from = nullptr;
	R_InformationRecord* to = nullptr;
	S101Creator::AssociationChoice choice;
	ASSERT_TRUE(MakeInformationPair(from, to, choice));

	EXPECT_EQ(creator.AddInformationAssociation(from, to, { L"NoSuchAssociation", choice.role }), nullptr);
	EXPECT_TRUE(from->m_inas.empty());

	auto inas = creator.AddInformationAssociation(from, to, choice);
	ASSERT_NE(inas, nullptr);
	EXPECT_EQ(inas->m_name.GetName(), to->GetRecordName().GetName());
	EXPECT_EQ(std::wstring(cell.m_dsgir.GetInformationAssociationCode(inas->m_niac)), choice.association);
	EXPECT_EQ(creator.FindInformationAssociation(from, to, choice), inas);
	EXPECT_EQ(creator.AddInformationAssociation(from, to, choice), nullptr);

	creator.Refresh(from);
	ASSERT_EQ(from->GetInformationRelationCount(), 1);
	EXPECT_EQ(from->GetAssociatedInformationID(0), to->GetID());

	ASSERT_TRUE(creator.DeleteInformationAssociation(from, inas));
	creator.Refresh(from);
	EXPECT_EQ(from->GetInformationRelationCount(), 0);
}

TEST_F(S101CreatorAssociations, DeletingAnInformationRecordTakesTheAssociationsToIt)
{
	R_FeatureRecord* from = nullptr;
	R_InformationRecord* to = nullptr;
	S101Creator::AssociationChoice choice;
	ASSERT_TRUE(MakeInformationPair(from, to, choice));
	ASSERT_NE(creator.AddInformationAssociation(from, to, choice), nullptr);
	creator.Refresh(from);

	const int informationBefore = cell.GetInformationCount();
	const int rcid = to->GetRCID();
	ASSERT_TRUE(creator.DeleteInformation(rcid));

	EXPECT_EQ(cell.GetInformationCount(), informationBefore - 1);
	EXPECT_TRUE(from->m_inas.empty());
	EXPECT_EQ(from->GetInformationRelationCount(), 0);
	EXPECT_FALSE(creator.DeleteInformation(rcid));
}

TEST_F(S101CreatorAssociations, AssociationsAreWrittenAndReadBack)
{
	R_FeatureRecord* from = nullptr;
	R_FeatureRecord* to = nullptr;
	S101Creator::AssociationChoice choice;
	ASSERT_TRUE(MakePair(from, to, choice));
	ASSERT_NE(creator.AddFeatureAssociation(from, to, choice), nullptr);

	R_FeatureRecord* described = nullptr;
	R_InformationRecord* information = nullptr;
	S101Creator::AssociationChoice informationChoice;
	ASSERT_TRUE(MakeInformationPair(described, information, informationChoice));
	ASSERT_NE(creator.AddInformationAssociation(described, information, informationChoice), nullptr);

	auto out = testpaths::tempDir() / "associated.000";
	ASSERT_TRUE(cell.SaveAsENC(out.wstring()));

	S101Cell again(&fc);
	ASSERT_TRUE(again.Read8211(out.wstring()));
	S101Creator reader(&fc, &again);

	auto readFrom = again.GetFeatureRecord((std::int64_t)from->GetRecordName().GetName());
	auto readTo = again.GetFeatureRecord((std::int64_t)to->GetRecordName().GetName());
	ASSERT_NE(readFrom, nullptr);
	ASSERT_NE(readTo, nullptr);
	EXPECT_NE(reader.FindFeatureAssociation(readFrom, readTo, choice), nullptr);

	auto readDescribed = again.GetFeatureRecord((std::int64_t)described->GetRecordName().GetName());
	auto readInformation = again.GetInformationRecord((std::int64_t)information->GetRecordName().GetName());
	ASSERT_NE(readDescribed, nullptr);
	ASSERT_NE(readInformation, nullptr);
	EXPECT_NE(reader.FindInformationAssociation(readDescribed, readInformation, informationChoice), nullptr);
}
