#include "Corridor.h"

#include "Turn.h"

#include "../LatLonUtility/Planar.h"

#include <array>
#include <cmath>
#include <map>
#include <numbers>
#include <optional>

namespace s100::route
{
	using namespace s100::planar;

	namespace
	{
		// The arc round the outside of a turn is drawn as this many chords.
		constexpr int kArcSegments = 32;

		constexpr double kMetresPerNauticalMile = s100::geodesy::kMetresPerNauticalMile;

		Side handOf(CorridorSide side)
		{
			return side == CorridorSide::Port ? Side::Left : Side::Right;
		}

		double limitOf(const Waypoint& waypoint, CorridorSide side)
		{
			return side == CorridorSide::Port ? waypoint.xtlPort : waypoint.xtlStarboard;
		}

		// A length in nautical miles on the plane at a latitude.
		double planarMiles(double nauticalMiles, double latitude)
		{
			return PlanarLength(nauticalMiles * kMetresPerNauticalMile, latitude);
		}

		struct LeadingPiece
		{
			CorridorLineKind kind = CorridorLineKind::Connector;
			std::vector<Point> points;
		};

		// The pieces of one side of one leg, in order along the leg: whatever joins it to the leg
		// before, then its own limit line.
		struct SidePieces
		{
			std::vector<LeadingPiece> leading;
			// Trimmed at either end where it meets a neighbour.
			std::array<Point, 2> line;
		};

		using Segment = std::array<Point, 2>;

		// The limit line of the leg, offset on the given side. The offset is a distance on the
		// ground, so it is scaled at each end's latitude.
		std::optional<Segment> offsetLine(Point from, Point to, double fromLat, double toLat, double limit, Side hand)
		{
			const auto normal = NormalVector(from, to, hand);
			if (!normal)
			{
				return std::nullopt;
			}
			return Segment{ from + *normal * planarMiles(limit, fromLat), to + *normal * planarMiles(limit, toLat) };
		}

		// Across a change of limit at `to`: from the old offset to the new, along the normal of the
		// leg that arrives.
		std::optional<std::vector<Point>> offsetConnector(Point from, Point to, double toLat, double previousLimit, double currentLimit, Side hand)
		{
			const auto normal = NormalVector(from, to, hand);
			if (!normal)
			{
				return std::nullopt;
			}
			return std::vector<Point>{ to + *normal * planarMiles(previousLimit, toLat), to + *normal * planarMiles(currentLimit, toLat) };
		}

		// The arc about `to`, starting on the normal of `from`->`to` and sweeping `sweepDegrees`
		// (positive anticlockwise).
		std::optional<std::vector<Point>> offsetArc(Point from, Point to, double toLat, double limit, double sweepDegrees, Side hand)
		{
			const double radius = planarMiles(limit, toLat);
			if (!(radius > 0.0))
			{
				return std::nullopt;
			}
			const double lineAngle = std::atan2(to.y - from.y, to.x - from.x);
			const double startAngle = hand == Side::Left ? lineAngle + std::numbers::pi / 2.0 : lineAngle - std::numbers::pi / 2.0;
			const double sweep = (sweepDegrees * std::numbers::pi) / 180.0;
			std::vector<Point> points;
			points.reserve(kArcSegments + 1);
			for (int i = 0; i <= kArcSegments; i++)
			{
				const double angle = startAngle + (sweep * i) / kArcSegments;
				points.push_back({ to.x + radius * std::cos(angle), to.y + radius * std::sin(angle) });
			}
			return points;
		}

		// Joins the limit line of a leg to the one before it on the same side. Lines that cross are
		// both cut at the crossing. Lines that do not cross because the limit changed are cut where
		// the other leg's normal through the waypoint meets them, and a connector is laid across
		// the step. Lines that merely part, on the outside of a turn, are left for the arc.
		void joinToPrevious(SidePieces& previous, SidePieces& current, const Segment& previousLeg, const Segment& currentLeg, Side hand)
		{
			if (const auto crossing = SegmentIntersection(previous.line[0], previous.line[1], current.line[0], current.line[1]))
			{
				previous.line[1] = *crossing;
				current.line[0] = *crossing;
				return;
			}
			const Point waypoint = currentLeg[0];
			const double previousOffset = Distance(previous.line[1], waypoint);
			const double currentOffset = Distance(current.line[0], waypoint);
			if (currentOffset > previousOffset)
			{
				// The limit widens: the new leg's normal through the waypoint cuts the old line short.
				const auto normal = NormalVector(currentLeg[0], currentLeg[1], hand);
				if (!normal)
				{
					return;
				}
				if (const auto cut = SegmentIntersection(previous.line[0], previous.line[1], waypoint, waypoint + *normal * (currentOffset * 2.0)))
				{
					previous.line[1] = *cut;
					current.leading.push_back({ CorridorLineKind::Connector, { *cut, current.line[0] } });
				}
			}
			else if (currentOffset < previousOffset)
			{
				// The limit narrows: the old leg's normal through the waypoint cuts the new line's start off.
				const auto normal = NormalVector(previousLeg[0], previousLeg[1], hand);
				if (!normal)
				{
					return;
				}
				if (const auto cut = SegmentIntersection(current.line[0], current.line[1], waypoint, waypoint + *normal * (previousOffset * 2.0)))
				{
					const Point previousEnd = previous.line[1];
					current.line[0] = *cut;
					current.leading.push_back({ CorridorLineKind::Connector, { previousEnd, *cut } });
				}
			}
		}

		// Drops a point that repeats the one before it.
		std::vector<Point> compact(const std::vector<Point>& points)
		{
			std::vector<Point> out;
			out.reserve(points.size());
			for (const Point& point : points)
			{
				if (!out.empty() && std::abs(out.back().x - point.x) < 1e-12 && std::abs(out.back().y - point.y) < 1e-12)
				{
					continue;
				}
				out.push_back(point);
			}
			return out;
		}

		std::vector<Position> unproject(const MercatorAbout& plane, std::span<const Point> points)
		{
			std::vector<Position> positions;
			positions.reserve(points.size());
			for (const Point& point : points)
			{
				positions.push_back(plane.Unproject(point));
			}
			return positions;
		}

		// One side of a leg as one run of points: what leads it, then its line.
		std::vector<Point> pathOf(const SidePieces& pieces)
		{
			std::vector<Point> points;
			for (const auto& piece : pieces.leading)
			{
				points.insert(points.end(), piece.points.begin(), piece.points.end());
			}
			points.push_back(pieces.line[0]);
			points.push_back(pieces.line[1]);
			return compact(points);
		}
	}

	RouteCorridor RouteCorridorOf(std::span<const Waypoint> route)
	{
		RouteCorridor corridor;
		if (route.size() < 2)
		{
			return corridor;
		}
		const MercatorAbout plane(route[0].position);
		std::vector<Point> points;
		points.reserve(route.size());
		for (const Waypoint& waypoint : route)
		{
			points.push_back(plane.Project(waypoint.position));
		}

		static constexpr CorridorSide kSides[] = { CorridorSide::Port, CorridorSide::Starboard };
		std::map<std::size_t, SidePieces> sides[2];
		const auto piecesOf = [&sides](CorridorSide side) -> std::map<std::size_t, SidePieces>& { return sides[side == CorridorSide::Port ? 0 : 1]; };

		for (const CorridorSide side : kSides)
		{
			const Side hand = handOf(side);
			SidePieces* lastPieces = nullptr;
			Segment lastLeg{};
			for (std::size_t i = 1; i < route.size(); i++)
			{
				const Waypoint& waypoint = route[i];
				if (!waypoint.HasLeg())
				{
					continue;
				}
				const Point from = points[i - 1];
				const Point to = points[i];
				const auto line = offsetLine(from, to, route[i - 1].position.lat, waypoint.position.lat, limitOf(waypoint, side), hand);
				if (!line)
				{
					continue;
				}
				SidePieces& pieces = piecesOf(side)[i];
				pieces.line = *line;
				if (lastPieces)
				{
					joinToPrevious(*lastPieces, pieces, lastLeg, { from, to }, hand);
				}
				lastPieces = &pieces;
				lastLeg = { from, to };
			}
		}

		// At each turn, the outside limit lines part: a connector takes up any change of limit, then
		// an arc closes the gap.
		for (std::size_t i = 2; i < route.size(); i++)
		{
			const Waypoint& before = route[i - 2];
			const Waypoint& at = route[i - 1];
			const Waypoint& waypoint = route[i];
			if (!at.HasLeg() || !waypoint.HasLeg())
			{
				continue;
			}
			const double turn = TurnAngle(before.position, at.position, waypoint.position);
			std::vector<CorridorSide> outside;
			if (turn == 0.0)
			{
				outside = { CorridorSide::Port, CorridorSide::Starboard };
			}
			else
			{
				outside = { turn > 0.0 ? CorridorSide::Port : CorridorSide::Starboard };
			}
			for (const CorridorSide side : outside)
			{
				auto found = piecesOf(side).find(i);
				if (found == piecesOf(side).end())
				{
					continue;
				}
				SidePieces& pieces = found->second;
				const Side hand = handOf(side);
				const double previousLimit = limitOf(at, side);
				const double currentLimit = limitOf(waypoint, side);
				// Straight on with a changed limit, the join already stepped across.
				if (previousLimit != currentLimit && !(turn == 0.0 && !pieces.leading.empty()))
				{
					if (auto connector = offsetConnector(points[i - 2], points[i - 1], at.position.lat, previousLimit, currentLimit, hand))
					{
						pieces.leading.push_back({ CorridorLineKind::Connector, std::move(*connector) });
					}
				}
				if (turn != 0.0)
				{
					// A starboard turn is clockwise, which is a negative sweep on the plane.
					if (auto arc = offsetArc(points[i - 2], points[i - 1], at.position.lat, currentLimit, -turn, hand))
					{
						pieces.leading.push_back({ CorridorLineKind::Arc, std::move(*arc) });
					}
				}
			}
		}

		for (std::size_t i = 1; i < route.size(); i++)
		{
			const auto port = piecesOf(CorridorSide::Port).find(i);
			const auto starboard = piecesOf(CorridorSide::Starboard).find(i);
			if (port == piecesOf(CorridorSide::Port).end() || starboard == piecesOf(CorridorSide::Starboard).end())
			{
				continue;
			}
			for (const CorridorSide side : kSides)
			{
				const SidePieces& pieces = side == CorridorSide::Port ? port->second : starboard->second;
				for (const auto& piece : pieces.leading)
				{
					corridor.lines.push_back({ i, side, piece.kind, unproject(plane, piece.points) });
				}
				corridor.lines.push_back({ i, side, CorridorLineKind::Limit, unproject(plane, pieces.line) });
			}

			std::vector<Point> around = pathOf(port->second);
			const std::vector<Point> back = pathOf(starboard->second);
			around.insert(around.end(), back.rbegin(), back.rend());
			std::vector<Point> ring = compact(around);
			if (ring.size() < 3)
			{
				continue;
			}
			ring.push_back(ring.front());
			corridor.legs.push_back({ i, unproject(plane, ring) });
		}
		return corridor;
	}

	double CorridorWidth(const Waypoint& waypoint)
	{
		return waypoint.xtlPort + waypoint.xtlStarboard;
	}

	double CrossTrackDistance(Position from, Position to, Position position)
	{
		const MercatorAbout plane(position);
		const Point a = plane.Project(from);
		const Point b = plane.Project(to);
		const Point p = plane.Project(position);
		const Point direction = b - a;
		const double span = direction.x * direction.x + direction.y * direction.y;
		if (span == 0.0)
		{
			return 0.0;
		}
		// Signed distance on the plane, left of the course negative; scaled back to miles at this latitude.
		const double left = (direction.x * (p.y - a.y) - direction.y * (p.x - a.x)) / std::sqrt(span);
		return -left / planarMiles(1.0, position.lat);
	}
}
