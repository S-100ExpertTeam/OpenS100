#include "stdafx.h"
#include "RouteCheck.h"

#include "../Route/Corridor.h"
#include "../Route/RouteMonitor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <tuple>

namespace s100::route
{
	namespace
	{
		using AlertKey = std::tuple<std::string, std::string, std::string>;

		// Once per feature and alert, in the order they were first met, the more urgent kept.
		void Merge(std::vector<alert::DetectedAlert>& all, std::vector<AlertKey>& keys, const std::vector<alert::DetectedAlert>& found)
		{
			for (const alert::DetectedAlert& one : found)
			{
				const AlertKey key = std::make_tuple(one.sourceId, one.featureId, one.reference);
				const auto seen = std::find(keys.begin(), keys.end(), key);
				if (seen == keys.end())
				{
					keys.push_back(key);
					all.push_back(one);
				}
				else if (one.priority < all[seen - keys.begin()].priority)
				{
					all[seen - keys.begin()] = one;
				}
			}
		}

		// What the stretches of one leg found, as one list: a feature met in two stretches is
		// one alert with the parts of both, as near as the nearer.
		void MergeParts(std::vector<alert::DetectedAlert>& all, std::vector<alert::DetectedAlert> found)
		{
			for (alert::DetectedAlert& one : found)
			{
				const auto seen = std::find_if(all.begin(), all.end(), [&](const alert::DetectedAlert& other) {
					return other.sourceId == one.sourceId && other.featureId == one.featureId && other.reference == one.reference;
				});
				if (seen == all.end())
				{
					all.push_back(std::move(one));
					continue;
				}
				for (alert::Geometry& geometry : one.geometries)
				{
					if (std::find(seen->geometries.begin(), seen->geometries.end(), geometry) == seen->geometries.end())
					{
						seen->geometries.push_back(std::move(geometry));
					}
				}
				for (alert::Geometry& geometry : one.withinArea)
				{
					seen->withinArea.push_back(std::move(geometry));
				}
				if (one.range && (!seen->range || *one.range < *seen->range))
				{
					seen->range = one.range;
					seen->bearing = one.bearing;
				}
			}
		}

		// The uncertainty of the charts across the corridor `along` miles down a leg: the worst
		// of the track and the two limits.
		double Across(const alert::UncertaintyLookup& lookup, Position from, double bearing, double along, const Waypoint& to)
		{
			const Position on = RhumbDestination(from, bearing, along);
			double worst = lookup.At(on);
			if (to.xtlPort > 0.0)
			{
				worst = (std::max)(worst, lookup.At(RhumbDestination(on, bearing - 90.0, to.xtlPort)));
			}
			if (to.xtlStarboard > 0.0)
			{
				worst = (std::max)(worst, lookup.At(RhumbDestination(on, bearing + 90.0, to.xtlStarboard)));
			}
			return worst;
		}

		// The stretches of the leg from `from` to `to`: the uncertainty is asked every twentieth
		// of a mile or so, and where it changes the place is narrowed down to a few metres.
		std::vector<LegUncertainty> UncertaintyAlong(const alert::UncertaintyLookup& lookup, Position from, const Waypoint& to)
		{
			const RhumbLeg leg = RhumbLegBetween(from, to.position);
			if (!(leg.distance > 0.0))
			{
				return {};
			}
			const int steps = std::clamp(static_cast<int>(std::ceil(leg.distance / 0.05)), 1, 200);
			std::vector<LegUncertainty> stretches;
			double start = 0.0;
			double at = 0.0;
			double value = Across(lookup, from, leg.bearing, 0.0, to);
			for (int i = 1; i <= steps; ++i)
			{
				const double next = leg.distance * i / steps;
				const double nextValue = Across(lookup, from, leg.bearing, next, to);
				if (nextValue != value)
				{
					double low = at;
					double high = next;
					for (int k = 0; k < 12; ++k)
					{
						const double middle = (low + high) / 2.0;
						if (Across(lookup, from, leg.bearing, middle, to) == value)
						{
							low = middle;
						}
						else
						{
							high = middle;
						}
					}
					stretches.push_back({ start, high, value });
					start = high;
					value = nextValue;
				}
				at = next;
			}
			stretches.push_back({ start, leg.distance, value });
			return stretches;
		}

		// Gives the legs their stretches and the wider corridors to search. The corridors are
		// those of the route with a waypoint put in wherever the uncertainty changes and the
		// limits of every stretch made wider by it, so that they join at the waypoints as the
		// corridor of the route does and step where the extension changes.
		void Extend(std::vector<LegCheck>& legs, std::span<const Waypoint> route, const alert::UncertaintyLookup& lookup)
		{
			if (lookup.Empty())
			{
				return;
			}
			bool any = false;
			for (LegCheck& leg : legs)
			{
				leg.uncertainty = UncertaintyAlong(lookup, route[leg.legIndex - 1].position, route[leg.legIndex]);
				const bool extended = std::any_of(leg.uncertainty.begin(), leg.uncertainty.end(),
					[](const LegUncertainty& stretch) { return stretch.metres > 0.0; });
				if (!extended)
				{
					leg.uncertainty.clear();
				}
				any = any || extended;
			}
			if (!any)
			{
				return;
			}

			Route wider;
			// For every waypoint of `wider`, the leg of the route its own leg is a stretch of.
			std::vector<std::size_t> owner;
			wider.push_back(route[0]);
			owner.push_back(0);
			for (std::size_t index = 1; index < route.size(); ++index)
			{
				const auto leg = std::find_if(legs.begin(), legs.end(), [&](const LegCheck& one) { return one.legIndex == index; });
				if (leg == legs.end() || leg->uncertainty.empty())
				{
					wider.push_back(route[index]);
					owner.push_back(index);
					continue;
				}
				const double bearing = RhumbLegBetween(route[index - 1].position, route[index].position).bearing;
				for (std::size_t k = 0; k < leg->uncertainty.size(); ++k)
				{
					const LegUncertainty& stretch = leg->uncertainty[k];
					Waypoint waypoint = route[index];
					if (k + 1 < leg->uncertainty.size())
					{
						waypoint.type = WaypointType::Intermediate;
						waypoint.radius = 0.0;
						waypoint.position = RhumbDestination(route[index - 1].position, bearing, stretch.to);
						waypoint.id += "~" + std::to_string(k);
					}
					const double more = stretch.metres / geodesy::kMetresPerNauticalMile;
					waypoint.xtlPort += more;
					waypoint.xtlStarboard += more;
					wider.push_back(std::move(waypoint));
					owner.push_back(index);
				}
			}

			RouteCorridor corridor = RouteCorridorOf(wider);
			for (LegCorridor& part : corridor.legs)
			{
				if (part.legIndex == 0 || part.legIndex >= owner.size())
				{
					continue;
				}
				const std::size_t index = owner[part.legIndex];
				const auto leg = std::find_if(legs.begin(), legs.end(), [&](const LegCheck& one) { return one.legIndex == index; });
				if (leg != legs.end() && !leg->uncertainty.empty())
				{
					leg->extended.push_back(std::move(part.ring));
				}
			}
		}

		// Searches the corridor of a leg, or the wider corridors in its place.
		void Search(LegCheck& leg, std::span<const alert::AlertSource> sources, const alert::AlertDetectionOptions& detection)
		{
			if (leg.extended.empty())
			{
				leg.alerts = alert::DetectAlerts(leg.area, sources, detection);
				return;
			}
			for (const std::vector<Position>& ring : leg.extended)
			{
				MergeParts(leg.alerts, alert::DetectAlerts(ring, sources, detection));
			}
			std::stable_sort(leg.alerts.begin(), leg.alerts.end(), [](const alert::DetectedAlert& a, const alert::DetectedAlert& b) {
				if (a.priority != b.priority)
				{
					return a.priority < b.priority;
				}
				return a.range && b.range && *a.range < *b.range;
			});
		}

		void Finish(RouteCheckResult& result)
		{
			std::stable_sort(result.alerts.begin(), result.alerts.end(),
				[](const alert::DetectedAlert& a, const alert::DetectedAlert& b) { return a.priority < b.priority; });
			result.highestPriority = alert::HighestAlertPriority(result.alerts);
		}
	}

	RouteMonitorCheck CheckRouteMonitoring(std::span<const Waypoint> route, std::optional<std::size_t> activeLeg,
		const OwnShipFix& fix, std::span<const alert::AlertSource> sources, const RouteMonitorCheckOptions& options)
	{
		RouteMonitorCheck monitor;
		std::vector<AlertKey> keys;

		alert::AlertDetectionOptions detection;
		detection.from = fix.position;
		detection.priorities = options.priorities;
		detection.hiddenViewingGroups = options.hiddenViewingGroups;
		detection.boundaryAlerts = options.boundaryAlerts;

		std::optional<alert::UncertaintyLookup> lookup;
		if (options.uncertainty)
		{
			lookup.emplace(sources);
		}

		// Ahead of the ship first: what is met there and on a leg is kept at the priority it has under way.
		monitor.lookAhead = alert::LookAheadArea(fix.position, fix.cog, fix.sog, options.lookAhead);
		if (lookup && !lookup->Empty())
		{
			// The worst the charts say anywhere about the area: at the ship, at its corners and
			// half way along its sides.
			double worst = lookup->At(fix.position);
			for (std::size_t i = 0; i < monitor.lookAhead.size(); ++i)
			{
				const Position& a = monitor.lookAhead[i];
				const Position& b = monitor.lookAhead[(i + 1) % monitor.lookAhead.size()];
				Position middle;
				middle.lon = (a.lon + b.lon) / 2.0;
				middle.lat = (a.lat + b.lat) / 2.0;
				worst = (std::max)({ worst, lookup->At(a), lookup->At(middle) });
			}
			if (worst > 0.0)
			{
				alert::LookAheadSettings wider = options.lookAhead;
				wider.minimumLength = alert::LookAheadLength(fix.sog, options.lookAhead) + worst / geodesy::kMetresPerNauticalMile;
				wider.minutes = 0.0;
				wider.width += 2.0 * worst;
				monitor.lookAhead = alert::LookAheadArea(fix.position, fix.cog, fix.sog, wider);
				monitor.lookAheadUncertainty = worst;
			}
		}
		detection.mode = alert::AlertMode::RouteMonitor;
		monitor.ahead = alert::DetectAlerts(monitor.lookAhead, sources, detection);
		Merge(monitor.check.alerts, keys, monitor.ahead);

		detection.mode = alert::AlertMode::RoutePlan;
		for (LegCorridor& leg : RouteMonitorAreas(route, activeLeg))
		{
			if (leg.legIndex == 0 || leg.legIndex >= route.size() || !route[leg.legIndex].HasLeg())
			{
				continue;
			}
			LegCheck check;
			check.legIndex = leg.legIndex;
			check.area = std::move(leg.ring);
			monitor.check.legs.push_back(std::move(check));
		}
		if (lookup)
		{
			Extend(monitor.check.legs, route, *lookup);
		}
		for (LegCheck& check : monitor.check.legs)
		{
			Search(check, sources, detection);
			Merge(monitor.check.alerts, keys, check.alerts);
		}
		Finish(monitor.check);
		return monitor;
	}

	RouteCheckResult CheckRoute(std::span<const Waypoint> route, std::span<const alert::AlertSource> sources,
		const RouteCheckOptions& options)
	{
		RouteCheckResult result;
		// In the order they were first met, as the web keeps them.
		std::vector<AlertKey> keys;

		RouteCorridor corridor = RouteCorridorOf(route);
		for (LegCorridor& leg : corridor.legs)
		{
			if (leg.legIndex == 0 || leg.legIndex >= route.size() || !route[leg.legIndex].HasLeg())
			{
				continue;
			}
			LegCheck check;
			check.legIndex = leg.legIndex;
			check.area = std::move(leg.ring);
			result.legs.push_back(std::move(check));
		}
		if (options.uncertainty)
		{
			Extend(result.legs, route, alert::UncertaintyLookup(sources));
		}
		for (LegCheck& check : result.legs)
		{
			alert::AlertDetectionOptions detection;
			detection.mode = alert::AlertMode::RoutePlan;
			detection.from = route[check.legIndex - 1].position;
			detection.priorities = options.priorities;
			detection.hiddenViewingGroups = options.hiddenViewingGroups;
			detection.boundaryAlerts = options.boundaryAlerts;
			Search(check, sources, detection);
			Merge(result.alerts, keys, check.alerts);
		}

		Finish(result);
		return result;
	}

	std::optional<std::string> LegIssueSummary(const LegCheck& leg)
	{
		if (leg.alerts.empty())
		{
			return std::nullopt;
		}
		std::array<int, 4> counts{};
		std::vector<std::string> messages;
		for (const alert::DetectedAlert& found : leg.alerts)
		{
			counts[static_cast<std::size_t>(found.priority)]++;
			if (std::find(messages.begin(), messages.end(), found.message) == messages.end())
			{
				messages.push_back(found.message);
			}
		}
		std::string summary;
		for (std::size_t i = 0; i < counts.size(); i++)
		{
			if (counts[i] == 0)
			{
				continue;
			}
			if (!summary.empty())
			{
				summary += ", ";
			}
			summary += alert::AlertPriorityName(static_cast<alert::AlertPriority>(i));
			summary += " " + std::to_string(counts[i]);
		}
		summary += ": ";
		for (std::size_t i = 0; i < messages.size(); i++)
		{
			if (i > 0)
			{
				summary += "; ";
			}
			summary += messages[i];
		}
		return summary;
	}
}
