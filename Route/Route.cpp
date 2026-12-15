#include "Route.h"

#include <cmath>
#include <cstdint>
#include <mutex>
#include <random>

namespace s100::route
{
	namespace
	{
		RoutePath with(const RoutePath& path, RoutePathStep step)
		{
			RoutePath extended = path;
			extended.push_back(std::move(step));
			return extended;
		}

		RoutePath with(const RoutePath& path, const char* field)
		{
			return with(path, RoutePathStep(std::string(field)));
		}

		void validateLegParams(const Waypoint& waypoint, const RoutePath& path, std::vector<RouteIssue>& issues)
		{
			if (!(waypoint.speed >= 0.0))
			{
				issues.push_back({ with(path, "speed"), "Speed must be zero or more." });
			}
			if (!(waypoint.xtlPort >= 0.0))
			{
				issues.push_back({ with(path, "xtlPort"), "Port cross-track limit must be zero or more." });
			}
			if (!(waypoint.xtlStarboard >= 0.0))
			{
				issues.push_back({ with(path, "xtlStarboard"), "Starboard cross-track limit must be zero or more." });
			}
		}

		// A waypoint of another kind at the same place, with what every kind of waypoint carries.
		Waypoint ofKind(const Waypoint& waypoint, WaypointType type)
		{
			Waypoint converted;
			converted.type = type;
			converted.id = waypoint.id;
			converted.position = waypoint.position;
			converted.name = waypoint.name;
			converted.remark = waypoint.remark;
			converted.routeWaypointID = waypoint.routeWaypointID;
			converted.routeWaypointExternalReferenceID = waypoint.routeWaypointExternalReferenceID;
			converted.routeWaypointFixed = waypoint.routeWaypointFixed;
			converted.routeWaypointTurnRadius = waypoint.routeWaypointTurnRadius;
			converted.routeWaypointExtensions = waypoint.routeWaypointExtensions;
			converted.manualSchedule = waypoint.manualSchedule;
			converted.calculatedSchedule = waypoint.calculatedSchedule;
			converted.recommendedSchedule = waypoint.recommendedSchedule;
			return converted;
		}

		Waypoint toStart(const Waypoint& waypoint)
		{
			return ofKind(waypoint, WaypointType::Start);
		}

		// Takes the leg parameters (and the S-421 leg) of `from`.
		void takeLeg(Waypoint& waypoint, const Waypoint& from)
		{
			waypoint.speed = from.speed;
			waypoint.xtlPort = from.xtlPort;
			waypoint.xtlStarboard = from.xtlStarboard;
			waypoint.leg = from.leg;
		}

		void defaultLeg(Waypoint& waypoint, const RouteDefaults& defaults)
		{
			waypoint.speed = defaults.speed;
			waypoint.xtlPort = defaults.xtl;
			waypoint.xtlStarboard = defaults.xtl;
		}

		TimePoint now()
		{
			return std::chrono::time_point_cast<std::chrono::milliseconds>(std::chrono::system_clock::now());
		}
	}

	std::string NewRouteId()
	{
		static std::mutex guard;
		static std::mt19937_64 engine{ std::random_device{}() };
		std::uint64_t high = 0;
		std::uint64_t low = 0;
		{
			std::scoped_lock lock(guard);
			high = engine();
			low = engine();
		}
		// Version 4, variant 1.
		high = (high & 0xFFFFFFFFFFFF0FFFull) | 0x0000000000004000ull;
		low = (low & 0x3FFFFFFFFFFFFFFFull) | 0x8000000000000000ull;

		static constexpr char digits[] = "0123456789abcdef";
		std::string id;
		id.reserve(36);
		for (int i = 0; i < 32; i++)
		{
			const std::uint64_t word = i < 16 ? high : low;
			const int shift = (15 - (i % 16)) * 4;
			id += digits[(word >> shift) & 0xF];
			if (i == 7 || i == 11 || i == 15 || i == 19)
			{
				id += '-';
			}
		}
		return id;
	}

	std::vector<RouteIssue> ValidateWaypoint(const Waypoint& waypoint, const RoutePath& path)
	{
		std::vector<RouteIssue> issues;
		if (waypoint.id.empty())
		{
			issues.push_back({ with(path, "id"), "Waypoint id is required." });
		}
		const Position& position = waypoint.position;
		if (!std::isfinite(position.lon) || std::abs(position.lon) > 180.0 || !std::isfinite(position.lat) || std::abs(position.lat) > 90.0)
		{
			issues.push_back({ with(path, "position"), "Waypoint position is out of range." });
		}
		if (waypoint.routeWaypointID && !(*waypoint.routeWaypointID > 0))
		{
			issues.push_back({ with(path, "routeWaypointID"), "routeWaypointID must be a positive integer." });
		}
		switch (waypoint.type)
		{
		case WaypointType::Start:
			break;
		case WaypointType::Intermediate:
			validateLegParams(waypoint, path, issues);
			if (!(waypoint.radius >= 0.0 && waypoint.radius <= kMaxTurnRadius))
			{
				issues.push_back({ with(path, "radius"), "Turn radius must be between 0 and 5 NM." });
			}
			break;
		case WaypointType::End:
			validateLegParams(waypoint, path, issues);
			break;
		default:
			issues.push_back({ with(path, "type"), "Unknown waypoint type." });
		}
		return issues;
	}

	std::vector<RouteIssue> ValidateRoute(std::span<const Waypoint> route)
	{
		std::vector<RouteIssue> issues;
		if (route.size() < kMinRouteLength)
		{
			issues.push_back({ {}, "Route must contain at least 2 waypoints." });
			return issues;
		}
		const Waypoint& first = route.front();
		const Waypoint& last = route.back();
		if (first.type != WaypointType::Start)
		{
			issues.push_back({ { std::size_t{ 0 }, std::string("type") }, "The first waypoint must be of type 'start'." });
		}
		if (last.type != WaypointType::End)
		{
			issues.push_back({ { route.size() - 1, std::string("type") }, "The last waypoint must be of type 'end'." });
		}
		for (std::size_t i = 1; i + 1 < route.size(); i++)
		{
			if (route[i].type != WaypointType::Intermediate)
			{
				issues.push_back({ { i, std::string("type") }, "Waypoint at index " + std::to_string(i) + " must be of type 'intermediate'." });
			}
		}
		// The first waypoint is departed from, not arrived at: no ETA, and nothing to calculate.
		if (first.calculatedSchedule)
		{
			issues.push_back({ { std::size_t{ 0 }, std::string("calculatedSchedule") }, "The first waypoint must not have a calculated schedule." });
		}
		if ((first.manualSchedule && first.manualSchedule->routeScheduleElementETA)
			|| (first.recommendedSchedule && first.recommendedSchedule->routeScheduleElementETA))
		{
			issues.push_back({ { std::size_t{ 0 } }, "The first waypoint must not have an ETA." });
		}
		for (std::size_t i = 0; i < route.size(); i++)
		{
			auto found = ValidateWaypoint(route[i], { i });
			issues.insert(issues.end(), std::make_move_iterator(found.begin()), std::make_move_iterator(found.end()));
		}
		return issues;
	}

	std::vector<RouteIssue> ValidateRoutePlan(const RoutePlan& plan)
	{
		std::vector<RouteIssue> issues;
		for (auto& issue : ValidateRoute(plan.route))
		{
			RoutePath path{ std::string("route") };
			path.insert(path.end(), issue.path.begin(), issue.path.end());
			issues.push_back({ std::move(path), std::move(issue.message) });
		}
		if (plan.name.find_first_not_of(" \t\r\n") == std::string::npos)
		{
			issues.push_back({ { std::string("name") }, "A route plan needs a name." });
		}
		for (std::size_t i = 0; i < plan.actionPoints.size(); i++)
		{
			auto found = ValidateActionPoint(plan.actionPoints[i], { std::string("actionPoints"), i });
			issues.insert(issues.end(), std::make_move_iterator(found.begin()), std::make_move_iterator(found.end()));
		}
		return issues;
	}

	std::string RouteIssueText(std::span<const RouteIssue> issues)
	{
		std::string text;
		for (const auto& issue : issues)
		{
			if (!text.empty())
			{
				text += '\n';
			}
			if (!issue.path.empty())
			{
				text += RoutePathText(issue.path) + ": ";
			}
			text += issue.message;
		}
		return text;
	}

	Waypoint NewStartWaypoint(Position position, std::string id)
	{
		Waypoint waypoint;
		waypoint.type = WaypointType::Start;
		waypoint.id = id.empty() ? NewRouteId() : std::move(id);
		waypoint.position = position;
		return waypoint;
	}

	Waypoint NewIntermediateWaypoint(Position position, double speed, double xtlPort, double xtlStarboard, double radius, std::string id)
	{
		Waypoint waypoint = NewStartWaypoint(position, std::move(id));
		waypoint.type = WaypointType::Intermediate;
		waypoint.speed = speed;
		waypoint.xtlPort = xtlPort;
		waypoint.xtlStarboard = xtlStarboard;
		waypoint.radius = radius;
		return waypoint;
	}

	Waypoint NewEndWaypoint(Position position, double speed, double xtlPort, double xtlStarboard, std::string id)
	{
		Waypoint waypoint = NewStartWaypoint(position, std::move(id));
		waypoint.type = WaypointType::End;
		waypoint.speed = speed;
		waypoint.xtlPort = xtlPort;
		waypoint.xtlStarboard = xtlStarboard;
		return waypoint;
	}

	RoutePlan NewRoutePlan(std::string name, Route route, TimePoint at)
	{
		RoutePlan plan;
		plan.id = NewRouteId();
		plan.name = std::move(name);
		plan.createdAt = at;
		plan.updatedAt = at;
		plan.route = std::move(route);
		return plan;
	}

	RoutePlan NewRoutePlan(std::string name, Route route)
	{
		return NewRoutePlan(std::move(name), std::move(route), now());
	}

	Route NormalizeRouteWaypointSequence(Route route)
	{
		for (std::size_t i = 0; i < route.size(); i++)
		{
			const int sequence = static_cast<int>(i) + 1;
			Waypoint& waypoint = route[i];
			waypoint.routeWaypointID = sequence;
			for (auto* schedule : { &waypoint.manualSchedule, &waypoint.calculatedSchedule, &waypoint.recommendedSchedule })
			{
				if (*schedule)
				{
					(*schedule)->routeWaypointID = sequence;
				}
			}
		}
		return route;
	}

	std::optional<Route> AppendWaypoint(const Route& route, Position position, const RouteDefaults& defaults)
	{
		Route waypoints = route;
		if (waypoints.empty())
		{
			waypoints.push_back(NewStartWaypoint(position));
		}
		else if (waypoints.size() == 1)
		{
			waypoints.push_back(NewEndWaypoint(position, defaults.speed, defaults.xtl, defaults.xtl));
		}
		else
		{
			const Waypoint end = waypoints.back();
			if (end.type != WaypointType::End)
			{
				return std::nullopt;
			}
			Waypoint turned = ofKind(end, WaypointType::Intermediate);
			takeLeg(turned, end);
			turned.radius = end.routeWaypointTurnRadius.value_or(defaults.radius);
			waypoints.back() = std::move(turned);
			waypoints.push_back(NewEndWaypoint(position, end.speed, end.xtlPort, end.xtlStarboard));
		}
		return NormalizeRouteWaypointSequence(std::move(waypoints));
	}

	std::optional<Route> InsertWaypoint(const Route& route, std::size_t index, Position position, const RouteDefaults& defaults)
	{
		if (route.size() < 2 || index < 1 || index >= route.size())
		{
			return std::nullopt;
		}
		Route waypoints = route;
		const Waypoint& existing = waypoints[index];
		Waypoint inserted = NewIntermediateWaypoint(position, defaults.speed, defaults.xtl, defaults.xtl, defaults.radius);
		if (existing.HasLeg())
		{
			takeLeg(inserted, existing);
			// The attributes of the leg it splits, without that leg's own id.
			if (inserted.leg)
			{
				inserted.leg->id.reset();
			}
		}
		waypoints.insert(waypoints.begin() + static_cast<std::ptrdiff_t>(index), std::move(inserted));
		return NormalizeRouteWaypointSequence(std::move(waypoints));
	}

	std::optional<Route> DeleteWaypoint(const Route& route, std::size_t index, const RouteDefaults& defaults)
	{
		if (index >= route.size())
		{
			return std::nullopt;
		}
		Route waypoints = route;
		waypoints.erase(waypoints.begin() + static_cast<std::ptrdiff_t>(index));
		if (waypoints.empty())
		{
			return Route{};
		}
		if (waypoints.size() == 1)
		{
			waypoints[0] = toStart(waypoints[0]);
			return NormalizeRouteWaypointSequence(std::move(waypoints));
		}
		if (index == 0)
		{
			waypoints[0] = toStart(waypoints[0]);
		}
		if (index == route.size() - 1)
		{
			Waypoint& last = waypoints.back();
			if (last.type == WaypointType::Intermediate)
			{
				Waypoint end = ofKind(last, WaypointType::End);
				takeLeg(end, last);
				last = std::move(end);
			}
			else if (last.type == WaypointType::Start)
			{
				// Only when the route was [start, start], which ValidateRoute rejects; make it sailable anyway.
				Waypoint end = ofKind(last, WaypointType::End);
				defaultLeg(end, defaults);
				last = std::move(end);
			}
		}
		return NormalizeRouteWaypointSequence(std::move(waypoints));
	}

	Route ReverseRoute(const Route& route, const RouteDefaults& defaults)
	{
		if (route.size() < 2)
		{
			return route;
		}
		const std::size_t length = route.size();
		Route reversed;
		reversed.reserve(length);
		reversed.push_back(toStart(route[length - 1]));
		for (std::size_t i = 1; i + 1 < length; i++)
		{
			const std::size_t oldIndex = length - 1 - i;
			const Waypoint& old = route[oldIndex];
			// The waypoint after it in the old order carries the leg that now leaves it.
			const Waypoint& oldNext = route[oldIndex + 1];
			if (!oldNext.HasLeg())
			{
				continue;
			}
			Waypoint waypoint = ofKind(old, WaypointType::Intermediate);
			takeLeg(waypoint, oldNext);
			waypoint.radius = old.type == WaypointType::Intermediate ? old.radius : old.routeWaypointTurnRadius.value_or(defaults.radius);
			reversed.push_back(std::move(waypoint));
		}
		const Waypoint& oldSecond = route[1];
		if (oldSecond.HasLeg())
		{
			Waypoint end = ofKind(route[0], WaypointType::End);
			takeLeg(end, oldSecond);
			reversed.push_back(std::move(end));
		}
		return NormalizeRouteWaypointSequence(std::move(reversed));
	}

	RhumbLeg RhumbLegBetween(Position from, Position to)
	{
		if (from == to)
		{
			return {};
		}
		const auto course = s100::geodesy::RhumbInverse(from, to);
		return { course.bearing, course.distance / s100::geodesy::kMetresPerNauticalMile };
	}

	Position RhumbDestination(Position from, double bearing, double distance)
	{
		return s100::geodesy::RhumbDirect(from, bearing, distance * s100::geodesy::kMetresPerNauticalMile);
	}

	std::vector<RouteLeg> RouteLegs(std::span<const Waypoint> route)
	{
		std::vector<RouteLeg> legs;
		double cumulativeDistance = 0.0;
		for (std::size_t index = 1; index < route.size(); index++)
		{
			if (!route[index].HasLeg())
			{
				continue;
			}
			const auto leg = RhumbLegBetween(route[index - 1].position, route[index].position);
			cumulativeDistance += leg.distance;
			legs.push_back({ index, leg.bearing, leg.distance, cumulativeDistance });
		}
		return legs;
	}

	std::optional<double> LegDuration(std::span<const Waypoint> route, std::size_t index)
	{
		if (index == 0 || index >= route.size())
		{
			return std::nullopt;
		}
		const Waypoint& to = route[index];
		if (!to.HasLeg() || !(to.speed > 0.0))
		{
			return std::nullopt;
		}
		return (RhumbLegBetween(route[index - 1].position, to.position).distance / to.speed) * 3600.0;
	}

	double RouteDistance(std::span<const Waypoint> route, std::size_t index)
	{
		double total = 0.0;
		for (std::size_t i = 1; i <= index && i < route.size(); i++)
		{
			total += RhumbLegBetween(route[i - 1].position, route[i].position).distance;
		}
		return total;
	}

	double RouteDistance(std::span<const Waypoint> route)
	{
		return route.empty() ? 0.0 : RouteDistance(route, route.size() - 1);
	}

	std::optional<double> RouteDuration(std::span<const Waypoint> route, std::size_t index)
	{
		double total = 0.0;
		for (std::size_t i = 1; i <= index && i < route.size(); i++)
		{
			total += LegDuration(route, i).value_or(0.0);
		}
		if (index > 0 && total > 0.0)
		{
			return total;
		}
		return std::nullopt;
	}

	std::optional<double> RouteDuration(std::span<const Waypoint> route)
	{
		return route.empty() ? std::nullopt : RouteDuration(route, route.size() - 1);
	}

	Route RecalculateSchedule(const Route& route)
	{
		Route scheduled = route;
		if (scheduled.empty())
		{
			return scheduled;
		}
		const Waypoint& start = route[0];
		std::optional<TimePoint> baseEtd;
		if (start.manualSchedule && start.manualSchedule->routeScheduleElementETD)
		{
			baseEtd = start.manualSchedule->routeScheduleElementETD;
		}
		else if (start.recommendedSchedule)
		{
			baseEtd = start.recommendedSchedule->routeScheduleElementETD;
		}

		scheduled[0].calculatedSchedule.reset();
		for (std::size_t index = 1; index < scheduled.size(); index++)
		{
			Waypoint& waypoint = scheduled[index];
			if (!baseEtd)
			{
				if (waypoint.calculatedSchedule)
				{
					waypoint.calculatedSchedule->routeScheduleElementETD.reset();
					waypoint.calculatedSchedule->routeScheduleElementETA.reset();
				}
				continue;
			}
			const double elapsed = RouteDuration(route, index).value_or(0.0);
			const TimePoint at = *baseEtd + std::chrono::milliseconds(std::llround(elapsed * 1000.0));
			if (!waypoint.calculatedSchedule)
			{
				waypoint.calculatedSchedule.emplace();
			}
			waypoint.calculatedSchedule->routeWaypointID = waypoint.routeWaypointID;
			waypoint.calculatedSchedule->routeScheduleElementETD = at;
			waypoint.calculatedSchedule->routeScheduleElementETA = at;
		}
		return scheduled;
	}
}
