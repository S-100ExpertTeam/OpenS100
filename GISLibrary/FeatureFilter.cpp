#include "stdafx.h"
#include "FeatureFilter.h"

#include "GF_ComplexAttributeType.h"
#include "GF_FeatureType.h"
#include "S100SpatialObject.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <optional>

namespace
{
	std::string Trimmed(const std::string& text)
	{
		const auto first = text.find_first_not_of(" \t\r\n");
		if (first == std::string::npos)
		{
			return {};
		}
		return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
	}

	// The whole text as a number, or nothing.
	std::optional<double> Number(const std::string& text)
	{
		const std::string trimmed = Trimmed(text);
		if (trimmed.empty())
		{
			return std::nullopt;
		}
		double value = 0.0;
		const char* begin = trimmed.data() + (trimmed.front() == '+' ? 1 : 0);
		const char* end = trimmed.data() + trimmed.size();
		const auto result = std::from_chars(begin, end, value);
		if (result.ec != std::errc() || result.ptr != end)
		{
			return std::nullopt;
		}
		return value;
	}

	bool SameText(const std::string& a, const std::string& b)
	{
		return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y)
		{
			return std::tolower(x) == std::tolower(y);
		});
	}

	// Of the attributes, and of those within the complex ones.
	bool AnyAccepted(const std::vector<GF::ThematicAttributeType*>& attributes, const GISLibrary::FeatureFilter& filter)
	{
		return std::any_of(attributes.begin(), attributes.end(), [&](GF::ThematicAttributeType* attribute)
		{
			if (const auto* complex = dynamic_cast<const GF::ComplexAttributeType*>(attribute))
			{
				return AnyAccepted(complex->carries, filter);
			}
			return attribute && attribute->IsSimple() && attribute->GetCode() == filter.attributeCode
				&& GISLibrary::FilterAccepts(attribute->GetValue(), filter.op, filter.value);
		});
	}
}

namespace GISLibrary
{
	const wchar_t* FilterOperatorText(FilterOperator op)
	{
		switch (op)
		{
		case FilterOperator::Greater: return L">";
		case FilterOperator::GreaterOrEqual: return L">=";
		case FilterOperator::Less: return L"<";
		case FilterOperator::LessOrEqual: return L"<=";
		default: return L"=";
		}
	}

	bool FilterAccepts(const std::string& featureValue, FilterOperator op, const std::string& value)
	{
		const auto have = Number(featureValue);
		const auto want = Number(value);
		if (have && want)
		{
			switch (op)
			{
			case FilterOperator::Greater: return *have > *want;
			case FilterOperator::GreaterOrEqual: return *have >= *want;
			case FilterOperator::Less: return *have < *want;
			case FilterOperator::LessOrEqual: return *have <= *want;
			default: return *have == *want;
			}
		}
		return op == FilterOperator::Equal && SameText(Trimmed(featureValue), Trimmed(value));
	}

	bool FilterAccepts(GF::FeatureType& feature, const std::wstring& featureCode, const FeatureFilter& filter)
	{
		if (!filter.featureCode.empty() && featureCode != filter.featureCode)
		{
			return false;
		}
		return filter.attributeCode.empty() || AnyAccepted(feature.attributes, filter);
	}

	std::vector<std::wstring> FilterFeatures(S100SpatialObject& dataset, const FeatureFilter& filter)
	{
		std::vector<std::wstring> found;
		const int count = dataset.GetFeatureCount();
		for (int i = 0; i < count; ++i)
		{
			GF::FeatureType* feature = dataset.GetFeatureTypeByIndex(i);
			if (!feature)
			{
				continue;
			}
			if (FilterAccepts(*feature, dataset.GetFeatureTypeCodeByID(feature->GetID()), filter))
			{
				found.push_back(feature->GetIDAsWString());
			}
		}
		return found;
	}
}
