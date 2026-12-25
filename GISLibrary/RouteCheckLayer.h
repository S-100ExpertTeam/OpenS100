#pragma once
// What a route check found, drawn over the chart and under the route: the parts of the flagged
// geometry that lie inside the corridors (RouteCheck.h), in the colour of their highlight style.
// Wide and see-through, so that the feature under a highlight can still be read.
//
// From opens100-web packages/openlayers/src/route-layer.ts (the `highlight` features).

#include "IRenderer.h"
#include "RouteCheck.h"

class Scaler;

namespace GISLibrary
{
	struct RouteCheckColours
	{
		s100::render::ColorF alarm{ 235 / 255.0f, 30 / 255.0f, 30 / 255.0f, 1.0f };    // AlarmHighlight
		s100::render::ColorF caution{ 245 / 255.0f, 200 / 255.0f, 0.0f, 1.0f };         // every other style
	};

	// Draws the highlights of every leg; an alert the mariner switched the highlight of off is
	// left out. The most urgent alert is drawn last, over the others.
	void DrawRouteCheck(s100::render::IRenderer& renderer, Scaler& scaler, const s100::route::RouteCheckResult& check,
		const RouteCheckColours& colours = {});
}
