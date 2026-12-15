#pragma once
// A planned route drawn over the chart: the scene of a route (Route/RouteScene.h) on the
// renderer of a view, in device pixels, with the values of Route/RouteStyle.h. Over the chart,
// under own ship.
//
// A view keeps the route (or a RouteEditSession), asks for its scene and hands it here every
// time it draws. The colours are those of the chart's palette where it has the route tokens
// (PLRTE, APLRT, CHGRD, CHBLK).
#include "IRenderer.h"

#include "../Route/RouteEdit.h"
#include "../Route/RouteScene.h"
#include "../Route/RouteStyle.h"

#include <optional>
#include <span>

class Scaler;

namespace s100::render
{
	class ColorPalette;
}

namespace GISLibrary
{
	struct RouteDrawOptions
	{
		// The waypoint the user has selected, drawn heavier.
		std::optional<std::size_t> selected;
		// Under way, the leg being sailed: index of the waypoint it reaches.
		std::optional<std::size_t> activeLeg;
		// The course, length and speed along each leg, and the names of the waypoints.
		bool labels = true;
		s100::route::RouteColours colours;
		s100::route::RouteStyle style;
	};

	// The colours of a route in a palette: its tokens where the palette has them, the fallback
	// colours for the rest.
	[[nodiscard]] s100::route::RouteColours RouteColoursOf(const s100::render::ColorPalette& palette, bool alternate = false);

	// Draws the items of a route scene in their order.
	void DrawRoute(s100::render::IRenderer& renderer, Scaler& scaler,
		std::span<const s100::route::RouteSceneItem> scene, const RouteDrawOptions& options = {});

	// Draws the guide of a route being laid: the line from the last waypoint to the pointer, a
	// ring at the pointer and the range, bearing and position read there.
	void DrawRouteGuide(s100::render::IRenderer& renderer, Scaler& scaler,
		const s100::route::RouteEditGuide& guide, const RouteDrawOptions& options = {});

	// Where a position is in a view, for the hit tests and the edit session of a route.
	[[nodiscard]] s100::route::RouteProjection RouteProjectionOf(Scaler& scaler);

	// The position at a pixel of a view.
	[[nodiscard]] s100::route::Position RoutePositionAt(Scaler& scaler, double deviceX, double deviceY);
}
