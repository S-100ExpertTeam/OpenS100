#pragma once
// Geometry as positions on the ellipsoid, for what is met, measured or cut against an area on
// the chart: a look-ahead area, the corridor of a route. It is what a drawing instruction draws,
// taken out of the dataset's own model, so that the tests of an alert know nothing of a dataset.
//
// Ported from opens100-web packages/core/src/geometry.ts (Point, MultiPoint, Curve, Surface).
#include "../LatLonUtility/Geodesy.h"

#include <utility>
#include <vector>

namespace s100::alert
{
	using Position = geodesy::Position;
	using Path = std::vector<Position>;

	// One piece of a surface: its outer ring and the holes in it. Rings are closed.
	struct Patch
	{
		Path exterior;
		std::vector<Path> interiors;

		friend bool operator==(const Patch&, const Patch&) = default;
	};

	enum class GeometryType { Point, MultiPoint, Curve, Surface };

	struct Geometry
	{
		GeometryType type = GeometryType::Point;
		// Point: the one position. MultiPoint: all of them.
		std::vector<Position> positions;
		// Curve: its lines, which need not join.
		std::vector<Path> segments;
		// Surface.
		std::vector<Patch> patches;

		friend bool operator==(const Geometry&, const Geometry&) = default;
	};

	[[nodiscard]] inline Geometry PointGeometry(Position position)
	{
		Geometry geometry;
		geometry.type = GeometryType::Point;
		geometry.positions.push_back(position);
		return geometry;
	}

	[[nodiscard]] inline Geometry MultiPointGeometry(std::vector<Position> positions)
	{
		Geometry geometry;
		geometry.type = GeometryType::MultiPoint;
		geometry.positions = std::move(positions);
		return geometry;
	}

	[[nodiscard]] inline Geometry CurveGeometry(std::vector<Path> segments)
	{
		Geometry geometry;
		geometry.type = GeometryType::Curve;
		geometry.segments = std::move(segments);
		return geometry;
	}

	[[nodiscard]] inline Geometry SurfaceGeometry(std::vector<Patch> patches)
	{
		Geometry geometry;
		geometry.type = GeometryType::Surface;
		geometry.patches = std::move(patches);
		return geometry;
	}

	// Every position of the geometry, in its order.
	template <typename Visit>
	void ForEachPosition(const Geometry& geometry, Visit&& visit)
	{
		for (const Position& position : geometry.positions)
		{
			visit(position);
		}
		for (const Path& segment : geometry.segments)
		{
			for (const Position& position : segment)
			{
				visit(position);
			}
		}
		for (const Patch& patch : geometry.patches)
		{
			for (const Position& position : patch.exterior)
			{
				visit(position);
			}
			for (const Path& ring : patch.interiors)
			{
				for (const Position& position : ring)
				{
					visit(position);
				}
			}
		}
	}
}
