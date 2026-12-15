#pragma once
// What of a route lies under a pixel of a view. Measured in device pixels on the items of a
// route scene, so that the tolerance is the same everywhere and no map library is asked.
#include "RouteScene.h"

#include <functional>
#include <optional>
#include <span>

namespace s100::route
{
	struct RoutePixel
	{
		double x = 0.0;
		double y = 0.0;
	};

	// Where a position is in the view; nothing for one the view cannot show.
	using RouteProjection = std::function<std::optional<RoutePixel>(Position)>;

	struct RouteHit
	{
		RouteSceneKind kind = RouteSceneKind::Waypoint;
		std::size_t index = 0;
		double distance = 0.0;   // device pixels from the pixel to the item
	};

	// The item of the given kinds nearest to the pixel, within `tolerance` device pixels. A
	// waypoint or an action point is its position; a leg, a limit, a turn and an action radius
	// are their lines. A leg label is never hit.
	[[nodiscard]] std::optional<RouteHit> HitTestRoute(std::span<const RouteSceneItem> scene, RoutePixel pixel,
		const RouteProjection& project, std::span<const RouteSceneKind> kinds, double tolerance = 6.0);
}
