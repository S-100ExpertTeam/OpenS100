#include "Planar.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace s100::planar
{
	namespace
	{
		constexpr double kRadiansPerDegree = std::numbers::pi / 180.0;
		constexpr double kWgs84A = 6378137.0;
		constexpr double kWgs84F = 1.0 / 298.257223563;
		constexpr double kE2 = kWgs84F * (2.0 - kWgs84F);
		const double kE = std::sqrt(kE2);

		// The isometric latitude of `phi` (radians): the ordinate of the ellipsoid's Mercator chart.
		double isometricLatitude(double phi)
		{
			const double sine = std::sin(phi);
			return std::atanh(sine) - kE * std::atanh(kE * sine);
		}

		// The latitude (radians) of an isometric latitude.
		double latitudeOfIsometric(double psi)
		{
			double phi = 2.0 * std::atan(std::exp(psi)) - std::numbers::pi / 2.0;
			for (int i = 0; i < 12; i++)
			{
				const double sine = kE * std::sin(phi);
				const double next = 2.0 * std::atan(std::exp(psi) * std::pow((1.0 + sine) / (1.0 - sine), kE / 2.0)) - std::numbers::pi / 2.0;
				const double change = std::abs(next - phi);
				phi = next;
				if (change < 1e-14)
				{
					break;
				}
			}
			return phi;
		}

		// Metres along a parallel per radian of longitude, at latitude `phi` (radians).
		double parallelRadius(double phi)
		{
			const double sine = std::sin(phi);
			return (kWgs84A * std::cos(phi)) / std::sqrt(1.0 - kE2 * sine * sine);
		}

		// A longitude difference or a longitude brought to [-180, 180).
		double wrap(double degrees)
		{
			return std::fmod(std::fmod(degrees + 180.0, 360.0) + 360.0, 360.0) - 180.0;
		}

		int sign(double value)
		{
			return (value > 0.0) - (value < 0.0);
		}

		bool within(Point a, Point b, Point c)
		{
			return std::min(a.x, b.x) <= c.x && c.x <= std::max(a.x, b.x)
				&& std::min(a.y, b.y) <= c.y && c.y <= std::max(a.y, b.y);
		}
	}

	double Length(Point v)
	{
		return std::hypot(v.x, v.y);
	}

	double Distance(Point a, Point b)
	{
		return Length(a - b);
	}

	std::optional<Point> Normalize(Point v)
	{
		const double size = Length(v);
		if (!std::isfinite(size) || size == 0.0)
		{
			return std::nullopt;
		}
		return Point{ v.x / size, v.y / size };
	}

	std::optional<Point> NormalVector(Point from, Point to, Side side)
	{
		const auto direction = Normalize(to - from);
		if (!direction)
		{
			return std::nullopt;
		}
		return side == Side::Left ? Point{ -direction->y, direction->x } : Point{ direction->y, -direction->x };
	}

	Point MercatorAbout::Project(geodesy::Position position) const
	{
		const double limited = std::clamp(position.lat, -89.5, 89.5) * kRadiansPerDegree;
		return { wrap(position.lon - reference.lon), isometricLatitude(limited) / kRadiansPerDegree };
	}

	geodesy::Position MercatorAbout::Unproject(Point point) const
	{
		geodesy::Position position;
		position.lon = wrap(reference.lon + point.x);
		position.lat = latitudeOfIsometric(point.y * kRadiansPerDegree) / kRadiansPerDegree;
		return position;
	}

	bool InRing(Point point, std::span<const Point> ring)
	{
		bool inside = false;
		for (std::size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i, i++)
		{
			const Point a = ring[i];
			const Point b = ring[j];
			if ((a.y > point.y) != (b.y > point.y)
				&& point.x < ((b.x - a.x) * (point.y - a.y)) / (b.y - a.y) + a.x)
			{
				inside = !inside;
			}
		}
		return inside;
	}

	bool SegmentsMeet(Point a, Point b, Point c, Point d)
	{
		const int o1 = sign(Cross(a, b, c));
		const int o2 = sign(Cross(a, b, d));
		const int o3 = sign(Cross(c, d, a));
		const int o4 = sign(Cross(c, d, b));
		if (o1 != o2 && o3 != o4)
		{
			return true;
		}
		return (o1 == 0 && within(a, b, c)) || (o2 == 0 && within(a, b, d))
			|| (o3 == 0 && within(c, d, a)) || (o4 == 0 && within(c, d, b));
	}

	std::optional<Point> SegmentIntersection(Point p1, Point q1, Point p2, Point q2)
	{
		const Point r = q1 - p1;
		const Point s = q2 - p2;
		const double rxs = Cross(r, s);
		if (rxs == 0.0)
		{
			return std::nullopt;
		}
		const Point qmp = p2 - p1;
		const double t = Cross(qmp, s) / rxs;
		const double u = Cross(qmp, r) / rxs;
		if (t >= 0.0 && t <= 1.0 && u >= 0.0 && u <= 1.0)
		{
			return Point{ p1.x + t * r.x, p1.y + t * r.y };
		}
		return std::nullopt;
	}

	double PlanarLength(double metres, double latitude)
	{
		const double metresPerDegree = parallelRadius(std::min(std::abs(latitude), 89.5) * kRadiansPerDegree) * kRadiansPerDegree;
		return metres / metresPerDegree;
	}
}
