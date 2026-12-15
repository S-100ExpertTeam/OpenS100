#include "RouteHitTest.h"

#include <algorithm>
#include <cmath>

namespace s100::route
{
	namespace
	{
		double distanceToSegment(RoutePixel p, RoutePixel a, RoutePixel b)
		{
			const double dx = b.x - a.x;
			const double dy = b.y - a.y;
			const double span = dx * dx + dy * dy;
			double t = span > 0.0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / span : 0.0;
			t = std::clamp(t, 0.0, 1.0);
			return std::hypot(p.x - (a.x + t * dx), p.y - (a.y + t * dy));
		}
	}

	std::optional<RouteHit> HitTestRoute(std::span<const RouteSceneItem> scene, RoutePixel pixel,
		const RouteProjection& project, std::span<const RouteSceneKind> kinds, double tolerance)
	{
		std::optional<RouteHit> nearest;
		for (const RouteSceneItem& item : scene)
		{
			if (item.kind == RouteSceneKind::LegLabel || std::find(kinds.begin(), kinds.end(), item.kind) == kinds.end())
			{
				continue;
			}

			double distance = -1.0;
			std::optional<RoutePixel> previous;
			for (const Position& position : item.positions)
			{
				const auto at = project(position);
				if (!at)
				{
					previous.reset();
					continue;
				}
				const double here = previous ? distanceToSegment(pixel, *previous, *at) : std::hypot(pixel.x - at->x, pixel.y - at->y);
				if (distance < 0.0 || here < distance)
				{
					distance = here;
				}
				previous = at;
			}
			if (distance < 0.0 || distance > tolerance)
			{
				continue;
			}
			if (!nearest || distance < nearest->distance)
			{
				nearest = RouteHit{ item.kind, item.index, distance };
			}
		}
		return nearest;
	}
}
