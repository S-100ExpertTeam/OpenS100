#include "stdafx.h"
#include "ChartProjection.h"
#include "GeoCommonFuc.h"
#include "MBR.h"

#include <GeographicLib/Constants.hpp>
#include <GeographicLib/TransverseMercator.hpp>

#include <algorithm>
#include <cmath>

namespace
{
	constexpr double RadiansToDegrees = 180.0 / M_PI;
	constexpr double MercatorLatitudeLimit = 85.0;
	// The sides of a box are followed in this many steps.
	constexpr int BoxSteps = 64;

	// The distance from the pole of a latitude given from that pole's side (90 at the pole).
	double polarRadius(double latitude)
	{
		return 2.0 * std::tan((90.0 - latitude) * ex / 2.0);
	}

	// How long a step along a direction of the world is on the ground, in radians of distance,
	// for each unit of the world: the frame turned back.
	double scaleAlong(const ProjectionFrame& frame, double dx, double dy)
	{
		const double determinant = frame.eastX * frame.northY - frame.northX * frame.eastY;
		const double length = std::hypot(dx, dy);
		if (determinant == 0 || length == 0)
		{
			return 1;
		}
		const double east = (dx * frame.northY - dy * frame.northX) / determinant;
		const double north = (dy * frame.eastX - dx * frame.eastY) / determinant;
		const double ground = std::hypot(east, north);
		return ground > 0 ? length / ground : 1;
	}

	class Mercator : public ChartProjection
	{
	public:
		MapProjection Kind() const override { return MapProjection::Mercator; }

		void Forward(double& x, double& y) const override
		{
			x *= ex;
			y = std::clamp(y, -MercatorLatitudeLimit, MercatorLatitudeLimit) * ex;
			y = std::log(std::tan((y / 2.0) + M_PI_D4));
		}

		void Inverse(double& x, double& y) const override
		{
			x *= RadiansToDegrees;
			y = (2.0 * std::atan(std::exp(y)) - M_PI / 2.0) * RadiansToDegrees;
		}

		MBR Limits() const override
		{
			MBR limits(-179.9, -84.9, 179.9, 84.9);
			ForwardBox(limits);
			return limits;
		}

		void ForwardBox(MBR& box) const override
		{
			Forward(box.xmin, box.ymin);
			Forward(box.xmax, box.ymax);
		}

		void InverseBox(MBR& box) const override
		{
			Inverse(box.xmin, box.ymin);
			Inverse(box.xmax, box.ymax);
		}

		ProjectionFrame Frame(double x, double y) const override
		{
			const double scale = ScaleFactor(x, y);
			return { scale, 0, 0, scale };
		}

		bool IsConformal() const override { return true; }
		bool DrawsRhumbLinesStraight() const override { return true; }
		bool HasStraightGraticule() const override { return true; }
		double WrapPeriod() const override { return 2.0 * M_PI; }
		double NorthAngle(double, double) const override { return 0; }
		double ScaleFactor(double, double y) const override { return std::cosh(y); }
	};

	class PolarStereographic : public ChartProjection
	{
	public:
		explicit PolarStereographic(bool north) : north(north) {}

		MapProjection Kind() const override
		{
			return north ? MapProjection::PolarStereographicNorth : MapProjection::PolarStereographicSouth;
		}

		void Forward(double& x, double& y) const override
		{
			const double radius = polarRadius((std::max)(north ? y : -y, 0.0));
			const double longitude = x * ex;
			x = radius * std::sin(longitude);
			y = north ? -radius * std::cos(longitude) : radius * std::cos(longitude);
		}

		void Inverse(double& x, double& y) const override
		{
			const double radius = std::hypot(x, y);
			const double longitude = radius > 0 ? std::atan2(x, north ? -y : y) : 0.0;
			x = longitude * RadiansToDegrees;
			y = north
				? 90.0 - 2.0 * std::atan(radius / 2.0) * RadiansToDegrees
				: -90.0 + 2.0 * std::atan(radius / 2.0) * RadiansToDegrees;
		}

		// A hemisphere: past the equator the other pole runs off to infinity.
		MBR Limits() const override
		{
			const double equator = polarRadius(0.0);
			return MBR(-equator, -equator, equator, equator);
		}

		// A ring sector about the pole: its box is that of its corners and of the points where its
		// two parallels are furthest left, right, up and down (every quarter turn of longitude).
		void ForwardBox(MBR& mbr) const override
		{
			const double west = mbr.xmin;
			const double east = (std::min)(mbr.xmax, west + 360.0);
			const double south = mbr.ymin;
			const double northern = mbr.ymax;
			MBR box;
			const auto add = [&](double longitude, double latitude)
			{
				Forward(longitude, latitude);
				box.CalcMBR(longitude, latitude);
			};
			const auto addMeridian = [&](double longitude)
			{
				add(longitude, south);
				add(longitude, northern);
			};
			addMeridian(west);
			addMeridian(east);
			for (double quarter = std::ceil(west / 90.0) * 90.0; quarter < east; quarter += 90.0)
			{
				addMeridian(quarter);
			}
			mbr = box;
		}

		void InverseBox(MBR& mbr) const override
		{
			const double corners[4][2] = { { mbr.xmin, mbr.ymin }, { mbr.xmin, mbr.ymax }, { mbr.xmax, mbr.ymin }, { mbr.xmax, mbr.ymax } };
			// The point of the box nearest the pole, and its corner furthest from it.
			double nearX = std::clamp(0.0, mbr.xmin, mbr.xmax);
			double nearY = std::clamp(0.0, mbr.ymin, mbr.ymax);
			const bool overPole = nearX == 0 && nearY == 0;
			double farX = 0;
			double farY = 0;
			double longitudeMin = 180.0;
			double longitudeMax = -180.0;
			for (const auto& corner : corners)
			{
				if (std::hypot(corner[0], corner[1]) > std::hypot(farX, farY))
				{
					farX = corner[0];
					farY = corner[1];
				}
				double longitude = corner[0];
				double latitude = corner[1];
				Inverse(longitude, latitude);
				longitudeMin = (std::min)(longitudeMin, longitude);
				longitudeMax = (std::max)(longitudeMax, longitude);
			}
			Inverse(nearX, nearY);
			Inverse(farX, farY);
			// The meridian of 180 degrees runs from the pole along x = 0, up in the north and down in the
			// south: a box over it, as one over the pole, holds longitudes from both of its ends.
			const bool overDateLine = mbr.xmin <= 0 && mbr.xmax >= 0 && (north ? mbr.ymax >= 0 : mbr.ymin <= 0);
			if (overPole || overDateLine)
			{
				longitudeMin = -180.0;
				longitudeMax = 180.0;
			}
			mbr = MBR(longitudeMin, (std::min)(nearY, farY), longitudeMax, (std::max)(nearY, farY));
		}

		ProjectionFrame Frame(double x, double y) const override
		{
			const double scale = ScaleFactor(x, y);
			const double angle = NorthAngle(x, y) * ex;
			const double sine = std::sin(angle);
			const double cosine = std::cos(angle);
			return { scale * cosine, -scale * sine, scale * sine, scale * cosine };
		}

		bool IsConformal() const override { return true; }
		bool IsPolar() const override { return true; }

		double NorthAngle(double x, double y) const override
		{
			if (x == 0 && y == 0)
			{
				return 0;
			}
			// North is towards the North Pole, away from the South Pole.
			return north
				? std::atan2(-x, -y) * RadiansToDegrees
				: std::atan2(x, y) * RadiansToDegrees;
		}

		double ScaleFactor(double x, double y) const override
		{
			return 1.0 + (x * x + y * y) / 4.0;
		}

	private:
		bool north;
	};

	class Equirectangular : public ChartProjection
	{
	public:
		MapProjection Kind() const override { return MapProjection::Equirectangular; }

		void Forward(double& x, double& y) const override
		{
			x *= ex;
			y = std::clamp(y, -90.0, 90.0) * ex;
		}

		void Inverse(double& x, double& y) const override
		{
			x *= RadiansToDegrees;
			y = std::clamp(y * RadiansToDegrees, -90.0, 90.0);
		}

		MBR Limits() const override
		{
			return MBR(-M_PI, -M_PI / 2.0, M_PI, M_PI / 2.0);
		}

		void ForwardBox(MBR& box) const override
		{
			Forward(box.xmin, box.ymin);
			Forward(box.xmax, box.ymax);
		}

		void InverseBox(MBR& box) const override
		{
			Inverse(box.xmin, box.ymin);
			Inverse(box.xmax, box.ymax);
		}

		// A degree of longitude is as wide on the chart at every latitude, and shorter on the
		// ground towards a pole: the ground is enlarged to the east and not to the north.
		ProjectionFrame Frame(double, double y) const override
		{
			const double cosine = (std::max)(std::cos(std::clamp(y, -M_PI / 2.0, M_PI / 2.0)), 1e-6);
			return { 1.0 / cosine, 0, 0, 1 };
		}

		bool HasStraightGraticule() const override { return true; }
		double WrapPeriod() const override { return 2.0 * M_PI; }
		double NorthAngle(double, double) const override { return 0; }
	};

	class TransverseMercator : public ChartProjection
	{
	public:
		TransverseMercator(double centralMeridian, double centralScale)
			: series(GeographicLib::Constants::WGS84_a(), GeographicLib::Constants::WGS84_f(), centralScale)
			, centralMeridian(centralMeridian)
		{
		}

		MapProjection Kind() const override { return MapProjection::TransverseMercator; }

		void Forward(double& x, double& y) const override
		{
			const double turn = std::clamp(std::remainder(x - centralMeridian, 360.0), -LongitudeLimit, LongitudeLimit);
			double easting = 0;
			double northing = 0;
			series.Forward(centralMeridian, std::clamp(y, -90.0, 90.0), centralMeridian + turn, easting, northing);
			x = easting / Unit;
			y = northing / Unit;
		}

		// The longitude is counted on from the central meridian, so it does not jump where the
		// zone lies over the meridian of 180 degrees.
		void Inverse(double& x, double& y) const override
		{
			double latitude = 0;
			double longitude = 0;
			series.Reverse(centralMeridian, x * Unit, y * Unit, latitude, longitude);
			x = centralMeridian + std::remainder(longitude - centralMeridian, 360.0);
			y = latitude;
		}

		MBR Limits() const override
		{
			MBR limits(centralMeridian - LongitudeLimit, -90.0, centralMeridian + LongitudeLimit, 90.0);
			ChartProjection::ForwardBox(limits);
			return limits;
		}

		// A box of the world over a pole holds every longitude the projection shows.
		void InverseBox(MBR& box) const override
		{
			const MBR world = box;
			ChartProjection::InverseBox(box);
			for (const double pole : { -90.0, 90.0 })
			{
				double x = centralMeridian;
				double y = pole;
				Forward(x, y);
				if (x >= world.xmin && x <= world.xmax && y >= world.ymin && y <= world.ymax)
				{
					box.xmin = centralMeridian - 180.0;
					box.xmax = centralMeridian + 180.0;
					(pole > 0 ? box.ymax : box.ymin) = pole;
				}
			}
		}

		ProjectionFrame Frame(double x, double y) const override
		{
			double convergence = 0;
			double scale = 1;
			Reverse(x, y, convergence, scale);
			// The convergence is the bearing of the chart's up: north is that far the other way.
			const double sine = std::sin(convergence * ex);
			const double cosine = std::cos(convergence * ex);
			return { scale * cosine, scale * sine, -scale * sine, scale * cosine };
		}

		bool IsConformal() const override { return true; }

		double NorthAngle(double x, double y) const override
		{
			double convergence = 0;
			double scale = 1;
			Reverse(x, y, convergence, scale);
			return -convergence;
		}

		double ScaleFactor(double x, double y) const override
		{
			double convergence = 0;
			double scale = 1;
			Reverse(x, y, convergence, scale);
			return scale;
		}

	private:
		void Reverse(double x, double y, double& convergence, double& scale) const
		{
			double latitude = 0;
			double longitude = 0;
			series.Reverse(centralMeridian, x * Unit, y * Unit, latitude, longitude, convergence, scale);
		}

		// The series is good to some 35 degrees from the central meridian.
		static constexpr double LongitudeLimit = 30.0;
		// Metres in a unit of the world: the radius a distance on the chart is counted with.
		static constexpr double Unit = 6378.1 * 1000.0;

		GeographicLib::TransverseMercator series;
		double centralMeridian;
	};
}

void ChartProjection::ForwardBox(MBR& box) const
{
	const MBR degrees = box;
	MBR world;
	const auto add = [&](double longitude, double latitude)
	{
		Forward(longitude, latitude);
		world.CalcMBR(longitude, latitude);
	};
	for (int step = 0; step <= BoxSteps; step++)
	{
		const double t = static_cast<double>(step) / BoxSteps;
		const double longitude = degrees.xmin + (degrees.xmax - degrees.xmin) * t;
		const double latitude = degrees.ymin + (degrees.ymax - degrees.ymin) * t;
		add(longitude, degrees.ymin);
		add(longitude, degrees.ymax);
		add(degrees.xmin, latitude);
		add(degrees.xmax, latitude);
	}
	box = world;
}

void ChartProjection::InverseBox(MBR& box) const
{
	const MBR world = box;
	MBR degrees;
	const auto add = [&](double x, double y)
	{
		Inverse(x, y);
		degrees.CalcMBR(x, y);
	};
	for (int step = 0; step <= BoxSteps; step++)
	{
		const double t = static_cast<double>(step) / BoxSteps;
		const double x = world.xmin + (world.xmax - world.xmin) * t;
		const double y = world.ymin + (world.ymax - world.ymin) * t;
		add(x, world.ymin);
		add(x, world.ymax);
		add(world.xmin, y);
		add(world.xmax, y);
	}
	box = degrees;
}

ProjectionFrame ChartProjection::Frame(double x, double y) const
{
	double longitude = x;
	double latitude = y;
	Inverse(longitude, latitude);
	// A step each way, kept off the poles.
	constexpr double step = 1e-5;
	latitude = std::clamp(latitude, -90.0 + 2 * step, 90.0 - 2 * step);
	const auto at = [&](double lon, double lat, double& wx, double& wy)
	{
		wx = lon;
		wy = lat;
		Forward(wx, wy);
	};
	double eastX = 0, eastY = 0, westX = 0, westY = 0, northX = 0, northY = 0, southX = 0, southY = 0;
	at(longitude + step, latitude, eastX, eastY);
	at(longitude - step, latitude, westX, westY);
	at(longitude, latitude + step, northX, northY);
	at(longitude, latitude - step, southX, southY);
	const double alongParallel = 2 * step * ex * std::cos(latitude * ex);
	const double alongMeridian = 2 * step * ex;
	return {
		(eastX - westX) / alongParallel, (eastY - westY) / alongParallel,
		(northX - southX) / alongMeridian, (northY - southY) / alongMeridian };
}

double ChartProjection::NorthAngle(double x, double y) const
{
	const ProjectionFrame frame = Frame(x, y);
	return std::atan2(frame.northX, frame.northY) * RadiansToDegrees;
}

double ChartProjection::ScaleFactor(double x, double y) const
{
	const ProjectionFrame frame = Frame(x, y);
	return IsConformal() ? std::hypot(frame.eastX, frame.eastY) : scaleAlong(frame, 1, 0);
}

double ChartProjection::ScaleFactorAlong(double x, double y, double dx, double dy) const
{
	return IsConformal() ? ScaleFactor(x, y) : scaleAlong(Frame(x, y), dx, dy);
}

double ChartProjection::BearingAngle(double x, double y, double bearing) const
{
	if (IsConformal())
	{
		return bearing + NorthAngle(x, y);
	}
	const ProjectionFrame frame = Frame(x, y);
	const double sine = std::sin(bearing * ex);
	const double cosine = std::cos(bearing * ex);
	const double onChart = std::atan2(sine * frame.eastX + cosine * frame.northX, sine * frame.eastY + cosine * frame.northY) * RadiansToDegrees;
	// The bearing turned by where north is, and by less than a quarter turn more: counted on
	// from the bearing, so that a greater bearing is a greater angle.
	const double north = std::atan2(frame.northX, frame.northY) * RadiansToDegrees;
	double more = onChart - bearing - north;
	more -= 360.0 * std::round(more / 360.0);
	return bearing + north + more;
}

std::shared_ptr<const ChartProjection> MakeMercatorProjection()
{
	return std::make_shared<Mercator>();
}

std::shared_ptr<const ChartProjection> MakePolarStereographicProjection(bool north)
{
	return std::make_shared<PolarStereographic>(north);
}

std::shared_ptr<const ChartProjection> MakeEquirectangularProjection()
{
	return std::make_shared<Equirectangular>();
}

std::shared_ptr<const ChartProjection> MakeTransverseMercatorProjection(double centralMeridian, double centralScale)
{
	return std::make_shared<TransverseMercator>(centralMeridian, centralScale > 0 ? centralScale : 0.9996);
}

std::shared_ptr<const ChartProjection> MakeUtmProjection(double longitude)
{
	const double zone = std::clamp(std::floor((std::remainder(longitude, 360.0) + 180.0) / 6.0), 0.0, 59.0);
	return MakeTransverseMercatorProjection(-177.0 + 6.0 * zone);
}

std::shared_ptr<const ChartProjection> MakeProjection(MapProjection kind)
{
	switch (kind)
	{
	case MapProjection::PolarStereographicNorth:
		return MakePolarStereographicProjection(true);
	case MapProjection::PolarStereographicSouth:
		return MakePolarStereographicProjection(false);
	case MapProjection::Equirectangular:
		return MakeEquirectangularProjection();
	case MapProjection::TransverseMercator:
		return MakeTransverseMercatorProjection(0.0);
	default:
		return MakeMercatorProjection();
	}
}
