#pragma once
// The pick report of the features of vector datasets (S-101, S-124, ...): what lies at a point of
// the view. The values of the grids (S-102, S-104, S-111) are in CoverageDataset::PickAllAt.
#include "Enum_SGeometryType.h"

#include "../GeoMetryLibrary/MBR.h"

#include <optional>
#include <string>
#include <vector>

class Layer;
class S100SpatialObject;
class Scaler;

namespace GISLibrary
{
	// Where a pick is made, in the coordinates the geometries hold (projected): the point, and a
	// box about it that a curve or a point has to touch.
	struct PickArea
	{
		MBR box;
		double x = 0;
		double y = 0;
	};

	// The area of a pick at a pixel of the view: a box of `halfSize` pixels on every side of it.
	// The size of the box is that of an unturned view, its place is where the pixel is on the
	// chart as it is turned.
	[[nodiscard]] PickArea pickArea(Scaler& scaler, long deviceX, long deviceY, long halfSize = 5);

	struct PickedFeature
	{
		std::wstring id;         // the record's identifier in its dataset
		std::wstring code;       // the feature type's code in the feature catalogue
		SGeometryType geometry = SGeometryType::none;
		double lon = 0;          // of the geometry, or of the point of a multipoint that was picked
		double lat = 0;
		int relations = 0;       // feature and information associations
	};

	// The features of a dataset at the area: the surfaces the point is in, then the composite
	// curves and the curves that cross the box, then the points and multipoints with a point in it.
	[[nodiscard]] std::vector<PickedFeature> PickFeatures(S100SpatialObject& dataset, const PickArea& area);

	struct PickedDataset
	{
		S100SpatialObject* dataset = nullptr;
		std::vector<PickedFeature> features;   // may be empty: the dataset was asked and has none there
	};

	// The datasets of a layer picked from, the topmost first. A layer of one dataset gives that
	// dataset. A layer that draws layers of its own (the System Database chart, an exchange set)
	// gives every vector dataset that covers the point, so that what is drawn over a chart (S-124
	// warnings, ...) and the chart are listed together; of the charts (S-101), only the topmost
	// with a feature there, since the smaller scales under it are not what is on screen.
	[[nodiscard]] std::vector<PickedDataset> PickFeatures(Layer* layer, const PickArea& area);

	// A feature or an information type as a list of the selection shows it: every text is ready
	// to show.
	struct SelectionRow
	{
		std::wstring id;
		std::wstring name;        // of its type in the feature catalogue; its code where the catalogue has none
		std::wstring geometry;    // GeometryTypeName, "No Geometry" for a feature without one, "-" for an information type
		std::wstring lat;         // in degrees; "-" where no place is given
		std::wstring lon;
		std::wstring relations;   // how many associations it has
		bool information = false; // an information type, not a feature
	};

	// "Point", "Curve" (a curve or a composite curve), "Surface", "Multi Point"; "-" for the others.
	[[nodiscard]] const wchar_t* GeometryTypeName(SGeometryType type);

	// The row of a feature that was picked, at the place it was picked at.
	[[nodiscard]] SelectionRow SelectionRowOf(S100SpatialObject& dataset, const PickedFeature& feature);
	// The row of a feature or of an information type chosen by its identifier, not at a place.
	// Empty when the dataset has none of that identifier.
	[[nodiscard]] std::optional<SelectionRow> FeatureSelectionRow(S100SpatialObject& dataset, const std::wstring& id);
	[[nodiscard]] std::optional<SelectionRow> InformationSelectionRow(S100SpatialObject& dataset, const std::wstring& id);
}
