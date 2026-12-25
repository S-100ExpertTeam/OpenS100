#include "stdafx.h"
#include "AreaClip.h"

#include <algorithm>
#include <optional>

namespace s100::alert
{
	namespace
	{
		using planar::Point;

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

		Path Unprojected(const std::vector<Point>& points, const planar::MercatorAbout& projection)
		{
			Path path;
			path.reserve(points.size());
			for (const Point& point : points)
			{
				path.push_back(projection.Unproject(point));
			}
			return path;
		}

		std::vector<Point> Closed(std::vector<Point> ring)
		{
			ring.push_back(ring.front());
			return ring;
		}

		std::vector<Point> Open(std::span<const Point> ring)
		{
			std::vector<Point> open(ring.begin(), ring.end());
			if (open.size() > 1 && open.front() == open.back())
			{
				open.pop_back();
			}
			return open;
		}

		// The stretches of `path` inside `area`. Each leg is cut at every edge of the area it
		// crosses and each piece kept or dropped by where its middle lies, so the area need not
		// be convex; pieces that follow on from one another stay one line.
		std::vector<std::vector<Point>> ClipPath(const std::vector<Point>& path, std::span<const Point> area)
		{
			std::vector<std::vector<Point>> pieces;
			std::optional<std::vector<Point>> current;
			const auto flush = [&] {
				if (current)
				{
					pieces.push_back(std::move(*current));
				}
				current.reset();
			};
			for (std::size_t i = 1; i < path.size(); i++)
			{
				const Point a = path[i - 1];
				const Point b = path[i];
				const double dx = b.x - a.x;
				const double dy = b.y - a.y;
				std::vector<double> cuts{ 0.0, 1.0 };
				for (std::size_t j = 1; j < area.size(); j++)
				{
					const Point c = area[j - 1];
					const Point d = area[j];
					const double edgeX = d.x - c.x;
					const double edgeY = d.y - c.y;
					const double denominator = dx * edgeY - dy * edgeX;
					if (denominator == 0.0)
					{
						continue;
					}
					const double t = ((c.x - a.x) * edgeY - (c.y - a.y) * edgeX) / denominator;
					const double u = ((c.x - a.x) * dy - (c.y - a.y) * dx) / denominator;
					if (t > 0.0 && t < 1.0 && u >= 0.0 && u <= 1.0)
					{
						cuts.push_back(t);
					}
				}
				std::sort(cuts.begin(), cuts.end());
				// The ends are the vertices themselves, so a line through several legs joins up exactly.
				const auto at = [&](double t) -> Point {
					return t == 0.0 ? a : t == 1.0 ? b : Point{ a.x + dx * t, a.y + dy * t };
				};
				for (std::size_t k = 1; k < cuts.size(); k++)
				{
					const double from = cuts[k - 1];
					const double to = cuts[k];
					if (to - from <= 0.0)
					{
						continue;
					}
					if (!planar::InRing(at((from + to) / 2.0), area))
					{
						flush();
						continue;
					}
					const Point start = at(from);
					if (current && !current->empty() && current->back() == start)
					{
						current->push_back(at(to));
					}
					else
					{
						flush();
						current = std::vector<Point>{ start, at(to) };
					}
				}
			}
			flush();
			return pieces;
		}

		double SignedArea(const std::vector<Point>& ring)
		{
			double sum = 0.0;
			for (std::size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i, i++)
			{
				sum += ring[j].x * ring[i].y - ring[i].x * ring[j].y;
			}
			return sum / 2.0;
		}

		int Sign(double value)
		{
			return value > 0.0 ? 1 : value < 0.0 ? -1 : 0;
		}

		bool IsConvex(const std::vector<Point>& ring)
		{
			int sign = 0;
			for (std::size_t i = 0; i < ring.size(); i++)
			{
				const int turn = Sign(planar::Cross(ring[i], ring[(i + 1) % ring.size()], ring[(i + 2) % ring.size()]));
				if (turn == 0)
				{
					continue;
				}
				if (sign != 0 && turn != sign)
				{
					return false;
				}
				sign = turn;
			}
			return true;
		}

		std::vector<Point> Anticlockwise(std::vector<Point> part)
		{
			if (SignedArea(part) < 0.0)
			{
				std::reverse(part.begin(), part.end());
			}
			return part;
		}

		// The area as convex pieces, each anticlockwise, which is what clipping a ring against it
		// needs. A convex area is one piece. Any other is taken as a fan about its first vertex,
		// and the fan gathered into as few pieces as stay convex: a sector wider than a half
		// circle comes to two or three.
		std::vector<std::vector<Point>> ConvexParts(std::span<const Point> area)
		{
			const std::vector<Point> ring = Open(area);
			if (ring.size() < 3)
			{
				return {};
			}
			if (IsConvex(ring))
			{
				return { Anticlockwise(ring) };
			}
			std::vector<std::vector<Point>> parts;
			const auto fan = [&](std::size_t start, std::size_t end) {
				std::vector<Point> part{ ring[0] };
				part.insert(part.end(), ring.begin() + start, ring.begin() + end);
				return part;
			};
			for (std::size_t start = 1; start < ring.size() - 1;)
			{
				std::size_t end = start + 1;
				while (end + 1 < ring.size() && IsConvex(fan(start, end + 2)))
				{
					end++;
				}
				std::vector<Point> part = fan(start, end + 1);
				if (SignedArea(part) != 0.0)
				{
					parts.push_back(Anticlockwise(std::move(part)));
				}
				start = end;
			}
			return parts;
		}

		// Sutherland-Hodgman: `ring` cut down to an anticlockwise convex `clip`; both open. Empty
		// when nothing is left.
		std::vector<Point> ClipRing(const std::vector<Point>& ring, const std::vector<Point>& clip)
		{
			std::vector<Point> output = Open(ring);
			for (std::size_t i = 0; i < clip.size() && !output.empty(); i++)
			{
				const Point c1 = clip[i];
				const Point c2 = clip[(i + 1) % clip.size()];
				const std::vector<Point> input = std::move(output);
				output.clear();
				for (std::size_t j = 0; j < input.size(); j++)
				{
					const Point from = input[(j + input.size() - 1) % input.size()];
					const Point to = input[j];
					const double fromSide = planar::Cross(c1, c2, from);
					const double toSide = planar::Cross(c1, c2, to);
					if ((fromSide >= 0.0) != (toSide >= 0.0))
					{
						const double t = fromSide / (fromSide - toSide);
						output.push_back({ from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t });
					}
					if (toSide >= 0.0)
					{
						output.push_back(to);
					}
				}
			}
			return output;
		}

		void AppendClipped(std::vector<Path>& segments, const Path& path, std::span<const Point> area,
			const planar::MercatorAbout& projection)
		{
			for (const auto& piece : ClipPath(Projected(path, projection), area))
			{
				segments.push_back(Unprojected(piece, projection));
			}
		}
	}

	std::vector<Geometry> ClipGeometryToArea(const Geometry& geometry, std::span<const Position> area)
	{
		if (area.size() < 4)
		{
			return {};
		}
		const planar::MercatorAbout projection(area[0]);
		std::vector<Point> planarArea;
		planarArea.reserve(area.size());
		for (const Position& position : area)
		{
			planarArea.push_back(projection.Project(position));
		}
		return ClipGeometryToPlanarArea(geometry, planarArea, projection);
	}

	std::vector<Geometry> ClipGeometryToPlanarArea(const Geometry& geometry, std::span<const planar::Point> area,
		const planar::MercatorAbout& projection)
	{
		std::vector<Geometry> result;
		switch (geometry.type)
		{
		case GeometryType::Point:
			if (!geometry.positions.empty() && planar::InRing(projection.Project(geometry.positions.front()), area))
			{
				result.push_back(geometry);
			}
			break;
		case GeometryType::MultiPoint:
		{
			std::vector<Position> positions;
			for (const Position& position : geometry.positions)
			{
				if (planar::InRing(projection.Project(position), area))
				{
					positions.push_back(position);
				}
			}
			if (!positions.empty())
			{
				result.push_back(MultiPointGeometry(std::move(positions)));
			}
			break;
		}
		case GeometryType::Curve:
		{
			std::vector<Path> segments;
			for (const Path& segment : geometry.segments)
			{
				AppendClipped(segments, segment, area, projection);
			}
			if (!segments.empty())
			{
				result.push_back(CurveGeometry(std::move(segments)));
			}
			break;
		}
		case GeometryType::Surface:
		{
			const auto parts = ConvexParts(area);
			std::vector<Patch> patches;
			std::vector<Path> boundary;
			for (const Patch& patch : geometry.patches)
			{
				const std::vector<Point> exterior = Projected(patch.exterior, projection);
				std::vector<std::vector<Point>> interiors;
				for (const Path& ring : patch.interiors)
				{
					interiors.push_back(Projected(ring, projection));
				}
				for (const auto& part : parts)
				{
					const std::vector<Point> shared = ClipRing(exterior, part);
					if (shared.size() < 3)
					{
						continue;
					}
					Patch clipped;
					clipped.exterior = Unprojected(Closed(shared), projection);
					for (const auto& ring : interiors)
					{
						const std::vector<Point> hole = ClipRing(ring, part);
						if (hole.size() >= 3)
						{
							clipped.interiors.push_back(Unprojected(Closed(hole), projection));
						}
					}
					patches.push_back(std::move(clipped));
				}
				AppendClipped(boundary, patch.exterior, area, projection);
				for (const Path& ring : patch.interiors)
				{
					AppendClipped(boundary, ring, area, projection);
				}
			}
			if (!patches.empty())
			{
				result.push_back(SurfaceGeometry(std::move(patches)));
			}
			if (!boundary.empty())
			{
				result.push_back(CurveGeometry(std::move(boundary)));
			}
			break;
		}
		}
		return result;
	}
}
