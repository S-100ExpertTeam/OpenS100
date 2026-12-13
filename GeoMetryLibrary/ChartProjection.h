#pragma once

#include <memory>

class MBR;
enum class MapProjection;

// What a projection does to the ground at a point of the world: the vectors, in world
// coordinates, that a step to the east and a step to the north on the ground become, for each
// radian of distance on the ground (a radian of distance is the earth's radius, EARTH_RADIUS).
// On a conformal projection the two are at right angles and as long as each other.
struct ProjectionFrame
{
	double eastX = 1;
	double eastY = 0;
	double northX = 0;
	double northY = 1;
};

// A projection of the chart: degrees of longitude and latitude to world coordinates, in units of
// the earth's radius with y up, and what the code that draws has to know of it. One is the
// projection of the chart at a time (SetMapProjection in GeoCommonFuc.h); nothing here reads
// that, so a projection can be used on its own.
//
// A new projection gives Kind, Forward, Inverse and Limits. The rest has a default that is
// counted from those, which a projection replaces where it knows better.
class ChartProjection
{
public:
	virtual ~ChartProjection() = default;

	virtual MapProjection Kind() const = 0;

	// Degrees of longitude (x) and latitude (y) to world coordinates, and back. A position
	// outside what the projection shows is brought to its edge.
	virtual void Forward(double& x, double& y) const = 0;
	virtual void Inverse(double& x, double& y) const = 0;

	// The world the projection can show.
	virtual MBR Limits() const = 0;

	// A box of longitudes and latitudes to the box of the world that holds it, and back. The
	// default follows the sides of the box, which are not straight in a projection whose
	// meridians and parallels are not.
	virtual void ForwardBox(MBR& box) const;
	virtual void InverseBox(MBR& box) const;

	// The default is counted from Forward and Inverse with a small step each way, the ground
	// taken for a sphere of the earth's radius.
	virtual ProjectionFrame Frame(double x, double y) const;

	// The scale is the same in every direction at a point.
	virtual bool IsConformal() const { return false; }
	// A rhumb line is straight on the chart (Mercator). Elsewhere a long segment of a curve gets
	// points between its ends (RhumbLinePointsBetween).
	virtual bool DrawsRhumbLinesStraight() const { return false; }
	// The meridians are the chart's columns and the parallels its rows: a box of longitudes and
	// latitudes is a box of the world, with its corners.
	virtual bool HasStraightGraticule() const { return false; }
	// The width of the world where it repeats in x, a turn of longitude; 0 where it has ends.
	virtual double WrapPeriod() const { return 0; }
	// About a pole: every longitude meets at a point of the chart.
	virtual bool IsPolar() const { return false; }

	// Degrees, clockwise from up, of true north at a world point.
	virtual double NorthAngle(double x, double y) const;
	// How much the projection enlarges the ground at a world point, along the chart's x: world
	// units per radian of distance on the ground. On a conformal projection, in every direction.
	virtual double ScaleFactor(double x, double y) const;

	// The same along a direction of the world (dx, dy), which need not be of unit length.
	double ScaleFactorAlong(double x, double y, double dx, double dy) const;
	// Degrees, clockwise from up, on the chart of a bearing (degrees clockwise from true north)
	// at a world point. On a conformal projection it is the bearing turned by NorthAngle; on
	// another the angles between bearings are not kept.
	double BearingAngle(double x, double y, double bearing) const;
};

// The projections there are. All are on the sphere but the transverse Mercator.
std::shared_ptr<const ChartProjection> MakeMercatorProjection();
std::shared_ptr<const ChartProjection> MakePolarStereographicProjection(bool north);
// Plate carree: x is the longitude and y the latitude, in radians, so a degree is as wide as it
// is tall everywhere, as EPSG:4326 is shown on a screen. Not conformal.
std::shared_ptr<const ChartProjection> MakeEquirectangularProjection();
// Transverse Mercator on the WGS 84 ellipsoid (GeographicLib), about a central meridian in
// degrees with the scale there (0.9996 for UTM), without false easting or northing: longitudes
// to 30 degrees either side of the central meridian.
std::shared_ptr<const ChartProjection> MakeTransverseMercatorProjection(double centralMeridian, double centralScale = 0.9996);
// The transverse Mercator of the UTM zone a longitude is in.
std::shared_ptr<const ChartProjection> MakeUtmProjection(double longitude);
// The projection of a kind with nothing else said: the transverse Mercator about Greenwich.
std::shared_ptr<const ChartProjection> MakeProjection(MapProjection kind);
