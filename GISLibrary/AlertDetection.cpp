#include "stdafx.h"
#include "AlertDetection.h"

#include "AreaClip.h"

#include "../LatLonUtility/Planar.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace s100::alert
{
	namespace
	{
		using planar::Point;

		constexpr double kDegreesPerRadian = 180.0 / std::numbers::pi;

		// The arc of a sector is drawn, and tested, as chords no wider than this.
		constexpr double kArcStepDegrees = 5.0;

		Position RhumbDestination(Position from, double bearing, double nauticalMiles)
		{
			return geodesy::RhumbDirect(from, bearing, nauticalMiles * geodesy::kMetresPerNauticalMile);
		}

		BoundingBox BoxOf(const Geometry& geometry)
		{
			BoundingBox box;
			box.minLon = box.minLat = std::numeric_limits<double>::infinity();
			box.maxLon = box.maxLat = -std::numeric_limits<double>::infinity();
			ForEachPosition(geometry, [&](const Position& position) {
				box.minLon = std::min(box.minLon, position.lon);
				box.maxLon = std::max(box.maxLon, position.lon);
				box.minLat = std::min(box.minLat, position.lat);
				box.maxLat = std::max(box.maxLat, position.lat);
			});
			return box;
		}

		// A coverage in longitude and latitude as plane coordinates: near enough for asking
		// whether a position is inside it.
		struct CoverageRings
		{
			int scale = 0;
			std::vector<planar::Point> exterior;
			std::vector<std::vector<planar::Point>> interiors;
		};

		std::vector<planar::Point> RingOf(const Path& path)
		{
			std::vector<planar::Point> ring;
			ring.reserve(path.size());
			for (const Position& position : path)
			{
				ring.push_back({ position.lon, position.lat });
			}
			return ring;
		}

		bool Covers(const CoverageRings& coverage, const Position& position)
		{
			const planar::Point point{ position.lon, position.lat };
			if (!planar::InRing(point, coverage.exterior))
			{
				return false;
			}
			return std::none_of(coverage.interiors.begin(), coverage.interiors.end(),
				[&](const std::vector<planar::Point>& hole) { return planar::InRing(point, hole); });
		}

		// True when every position of the pieces lies within one coverage of a scale larger
		// than `scale` (a smaller denominator).
		bool CoveredAtALargerScale(const std::vector<Geometry>& pieces, int scale, const std::vector<CoverageRings>& coverages)
		{
			if (pieces.empty())
			{
				return false;
			}
			for (const CoverageRings& coverage : coverages)
			{
				if (coverage.scale >= scale)
				{
					continue;
				}
				bool all = true;
				bool any = false;
				for (const Geometry& piece : pieces)
				{
					ForEachPosition(piece, [&](const Position& position) {
						any = true;
						all = all && Covers(coverage, position);
					});
				}
				if (any && all)
				{
					return true;
				}
			}
			return false;
		}

		bool BoxesMeet(const BoundingBox& a, const BoundingBox& b)
		{
			return a.minLon <= b.maxLon && b.minLon <= a.maxLon && a.minLat <= b.maxLat && b.minLat <= a.maxLat;
		}

		// A surface as its boundary: every ring, exterior and interior, as a curve. Anything
		// else as it is.
		Geometry BoundaryOf(const Geometry& geometry)
		{
			if (geometry.type != GeometryType::Surface)
			{
				return geometry;
			}
			std::vector<Path> segments;
			for (const Patch& patch : geometry.patches)
			{
				segments.push_back(patch.exterior);
				segments.insert(segments.end(), patch.interiors.begin(), patch.interiors.end());
			}
			return CurveGeometry(std::move(segments));
		}

		std::vector<Point> Projected(const Path& path, const planar::MercatorAbout& projection)
		{
			std::vector<Point> points;
			points.reserve(path.size());
			for (const Position& position : path)
			{
				points.push_back(projection.Project(position));
			}
			return points;
		}

		// Whether a line has a vertex inside the area or crosses its edge.
		bool PathMeetsArea(const std::vector<Point>& path, std::span<const Point> area)
		{
			for (const Point& point : path)
			{
				if (planar::InRing(point, area))
				{
					return true;
				}
			}
			for (std::size_t i = 1; i < path.size(); i++)
			{
				for (std::size_t j = 1; j < area.size(); j++)
				{
					if (planar::SegmentsMeet(path[i - 1], path[i], area[j - 1], area[j]))
					{
						return true;
					}
				}
			}
			return false;
		}

		bool GeometryMeetsArea(const Geometry& geometry, std::span<const Point> area, const planar::MercatorAbout& projection)
		{
			switch (geometry.type)
			{
			case GeometryType::Point:
			case GeometryType::MultiPoint:
				for (const Position& position : geometry.positions)
				{
					if (planar::InRing(projection.Project(position), area))
					{
						return true;
					}
					if (geometry.type == GeometryType::Point)
					{
						break;
					}
				}
				return false;
			case GeometryType::Curve:
				for (const Path& segment : geometry.segments)
				{
					if (PathMeetsArea(Projected(segment, projection), area))
					{
						return true;
					}
				}
				return false;
			case GeometryType::Surface:
				for (const Patch& patch : geometry.patches)
				{
					const std::vector<Point> exterior = Projected(patch.exterior, projection);
					if (PathMeetsArea(exterior, area))
					{
						return true;
					}
					std::vector<std::vector<Point>> interiors;
					for (const Path& ring : patch.interiors)
					{
						interiors.push_back(Projected(ring, projection));
						if (PathMeetsArea(interiors.back(), area))
						{
							return true;
						}
					}
					// No boundary touched: the area is wholly inside the patch, wholly in one of
					// its holes, or clear of it.
					const Point probe = area[0];
					if (planar::InRing(probe, exterior)
						&& std::none_of(interiors.begin(), interiors.end(), [&](const auto& ring) { return planar::InRing(probe, ring); }))
					{
						return true;
					}
				}
				return false;
			}
			return false;
		}

		struct Approach
		{
			double range = 0.0;
			double bearing = 0.0;
		};

		// Nearest approach of a geometry to `from`, on the plane sailing triangle: good to a few
		// metres at look-ahead ranges.
		Approach Nearest(const Geometry& geometry, Position from)
		{
			// Miles to a degree of longitude and of latitude at the ship, on the ellipsoid: a
			// minute of the parallel and of the meridian through her, measured.
			constexpr double step = 1.0 / 60.0;
			const double latitude = std::clamp(from.lat, -89.0, 89.0);
			const double east = geodesy::RhumbInverse({ latitude, 0.0 }, { latitude, step }).distance
				/ geodesy::kMetresPerNauticalMile / step;
			const double north = geodesy::RhumbInverse({ latitude - step / 2.0, 0.0 }, { latitude + step / 2.0, 0.0 }).distance
				/ geodesy::kMetresPerNauticalMile / step;
			const auto local = [&](const Position& position) -> Point {
				const double turned = std::fmod(std::fmod(position.lon - from.lon + 180.0, 360.0) + 360.0, 360.0) - 180.0;
				return { turned * east, (position.lat - from.lat) * north };
			};

			Point best{ std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity() };
			double bestSquared = std::numeric_limits<double>::infinity();
			const auto offer = [&](Point point) {
				const double squared = point.x * point.x + point.y * point.y;
				if (squared < bestSquared)
				{
					bestSquared = squared;
					best = point;
				}
			};
			const auto localPath = [&](const Path& path) {
				std::vector<Point> points;
				points.reserve(path.size());
				for (const Position& position : path)
				{
					points.push_back(local(position));
				}
				return points;
			};
			const auto along = [&](const std::vector<Point>& points) {
				if (points.size() == 1)
				{
					offer(points[0]);
				}
				for (std::size_t i = 1; i < points.size(); i++)
				{
					const Point a = points[i - 1];
					const Point b = points[i];
					const double dx = b.x - a.x;
					const double dy = b.y - a.y;
					const double span = dx * dx + dy * dy;
					const double t = span == 0.0 ? 0.0 : std::clamp(-(a.x * dx + a.y * dy) / span, 0.0, 1.0);
					offer({ a.x + t * dx, a.y + t * dy });
				}
			};

			switch (geometry.type)
			{
			case GeometryType::Point:
			case GeometryType::MultiPoint:
				for (const Position& position : geometry.positions)
				{
					offer(local(position));
				}
				break;
			case GeometryType::Curve:
				for (const Path& segment : geometry.segments)
				{
					along(localPath(segment));
				}
				break;
			case GeometryType::Surface:
				for (const Patch& patch : geometry.patches)
				{
					const Point origin{ 0.0, 0.0 };
					const std::vector<Point> exterior = localPath(patch.exterior);
					std::vector<std::vector<Point>> interiors;
					for (const Path& ring : patch.interiors)
					{
						interiors.push_back(localPath(ring));
					}
					if (planar::InRing(origin, exterior)
						&& std::none_of(interiors.begin(), interiors.end(), [&](const auto& ring) { return planar::InRing(origin, ring); }))
					{
						offer(origin);
					}
					along(exterior);
					for (const auto& ring : interiors)
					{
						along(ring);
					}
				}
				break;
			}

			Approach approach;
			approach.range = std::sqrt(bestSquared);
			approach.bearing = bestSquared == 0.0 ? 0.0
				: std::fmod(std::atan2(best.x, best.y) * kDegreesPerRadian + 360.0, 360.0);
			return approach;
		}
	}

	double LookAheadLength(double speedOverGround, const LookAheadSettings& settings)
	{
		return std::max({ speedOverGround * (settings.minutes / 60.0), settings.minimumLength, 0.0 });
	}

	std::vector<Position> LookAheadArea(Position position, double courseOverGround, double speedOverGround,
		const LookAheadSettings& settings)
	{
		const double course = courseOverGround;
		const double length = LookAheadLength(speedOverGround, settings);
		std::vector<Position> ring;
		if (settings.shape == LookAheadShape::Rectangle)
		{
			const double half = std::max(settings.width, 0.0) / 2.0 / geodesy::kMetresPerNauticalMile;
			const Position port = RhumbDestination(position, course - 90.0, half);
			const Position starboard = RhumbDestination(position, course + 90.0, half);
			ring.push_back(port);
			ring.push_back(RhumbDestination(port, course, length));
			ring.push_back(RhumbDestination(starboard, course, length));
			ring.push_back(starboard);
		}
		else
		{
			const double half = std::clamp(settings.halfAngle, 0.0, 180.0);
			const int steps = std::max(1, static_cast<int>(std::ceil((2.0 * half) / kArcStepDegrees)));
			ring.push_back(position);
			for (int step = 0; step <= steps; step++)
			{
				ring.push_back(RhumbDestination(position, course - half + (2.0 * half * step) / steps, length));
			}
		}
		ring.push_back(ring.front());
		return ring;
	}

	AlertPart MakeAlertPart(Geometry geometry)
	{
		AlertPart part;
		part.box = BoxOf(geometry);
		part.geometry = std::move(geometry);
		return part;
	}

	void AddAlertGeometry(AlertSource& source, const std::string& featureId, const std::string& featureCode,
		const std::string& reference, std::optional<int> plan, std::optional<int> monitor, Geometry geometry)
	{
		auto candidate = std::find_if(source.candidates.begin(), source.candidates.end(), [&](const AlertCandidate& each) {
			return each.featureId == featureId && each.reference == reference;
		});
		if (candidate == source.candidates.end())
		{
			AlertCandidate made;
			made.featureId = featureId;
			made.featureCode = featureCode;
			made.reference = reference;
			made.plan = plan;
			made.monitor = monitor;
			source.candidates.push_back(std::move(made));
			candidate = source.candidates.end() - 1;
		}
		for (const AlertPart& part : candidate->parts)
		{
			if (part.geometry == geometry)
			{
				return;
			}
		}
		candidate->parts.push_back(MakeAlertPart(std::move(geometry)));
	}

	std::vector<DetectedAlert> DetectAlerts(std::span<const Position> area, std::span<const AlertSource> sources,
		const AlertDetectionOptions& options)
	{
		std::vector<DetectedAlert> detected;
		if (area.size() < 4)
		{
			return detected;
		}
		const planar::MercatorAbout projection(area[0]);
		std::vector<Point> planarArea;
		planarArea.reserve(area.size());
		BoundingBox areaBox;
		areaBox.minLon = areaBox.minLat = std::numeric_limits<double>::infinity();
		areaBox.maxLon = areaBox.maxLat = -std::numeric_limits<double>::infinity();
		for (const Position& position : area)
		{
			planarArea.push_back(projection.Project(position));
			areaBox.minLon = std::min(areaBox.minLon, position.lon);
			areaBox.maxLon = std::max(areaBox.maxLon, position.lon);
			areaBox.minLat = std::min(areaBox.minLat, position.lat);
			areaBox.maxLat = std::max(areaBox.maxLat, position.lat);
		}
		// The quick rejection is on raw longitudes, which an area across the date line would defeat.
		const bool acrossDateLine = areaBox.maxLon - areaBox.minLon > 180.0;

		// The coverages of every source, for leaving out what a larger scale covers.
		std::vector<CoverageRings> coverages;
		for (const AlertSource& source : sources)
		{
			for (const AlertCoverage& coverage : source.coverage)
			{
				if (coverage.scale <= 0 || coverage.area.exterior.size() < 4)
				{
					continue;
				}
				CoverageRings rings;
				rings.scale = coverage.scale;
				rings.exterior = RingOf(coverage.area.exterior);
				for (const Path& interior : coverage.area.interiors)
				{
					rings.interiors.push_back(RingOf(interior));
				}
				coverages.push_back(std::move(rings));
			}
		}

		for (const AlertSource& source : sources)
		{
			// The largest scale of the source itself; nothing is left out of a source without one.
			int ownScale = 0;
			for (const AlertCoverage& coverage : source.coverage)
			{
				if (coverage.scale > 0 && (ownScale == 0 || coverage.scale < ownScale))
				{
					ownScale = coverage.scale;
				}
			}
			const bool hasLargerScale = ownScale > 0 && std::any_of(coverages.begin(), coverages.end(),
				[&](const CoverageRings& coverage) { return coverage.scale < ownScale; });
			const auto superseded = [&](const Geometry& geometry) {
				return hasLargerScale
					&& CoveredAtALargerScale(ClipGeometryToPlanarArea(geometry, planarArea, projection), ownScale, coverages);
			};

			for (const AlertCandidate& candidate : source.candidates)
			{
				const std::optional<int> group = options.mode == AlertMode::RouteMonitor ? candidate.monitor : candidate.plan;
				if (group && options.excludedAlertGroups.contains(*group))
				{
					continue;
				}
				const bool byBoundary = options.boundaryAlerts.contains(candidate.reference);
				std::vector<Geometry> geometries;
				for (const AlertPart& part : candidate.parts)
				{
					if (!acrossDateLine && !BoxesMeet(part.box, areaBox))
					{
						continue;
					}
					if (byBoundary && part.geometry.type == GeometryType::Surface)
					{
						Geometry outline = BoundaryOf(part.geometry);
						if (GeometryMeetsArea(outline, planarArea, projection) && !superseded(outline))
						{
							geometries.push_back(std::move(outline));
						}
					}
					else if (GeometryMeetsArea(part.geometry, planarArea, projection) && !superseded(part.geometry))
					{
						geometries.push_back(part.geometry);
					}
				}
				if (geometries.empty())
				{
					continue;
				}

				const AlertCatalogue* catalogue = source.catalogue;
				const AlertItem* item = nullptr;
				if (catalogue)
				{
					const auto found = catalogue->alerts.find(candidate.reference);
					if (found != catalogue->alerts.end())
					{
						item = &found->second;
					}
				}
				const AlertInfo* info = item && item->In(options.mode) ? &*item->In(options.mode) : nullptr;
				// An alert the catalogue defines, but not for this mode, is not raised in it.
				if (item && !info)
				{
					continue;
				}

				AlertPriority priority = AlertPriority::Caution;
				if (info)
				{
					priority = info->defaultPriority;
					const auto chosen = options.priorities.find(candidate.reference);
					if (chosen != options.priorities.end()
						&& std::find(info->priorities.begin(), info->priorities.end(), chosen->second) != info->priorities.end())
					{
						priority = chosen->second;
					}
				}

				const AlertHighlight* highlight = nullptr;
				if (info && info->highlight)
				{
					const auto found = catalogue->highlights.find(*info->highlight);
					if (found != catalogue->highlights.end())
					{
						highlight = &found->second;
					}
				}
				// The instruction's own viewing group when it names one; otherwise the highlight
				// answers to all of its groups, and is off while any of them is (Part 9 9-13.4.6
				// `msg`; 9-11.1.3 for the instruction itself).
				bool switchedOff = false;
				if (highlight && highlight->optional)
				{
					if (group)
					{
						switchedOff = options.hiddenViewingGroups.contains(*group);
					}
					else
					{
						switchedOff = std::any_of(highlight->viewingGroups.begin(), highlight->viewingGroups.end(),
							[&](int viewingGroup) { return options.hiddenViewingGroups.contains(viewingGroup); });
					}
				}

				const auto messageText = [&](const std::optional<std::string>& id) -> std::optional<std::string> {
					if (!catalogue || !id)
					{
						return std::nullopt;
					}
					const auto found = catalogue->messages.find(*id);
					if (found == catalogue->messages.end())
					{
						return std::nullopt;
					}
					return found->second.text;
				};

				DetectedAlert alert;
				alert.sourceId = source.id;
				alert.sourceName = source.name;
				alert.featureId = candidate.featureId;
				alert.featureCode = candidate.featureCode;
				alert.reference = candidate.reference;
				alert.priority = priority;
				alert.message = candidate.reference;
				if (item && item->name && !item->name->empty())
				{
					alert.message = *item->name;
				}
				if (info)
				{
					if (const auto text = messageText(info->message); text && !text->empty())
					{
						alert.message = *text;
					}
				}
				alert.highlightStyle = highlight ? highlight->style
					: priority == AlertPriority::Alarm ? kAlarmHighlight : kCautionHighlight;
				alert.highlighted = !switchedOff;
				if (switchedOff)
				{
					alert.highlightOffMessage = messageText(highlight->offMessage);
				}
				if (options.from)
				{
					Approach nearest{ std::numeric_limits<double>::infinity(), 0.0 };
					for (const Geometry& geometry : geometries)
					{
						const Approach approach = Nearest(geometry, *options.from);
						if (approach.range < nearest.range)
						{
							nearest = approach;
						}
					}
					alert.range = nearest.range;
					alert.bearing = nearest.bearing;
				}
				for (const Geometry& geometry : geometries)
				{
					auto clipped = ClipGeometryToPlanarArea(geometry, planarArea, projection);
					alert.withinArea.insert(alert.withinArea.end(), std::make_move_iterator(clipped.begin()),
						std::make_move_iterator(clipped.end()));
				}
				alert.geometries = std::move(geometries);
				detected.push_back(std::move(alert));
			}
		}

		std::stable_sort(detected.begin(), detected.end(), [](const DetectedAlert& a, const DetectedAlert& b) {
			if (a.priority != b.priority)
			{
				return a.priority < b.priority;
			}
			return a.range.value_or(0.0) < b.range.value_or(0.0);
		});
		return detected;
	}

	std::optional<AlertPriority> HighestAlertPriority(std::span<const DetectedAlert> alerts)
	{
		std::optional<AlertPriority> highest;
		for (const DetectedAlert& alert : alerts)
		{
			if (!highest || alert.priority < *highest)
			{
				highest = alert.priority;
			}
		}
		return highest;
	}
}

namespace s100::alert
{
	std::optional<double> ZoneOfConfidenceUncertainty(int category)
	{
		switch (category)
		{
		case 1: return 5.0;     // A1
		case 2: return 20.0;    // A2
		case 3: return 50.0;    // B
		case 4:                 // C
		case 5:                 // D
		case 6: return 500.0;   // U
		default: return std::nullopt;
		}
	}

	UncertaintyLookup::UncertaintyLookup(std::span<const AlertSource> sources)
	{
		for (const AlertSource& source : sources)
		{
			int scale = 0;
			for (const AlertCoverage& coverage : source.coverage)
			{
				if (coverage.scale > 0 && (scale == 0 || coverage.scale < scale))
				{
					scale = coverage.scale;
				}
			}
			for (const UncertaintyArea& area : source.uncertainty)
			{
				if (area.area.exterior.size() < 4 || !(area.metres >= 0.0))
				{
					continue;
				}
				Entry entry;
				entry.scale = scale;
				entry.metres = area.metres;
				entry.minLon = entry.maxLon = area.area.exterior.front().lon;
				entry.minLat = entry.maxLat = area.area.exterior.front().lat;
				for (const Position& position : area.area.exterior)
				{
					entry.minLon = std::min(entry.minLon, position.lon);
					entry.maxLon = std::max(entry.maxLon, position.lon);
					entry.minLat = std::min(entry.minLat, position.lat);
					entry.maxLat = std::max(entry.maxLat, position.lat);
					entry.exterior.push_back({ position.lon, position.lat });
				}
				for (const Path& interior : area.area.interiors)
				{
					std::vector<planar::Point> ring;
					ring.reserve(interior.size());
					for (const Position& position : interior)
					{
						ring.push_back({ position.lon, position.lat });
					}
					entry.interiors.push_back(std::move(ring));
				}
				entries.push_back(std::move(entry));
			}
		}
	}

	double UncertaintyLookup::At(Position position) const
	{
		const planar::Point point{ position.lon, position.lat };
		// A dataset of a scale not known says only where no other does.
		const auto rank = [](int scale) { return scale > 0 ? scale : (std::numeric_limits<int>::max)(); };
		int best = 0;
		double metres = 0.0;
		bool found = false;
		for (const Entry& entry : entries)
		{
			if (position.lon < entry.minLon || position.lon > entry.maxLon || position.lat < entry.minLat || position.lat > entry.maxLat)
			{
				continue;
			}
			if (found && rank(entry.scale) > best)
			{
				continue;
			}
			if (!planar::InRing(point, entry.exterior)
				|| std::any_of(entry.interiors.begin(), entry.interiors.end(),
					[&](const std::vector<planar::Point>& hole) { return planar::InRing(point, hole); }))
			{
				continue;
			}
			if (!found || rank(entry.scale) < best)
			{
				best = rank(entry.scale);
				metres = entry.metres;
				found = true;
			}
			else
			{
				metres = std::max(metres, entry.metres);
			}
		}
		return metres;
	}
}
