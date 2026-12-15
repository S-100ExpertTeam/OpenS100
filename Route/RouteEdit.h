#pragma once
// Laying and changing a route on a chart: what the clicks, drags and keys of a view mean.
//
// Two ways of working, one at a time. Appending: each click puts the next waypoint down, with
// a guide line from the last one and its range and bearing at the pointer; a double click, a
// right click or Escape stops. Editing: a waypoint is dragged to move it, a leg is dragged to
// put a waypoint into it, a click selects a waypoint and Backspace or Delete takes it off; a
// right click offers the same on a menu, and on the last waypoint, to carry the route on.
//
// The session holds no route of its own to keep: the host gives it the route with SetRoute and
// is handed every change through onChange. It knows positions and device pixels only; the host
// says where a position is in its view (RouteProjection), turns its own mouse and key messages
// into the calls here, and draws the guide and the route being dragged.
//
// From opens100-web packages/openlayers/src/route-editor.ts, lowered out of the map library as
// docs/plans/route-edit-core-plan.md has it.
#include "RouteHitTest.h"
#include "RouteScene.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace s100::route
{
	enum class RouteEditMode { None, Append, Edit };

	enum class RouteEditKey { Escape, Delete, Backspace };

	// Where the pointer is: on the chart and in the view.
	struct RoutePointer
	{
		Position position;
		RoutePixel pixel;
	};

	// An entry of the menu a right click offers.
	struct RouteMenuItem
	{
		std::string id;      // "delete-waypoint", "append-after", "insert-waypoint"
		std::string label;
		std::function<void()> run;
	};

	// While appending: the line from the last waypoint to the pointer, and what is read there.
	struct RouteEditGuide
	{
		std::optional<Position> from;   // the last waypoint; none before the first
		Position to;
		std::string tip;                // "1.23 NM  045 deg" over the position
	};

	// What is being dragged: a waypoint to a new place, or a new waypoint out of a leg.
	struct RouteEditDrag
	{
		bool leg = false;        // a waypoint is being pulled out of the leg that reaches `index`
		std::size_t index = 0;
		Position position;
	};

	class RouteEditSession
	{
	public:
		struct Options
		{
			RouteDefaults defaults;
			RouteProjection project;
			// Every change to the route, as a new route.
			std::function<void(const Route&)> onChange;
			std::function<void(std::optional<std::size_t>)> onSelect;
			std::function<void(RouteEditMode)> onModeChange;
		};

		explicit RouteEditSession(Options options);

		[[nodiscard]] RouteEditMode Mode() const { return mode; }
		[[nodiscard]] std::optional<std::size_t> SelectedIndex() const { return selected; }
		[[nodiscard]] const Route& CurrentRoute() const { return route; }
		[[nodiscard]] const std::vector<ActionPoint>& ActionPoints() const { return actionPoints; }

		// What a new leg or turn gets from now on.
		void SetDefaults(const RouteDefaults& defaults) { options.defaults = defaults; }
		void SetRoute(Route route);
		void SetRoute(Route route, std::vector<ActionPoint> actionPoints);
		void SetMode(RouteEditMode mode);
		void Select(std::optional<std::size_t> index);
		// Takes the selected waypoint off the route.
		void DeleteSelected();

		// A click that was not a drag.
		void Click(const RoutePointer& at);
		void DoubleClick(const RoutePointer& at);
		void PointerMove(const RoutePointer& at);

		// The button went down. True when a waypoint or a leg was taken hold of: the host then
		// leaves its map where it is and hands the moves and the release here.
		bool DragStart(const RoutePointer& at);
		void DragMove(const RoutePointer& at);
		void DragEnd(const RoutePointer& at);
		void DragCancel();

		// What a right click at the pointer offers; nothing where there is nothing to offer.
		// While appending, a right click ends the appending and offers nothing.
		[[nodiscard]] std::vector<RouteMenuItem> ContextMenu(const RoutePointer& at);

		// True when the key was used.
		bool Key(RouteEditKey key);

		[[nodiscard]] const std::optional<RouteEditGuide>& Guide() const { return guide; }
		[[nodiscard]] const std::optional<RouteEditDrag>& Drag() const { return drag; }

		// The route as it would be if the drag ended where it is; the route itself with no drag.
		[[nodiscard]] Route PreviewRoute() const;

		// The scene of the route (of the preview while something is dragged).
		[[nodiscard]] std::vector<RouteSceneItem> Scene() const;

	private:
		Options options;
		RouteEditMode mode = RouteEditMode::None;
		Route route;
		std::vector<ActionPoint> actionPoints;
		std::vector<RouteSceneItem> scene;
		std::optional<std::size_t> selected;
		std::optional<RouteEditGuide> guide;
		std::optional<RouteEditDrag> drag;
		RoutePixel dragFrom;
		bool dragMoved = false;

		void Change(Route changed);
		[[nodiscard]] std::optional<RouteHit> Hit(RoutePixel pixel, std::initializer_list<RouteSceneKind> kinds, double tolerance) const;
	};

	// A position as a route keeps it: the longitude brought to [-180, 180), the latitude kept
	// short of the poles.
	[[nodiscard]] Position NormalizeRoutePosition(Position position);
}
