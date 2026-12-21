#pragma once
// What a vector dataset (S-101, S-124, ...) holds, counted: how many features and information
// types there are of every type and of every kind of geometry, and for an S-101 cell its
// edition, update and date of issue. For a list of the charts that are open and for a report
// on a cell; the features at a place are in FeaturePick.h.
#include <string>
#include <vector>

class Layer;
class S100SpatialObject;

namespace GISLibrary
{
	// The features or the information types of one type.
	struct TypeCount
	{
		std::wstring code;      // of the type in the feature catalogue
		std::wstring name;      // its name there; the code where the catalogue has none
		int count = 0;
		// Of features only, by their geometry: a multi point is a point, a composite curve a curve.
		int points = 0;
		int curves = 0;
		int surfaces = 0;
		int noGeometry = 0;
	};

	struct DatasetSummary
	{
		std::wstring fileName;
		// Of an S-101 cell; empty for other datasets and where the cell does not say.
		std::wstring edition;
		std::wstring updateNumber;
		std::wstring issueDate;     // YYYY-MM-DD

		int features = 0;
		int informations = 0;
		int points = 0;
		int curves = 0;
		int surfaces = 0;
		int noGeometry = 0;
		// By name, then by code.
		std::vector<TypeCount> featureTypes;
		std::vector<TypeCount> informationTypes;
	};

	[[nodiscard]] DatasetSummary SummaryOf(S100SpatialObject& dataset);

	// The vector datasets of a layer, each with its summary: the dataset of the layer itself,
	// or those of the layers inside it (an exchange set, the System Database chart). Layers
	// that are not open and grids are left out.
	[[nodiscard]] std::vector<DatasetSummary> SummariesOf(Layer* layer);

	// Several datasets counted as one, under a name: the types of the same code are added up.
	// The edition, update and date of issue are kept only where there is one dataset.
	[[nodiscard]] DatasetSummary CombinedSummary(const std::vector<DatasetSummary>& summaries, const std::wstring& name);

	// A report to be read: the head of the dataset, then a line "name : count" for every type.
	[[nodiscard]] std::wstring SummaryText(const DatasetSummary& summary);
}
