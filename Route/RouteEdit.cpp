#include "RouteEdit.h"

#include <algorithm>
#include <cmath>

namespace s100::route
{
	namespace
	{
		// A press and a release this close together are a click, not a drag.
		constexpr double kDragThreshold = 3.0;
		constexpr double kWaypointTolerance = 10.0;
		constexpr double kLegTolerance = 8.0;
	}

	Position NormalizeRoutePosition(Position position)
	{
		Position normal;
		// A longitude already on the chart is kept to the last bit.
		normal.lon = position.lon >= -180.0 && position.lon < 180.0
			? position.lon
			: std::fmod(std::fmod(position.lon + 180.0, 360.0) + 360.0, 360.0) - 180.0;
		normal.lat = std::clamp(position.lat, -89.5, 89.5);
		return normal;
	}

	RouteEditSession::RouteEditSession(Options options) : options(std::move(options))
	{
	}

	void RouteEditSession::SetRoute(Route changed)
	{
		route = std::move(changed);
		scene = BuildRouteScene(route, actionPoints);
		if (selected && *selected >= route.size())
		{
			Select(std::nullopt);
		}
	}

	void RouteEditSession::SetRoute(Route changed, std::vector<ActionPoint> points)
	{
		actionPoints = std::move(points);
		SetRoute(std::move(changed));
	}

	void RouteEditSession::SetMode(RouteEditMode changed)
	{
		if (mode == changed)
		{
			return;
		}
		mode = changed;
		guide.reset();
		drag.reset();
		if (mode != RouteEditMode::Edit)
		{
			Select(std::nullopt);
		}
		if (options.onModeChange)
		{
			options.onModeChange(mode);
		}
	}

	void RouteEditSession::Select(std::optional<std::size_t> index)
	{
		if (selected == index)
		{
			return;
		}
		selected = index;
		if (options.onSelect)
		{
			options.onSelect(index);
		}
	}

	void RouteEditSession::DeleteSelected()
	{
		if (!selected)
		{
			return;
		}
		const std::size_t index = *selected;
		Select(std::nullopt);
		if (auto changed = DeleteWaypoint(route, index, options.defaults))
		{
			Change(std::move(*changed));
		}
	}

	void RouteEditSession::Change(Route changed)
	{
		SetRoute(std::move(changed));
		if (options.onChange)
		{
			options.onChange(route);
		}
	}

	std::optional<RouteHit> RouteEditSession::Hit(RoutePixel pixel, std::initializer_list<RouteSceneKind> kinds, double tolerance) const
	{
		if (!options.project)
		{
			return std::nullopt;
		}
		return HitTestRoute(scene, pixel, options.project, std::span<const RouteSceneKind>(kinds.begin(), kinds.size()), tolerance);
	}

	void RouteEditSession::Click(const RoutePointer& at)
	{
		if (mode == RouteEditMode::Append)
		{
			const Position position = NormalizeRoutePosition(at.position);
			if (!route.empty() && route.back().position == position)
			{
				return;
			}
			if (auto changed = AppendWaypoint(route, position, options.defaults))
			{
				Change(std::move(*changed));
			}
			return;
		}
		if (mode == RouteEditMode::Edit)
		{
			const auto hit = Hit(at.pixel, { RouteSceneKind::Waypoint }, kWaypointTolerance);
			Select(hit ? std::optional<std::size_t>(hit->index) : std::nullopt);
		}
	}

	void RouteEditSession::DoubleClick(const RoutePointer&)
	{
		// The double click ends the route.
		if (mode == RouteEditMode::Append)
		{
			SetMode(RouteEditMode::Edit);
		}
	}

	void RouteEditSession::PointerMove(const RoutePointer& at)
	{
		if (mode != RouteEditMode::Append)
		{
			guide.reset();
			return;
		}
		RouteEditGuide next;
		next.to = NormalizeRoutePosition(at.position);
		next.tip = FormatRoutePosition(next.to);
		if (!route.empty())
		{
			next.from = route.back().position;
			const auto leg = RhumbLegBetween(*next.from, next.to);
			next.tip = FormatRouteDistance(leg.distance) + "  " + FormatRouteBearing(leg.bearing) + "\n" + next.tip;
		}
		guide = std::move(next);
	}

	bool RouteEditSession::DragStart(const RoutePointer& at)
	{
		drag.reset();
		if (mode != RouteEditMode::Edit)
		{
			return false;
		}
		const auto waypoint = Hit(at.pixel, { RouteSceneKind::Waypoint }, kWaypointTolerance);
		const auto hit = waypoint ? waypoint : Hit(at.pixel, { RouteSceneKind::Leg }, kLegTolerance);
		if (!hit)
		{
			return false;
		}
		RouteEditDrag taken;
		taken.leg = hit->kind == RouteSceneKind::Leg;
		taken.index = hit->index;
		taken.position = taken.leg ? NormalizeRoutePosition(at.position) : route[hit->index].position;
		drag = taken;
		dragFrom = at.pixel;
		dragMoved = false;
		return true;
	}

	void RouteEditSession::DragMove(const RoutePointer& at)
	{
		if (!drag)
		{
			return;
		}
		if (!dragMoved && std::hypot(at.pixel.x - dragFrom.x, at.pixel.y - dragFrom.y) < kDragThreshold)
		{
			return;
		}
		dragMoved = true;
		drag->position = NormalizeRoutePosition(at.position);
	}

	void RouteEditSession::DragEnd(const RoutePointer& at)
	{
		if (!drag)
		{
			return;
		}
		DragMove(at);
		const RouteEditDrag ended = *drag;
		const bool moved = dragMoved;
		drag.reset();
		if (!moved)
		{
			// A click: a waypoint is selected, anything else clears the selection.
			Select(ended.leg ? std::nullopt : std::optional<std::size_t>(ended.index));
			return;
		}
		if (ended.leg)
		{
			if (auto changed = InsertWaypoint(route, ended.index, ended.position, options.defaults))
			{
				Change(std::move(*changed));
				Select(ended.index);
			}
			return;
		}
		if (ended.index < route.size())
		{
			Route changed = route;
			changed[ended.index].position = ended.position;
			Change(std::move(changed));
			Select(ended.index);
		}
	}

	void RouteEditSession::DragCancel()
	{
		drag.reset();
	}

	std::vector<RouteMenuItem> RouteEditSession::ContextMenu(const RoutePointer& at)
	{
		std::vector<RouteMenuItem> items;
		if (mode == RouteEditMode::None)
		{
			return items;
		}
		if (mode == RouteEditMode::Append)
		{
			SetMode(RouteEditMode::Edit);
			return items;
		}
		if (const auto waypoint = Hit(at.pixel, { RouteSceneKind::Waypoint }, kWaypointTolerance))
		{
			const std::size_t index = waypoint->index;
			Select(index);
			items.push_back({ "delete-waypoint", "Delete WP " + std::to_string(index + 1), [this] { DeleteSelected(); } });
			if (index + 1 == route.size())
			{
				items.push_back({ "append-after", "Add waypoints after", [this] { SetMode(RouteEditMode::Append); } });
			}
			return items;
		}
		if (const auto leg = Hit(at.pixel, { RouteSceneKind::Leg, RouteSceneKind::Limit }, kLegTolerance))
		{
			const std::size_t index = leg->index;
			const Position position = NormalizeRoutePosition(at.position);
			items.push_back({ "insert-waypoint", "Insert waypoint here", [this, index, position]
				{
					if (auto changed = InsertWaypoint(route, index, position, options.defaults))
					{
						Change(std::move(*changed));
						Select(index);
					}
				} });
		}
		return items;
	}

	bool RouteEditSession::Key(RouteEditKey key)
	{
		if (mode == RouteEditMode::None)
		{
			return false;
		}
		if (key == RouteEditKey::Escape)
		{
			if (drag)
			{
				DragCancel();
				return true;
			}
			SetMode(mode == RouteEditMode::Append ? RouteEditMode::Edit : RouteEditMode::None);
			return true;
		}
		if (mode == RouteEditMode::Edit && selected)
		{
			DeleteSelected();
			return true;
		}
		return false;
	}

	Route RouteEditSession::PreviewRoute() const
	{
		if (!drag || !dragMoved)
		{
			return route;
		}
		if (drag->leg)
		{
			return InsertWaypoint(route, drag->index, drag->position, options.defaults).value_or(route);
		}
		Route preview = route;
		if (drag->index < preview.size())
		{
			preview[drag->index].position = drag->position;
		}
		return preview;
	}

	std::vector<RouteSceneItem> RouteEditSession::Scene() const
	{
		if (!drag || !dragMoved)
		{
			return scene;
		}
		return BuildRouteScene(PreviewRoute(), actionPoints);
	}
}
