#pragma once
// What a display list has flagged with an alert, as the detection of alerts takes it
// (AlertDetection.h): for every instruction with an `AlertReference`, the geometry it draws, in
// degrees. A line instruction that names curves of its feature (the unsafe edges of a depth
// area) gives those curves; any other gives the geometry of its feature.
#include "AlertDetection.h"

#include <string>

class SENC_DisplayList;
class SGeometry;
class S100SpatialObject;

namespace s100::alert
{
	// The flagged geometry of one dataset. `catalogue` may be null and must outlive the source.
	// The list does not change once built, so this is asked once per portrayal of a dataset -
	// and again when the viewing dates change (ViewingDate.h): what is not in force on them is
	// left out.
	[[nodiscard]] AlertSource AlertSourceOf(SENC_DisplayList& displayList, std::string id, std::string name,
		const AlertCatalogue* catalogue);

	// Where a dataset has data and at what scale: its DataCoverage features, with the optimum
	// display scale of each (the maximum where there is no optimum). A coverage without a scale
	// is left out.
	[[nodiscard]] std::vector<AlertCoverage> AlertCoverageOf(S100SpatialObject& dataset);

	// How far out the positions of a dataset may be, and where: its QualityOfBathymetricData
	// features. The horizontal position uncertainty of the zone of confidence where it is given,
	// else what the category of the zone stands for (S-98 11.9.10.1); of several zones of one
	// feature (they differ by date) the worst. A feature that says neither counts as unassessed.
	[[nodiscard]] std::vector<UncertaintyArea> UncertaintyAreasOf(S100SpatialObject& dataset);

	// The geometry of a feature in degrees; nothing for a geometry there is no shape of
	// (a coverage) or none at all.
	[[nodiscard]] std::optional<Geometry> GeometryOf(SGeometry* geometry);
}
