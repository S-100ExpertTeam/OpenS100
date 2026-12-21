// What a vector dataset holds, counted (GISLibrary/DatasetSummary.h).
#include <gtest/gtest.h>

#include "TestPaths.h"
#include "DatasetSummary.h"
#include "FeatureCatalogue.h"
#include "GF_FeatureType.h"
#include "Layer.h"
#include "LayerContainer.h"
#include "LayerManager.h"
#include "S100Layer.h"
#include "S101Cell.h"

#include <filesystem>
#include <memory>
#include <numeric>

namespace
{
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

	class DatasetSummaryOf : public ::testing::Test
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

		std::unique_ptr<S100Layer> OpenLayer()
		{
			auto layer = std::make_unique<S100Layer>(101, &fc, nullptr);
			auto* cell = new S101Cell(&fc);
			layer->m_spatialObject = cell;
			cell->SetLayer(layer.get());
			EXPECT_TRUE(cell->Open(cellPath.wstring()));
			return layer;
		}

		std::filesystem::path cellPath;
		FeatureCatalogue fc;
	};
}

TEST_F(DatasetSummaryOf, CountsTheFeaturesOfACellByTypeAndGeometry)
{
	auto layer = OpenLayer();
	auto& cell = *layer->GetS100SpatialObject();
	const auto summary = GISLibrary::SummaryOf(cell);

	EXPECT_EQ(summary.fileName, L"10100AA_X01NE.000");
	EXPECT_EQ(summary.features, cell.GetFeatureCount());
	EXPECT_EQ(summary.informations, cell.GetInformationCount());
	EXPECT_GT(summary.features, 0);
	EXPECT_EQ(summary.points + summary.curves + summary.surfaces + summary.noGeometry, summary.features);
	EXPECT_GT(summary.surfaces, 0);
	EXPECT_FALSE(summary.edition.empty());

	int counted = 0;
	for (const auto& type : summary.featureTypes)
	{
		EXPECT_GT(type.count, 0);
		EXPECT_EQ(type.points + type.curves + type.surfaces + type.noGeometry, type.count);
		EXPECT_FALSE(type.code.empty());
		// The name is the catalogue's.
		auto known = fc.GetFeatureType(type.code);
		ASSERT_NE(known, nullptr) << std::string(type.code.begin(), type.code.end());
		EXPECT_EQ(type.name, known->GetNameW());
		counted += type.count;
	}
	EXPECT_EQ(counted, summary.features);
	for (std::size_t i = 1; i < summary.featureTypes.size(); i++)
	{
		EXPECT_LE(summary.featureTypes[i - 1].name, summary.featureTypes[i].name);
	}

	// One type counted by hand.
	const auto& first = summary.featureTypes.front();
	int byHand = 0;
	for (int i = 0; i < cell.GetFeatureCount(); i++)
	{
		byHand += cell.GetFeatureTypeCodeByID(cell.GetFeatureTypeByIndex(i)->GetID()) == first.code ? 1 : 0;
	}
	EXPECT_EQ(first.count, byHand);

	const int informations = std::accumulate(summary.informationTypes.begin(), summary.informationTypes.end(), 0,
		[](int sum, const GISLibrary::TypeCount& type) { return sum + type.count; });
	EXPECT_EQ(informations, summary.informations);
}

TEST_F(DatasetSummaryOf, NamesATypeByItsCodeWithoutACatalogue)
{
	auto layer = OpenLayer();
	auto& cell = *layer->GetS100SpatialObject();
	// The catalogue of the layer comes first, then the dataset's own.
	layer->SetFeatureCatalog(nullptr);
	cell.SetFC(nullptr);
	const auto summary = GISLibrary::SummaryOf(cell);
	ASSERT_FALSE(summary.featureTypes.empty());
	for (const auto& type : summary.featureTypes)
	{
		EXPECT_EQ(type.name, type.code);
	}
}

TEST_F(DatasetSummaryOf, SummarisesTheLayerItselfOrTheLayersInsideIt)
{
	auto layer = OpenLayer();
	const auto one = GISLibrary::SummariesOf(layer.get());
	ASSERT_EQ(one.size(), 1u);
	EXPECT_EQ(one[0].features, layer->GetS100SpatialObject()->GetFeatureCount());

	Layer outer;
	auto* chart = new Chart();
	outer.m_spatialObject = chart;
	chart->inner.layers.push_back(OpenLayer().release());
	chart->inner.layers.push_back(OpenLayer().release());
	const auto two = GISLibrary::SummariesOf(&outer);
	ASSERT_EQ(two.size(), 2u);
	EXPECT_EQ(two[1].features, one[0].features);

	EXPECT_TRUE(GISLibrary::SummariesOf(nullptr).empty());

	// Counted as one: every number twice, the same types.
	const auto both = GISLibrary::CombinedSummary(two, L"chart");
	EXPECT_EQ(both.fileName, L"chart");
	EXPECT_TRUE(both.edition.empty());
	EXPECT_EQ(both.features, 2 * one[0].features);
	EXPECT_EQ(both.surfaces, 2 * one[0].surfaces);
	ASSERT_EQ(both.featureTypes.size(), one[0].featureTypes.size());
	for (std::size_t i = 0; i < both.featureTypes.size(); i++)
	{
		EXPECT_EQ(both.featureTypes[i].code, one[0].featureTypes[i].code);
		EXPECT_EQ(both.featureTypes[i].count, 2 * one[0].featureTypes[i].count);
	}
	const auto alone = GISLibrary::CombinedSummary(one, L"cell");
	EXPECT_EQ(alone.fileName, L"cell");
	EXPECT_EQ(alone.edition, one[0].edition);
	EXPECT_EQ(alone.features, one[0].features);
}

TEST_F(DatasetSummaryOf, WritesAReportWithALineForEveryType)
{
	auto layer = OpenLayer();
	const auto summary = GISLibrary::SummaryOf(*layer->GetS100SpatialObject());
	const std::wstring text = GISLibrary::SummaryText(summary);

	EXPECT_NE(text.find(L"Dataset : 10100AA_X01NE.000\n"), std::wstring::npos);
	EXPECT_NE(text.find(L"Features : " + std::to_wstring(summary.features) + L" (point "), std::wstring::npos);
	EXPECT_NE(text.find(L"[Feature types]\n"), std::wstring::npos);
	for (const auto& type : summary.featureTypes)
	{
		EXPECT_NE(text.find(type.name + L" : " + std::to_wstring(type.count) + L"\n"), std::wstring::npos);
	}
}
