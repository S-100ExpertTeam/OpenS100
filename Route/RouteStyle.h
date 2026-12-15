#pragma once
// How a planned route looks, as values: the colour tokens of a chart's palette it is drawn in
// and what is drawn where no palette has them, the widths, dashes and radii. A view turns the
// values into the strokes of its renderer.
//
// From opens100-web packages/openlayers/src/route-layer.ts (styleOf, FALLBACK).
#include <cmath>
#include <cstdint>

namespace s100::route
{
	struct RouteRgb
	{
		std::uint8_t r = 0;
		std::uint8_t g = 0;
		std::uint8_t b = 0;

		friend bool operator==(const RouteRgb&, const RouteRgb&) = default;
	};

	// The colour tokens of an S-101 portrayal catalogue a route is drawn in.
	inline constexpr const char* kRouteTokenPlanned = "PLRTE";     // the planned route
	inline constexpr const char* kRouteTokenAlternate = "APLRT";   // the alternate route
	inline constexpr const char* kRouteTokenLimit = "CHGRD";       // the corridor, action points
	inline constexpr const char* kRouteTokenLabel = "CHBLK";       // texts

	struct RouteColours
	{
		RouteRgb route{ 214, 63, 36 };     // S-52 planned route red
		RouteRgb limit{ 118, 140, 151 };
		RouteRgb label{ 18, 24, 31 };
		RouteRgb halo{ 255, 255, 255 };    // behind lines and texts, so that they read over a chart
	};

	// The colours where no palette is loaded; the alternate route is orange.
	[[nodiscard]] constexpr RouteColours FallbackRouteColours(bool alternate = false)
	{
		RouteColours colours;
		if (alternate)
		{
			colours.route = { 227, 128, 57 };
		}
		return colours;
	}

	// Widths and radii in device pixels; dashes as ink and gap in device pixels.
	struct RouteStyle
	{
		float casingWidth = 5.0f;            // the halo under a leg
		float casingAlpha = 0.75f;
		float legWidth = 2.0f;
		float activeLegWidth = 3.5f;         // the leg being sailed
		float legDash[2] = { 14.0f, 7.0f };
		float turnWidth = 2.0f;
		float turnAlpha = 0.6f;
		float turnDash[2] = { 4.0f, 4.0f };
		float limitWidth = 1.0f;
		float limitAlpha = 0.9f;
		float limitDash[2] = { 2.0f, 3.0f };
		float waypointRadius = 5.5f;
		float waypointWidth = 2.0f;
		float selectedWaypointRadius = 7.0f;
		float selectedWaypointWidth = 3.0f;
		float selectedRingRadius = 11.0f;    // a second ring about the selected waypoint
		float selectedRingWidth = 2.0f;
		float selectedRingAlpha = 0.6f;
		float waypointFillAlpha = 0.85f;     // white inside the ring
		float actionPointRadius = 5.5f;
		float actionRadiusWidth = 1.5f;
		float actionRadiusDash[2] = { 2.0f, 4.0f };
		float actionRadiusFillAlpha = 0.08f;
		float textSize = 12.0f;
		float labelOffset = 10.0f;           // of the two lines of a leg label, either side of the leg
		float waypointLabelOffset = 9.0f;    // of a waypoint's label, below it
		float guideWidth = 2.0f;             // the line to the pointer while a route is being laid
		float guideDash[2] = { 4.0f, 8.0f };
		float guideRadius = 5.0f;
	};

	// The angle a leg label is turned by, clockwise in degrees, so that it runs along the leg and
	// is read from the left: a course past south is turned round, so that the text is not upside
	// down. `viewRotation` is how far the view is turned, clockwise in degrees.
	[[nodiscard]] inline double LegLabelRotation(double bearing, double viewRotation)
	{
		double rotation = std::fmod(std::fmod(bearing + viewRotation, 360.0) + 360.0, 360.0) - 90.0;
		if (rotation > 90.0)
		{
			rotation -= 180.0;
		}
		return rotation;
	}
}
