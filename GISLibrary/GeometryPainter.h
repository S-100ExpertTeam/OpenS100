#pragma once
// Drawing of GeoMetryLibrary shapes (a shapefile: the background map of the world, a layer that
// is no S-100 dataset) on a renderer.
//
// GeoMetryLibrary is pure geometry; this is the render side of it.
#include "IRenderer.h"

class Geometry;
class Scaler;

namespace GISLibrary
{
	// What a polygon is filled with and what its edge and a line are drawn in: white and black,
	// unless the one who draws has colours of its own (the land of the background map).
	struct GeometryColors
	{
		s100::render::ColorF fill{ 1.0f, 1.0f, 1.0f, 1.0f };
		s100::render::ColorF edge{ 0.0f, 0.0f, 0.0f, 1.0f };
	};

	// Draws a GeoPoint/GeoPointZ/GeoMultiPoint/GeoMultiPointZ/GeoPolyline/GeoPolygon: a polygon
	// filled with an edge, a line, points as small squares, the height of a point as a number.
	// Other geometry types are ignored. `offset` moves the shape along x (the copy of the world
	// a turn of longitude away).
	void DrawGeometry(s100::render::IRenderer& renderer, Geometry& geometry, Scaler& scaler, double offset = 0.0,
		const GeometryColors& colors = {});

	// Fills what the parts of a GeoPolyline go round, as one area (a part inside another is a
	// hole of it): the records of a polygon shapefile are kept as lines, and the land of the
	// background map is filled from them. Other geometry types are ignored.
	void FillRings(s100::render::IRenderer& renderer, Geometry& geometry, Scaler& scaler, double offset,
		const s100::render::ColorF& color);
}
