#pragma once
// Plane geometry for areas a few miles across: the corridor of a route, a look-ahead area and
// whatever else has to be met, measured or cut against chart geometry.
//
// The plane is the Mercator chart of the WGS 84 ellipsoid about a reference position, in degrees
// both ways: x is the longitude from the reference, y the isometric latitude. Rhumb lines are
// straight on it, and longitudes are taken the short way round from the reference, so that an
// area across the date line stays whole.
//
// Ported from opens100-web packages/core/src/planar.ts and route/vector.ts.
#include "Geodesy.h"

#include <optional>
#include <span>

namespace s100::planar
{
	struct Point
	{
		double x = 0.0;
		double y = 0.0;

		friend bool operator==(const Point&, const Point&) = default;
	};

	constexpr Point operator+(Point a, Point b) { return { a.x + b.x, a.y + b.y }; }
	constexpr Point operator-(Point a, Point b) { return { a.x - b.x, a.y - b.y }; }
	constexpr Point operator*(Point v, double s) { return { v.x * s, v.y * s }; }
	constexpr double Dot(Point a, Point b) { return a.x * b.x + a.y * b.y; }
	constexpr double Cross(Point a, Point b) { return a.x * b.y - a.y * b.x; }
	double Length(Point v);
	double Distance(Point a, Point b);

	// The vector at length one; nothing for a vector of no length.
	[[nodiscard]] std::optional<Point> Normalize(Point v);

	enum class Side { Left, Right };

	// The unit normal to `from`->`to` on the given side; nothing for a segment of no length.
	[[nodiscard]] std::optional<Point> NormalVector(Point from, Point to, Side side);

	// Mercator of the WGS 84 ellipsoid about a reference position.
	class MercatorAbout
	{
	public:
		explicit MercatorAbout(geodesy::Position reference) : reference(reference) {}

		[[nodiscard]] Point Project(geodesy::Position position) const;
		[[nodiscard]] geodesy::Position Unproject(Point point) const;

	private:
		geodesy::Position reference;
	};

	// Even-odd; the ring may be closed or open.
	[[nodiscard]] bool InRing(Point point, std::span<const Point> ring);

	// Twice the signed area of the triangle: positive when `c` lies to the left of `a`->`b`.
	constexpr double Cross(Point a, Point b, Point c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); }

	// Whether the segments `a`-`b` and `c`-`d` touch or cross.
	[[nodiscard]] bool SegmentsMeet(Point a, Point b, Point c, Point d);

	// Where the segments `p1`-`q1` and `p2`-`q2` cross; nothing when they do not or are parallel.
	[[nodiscard]] std::optional<Point> SegmentIntersection(Point p1, Point q1, Point p2, Point q2);

	// A distance on the ground (metres) as a length on the plane at a latitude (degrees): a degree
	// of longitude is as long as the parallel of the ellipsoid makes it there, and the Mercator
	// plane stretches northings by the same amount.
	[[nodiscard]] double PlanarLength(double metres, double latitude);
}
