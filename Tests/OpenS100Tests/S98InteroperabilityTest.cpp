// The interoperability catalogue (S-100 Part 16, S-98): reading the editions of its file, and
// what a level of it does to the display list of a dataset.
#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "TestPaths.h"
#include "DrawingOrder.h"
#include "DrawingSet.h"
#include "FeatureCatalogue.h"
#include "GISLibrary.h"
#include "IC_InteroperabilityCatalogue.h"
#include "LayerManager.h"
#include "PCOutputSchemaManager.h"
#include "S100Layer.h"
#include "S101Cell.h"
#include "S98Interoperability.h"
#include "SENC_DisplayList.h"
#include "SENC_Instruction.h"
#include "../GeoMetryLibrary/Scaler.h"
#include "../PortrayalCatalogue/PortrayalCatalogue.h"

namespace
{
	// As the schema of S-100 5.0.0 has it: cat: header with gco:CharacterString, classes with
	// S100_ in front, identifier elements, order and drawingPriority.
	const char* const edition5 = R"(<?xml version="1.0" encoding="UTF-8"?>
<S100IC:S100_IC_InteroperabilityCatalogue xmlns:S100IC="http://www.iho.int/S100/IC/5.0"
	xmlns:gco="http://standards.iso.org/iso/19115/-3/gco/1.0" xmlns:cat="http://standards.iso.org/iso/19115/-3/cat/1.0">
	<cat:name><gco:CharacterString>IOPC-TEST</gco:CharacterString></cat:name>
	<cat:scope><gco:CharacterString>interoperability</gco:CharacterString></cat:scope>
	<cat:versionNumber><gco:CharacterString>2</gco:CharacterString></cat:versionNumber>
	<cat:versionDate></cat:versionDate>
	<cat:language><gco:CharacterString>eng</gco:CharacterString></cat:language>
	<description>A catalogue for the tests</description>
	<comment>hypothetical</comment>
	<requirementType>IHO</requirementType>
	<productCovered>S-101</productCovered>
	<productCovered>S-111</productCovered>
	<displayPlanes>
		<S100_IC_DisplayPlane>
			<identifier>1</identifier>
			<name>DP1 : land on top</name>
			<order>95</order>
			<description>land over everything</description>
			<features>
				<S100_IC_Feature>
					<identifier>urn:test:land</identifier>
					<featureCode>LandArea</featureCode>
					<product>S-101</product>
					<drawingPriority>1</drawingPriority>
					<viewingGroup>12010</viewingGroup>
				</S100_IC_Feature>
				<S100_IC_Feature>
					<identifier>urn:test:current</identifier>
					<featureCode>SurfaceCurrent</featureCode>
					<product>S-111</product>
					<drawingPriority>2</drawingPriority>
					<viewingGroup>33060</viewingGroup>
				</S100_IC_Feature>
			</features>
			<drawingInstructions></drawingInstructions>
		</S100_IC_DisplayPlane>
		<S100_IC_DisplayPlane>
			<identifier>2</identifier>
			<name>DP2</name>
			<order>3</order>
			<features>
				<S100_IC_Feature>
					<identifier>urn:test:land:again</identifier>
					<featureCode>LandArea</featureCode>
					<product>S-101</product>
					<drawingPriority>1</drawingPriority>
					<viewingGroup>12010</viewingGroup>
				</S100_IC_Feature>
			</features>
		</S100_IC_DisplayPlane>
	</displayPlanes>
	<predefinedProductCombinations>
		<S100_IC_PredefinedCombination>
			<identifier>urn:test:pdc:1</identifier>
			<name>ChartAlone</name>
			<description>the chart with no depth areas</description>
			<useConditions>all conditions</useConditions>
			<interoperabilityLevel>2</interoperabilityLevel>
			<includedProduct>S-101</includedProduct>
			<suppressedFeatureLayers>
				<S100_IC_SuppressedFeatureLayer>
					<identifier>urn:test:sfl:1</identifier>
					<featureCode>DepthArea</featureCode>
					<product>S-101</product>
					<featureRef>urn:test:land</featureRef>
				</S100_IC_SuppressedFeatureLayer>
			</suppressedFeatureLayers>
		</S100_IC_PredefinedCombination>
		<S100_IC_PredefinedCombination>
			<identifier>urn:test:pdc:2</identifier>
			<name>ChartAndCurrents</name>
			<interoperabilityLevel>2</interoperabilityLevel>
			<includedProduct>S-101</includedProduct>
			<includedProduct>S-111</includedProduct>
			<suppressedFeatureLayers>
				<S100_IC_SuppressedFeatureLayer>
					<identifier>urn:test:sfl:2</identifier>
					<featureCode>LandArea</featureCode>
					<product>S-101</product>
					<featureRef>urn:test:current</featureRef>
				</S100_IC_SuppressedFeatureLayer>
			</suppressedFeatureLayers>
		</S100_IC_PredefinedCombination>
	</predefinedProductCombinations>
	<hybridizationRules>
		<S100_IC_SimpleRule><ruleIdentifier>simpleRuleX</ruleIdentifier></S100_IC_SimpleRule>
		<S100_IC_ThematicRule><ruleIdentifier>thematicRuleA</ruleIdentifier></S100_IC_ThematicRule>
		<S100_IC_CompleteRule><ruleIdentifier>completeRule1</ruleIdentifier></S100_IC_CompleteRule>
	</hybridizationRules>
	<hybridPC><S100_IC_HybridPC>HYBRIDPC.XML</S100_IC_HybridPC></hybridPC>
	<hybridFC><S100_IC_HybridFC>HYBRIDFC.XML</S100_IC_HybridFC></hybridFC>
</S100IC:S100_IC_InteroperabilityCatalogue>
)";

	// As the sample of 2016 has it: plain header, id attributes, displayPriority and drawOrder.
	const char* const edition2016 = R"(<?xml version="1.0" encoding="UTF-8"?>
<S100IC:S100_IC_InteroperabilityCatalogue xmlns:S100IC="http://www.iho.int/S100/IC">
	<name>ICAP</name>
	<scope>interoperability</scope>
	<versionNumber>1</versionNumber>
	<versionDate>2021-01-28</versionDate>
	<language>eng</language>
	<description>IC - Appraisal and planning</description>
	<requirementType>IHO</requirementType>
	<productCovered>S-101</productCovered>
	<displayPlanes>
		<S100_IC_DisplayPlane>
			<identifier>1</identifier>
			<name>DP1</name>
			<displayPriority>7</displayPriority>
			<features>
				<S100_IC_Feature id="urn:mrn:iho:s101:1.0:RESARE_1">
					<featureCode>DepthArea</featureCode>
					<product>S-101</product>
					<drawOrder>4</drawOrder>
					<viewingGroup>13030</viewingGroup>
					<significant>false</significant>
				</S100_IC_Feature>
			</features>
		</S100_IC_DisplayPlane>
	</displayPlanes>
	<predefinedProductCombinations>
		<S100_IC_PredefinedCombination id="urn:mrn:iho:iop:0.1:pdc:1">
			<name>ENCandCurrents</name>
			<interoperabilityLevel>2</interoperabilityLevel>
			<includedProduct>S-101</includedProduct>
			<includedProduct>S-111</includedProduct>
			<suppressedFeatureLayers>
				<S100_IC_SuppressedFeatureLayer id="urn:mrn:iho:iop:0.1:sfl:1">
					<featureCode>Tideway</featureCode>
					<product>S-101</product>
					<featureRef>urn:mrn:iho:s111:1.0:CURENT</featureRef>
				</S100_IC_SuppressedFeatureLayer>
			</suppressedFeatureLayers>
		</S100_IC_PredefinedCombination>
	</predefinedProductCombinations>
</S100IC:S100_IC_InteroperabilityCatalogue>
)";

	// The class names with no S100_ in front.
	const char* const editionPlain = R"(<?xml version="1.0" encoding="UTF-8"?>
<S100IC:IC_InteroperabilityCatalogue xmlns:S100IC="http://www.iho.int/S100/IC/5.2" xmlns:cat="c" xmlns:gco="g">
	<cat:name><gco:CharacterString>PLAIN</gco:CharacterString></cat:name>
	<interoperabilityLevel>1</interoperabilityLevel>
	<displayPlanes>
		<IC_DisplayPlane>
			<identifier>P</identifier>
			<order>12</order>
			<features>
				<IC_Feature><identifier>F</identifier><featureCode>Coastline</featureCode><product>S-101</product></IC_Feature>
			</features>
		</IC_DisplayPlane>
	</displayPlanes>
	<hybridFC>PLAINFC.XML</hybridFC>
</S100IC:IC_InteroperabilityCatalogue>
)";

	std::filesystem::path Written(const char* name, const char* text)
	{
		const auto directory = testpaths::tempDir() / "s98";
		std::filesystem::create_directories(directory);
		const auto path = directory / name;
		std::ofstream(path, std::ios::binary) << text;
		return path;
	}

	// The Korean cell with its display list, in a layer of its own.
	struct PortrayedCell
	{
		FeatureCatalogue fc;
		PortrayalCatalogue pc;
		std::unique_ptr<S100Layer> layer;
		S101Cell* cell = nullptr;

		bool Open()
		{
			const auto root = testpaths::repoRoot();
			if (!fc.Read((root / "ProgramData" / "FC" / "S-101_FC.xml").string()))
			{
				return false;
			}
			if (!pc.Open((root / "ProgramData" / "PC" / "S101_Portrayal" / "portrayal_catalogue.xml").string()))
			{
				return false;
			}
			layer = std::make_unique<S100Layer>(&fc, &pc);
			cell = new S101Cell(&fc);   // the layer owns its dataset
			layer->m_spatialObject = cell;
			cell->SetLayer(layer.get());
			layer->SetProductNumber(101);
			if (!cell->Open(testpaths::korS101Cell().wstring()))
			{
				return false;
			}
			layer->BuildPortrayalCatalogue();
			return cell->pcManager && cell->pcManager->displayListSENC;
		}

		SENC_DisplayList& List() { return *cell->pcManager->displayListSENC; }
	};

	struct Snapshot
	{
		std::vector<SENC_Instruction*> order;
		std::vector<int> priority;
		std::vector<std::vector<int>> viewingGroup;

		explicit Snapshot(SENC_DisplayList& list)
		{
			for (auto& [key, instruction] : list.displayInstructions)
			{
				order.push_back(instruction);
				priority.push_back(instruction->drawingPriority);
				viewingGroup.push_back(instruction->viewingGroup);
			}
		}

		bool operator==(const Snapshot&) const = default;
	};

	int Count(SENC_DisplayList& list, const std::wstring& code)
	{
		int count = 0;
		for (auto& [key, instruction] : list.displayInstructions)
		{
			count += instruction->code == code ? 1 : 0;
		}
		return count;
	}

	// Every instruction is under the key of its own priority and kind.
	bool InOrder(SENC_DisplayList& list)
	{
		for (auto& [key, instruction] : list.displayInstructions)
		{
			if (key != list.GetKey(instruction->drawingPriority, instruction->type))
			{
				return false;
			}
		}
		return true;
	}

	// The feature types the view of the whole cell is drawn with.
	std::set<std::wstring> Drawn(PortrayedCell& portrayed, std::set<int>* at = nullptr, const std::wstring& code = L"")
	{
		Scaler scaler;
		scaler.SetScreen(0, 0, 1600, 1000);
		scaler.SetMap(portrayed.layer->m_mbr);

		DrawingSet set;
		std::set<int> priorities;
		s100::render::CollectInstructions(portrayed.List(), 1, scaler, nullptr, set, priorities);

		std::set<std::wstring> codes;
		for (const int priority : priorities)
		{
			for (auto list : { set.GetAreaList(priority), set.GetLineList(priority), set.GetPointList(priority), set.GetTextList(priority) })
			{
				for (SENC_Instruction* instruction : *list)
				{
					codes.insert(instruction->code);
					if (at && instruction->code == code)
					{
						at->insert(priority);
					}
				}
			}
		}
		return codes;
	}
	// The two feature types the display list has the most instructions of: the tests move the
	// first ("land") and suppress the second ("depth"), whatever the cell holds.
	struct TwoTypes
	{
		std::wstring land;
		std::wstring depth;
		std::filesystem::path catalogue;
	};

	std::string Replaced(std::string text, const std::string& from, const std::string& to)
	{
		for (size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size()))
		{
			text.replace(at, from.size(), to);
		}
		return text;
	}

	TwoTypes MostDrawn(SENC_DisplayList& list)
	{
		std::map<std::wstring, int> counts;
		for (auto& [key, instruction] : list.displayInstructions)
		{
			if (!instruction->code.empty() && instruction->type >= 1 && instruction->type <= 3)
			{
				counts[instruction->code]++;
			}
		}
		TwoTypes types;
		int first = 0;
		int second = 0;
		for (auto& [code, count] : counts)
		{
			if (count > first)
			{
				types.depth = types.land;
				second = first;
				types.land = code;
				first = count;
			}
			else if (count > second)
			{
				types.depth = code;
				second = count;
			}
		}
		// The catalogue of the tests, with these two in the place of its land and depth.
		std::string text = Replaced(edition5, "LandArea", pugi::as_utf8(types.land));
		text = Replaced(text, "DepthArea", pugi::as_utf8(types.depth));
		types.catalogue = Written("edition5-cell.xml", text.c_str());
		return types;
	}
}

TEST(S98Catalogue, ReadsTheEditionOfS100Five)
{
	S100::IC_InteroperabilityCatalogue catalogue;
	ASSERT_TRUE(catalogue.Open(Written("edition5.xml", edition5).wstring()));

	EXPECT_EQ(catalogue.Name, "IOPC-TEST");
	ASSERT_TRUE(catalogue.Scope);
	EXPECT_EQ(*catalogue.Scope, "interoperability");
	EXPECT_EQ(catalogue.VersionNumber, "2");
	EXPECT_EQ(catalogue.Description, "A catalogue for the tests");
	EXPECT_EQ(catalogue.RequirementType, S100::requirementType::IHO);
	ASSERT_EQ(catalogue.ProductCovered.size(), 2u);
	EXPECT_EQ(catalogue.ProductCovered[1], "S-111");

	ASSERT_EQ(catalogue.DisplayPlanes.size(), 2u);
	const auto& plane = catalogue.DisplayPlanes[0];
	EXPECT_EQ(plane.Identifier, "1");
	EXPECT_EQ(plane.Name, "DP1 : land on top");
	EXPECT_EQ(plane.Order, 95);
	ASSERT_EQ(plane.Features.size(), 2u);
	EXPECT_EQ(plane.Features[0].Identifier, "urn:test:land");
	EXPECT_EQ(plane.Features[0].FeatureCode, "LandArea");
	EXPECT_EQ(plane.Features[0].Product, "S-101");
	EXPECT_EQ(plane.Features[0].DrawingPriority, 1);
	EXPECT_EQ(plane.Features[0].ViewingGroup, 12010);
	EXPECT_EQ(plane.Features[1].Product, "S-111");

	ASSERT_EQ(catalogue.PredefinedProductCombinations.size(), 2u);
	const auto& combination = catalogue.PredefinedProductCombinations[1];
	EXPECT_EQ(combination.Identifier, "urn:test:pdc:2");
	EXPECT_EQ(combination.Name, "ChartAndCurrents");
	ASSERT_TRUE(combination.InteroperabilityLevel);
	EXPECT_EQ(*combination.InteroperabilityLevel, 2);
	ASSERT_EQ(combination.IncludedProduct.size(), 2u);
	ASSERT_EQ(combination.SuppressedFeatureLayers.size(), 1u);
	EXPECT_EQ(combination.SuppressedFeatureLayers[0].FeatureCode, "LandArea");
	EXPECT_EQ(combination.SuppressedFeatureLayers[0].Product, "S-101");
	ASSERT_EQ(combination.SuppressedFeatureLayers[0].FeatureRef.size(), 1u);
	EXPECT_EQ(combination.SuppressedFeatureLayers[0].FeatureRef[0].Value, "urn:test:current");

	// The rules keep which class they were written as.
	ASSERT_EQ(catalogue.HybridizationRules.size(), 3u);
	EXPECT_EQ(catalogue.HybridizationRules[0].RuleKind, S100::IC_HybridFeatureCreationRule::Kind::simple);
	EXPECT_EQ(catalogue.HybridizationRules[1].RuleKind, S100::IC_HybridFeatureCreationRule::Kind::thematic);
	EXPECT_EQ(catalogue.HybridizationRules[2].RuleKind, S100::IC_HybridFeatureCreationRule::Kind::complete);
	EXPECT_EQ(catalogue.HybridizationRules[2].RuleIdentifier, "completeRule1");

	// The hybrid catalogues are read from their own nodes.
	ASSERT_EQ(catalogue.HybridFC.size(), 1u);
	EXPECT_EQ(catalogue.HybridFC[0], "HYBRIDFC.XML");
	ASSERT_EQ(catalogue.HybridPC.size(), 1u);
	EXPECT_EQ(catalogue.HybridPC[0], "HYBRIDPC.XML");
}

TEST(S98Catalogue, ReadsTheEditionOfTheFirstSample)
{
	S100::IC_InteroperabilityCatalogue catalogue;
	ASSERT_TRUE(catalogue.Open(Written("edition2016.xml", edition2016).wstring()));

	EXPECT_EQ(catalogue.Name, "ICAP");
	EXPECT_EQ(catalogue.VersionNumber, "1");
	ASSERT_EQ(catalogue.DisplayPlanes.size(), 1u);
	EXPECT_EQ(catalogue.DisplayPlanes[0].Order, 7);
	ASSERT_EQ(catalogue.DisplayPlanes[0].Features.size(), 1u);
	EXPECT_EQ(catalogue.DisplayPlanes[0].Features[0].Identifier, "urn:mrn:iho:s101:1.0:RESARE_1");
	EXPECT_EQ(catalogue.DisplayPlanes[0].Features[0].DrawingPriority, 4);
	EXPECT_EQ(catalogue.DisplayPlanes[0].Features[0].ViewingGroup, 13030);

	ASSERT_EQ(catalogue.PredefinedProductCombinations.size(), 1u);
	EXPECT_EQ(catalogue.PredefinedProductCombinations[0].Identifier, "urn:mrn:iho:iop:0.1:pdc:1");
	ASSERT_EQ(catalogue.PredefinedProductCombinations[0].SuppressedFeatureLayers.size(), 1u);
	EXPECT_EQ(catalogue.PredefinedProductCombinations[0].SuppressedFeatureLayers[0].Identifier, "urn:mrn:iho:iop:0.1:sfl:1");
	EXPECT_EQ(catalogue.PredefinedProductCombinations[0].SuppressedFeatureLayers[0].FeatureCode, "Tideway");
}

TEST(S98Catalogue, ReadsTheClassNamesWithNothingInFront)
{
	S100::IC_InteroperabilityCatalogue catalogue;
	ASSERT_TRUE(catalogue.Open(Written("plain.xml", editionPlain).string()));

	EXPECT_EQ(catalogue.Name, "PLAIN");
	ASSERT_TRUE(catalogue.InteroperabilityLevel);
	EXPECT_EQ(*catalogue.InteroperabilityLevel, 1);
	ASSERT_EQ(catalogue.DisplayPlanes.size(), 1u);
	EXPECT_EQ(catalogue.DisplayPlanes[0].Order, 12);
	ASSERT_EQ(catalogue.DisplayPlanes[0].Features.size(), 1u);
	EXPECT_EQ(catalogue.DisplayPlanes[0].Features[0].FeatureCode, "Coastline");
	// With no viewing group or priority written they are none, not what memory held.
	EXPECT_EQ(catalogue.DisplayPlanes[0].Features[0].ViewingGroup, 0);
	EXPECT_EQ(catalogue.DisplayPlanes[0].Features[0].DrawingPriority, 0);
	ASSERT_EQ(catalogue.HybridFC.size(), 1u);
	EXPECT_EQ(catalogue.HybridFC[0], "PLAINFC.XML");
}

TEST(S98Catalogue, RefusesWhatIsNotACatalogue)
{
	S100::IC_InteroperabilityCatalogue catalogue;
	EXPECT_FALSE(catalogue.Open((testpaths::tempDir() / "s98" / "none.xml").wstring()));
	EXPECT_FALSE(catalogue.Open(Written("other.xml", "<?xml version=\"1.0\"?><S100FC:S100_FC_FeatureCatalogue xmlns:S100FC=\"f\"/>").wstring()));
	EXPECT_FALSE(catalogue.Open(Written("broken.xml", "<S100IC:S100_IC_InteroperabilityCatalogue").wstring()));

	// The catalogue that was open stays when another is refused.
	S100::S98Interoperability interoperability;
	ASSERT_TRUE(interoperability.Open(Written("edition5.xml", edition5).wstring()));
	EXPECT_FALSE(interoperability.Open(Written("other.xml", "<a/>").wstring()));
	EXPECT_TRUE(interoperability.IsOpen());
	EXPECT_EQ(interoperability.Catalogue().Name, "IOPC-TEST");
	interoperability.Close();
	EXPECT_FALSE(interoperability.IsOpen());
	EXPECT_EQ(interoperability.Catalogue().DisplayPlanes.size(), 0u);
}

TEST(S98Interoperability, FindsWhatTheCatalogueSaysOfAFeatureType)
{
	S100::S98Interoperability interoperability;
	ASSERT_TRUE(interoperability.Open(Written("edition5.xml", edition5).wstring()));

	const S100::IC_DisplayPlane* plane = nullptr;
	const S100::IC_Feature* feature = nullptr;
	// The first plane of the file that has the feature type.
	ASSERT_TRUE(interoperability.FindFeature("S-101", "LandArea", plane, feature));
	EXPECT_EQ(plane->Order, 95);
	EXPECT_EQ(feature->Identifier, "urn:test:land");
	// The product is part of the name.
	EXPECT_FALSE(interoperability.FindFeature("S-102", "LandArea", plane, feature));
	EXPECT_FALSE(interoperability.FindFeature("S-101", "SurfaceCurrent", plane, feature));
	EXPECT_TRUE(interoperability.FindFeature("S-111", "SurfaceCurrent", plane, feature));

	// A level outside 0 to 4 is brought to the nearest.
	interoperability.SetLevel(9);
	EXPECT_EQ(interoperability.Level(), 4);
	interoperability.SetLevel(-3);
	EXPECT_EQ(interoperability.Level(), 0);

	// Nothing is suppressed below level 2, and a combination holds only when every product of
	// it is shown.
	interoperability.SetProducts({ "S-101" });
	interoperability.SetLevel(1);
	EXPECT_FALSE(interoperability.IsSuppressed("S-101", "DepthArea"));
	EXPECT_TRUE(interoperability.Combinations().empty());
	interoperability.SetLevel(2);
	EXPECT_TRUE(interoperability.IsSuppressed("S-101", "DepthArea"));
	EXPECT_FALSE(interoperability.IsSuppressed("S-101", "LandArea"));
	EXPECT_FALSE(interoperability.IsSuppressed("S-102", "DepthArea"));
	ASSERT_EQ(interoperability.Combinations().size(), 1u);
	EXPECT_EQ(interoperability.Combinations()[0]->Name, "ChartAlone");

	interoperability.SetProducts({ "S-101", "S-111", "S-102" });
	EXPECT_TRUE(interoperability.IsSuppressed("S-101", "LandArea"));
	EXPECT_EQ(interoperability.Combinations().size(), 2u);

	interoperability.SetProducts({ "S-111" });
	EXPECT_FALSE(interoperability.IsSuppressed("S-101", "DepthArea"));

	EXPECT_EQ(S100::S98Interoperability::ProductName(101), "S-101");
	EXPECT_EQ(S100::S98Interoperability::ProductName(0), "");
}

TEST(S98Interoperability, ALevelChangesTheDisplayListAndIsTakenBack)
{
	if (!std::filesystem::exists(testpaths::korS101Cell()))
	{
		GTEST_SKIP() << "no " << testpaths::korS101Cell().string();
	}
	PortrayedCell portrayed;
	ASSERT_TRUE(portrayed.Open());
	SENC_DisplayList& list = portrayed.List();
	const TwoTypes types = MostDrawn(list);
	ASSERT_FALSE(types.land.empty());
	ASSERT_FALSE(types.depth.empty());

	const int land = Count(list, types.land);
	const int depth = Count(list, types.depth);
	ASSERT_GT(land, 0);
	ASSERT_GT(depth, 0);
	const Snapshot portrayal(list);
	ASSERT_TRUE(Drawn(portrayed).contains(types.depth));

	S100::S98Interoperability interoperability;
	ASSERT_TRUE(interoperability.Open(types.catalogue.wstring()));
	interoperability.SetProducts({ "S-101" });

	// Level 0: as the portrayal has it.
	auto report = interoperability.Apply(list, "S-101");
	EXPECT_EQ(report.adjusted, 0);
	EXPECT_EQ(report.suppressed, 0);
	EXPECT_TRUE(Snapshot(list) == portrayal);

	// Level 1: the land is drawn at the order of its plane, in the viewing group of the
	// catalogue; nothing is suppressed.
	interoperability.SetLevel(1);
	report = interoperability.Apply(list, "S-101");
	EXPECT_EQ(report.adjusted, land);
	EXPECT_EQ(report.suppressed, 0);
	EXPECT_TRUE(report.combinations.empty());
	EXPECT_TRUE(InOrder(list));
	EXPECT_EQ(list.displayInstructions.size(), portrayal.order.size());
	for (auto& [key, instruction] : list.displayInstructions)
	{
		if (instruction->code == types.land)
		{
			EXPECT_EQ(instruction->drawingPriority, 95);
			ASSERT_EQ(instruction->viewingGroup.size(), 1u);
			EXPECT_EQ(instruction->viewingGroup[0], 12010);
		}
		EXPECT_FALSE(instruction->suppressed);
	}
	std::set<int> at;
	auto drawn = Drawn(portrayed, &at, types.land);
	EXPECT_EQ(at, std::set<int>{ 95 });
	EXPECT_TRUE(drawn.contains(types.depth));

	// Level 2: and the depth areas are not drawn.
	interoperability.SetLevel(2);
	report = interoperability.Apply(list, "S-101");
	EXPECT_EQ(report.adjusted, land);
	EXPECT_EQ(report.suppressed, depth);
	ASSERT_EQ(report.combinations.size(), 1u);
	EXPECT_EQ(report.combinations[0], "ChartAlone");
	drawn = Drawn(portrayed);
	EXPECT_FALSE(drawn.contains(types.depth));
	EXPECT_TRUE(drawn.contains(types.land));

	// With the currents shown too, the second combination takes the land away as well.
	interoperability.SetProducts({ "S-101", "S-111" });
	report = interoperability.Apply(list, "S-101");
	EXPECT_EQ(report.suppressed, depth + land);
	drawn = Drawn(portrayed);
	EXPECT_FALSE(drawn.contains(types.land));

	// A dataset of another product is not touched by what is said of S-101.
	report = interoperability.Apply(list, "S-102");
	EXPECT_EQ(report.adjusted, 0);
	EXPECT_EQ(report.suppressed, 0);
	EXPECT_TRUE(Snapshot(list) == portrayal);

	// Back to level 0, and without a catalogue: the portrayal again, in the same order.
	interoperability.SetLevel(2);
	interoperability.Apply(list, "S-101");
	interoperability.SetLevel(0);
	interoperability.Apply(list, "S-101");
	EXPECT_TRUE(Snapshot(list) == portrayal);

	interoperability.SetLevel(2);
	interoperability.Apply(list, "S-101");
	S100::S98Interoperability::Restore(list);
	EXPECT_TRUE(Snapshot(list) == portrayal);
	EXPECT_TRUE(Drawn(portrayed).contains(types.depth));
}

TEST(S98Interoperability, TheActiveCatalogueIsFollowedByAListBuiltLater)
{
	if (!std::filesystem::exists(testpaths::korS101Cell()))
	{
		GTEST_SKIP() << "no " << testpaths::korS101Cell().string();
	}
	PortrayedCell portrayed;
	ASSERT_TRUE(portrayed.Open());
	const TwoTypes types = MostDrawn(portrayed.List());
	const int land = Count(portrayed.List(), types.land);
	ASSERT_GT(land, 0);

	S100::S98Interoperability interoperability;
	ASSERT_TRUE(interoperability.Open(types.catalogue.wstring()));
	interoperability.SetProducts({ "S-101" });
	interoperability.SetLevel(2);

	ASSERT_EQ(S100::S98Interoperability::Active(), nullptr);
	S100::S98Interoperability::SetActive(&interoperability);
	portrayed.layer->BuildPortrayalCatalogue();
	S100::S98Interoperability::SetActive(nullptr);

	ASSERT_TRUE(portrayed.cell->pcManager && portrayed.cell->pcManager->displayListSENC);
	EXPECT_EQ(Count(portrayed.List(), types.land), land);
	EXPECT_TRUE(InOrder(portrayed.List()));
	for (auto& [key, instruction] : portrayed.List().displayInstructions)
	{
		if (instruction->code == types.land)
		{
			EXPECT_EQ(instruction->drawingPriority, 95);
			EXPECT_TRUE(instruction->portrayedDrawingPriority.has_value());
		}
		EXPECT_EQ(instruction->suppressed, instruction->code == types.depth);
	}

	// With none active a list is built as the portrayal has it.
	portrayed.layer->BuildPortrayalCatalogue();
	for (auto& [key, instruction] : portrayed.List().displayInstructions)
	{
		EXPECT_FALSE(instruction->suppressed);
		EXPECT_FALSE(instruction->portrayedDrawingPriority.has_value());
	}
}

TEST(S98Interoperability, TheLayersThatAreOnGiveTheProducts)
{
	if (!std::filesystem::exists(testpaths::korS101Cell()))
	{
		GTEST_SKIP() << "no " << testpaths::korS101Cell().string();
	}
	CGISLibraryApp gis;
	auto catalogues = gis.GetCatalogManager();
	ASSERT_NE(catalogues->addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()), nullptr);
	ASSERT_NE(catalogues->addPC((testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal" / "portrayal_catalogue.xml").wstring()), nullptr);
	ASSERT_TRUE(gis.AddLayer(testpaths::korS101Cell().wstring()));
	LayerManager& layers = *gis.GetLayerManager();
	ASSERT_EQ(layers.LayerCount(), 1);
	auto dataset = static_cast<S100SpatialObject*>(layers.GetLayer(0)->GetSpatialObject());
	ASSERT_TRUE(dataset && dataset->pcManager && dataset->pcManager->displayListSENC);
	const TwoTypes types = MostDrawn(*dataset->pcManager->displayListSENC);

	S100::S98Interoperability interoperability;
	ASSERT_TRUE(interoperability.Open(types.catalogue.wstring()));
	interoperability.SetLevel(2);

	auto report = interoperability.ApplyToLayers(layers);
	EXPECT_EQ(interoperability.Products(), std::set<std::string>{ "S-101" });
	EXPECT_GT(report.adjusted, 0);
	EXPECT_GT(report.suppressed, 0);
	ASSERT_EQ(report.combinations.size(), 1u);
	EXPECT_EQ(report.combinations[0], "ChartAlone");

	// A layer that is off is no product that is shown, and its list is left as it is.
	layers.GetLayer(0)->LayerOff();
	interoperability.SetLevel(0);
	report = interoperability.ApplyToLayers(layers);
	EXPECT_TRUE(interoperability.Products().empty());
	EXPECT_EQ(report.adjusted, 0);
}
