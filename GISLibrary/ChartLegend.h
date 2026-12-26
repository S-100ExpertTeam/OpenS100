#pragma once
// The legend of a chart display (S-98 11.10): the general information about the chart at a
// position the mariner selects - units, the scale of the display, the quality of the data,
// the datums, the safety values, the magnetic variation, the edition and the update of the
// dataset in use, and the projection of the display.
//
// What depends on the place is read from the meta features of the ENC there (Table 4):
//   data quality        the category of zone of confidence of the QualityOfBathymetricData;
//                       of several zones (they differ by date) the worst, of several features
//                       (they differ by depth) the one whose depths hold the safety contour;
//                       and the horizontal position uncertainty of the
//                       QualityOfNonBathymetricData where there is one
//   datums              the vertical datum of the SoundingDatum and the VerticalDatumOfData
//   magnetic variation  the MagneticVariation there, or the nearest one of the dataset
//   safety contour      the one displayed is the shallowest depth area of the dataset that is
//                       not shoaler than the one selected
//
// The legend is a list of names and values, ready to show; DrawChartLegend puts it in a box at
// the top right of a view and marks the position.
#include "IRenderer.h"

#include <optional>
#include <string>
#include <vector>

class S100SpatialObject;
class Scaler;
enum class MapProjection;

namespace GISLibrary
{
	struct LegendItem
	{
		std::string name;
		std::string value;

		friend bool operator==(const LegendItem&, const LegendItem&) = default;
	};

	// What the display itself knows.
	struct LegendDisplay
	{
		double scale = 0.0;            // denominator of the display scale
		double safetyContour = 30.0;   // metres, as the mariner selected it
		// Metres; nothing when the display has no setting of its own and the portrayal
		// catalogue's default applies.
		std::optional<double> safetyDepth;
		std::string projection;
	};

	// "4°15'W 1990 (8'E)" (S-98 Table 4): the variation in degrees, east positive; the year it is
	// of and the change in a year, in minutes of arc and east positive, where they are given.
	[[nodiscard]] std::string MagneticVariationText(double variation, std::optional<int> year, std::optional<double> annualChange);

	// "34°57.300'N 128°45.120'E".
	[[nodiscard]] std::string LegendPositionText(double lon, double lat);

	[[nodiscard]] std::string ProjectionNameOf(MapProjection projection);

	// The legend at a position (degrees). `chart` is the ENC in use there; without one the
	// legend has only what the display knows.
	[[nodiscard]] std::vector<LegendItem> ChartLegendOf(S100SpatialObject* chart, double lon, double lat, const LegendDisplay& display);

	// The legend in a box at the top right of the view, and a mark at the position.
	void DrawChartLegend(s100::render::IRenderer& renderer, Scaler& scaler, const std::vector<LegendItem>& legend, double lon, double lat);
}
