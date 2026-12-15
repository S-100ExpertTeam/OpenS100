#pragma once
// Measuring on the chart: the length of a line laid over it and the area of a polygon.
//
// A view keeps the positions its user has put down and asks here for the numbers and for the
// picture. The numbers come from s100::geodesy (WGS 84): a line is measured along rhumb lines,
// as a course is steered; an area is that of the polygon with geodesic sides. The picture is
// drawn on the renderer of the view, over the chart, in device pixels.
#include "IRenderer.h"

#include "../LatLonUtility/Geodesy.h"

#include <optional>
#include <span>
#include <string>
#include <vector>

class Scaler;

namespace GISLibrary
{
	// One leg of a measured line, from a position to the next.
	struct MeasuredLeg
	{
		double distance = 0.0;   // metres, along the rhumb line
		double bearing = 0.0;    // degrees in [0, 360), clockwise from true north
		double total = 0.0;      // metres from the first position of the line to the end of this leg
	};

	// The legs between the positions in turn: one fewer than the positions, none for a single one.
	[[nodiscard]] std::vector<MeasuredLeg> MeasureLine(std::span<const s100::geodesy::Position> positions);

	// The area of the polygon with these corners, in square metres (s100::geodesy::PolygonArea).
	[[nodiscard]] double MeasureArea(std::span<const s100::geodesy::Position> ring);

	// "12.34 km", "6.66 NM", "250.00 m".
	[[nodiscard]] std::string FormatMeasuredLength(double metres, s100::geodesy::LengthUnit unit);

	// Square metres below a square kilometre ("5234.00 m²"), square kilometres from there on
	// ("1.234 km²" below ten, "37.26 km²" above).
	[[nodiscard]] std::string FormatMeasuredArea(double squareMetres);

	// "045°": three digits, as a bearing is written.
	[[nodiscard]] std::string FormatMeasuredBearing(double degrees);

	// Draws a measured line: the legs, a ring about every position and, at the end of every leg, the
	// length of the line up to there. With `next` (where the pointer is while the line is still
	// being laid) a further leg is drawn to it, labelled with its own length and bearing.
	void DrawMeasuredLine(s100::render::IRenderer& renderer, Scaler& scaler,
		std::span<const s100::geodesy::Position> positions, s100::geodesy::LengthUnit unit,
		std::optional<s100::geodesy::Position> next = std::nullopt);

	// Draws a measured area: the polygon filled and outlined, its area written at its middle.
	// With `next` the polygon is the one that the pointer would close. Fewer than three corners
	// draw as the line laid so far.
	void DrawMeasuredArea(s100::render::IRenderer& renderer, Scaler& scaler,
		std::span<const s100::geodesy::Position> ring,
		std::optional<s100::geodesy::Position> next = std::nullopt);
}
