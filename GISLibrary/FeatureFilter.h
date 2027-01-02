#pragma once
// The features of a dataset chosen by what they are and by the value of one of their
// attributes: "the DepthArea features whose depthRangeMinimumValue is less than 5".
//
// A value is compared as a number where both it and the value of the feature are numbers, and
// as text without regard to case otherwise; text is only ever equal or not. The value of an
// enumeration is its code, as the dataset holds it. A sub-attribute of a complex attribute is
// asked by its own code, at any depth.

#include <string>
#include <vector>

class S100SpatialObject;

namespace GF
{
	class FeatureType;
}

namespace GISLibrary
{
	enum class FilterOperator { Greater, GreaterOrEqual, Equal, Less, LessOrEqual };

	// ">", ">=", "=", "<" or "<=".
	[[nodiscard]] const wchar_t* FilterOperatorText(FilterOperator op);

	struct FeatureFilter
	{
		// The code of the feature type; empty for every type.
		std::wstring featureCode;
		// The code of the attribute; empty for every feature of the type, whatever its attributes.
		std::string attributeCode;
		FilterOperator op = FilterOperator::Equal;
		std::string value;
	};

	// Whether a value of a feature answers the filter's operator and value.
	[[nodiscard]] bool FilterAccepts(const std::string& featureValue, FilterOperator op, const std::string& value);

	// Whether a feature of the type `featureCode` is one the filter chooses.
	[[nodiscard]] bool FilterAccepts(GF::FeatureType& feature, const std::wstring& featureCode, const FeatureFilter& filter);

	// The identifiers of the features the filter accepts, in the order of the dataset.
	[[nodiscard]] std::vector<std::wstring> FilterFeatures(S100SpatialObject& dataset, const FeatureFilter& filter);
}
