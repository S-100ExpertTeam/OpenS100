#pragma once
// What a display list has flagged with an alert, as the detection of alerts takes it
// (AlertDetection.h): for every instruction with an `AlertReference`, the geometry it draws, in
// degrees. A line instruction that names curves of its feature (the unsafe edges of a depth
// area) gives those curves; any other gives the geometry of its feature.
#include "AlertDetection.h"

#include <string>

class SENC_DisplayList;
class SGeometry;

namespace s100::alert
{
	// The flagged geometry of one dataset. `catalogue` may be null and must outlive the source.
	// The list does not change once built, so this is asked once per portrayal of a dataset.
	[[nodiscard]] AlertSource AlertSourceOf(SENC_DisplayList& displayList, std::string id, std::string name,
		const AlertCatalogue* catalogue);

	// The geometry of a feature in degrees; nothing for a geometry there is no shape of
	// (a coverage) or none at all.
	[[nodiscard]] std::optional<Geometry> GeometryOf(SGeometry* geometry);
}
