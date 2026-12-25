#pragma once
// The part of a geometry that lies inside an area.
//
// A graphical highlight marks where the danger is, and the danger is where the area meets the
// feature: the stretch of safety contour in front of the ship, not the whole coast it belongs
// to; the corner of a restricted area a route is about to enter, not the area out to the horizon.
//
// Points are kept or dropped. Lines are cut where they cross the edge of the area. A surface
// comes back as two things, because they are drawn differently: the surface it shares with the
// area, to be filled, and the stretches of its own boundary inside the area, to be stroked. The
// edge of the area is not the edge of the feature, and stroking the clipped surface would draw
// it as though it were.
//
// Ported from opens100-web packages/core/src/area-clip.ts.
#include "AlertGeometry.h"

#include "../LatLonUtility/Planar.h"

#include <span>
#include <vector>

namespace s100::alert
{
	// Clips `geometry` to `area`, a closed ring. Lines are cut against any simple ring; surfaces
	// need the ring to be convex or, failing that, star-shaped about its first position - which
	// a rectangle is, and a sector about its apex. The result is empty when nothing lies inside.
	[[nodiscard]] std::vector<Geometry> ClipGeometryToArea(const Geometry& geometry, std::span<const Position> area);

	// The same, for a caller that has the area on the plane already.
	[[nodiscard]] std::vector<Geometry> ClipGeometryToPlanarArea(const Geometry& geometry,
		std::span<const planar::Point> area, const planar::MercatorAbout& projection);
}
