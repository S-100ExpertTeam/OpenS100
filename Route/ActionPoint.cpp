#include "ActionPoint.h"

#include <cmath>

namespace s100::route
{
	namespace
	{
		RoutePath with(const RoutePath& path, const char* field)
		{
			RoutePath extended = path;
			extended.emplace_back(std::string(field));
			return extended;
		}
	}

	std::string RoutePathText(const RoutePath& path)
	{
		std::string text;
		for (const auto& step : path)
		{
			if (!text.empty())
			{
				text += '.';
			}
			if (const auto* name = std::get_if<std::string>(&step))
			{
				text += *name;
			}
			else
			{
				text += std::to_string(std::get<std::size_t>(step));
			}
		}
		return text;
	}

	std::vector<RouteIssue> ValidateActionPoint(const ActionPoint& point, const RoutePath& path)
	{
		std::vector<RouteIssue> issues;
		if (!std::isfinite(point.position.lon) || std::abs(point.position.lon) > 180.0
			|| !std::isfinite(point.position.lat) || std::abs(point.position.lat) > 90.0)
		{
			issues.push_back({ with(path, "position"), "Action point position is out of range." });
		}
		if (point.radius && !(*point.radius > 0.0))
		{
			issues.push_back({ with(path, "radius"), "Action point radius must be positive." });
		}
		if (point.radius && point.timeToAct)
		{
			issues.push_back({ path, "Only one of radius or timeToAct should be provided." });
		}
		if (point.requiredAction == "CriticalPoint" && point.timeToAct && *point.timeToAct >= 0.0)
		{
			issues.push_back({ with(path, "timeToAct"), "timeToAct must be negative when requiredAction is CriticalPoint." });
		}
		return issues;
	}
}
