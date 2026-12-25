#pragma once
// What a route check found, drawn over the chart and under the route: the parts of the flagged
// geometry that lie inside the corridors (RouteCheck.h).
//
// An alarm highlight (the safety contour) is the danger highlight of S-98 11.9.9 and D-3.4: a
// boundary and a see-through fill in the danger colour (DNGHL). Any other highlight is the
// indication highlight of S-98 11.9.6: the symbol INDHLT01 at a point and the line style
// INDHLT02 along a curve, where the catalogue of the renderer has them, and a see-through fill
// in their yellow (CHYLW).
//
// From opens100-web packages/openlayers/src/route-layer.ts (the `highlight` features).

#include "IRenderer.h"
#include "RouteCheck.h"

#include <string>

class Scaler;

namespace s100::render
{
	class ColorPalette;
}

namespace GISLibrary
{
	struct RouteCheckStyle
	{
		s100::render::ColorF alarm{ 235 / 255.0f, 30 / 255.0f, 30 / 255.0f, 1.0f };    // AlarmHighlight
		s100::render::ColorF caution{ 245 / 255.0f, 200 / 255.0f, 0.0f, 1.0f };         // every other style
		// The symbol and the line style of an indication highlight in the catalogue the renderer
		// draws with (INDHLT01, INDHLT02). Empty: a ring and a wide line in the caution colour.
		std::string indicationSymbol;
		std::string indicationLineStyle;
		// Pixels to a millimetre of the symbol, as the painter of a chart draws its symbols.
		float symbolScale = 5.0f;
	};

	// The colours of the highlights in a palette (DNGHL, CHYLW) where it has them.
	[[nodiscard]] RouteCheckStyle RouteCheckStyleOf(const s100::render::ColorPalette& palette);

	// Draws the highlights of every leg; an alert the mariner switched the highlight of off is
	// left out. The most urgent alert is drawn last, over the others.
	void DrawRouteCheck(s100::render::IRenderer& renderer, Scaler& scaler, const s100::route::RouteCheckResult& check,
		const RouteCheckStyle& style = {});
}
