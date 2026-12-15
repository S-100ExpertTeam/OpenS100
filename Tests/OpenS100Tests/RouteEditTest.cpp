// Laying and changing a route with the pointer and the keys (Route/RouteEdit.h).
#include <gtest/gtest.h>

#include "Route/RouteEdit.h"
#include "RouteTestSupport.h"

#include <algorithm>

using namespace s100::route;
using namespace route_test;

namespace
{
	const Position kOrigin = At(37, 126.5);

	// A hundred pixels to the minute of latitude, north up, the origin at (500, 500).
	std::optional<RoutePixel> Project(Position position)
	{
		return RoutePixel{ (position.lon - kOrigin.lon) * 6000.0 + 500.0, (kOrigin.lat - position.lat) * 6000.0 + 500.0 };
	}

	// The pointer at a pixel of that view.
	RoutePointer Pointer(double x, double y)
	{
		RoutePointer pointer;
		pointer.pixel = { x, y };
		pointer.position = At(kOrigin.lat - (y - 500.0) / 6000.0, kOrigin.lon + (x - 500.0) / 6000.0);
		return pointer;
	}

	// North three minutes, then east six: waypoints at (500, 500), (500, 200) and (1100, 200).
	Route Dogleg()
	{
		return { StartAt(Pointer(500, 500).position), MiddleAt(Pointer(500, 200).position, 0.5), EndAt(Pointer(1100, 200).position) };
	}

	// A session and what it told its host.
	struct Host
	{
		int changes = 0;
		Route last;
		std::vector<std::optional<std::size_t>> selections;
		std::vector<RouteEditMode> modes;
		RouteEditSession session;

		Host() : session(Options())
		{
		}

		RouteEditSession::Options Options()
		{
			RouteEditSession::Options options;
			options.project = Project;
			options.onChange = [this](const Route& route) { changes++; last = route; };
			options.onSelect = [this](std::optional<std::size_t> index) { selections.push_back(index); };
			options.onModeChange = [this](RouteEditMode mode) { modes.push_back(mode); };
			return options;
		}
	};

	std::vector<std::string> Ids(const std::vector<RouteMenuItem>& items)
	{
		std::vector<std::string> ids;
		for (const auto& item : items)
		{
			ids.push_back(item.id);
		}
		return ids;
	}

	const RouteMenuItem& Item(const std::vector<RouteMenuItem>& items, const std::string& id)
	{
		return *std::find_if(items.begin(), items.end(), [&](const RouteMenuItem& item) { return item.id == id; });
	}
}

TEST(RouteEdit, PutsAWaypointDownAtEveryClickWhileAppending)
{
	Host host;
	auto& session = host.session;
	session.SetMode(RouteEditMode::Append);
	session.Click(Pointer(500, 500));
	EXPECT_EQ(Types(session.CurrentRoute()), std::vector{ WaypointType::Start });
	session.Click(Pointer(500, 200));
	session.Click(Pointer(1100, 200));

	EXPECT_EQ(host.changes, 3);
	EXPECT_EQ(host.last, session.CurrentRoute());
	EXPECT_EQ(Types(session.CurrentRoute()), (std::vector{ WaypointType::Start, WaypointType::Intermediate, WaypointType::End }));
	EXPECT_EQ(session.CurrentRoute()[2].position, Pointer(1100, 200).position);
	EXPECT_TRUE(ValidateRoute(session.CurrentRoute()).empty());

	// A second click on the last waypoint adds nothing.
	session.Click(Pointer(1100, 200));
	EXPECT_EQ(host.changes, 3);
}

TEST(RouteEdit, GivesNewWaypointsTheDefaultsOfTheSession)
{
	Host host;
	RouteDefaults defaults;
	defaults.speed = 12.0;
	defaults.xtl = 0.2;
	defaults.radius = 0.3;
	host.session.SetDefaults(defaults);
	host.session.SetMode(RouteEditMode::Append);
	host.session.Click(Pointer(500, 500));
	host.session.Click(Pointer(500, 200));
	host.session.Click(Pointer(1100, 200));
	const Route& route = host.session.CurrentRoute();
	EXPECT_EQ(route[1].speed, 12.0);
	EXPECT_EQ(route[1].xtlPort, 0.2);
	EXPECT_EQ(route[1].radius, 0.3);
	EXPECT_EQ(route[2].speed, 12.0);
}

TEST(RouteEdit, GuidesFromTheLastWaypointToThePointerWhileAppending)
{
	Host host;
	auto& session = host.session;
	session.SetMode(RouteEditMode::Append);
	session.PointerMove(Pointer(500, 500));
	ASSERT_TRUE(session.Guide().has_value());
	EXPECT_FALSE(session.Guide()->from.has_value());
	EXPECT_EQ(session.Guide()->tip, FormatRoutePosition(Pointer(500, 500).position));

	session.Click(Pointer(500, 500));
	session.PointerMove(Pointer(500, 200));
	ASSERT_TRUE(session.Guide().has_value());
	EXPECT_EQ(session.Guide()->from, Pointer(500, 500).position);
	EXPECT_EQ(session.Guide()->to, Pointer(500, 200).position);
	// Three minutes of latitude due north, over the position.
	EXPECT_TRUE(session.Guide()->tip.starts_with("3.00 NM  000")) << session.Guide()->tip;
	EXPECT_TRUE(session.Guide()->tip.ends_with("\n" + FormatRoutePosition(Pointer(500, 200).position)));

	session.SetMode(RouteEditMode::Edit);
	EXPECT_FALSE(session.Guide().has_value());
	session.PointerMove(Pointer(600, 300));
	EXPECT_FALSE(session.Guide().has_value());
}

TEST(RouteEdit, StopsAppendingAtADoubleClickARightClickOrEscape)
{
	Host host;
	auto& session = host.session;
	session.SetMode(RouteEditMode::Append);
	session.DoubleClick(Pointer(500, 500));
	EXPECT_EQ(session.Mode(), RouteEditMode::Edit);

	session.SetMode(RouteEditMode::Append);
	EXPECT_TRUE(session.ContextMenu(Pointer(500, 500)).empty());
	EXPECT_EQ(session.Mode(), RouteEditMode::Edit);

	session.SetMode(RouteEditMode::Append);
	EXPECT_TRUE(session.Key(RouteEditKey::Escape));
	EXPECT_EQ(session.Mode(), RouteEditMode::Edit);
	EXPECT_TRUE(session.Key(RouteEditKey::Escape));
	EXPECT_EQ(session.Mode(), RouteEditMode::None);
	EXPECT_FALSE(session.Key(RouteEditKey::Escape));

	using enum RouteEditMode;
	EXPECT_EQ(host.modes, (std::vector{ Append, Edit, Append, Edit, Append, Edit, None }));
}

TEST(RouteEdit, SelectsTheWaypointClickedAndClearsElsewhere)
{
	Host host;
	auto& session = host.session;
	session.SetRoute(Dogleg());
	session.Click(Pointer(500, 200));
	EXPECT_FALSE(session.SelectedIndex().has_value());   // not editing

	session.SetMode(RouteEditMode::Edit);
	session.Click(Pointer(504, 197));
	EXPECT_EQ(session.SelectedIndex(), 1u);
	session.Click(Pointer(800, 400));
	EXPECT_FALSE(session.SelectedIndex().has_value());
	EXPECT_EQ(host.selections, (std::vector<std::optional<std::size_t>>{ 1u, std::nullopt }));
	EXPECT_EQ(host.changes, 0);
}

TEST(RouteEdit, TakesTheSelectedWaypointOffWithDeleteOrBackspace)
{
	Host host;
	auto& session = host.session;
	session.SetRoute(Dogleg());
	session.SetMode(RouteEditMode::Edit);
	EXPECT_FALSE(session.Key(RouteEditKey::Delete));

	session.Select(1);
	EXPECT_TRUE(session.Key(RouteEditKey::Backspace));
	EXPECT_EQ(host.changes, 1);
	EXPECT_EQ(Types(session.CurrentRoute()), (std::vector{ WaypointType::Start, WaypointType::End }));
	EXPECT_FALSE(session.SelectedIndex().has_value());

	session.Select(1);
	EXPECT_TRUE(session.Key(RouteEditKey::Delete));
	EXPECT_EQ(Types(session.CurrentRoute()), std::vector{ WaypointType::Start });
}

TEST(RouteEdit, DropsASelectionTheRouteNoLongerHas)
{
	Host host;
	auto& session = host.session;
	session.SetRoute(Dogleg());
	session.SetMode(RouteEditMode::Edit);
	session.Select(2);
	session.SetRoute({ StartAt(Pointer(500, 500).position), EndAt(Pointer(500, 200).position) });
	EXPECT_FALSE(session.SelectedIndex().has_value());
}

TEST(RouteEdit, MovesAWaypointByDraggingIt)
{
	Host host;
	auto& session = host.session;
	const Route before = Dogleg();
	session.SetRoute(before);

	EXPECT_FALSE(session.DragStart(Pointer(500, 200)));   // not editing
	session.SetMode(RouteEditMode::Edit);
	EXPECT_FALSE(session.DragStart(Pointer(800, 400)));   // nothing there
	ASSERT_TRUE(session.DragStart(Pointer(502, 201)));
	ASSERT_TRUE(session.Drag().has_value());
	EXPECT_FALSE(session.Drag()->leg);
	EXPECT_EQ(session.Drag()->index, 1u);

	// Within the threshold nothing has moved yet.
	session.DragMove(Pointer(503, 202));
	EXPECT_EQ(session.PreviewRoute(), before);

	session.DragMove(Pointer(450, 150));
	EXPECT_EQ(session.PreviewRoute()[1].position, Pointer(450, 150).position);
	EXPECT_EQ(session.CurrentRoute(), before);
	EXPECT_EQ(host.changes, 0);
	// The scene follows the drag.
	const auto scene = session.Scene();
	const auto moved = std::find_if(scene.begin(), scene.end(), [](const RouteSceneItem& item) { return item.kind == RouteSceneKind::Waypoint && item.index == 1; });
	ASSERT_NE(moved, scene.end());
	EXPECT_EQ(moved->positions[0], Pointer(450, 150).position);

	session.DragEnd(Pointer(440, 140));
	EXPECT_FALSE(session.Drag().has_value());
	EXPECT_EQ(host.changes, 1);
	EXPECT_EQ(session.CurrentRoute()[1].position, Pointer(440, 140).position);
	EXPECT_EQ(session.CurrentRoute()[1].radius, before[1].radius);
	EXPECT_EQ(session.SelectedIndex(), 1u);
}

TEST(RouteEdit, PullsANewWaypointOutOfALeg)
{
	Host host;
	auto& session = host.session;
	session.SetRoute(Dogleg());
	session.SetMode(RouteEditMode::Edit);
	ASSERT_TRUE(session.DragStart(Pointer(503, 350)));
	EXPECT_TRUE(session.Drag()->leg);
	EXPECT_EQ(session.Drag()->index, 1u);

	session.DragMove(Pointer(560, 350));
	EXPECT_EQ(session.PreviewRoute().size(), 4u);
	EXPECT_EQ(session.CurrentRoute().size(), 3u);

	session.DragEnd(Pointer(560, 350));
	const Route& route = session.CurrentRoute();
	ASSERT_EQ(route.size(), 4u);
	EXPECT_EQ(route[1].position, Pointer(560, 350).position);
	EXPECT_EQ(Types(route), (std::vector{ WaypointType::Start, WaypointType::Intermediate, WaypointType::Intermediate, WaypointType::End }));
	EXPECT_EQ(host.changes, 1);
	EXPECT_EQ(session.SelectedIndex(), 1u);
}

TEST(RouteEdit, TakesAPressAndReleaseInOnePlaceForAClick)
{
	Host host;
	auto& session = host.session;
	session.SetRoute(Dogleg());
	session.SetMode(RouteEditMode::Edit);
	ASSERT_TRUE(session.DragStart(Pointer(1100, 200)));
	session.DragEnd(Pointer(1101, 200));
	EXPECT_EQ(session.SelectedIndex(), 2u);
	EXPECT_EQ(host.changes, 0);

	// On a leg it clears the selection.
	ASSERT_TRUE(session.DragStart(Pointer(500, 350)));
	session.DragEnd(Pointer(500, 350));
	EXPECT_FALSE(session.SelectedIndex().has_value());
	EXPECT_EQ(host.changes, 0);
}

TEST(RouteEdit, LetsGoOfADragAtEscape)
{
	Host host;
	auto& session = host.session;
	const Route before = Dogleg();
	session.SetRoute(before);
	session.SetMode(RouteEditMode::Edit);
	ASSERT_TRUE(session.DragStart(Pointer(500, 200)));
	session.DragMove(Pointer(400, 100));
	EXPECT_TRUE(session.Key(RouteEditKey::Escape));
	EXPECT_FALSE(session.Drag().has_value());
	EXPECT_EQ(session.Mode(), RouteEditMode::Edit);
	session.DragEnd(Pointer(400, 100));
	EXPECT_EQ(session.CurrentRoute(), before);
	EXPECT_EQ(host.changes, 0);
}

TEST(RouteEdit, OffersToDeleteAWaypointAndToCarryOnFromTheLast)
{
	Host host;
	auto& session = host.session;
	session.SetRoute(Dogleg());
	EXPECT_TRUE(session.ContextMenu(Pointer(500, 200)).empty());   // not editing
	session.SetMode(RouteEditMode::Edit);

	const auto last = session.ContextMenu(Pointer(1100, 200));
	EXPECT_EQ(Ids(last), (std::vector<std::string>{ "delete-waypoint", "append-after" }));
	EXPECT_EQ(last[0].label, "Delete WP 3");
	EXPECT_EQ(session.SelectedIndex(), 2u);
	Item(last, "append-after").run();
	EXPECT_EQ(session.Mode(), RouteEditMode::Append);

	session.SetMode(RouteEditMode::Edit);
	const auto middle = session.ContextMenu(Pointer(500, 200));
	EXPECT_EQ(Ids(middle), std::vector<std::string>{ "delete-waypoint" });
	Item(middle, "delete-waypoint").run();
	EXPECT_EQ(session.CurrentRoute().size(), 2u);
	EXPECT_EQ(host.changes, 1);
}

TEST(RouteEdit, OffersToPutAWaypointIntoTheLegUnderThePointer)
{
	Host host;
	auto& session = host.session;
	session.SetRoute(Dogleg());
	session.SetMode(RouteEditMode::Edit);
	EXPECT_TRUE(session.ContextMenu(Pointer(800, 400)).empty());

	const auto items = session.ContextMenu(Pointer(800, 203));
	ASSERT_EQ(Ids(items), std::vector<std::string>{ "insert-waypoint" });
	items[0].run();
	const Route& route = session.CurrentRoute();
	ASSERT_EQ(route.size(), 4u);
	EXPECT_EQ(route[2].position, Pointer(800, 203).position);
	EXPECT_EQ(session.SelectedIndex(), 2u);
	EXPECT_EQ(host.changes, 1);
}

TEST(RouteEdit, KeepsAPositionOnTheChart)
{
	EXPECT_EQ(NormalizeRoutePosition(At(37, 190)), At(37, -170));
	EXPECT_EQ(NormalizeRoutePosition(At(37, -190)), At(37, 170));
	EXPECT_EQ(NormalizeRoutePosition(At(37, 180)), At(37, -180));
	EXPECT_EQ(NormalizeRoutePosition(At(95, 10)), At(89.5, 10));
	EXPECT_EQ(NormalizeRoutePosition(At(-95, 10)), At(-89.5, 10));
}
