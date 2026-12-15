#pragma once
// A route action point (IEC 63173-1 Table 9): somewhere along the route the mariner has
// something to do - report in, check the under-keel clearance, read a note - and where, or how
// long before arriving, to be told of it.
//
// Ported from opens100-web packages/core/src/route/action-point.ts.
#include "S421Model.h"

#include <cstddef>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace s100::route
{
	// IEC 63173-1 Table 10: the actions the catalogue knows.
	inline constexpr const char* kActionPointRequiredActions[] = {
		"UserDefined", "Report", "UKCM", "Note", "CriticalPoint", "Reserved", "Reserved1", "Reserved2", "Reserved3", "Reserved4",
	};

	struct ActionPoint
	{
		std::optional<std::string> id;
		std::optional<std::string> actionPointID;
		std::optional<std::string> name;
		std::optional<std::string> externalReference;
		Position position;
		// One of the catalogue's actions; a file may carry a code or text the catalogue does not know.
		std::optional<std::string> requiredAction;
		std::optional<std::string> requiredActionDescription;
		// Nautical miles from the point within which the action is due (S-421 routeActionPointDistance).
		std::optional<double> radius;
		// Minutes: negative, that long before arriving at the point; positive, that long after.
		std::optional<double> timeToAct;
		std::vector<S421RouteExtension> extensions;

		friend bool operator==(const ActionPoint&, const ActionPoint&) = default;
	};

	// One step of the way to what an issue is about: a field's name, or an index into a list.
	using RoutePathStep = std::variant<std::string, std::size_t>;
	using RoutePath = std::vector<RoutePathStep>;

	struct RouteIssue
	{
		// Where in the route: waypoint index, then field.
		RoutePath path;
		std::string message;

		friend bool operator==(const RouteIssue&, const RouteIssue&) = default;
	};

	// "route.1.speed": the steps of a path joined with dots.
	[[nodiscard]] std::string RoutePathText(const RoutePath& path);

	// IEC 63173-1 7.2.5: a point is reached by distance or by time, not both; a critical point is
	// warned of ahead.
	[[nodiscard]] std::vector<RouteIssue> ValidateActionPoint(const ActionPoint& point, const RoutePath& path = {});
}
