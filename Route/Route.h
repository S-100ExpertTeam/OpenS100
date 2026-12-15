#pragma once
// A planned route: the waypoints, the legs between them and the schedule along them, each with
// the attributes S-421 (IEC 63173-1) gives it, so that a route read from or written to S-421 or
// RTZ is a mapping, not a conversion.
//
// A waypoint is one of three kinds. The first has nowhere it came from, so no leg; the last has
// nowhere it goes, so no turn; the ones between carry the leg that reaches them (speed and the
// cross-track limits either side) and the radius of the turn made at them. Editing keeps the
// kinds right: the end becomes an intermediate when another is appended after it, and so on.
//
// Legs are rhumb lines, which is what a loxodrome leg is; leg times are kept to the second, so
// that a schedule does not drift along a route.
//
// Units: nautical miles for the cross-track limits and the turn radius, knots for speed. S-421
// carries the limits in metres; the reader and the writer scale them.
//
// Ported from opens100-web packages/core/src/route/route.ts. Where that throws (an index out of
// range), the functions here give nothing back.
#include "ActionPoint.h"
#include "RtzModel.h"
#include "S421Model.h"

#include <optional>
#include <span>
#include <string>
#include <vector>

namespace s100::route
{
	enum class WaypointType { Start, Intermediate, End };

	struct Waypoint
	{
		WaypointType type = WaypointType::Start;
		// Unique within the route, kept through edits; an S-421 or RTZ file's own id where it came from one.
		std::string id;
		Position position;
		// 1-based sequence, as S-421 numbers waypoints; NormalizeRouteWaypointSequence keeps it right.
		std::optional<int> routeWaypointID;
		std::optional<std::string> name;
		std::optional<std::string> routeWaypointExternalReferenceID;
		std::optional<bool> routeWaypointFixed;
		// As read from a file; the `radius` of an intermediate waypoint is the one the route uses.
		std::optional<double> routeWaypointTurnRadius;
		std::vector<S421RouteExtension> routeWaypointExtensions;
		// The S-421 attributes of the leg that reaches this waypoint; not used by the first.
		std::optional<S421WaypointLeg> leg;
		std::optional<S421ScheduleElement> manualSchedule;
		std::optional<S421ScheduleElement> calculatedSchedule;
		std::optional<S421ScheduleElement> recommendedSchedule;
		std::optional<std::string> remark;

		// The leg that reaches the waypoint. Not used by the first waypoint.
		double speed = 0.0;          // knots
		// Cross-track limits, in nautical miles. MSC.530(106) 11.3.8 leaves them optional; a limit
		// of zero stands for none, which keeps the drawing and the checks simple.
		double xtlStarboard = 0.0;
		double xtlPort = 0.0;

		// The turn made at the waypoint, in nautical miles, up to 5. Not used by the first or the last.
		double radius = 0.0;

		// Whether a leg reaches the waypoint: every one but the first.
		[[nodiscard]] bool HasLeg() const { return type != WaypointType::Start; }
		[[nodiscard]] bool HasTurn() const { return type == WaypointType::Intermediate; }

		friend bool operator==(const Waypoint&, const Waypoint&) = default;
	};

	using Route = std::vector<Waypoint>;

	struct RoutePlan
	{
		std::string id;
		std::string name;
		TimePoint createdAt;
		TimePoint updatedAt;
		Route route;
		std::vector<ActionPoint> actionPoints;
		// What the file carried beyond the waypoints, when the plan came from one.
		std::optional<S421RouteMetadata> s421;
		std::optional<RtzRouteMetadata> rtz;
	};

	// What a new leg or turn gets until the planner says otherwise.
	struct RouteDefaults
	{
		double xtl = 0.5;     // nautical miles either side
		double speed = 5.0;   // knots
		double radius = 1.0;  // nautical miles
	};

	inline constexpr std::size_t kMinRouteLength = 2;
	inline constexpr double kMaxTurnRadius = 5.0;

	// A fresh id for a waypoint, an action point or a plan: a version 4 UUID.
	[[nodiscard]] std::string NewRouteId();

	// What is wrong with one waypoint on its own: its fields, not its place in the route.
	[[nodiscard]] std::vector<RouteIssue> ValidateWaypoint(const Waypoint& waypoint, const RoutePath& path = {});

	// What is wrong with the route: too short, the kinds out of order, a schedule where the first
	// waypoint cannot have one, or a field out of range. An empty list is a route that can be sailed.
	[[nodiscard]] std::vector<RouteIssue> ValidateRoute(std::span<const Waypoint> route);

	// Everything wrong with a plan: its route, its name and its action points.
	[[nodiscard]] std::vector<RouteIssue> ValidateRoutePlan(const RoutePlan& plan);

	// The issues as lines of text, "path: message".
	[[nodiscard]] std::string RouteIssueText(std::span<const RouteIssue> issues);

	// A waypoint of each kind, with an id of its own when none is given.
	[[nodiscard]] Waypoint NewStartWaypoint(Position position, std::string id = {});
	[[nodiscard]] Waypoint NewIntermediateWaypoint(Position position, double speed, double xtlPort, double xtlStarboard, double radius, std::string id = {});
	[[nodiscard]] Waypoint NewEndWaypoint(Position position, double speed, double xtlPort, double xtlStarboard, std::string id = {});

	// An empty plan with a fresh id, dated `at`.
	[[nodiscard]] RoutePlan NewRoutePlan(std::string name, Route route, TimePoint at);
	// The same, dated now.
	[[nodiscard]] RoutePlan NewRoutePlan(std::string name, Route route = {});

	// The route with routeWaypointID running 1, 2, 3... in order, and the schedules of each
	// waypoint numbered to match.
	[[nodiscard]] Route NormalizeRouteWaypointSequence(Route route);

	// The route with a waypoint added at the end. The first is a start, the second an end; from
	// the third on, the old end becomes an intermediate and the new end takes over its leg
	// parameters. Nothing when the last waypoint of a longer route is not an end.
	[[nodiscard]] std::optional<Route> AppendWaypoint(const Route& route, Position position, const RouteDefaults& defaults = {});

	// The route with an intermediate waypoint put in at `index`, on the leg that reached the
	// waypoint there; it takes that leg's speed and limits. Nothing for a route of fewer than two
	// waypoints or an index outside 1..size-1.
	[[nodiscard]] std::optional<Route> InsertWaypoint(const Route& route, std::size_t index, Position position, const RouteDefaults& defaults = {});

	// The route without the waypoint at `index`. Deleting the start makes the next waypoint the
	// start; deleting the end makes the one before it the end; a lone survivor is a start.
	// Nothing for an index out of range.
	[[nodiscard]] std::optional<Route> DeleteWaypoint(const Route& route, std::size_t index, const RouteDefaults& defaults = {});

	// The route sailed the other way. A leg's parameters belong to the waypoint it reaches, so
	// each moves one waypoint along; turn radii stay where the turns are.
	[[nodiscard]] Route ReverseRoute(const Route& route, const RouteDefaults& defaults = {});

	// A steady course and how far it is along it.
	struct RhumbLeg
	{
		double bearing = 0.0;    // degrees true, [0, 360)
		double distance = 0.0;   // nautical miles
	};

	// The rhumb line between two positions, in the units of a route.
	[[nodiscard]] RhumbLeg RhumbLegBetween(Position from, Position to);
	// The position `distance` nautical miles from `from` on a steady `bearing`.
	[[nodiscard]] Position RhumbDestination(Position from, double bearing, double distance);

	// One leg of the route as sailed: from the waypoint before to the one it reaches.
	struct RouteLeg
	{
		std::size_t index = 0;             // of the waypoint the leg reaches; the leg's own number is one less
		double bearing = 0.0;              // degrees true
		double distance = 0.0;             // nautical miles
		double cumulativeDistance = 0.0;   // nautical miles from the start of the route to the end of this leg
	};

	// The legs of the route, in order; none for a route of fewer than two waypoints.
	[[nodiscard]] std::vector<RouteLeg> RouteLegs(std::span<const Waypoint> route);

	// Seconds to sail the leg reaching waypoint `index` at its planned speed; nothing for the
	// first waypoint or a leg with no speed.
	[[nodiscard]] std::optional<double> LegDuration(std::span<const Waypoint> route, std::size_t index);

	// Nautical miles from the start of the route to waypoint `index` (to the last one by default).
	[[nodiscard]] double RouteDistance(std::span<const Waypoint> route, std::size_t index);
	[[nodiscard]] double RouteDistance(std::span<const Waypoint> route);

	// Seconds from the start of the route to waypoint `index`, over the legs that have a speed;
	// nothing when none do.
	[[nodiscard]] std::optional<double> RouteDuration(std::span<const Waypoint> route, std::size_t index);
	[[nodiscard]] std::optional<double> RouteDuration(std::span<const Waypoint> route);

	// The calculated schedule, from the first waypoint's manual (failing that, recommended) ETD and
	// each leg's distance and speed. Without that ETD the calculated times are cleared. No time is
	// allowed for turns or for stopping at a waypoint, so a waypoint's calculated ETD is its ETA.
	[[nodiscard]] Route RecalculateSchedule(const Route& route);
}
