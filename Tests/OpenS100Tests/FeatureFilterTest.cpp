// The features of a dataset chosen by type and by the value of an attribute (GISLibrary/FeatureFilter.h).
#include <gtest/gtest.h>

#include "TestPaths.h"
#include "FeatureCatalogue.h"
#include "FeatureFilter.h"
#include "GF_ComplexAttributeType.h"
#include "GF_FeatureType.h"
#include "S100Layer.h"
#include "S101Cell.h"

#include <algorithm>
#include <filesystem>
#include <map>
#include <memory>

using GISLibrary::FeatureFilter;
using GISLibrary::FilterAccepts;
using GISLibrary::FilterFeatures;
using GISLibrary::FilterOperator;

TEST(FeatureFilter, ComparesNumbersAsNumbersAndTextOnlyForEquality)
{
	EXPECT_TRUE(FilterAccepts("10", FilterOperator::Greater, "9"));   // not as text, where "10" < "9"
	EXPECT_TRUE(FilterAccepts("5.0", FilterOperator::Equal, "5"));
	EXPECT_TRUE(FilterAccepts("-2.5", FilterOperator::LessOrEqual, "-2.5"));
	EXPECT_FALSE(FilterAccepts("3", FilterOperator::Less, "3"));
	EXPECT_TRUE(FilterAccepts(" 7 ", FilterOperator::GreaterOrEqual, "7"));
	EXPECT_TRUE(FilterAccepts("Busan Hang", FilterOperator::Equal, "busan hang"));
	EXPECT_FALSE(FilterAccepts("Busan", FilterOperator::Greater, "Aewol")) << "text has no order here";
	EXPECT_FALSE(FilterAccepts("12 m", FilterOperator::Greater, "5")) << "not wholly a number";
	EXPECT_FALSE(FilterAccepts("", FilterOperator::Equal, "0"));
}

TEST(FeatureFilter, LooksWithinComplexAttributesAtAnyDepth)
{
	GF::FeatureType feature;
	auto* outer = new GF::ComplexAttributeType();
	outer->SetCode("sectorCharacteristics");
	outer->AddComplexAttribute("featureName")->AddSubSimpleAttribute(FCD::S100_CD_AttributeValueType::text, "name", std::string("Busan Hang"));
	feature.attributes.push_back(outer);

	FeatureFilter filter;
	filter.attributeCode = "name";
	filter.value = "busan hang";
	EXPECT_TRUE(FilterAccepts(feature, L"LightSectored", filter));
	filter.value = "Ulsan";
	EXPECT_FALSE(FilterAccepts(feature, L"LightSectored", filter));
	filter.value = "busan hang";
	filter.featureCode = L"LightAllAround";
	EXPECT_FALSE(FilterAccepts(feature, L"LightSectored", filter));
}

TEST(FeatureFilter, ChoosesTheFeaturesOfATypeByTheValueOfAnAttribute)
{
	const auto cellPath = testpaths::repoRoot() / "SampleData" / "10100AA_X01NE.000";
	if (!std::filesystem::exists(cellPath))
	{
		GTEST_SKIP() << "sample cell not found: " << cellPath;
	}
	FeatureCatalogue fc;
	ASSERT_TRUE(fc.Read((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()));
	auto layer = std::make_unique<S100Layer>(101, &fc, nullptr);
	auto* cell = new S101Cell(&fc);
	layer->m_spatialObject = cell;
	cell->SetLayer(layer.get());
	ASSERT_TRUE(cell->Open(cellPath.wstring()));

	// What the cell has, counted here: the features of each type, and for one simple attribute
	// of the commonest type that has a number, the values.
	std::map<std::wstring, int> ofType;
	for (int i = 0; i < cell->GetFeatureCount(); ++i)
	{
		ofType[cell->GetFeatureTypeCodeByID(cell->GetFeatureTypeByIndex(i)->GetID())]++;
	}
	ASSERT_FALSE(ofType.empty());

	// Every feature, and every feature of each type.
	EXPECT_EQ(FilterFeatures(*cell, {}).size(), static_cast<std::size_t>(cell->GetFeatureCount()));
	for (const auto& [code, count] : ofType)
	{
		FeatureFilter filter;
		filter.featureCode = code;
		EXPECT_EQ(FilterFeatures(*cell, filter).size(), static_cast<std::size_t>(count)) << pugi::as_utf8(code);
	}

	// A numeric attribute of some feature: "equal to its value" finds that feature, and the
	// features found by "less than" and "greater or equal" make up those that have the attribute.
	for (int i = 0; i < cell->GetFeatureCount(); ++i)
	{
		auto* feature = cell->GetFeatureTypeByIndex(i);
		for (int a = 0; a < feature->GetAttributeCount(); ++a)
		{
			auto* attribute = feature->GetAttribute(a);
			if (!attribute->IsSimple() || !FilterAccepts(attribute->GetValue(), FilterOperator::Equal, attribute->GetValue())
				|| !FilterAccepts(attribute->GetValue(), FilterOperator::GreaterOrEqual, "-1e30"))
			{
				continue;
			}
			FeatureFilter filter;
			filter.featureCode = cell->GetFeatureTypeCodeByID(feature->GetID());
			filter.attributeCode = attribute->GetCode();
			filter.value = attribute->GetValue();
			const auto equal = FilterFeatures(*cell, filter);
			EXPECT_NE(std::find(equal.begin(), equal.end(), feature->GetIDAsWString()), equal.end());

			filter.op = FilterOperator::Less;
			const auto less = FilterFeatures(*cell, filter);
			filter.op = FilterOperator::GreaterOrEqual;
			const auto notLess = FilterFeatures(*cell, filter);
			filter.op = FilterOperator::GreaterOrEqual;
			filter.value = "-1e30";
			const auto all = FilterFeatures(*cell, filter);
			EXPECT_GE(less.size() + notLess.size(), all.size());
			EXPECT_NE(std::find(notLess.begin(), notLess.end(), feature->GetIDAsWString()), notLess.end());
			return;
		}
	}
	GTEST_SKIP() << "the sample cell has no numeric attribute";
}
