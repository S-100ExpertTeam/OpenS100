// The chart projections (GeoMetryLibrary/GeoCommonFuc.h, ChartProjection.h): Mercator and the
// stereographic projections about the poles, and below them the others.
#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <memory>
#include <utility>

#include "../GeoMetryLibrary/ChartProjection.h"
#include "../GeoMetryLibrary/ENCCommon.h"
#include "../GeoMetryLibrary/GeoCommonFuc.h"
#include "../GeoMetryLibrary/MBR.h"
#include "../GeoMetryLibrary/Scaler.h"

namespace
{
	// The projection is one for the process: every test leaves Mercator behind.
	struct ProjectionScope
	{
		explicit ProjectionScope(MapProjection value) { SetMapProjection(value); }
		~ProjectionScope() { SetMapProjection(MapProjection::Mercator); }
	};

	constexpr double Pi = 3.14159265358979323846;
}

TEST(MapProjection, MercatorStretchesTheLatitudes)
{
	ProjectionScope scope(MapProjection::Mercator);
	EXPECT_FALSE(IsPolarProjection());

	double x = 129.0;
	double y = 35.0;
	projection(x, y);
	EXPECT_NEAR(x, 129.0 * Pi / 180.0, 1e-12);
	EXPECT_NEAR(y, std::log(std::tan(Pi / 4 + 35.0 * Pi / 360.0)), 1e-12);
	EXPECT_NEAR(ProjectionScaleFactor(x, y), 1.0 / std::cos(35.0 * Pi / 180.0), 1e-12);
	EXPECT_EQ(NorthAngle(x, y), 0.0);

	inverseProjection(x, y);
	EXPECT_NEAR(x, 129.0, 1e-9);
	EXPECT_NEAR(y, 35.0, 1e-9);

	// Past 85 degrees the latitude stays at 85: the pole is at infinity.
	double poleX = 0;
	double poleY = 90.0;
	projection(poleX, poleY);
	inverseProjection(poleX, poleY);
	EXPECT_NEAR(poleY, 85.0, 1e-9);
}

TEST(MapProjection, NorthPolarPutsThePoleAtTheOriginAndGreenwichDown)
{
	ProjectionScope scope(MapProjection::PolarStereographicNorth);
	EXPECT_TRUE(IsPolarProjection());

	double x = 37.0;
	double y = 90.0;
	projection(x, y);
	EXPECT_NEAR(x, 0.0, 1e-12);
	EXPECT_NEAR(y, 0.0, 1e-12);
	EXPECT_NEAR(ProjectionScaleFactor(x, y), 1.0, 1e-12);

	// 80N on the Greenwich meridian is straight down from the pole, 90E to the right.
	const double radius = 2.0 * std::tan(5.0 * Pi / 180.0);
	x = 0.0;
	y = 80.0;
	projection(x, y);
	EXPECT_NEAR(x, 0.0, 1e-12);
	EXPECT_NEAR(y, -radius, 1e-12);
	EXPECT_NEAR(NorthAngle(x, y), 0.0, 1e-9);
	x = 90.0;
	y = 80.0;
	projection(x, y);
	EXPECT_NEAR(x, radius, 1e-12);
	EXPECT_NEAR(y, 0.0, 1e-12);
	// North, towards the pole, is to the left there.
	EXPECT_NEAR(NorthAngle(x, y), -90.0, 1e-9);

	for (const auto& [lon, lat] : { std::pair{ -170.0, 62.5 }, std::pair{ 15.0, 89.0 }, std::pair{ 179.5, 10.0 } })
	{
		double px = lon;
		double py = lat;
		projection(px, py);
		inverseProjection(px, py);
		EXPECT_NEAR(px, lon, 1e-9);
		EXPECT_NEAR(py, lat, 1e-9);
	}

	// The southern hemisphere is not shown: it stays on the equator.
	x = 20.0;
	y = -40.0;
	projection(x, y);
	inverseProjection(x, y);
	EXPECT_NEAR(y, 0.0, 1e-9);
}

TEST(MapProjection, SouthPolarPutsThePoleAtTheOriginAndGreenwichUp)
{
	ProjectionScope scope(MapProjection::PolarStereographicSouth);

	double x = 0.0;
	double y = -80.0;
	projection(x, y);
	EXPECT_NEAR(x, 0.0, 1e-12);
	EXPECT_NEAR(y, 2.0 * std::tan(5.0 * Pi / 180.0), 1e-12);
	EXPECT_NEAR(NorthAngle(x, y), 0.0, 1e-9);

	x = 90.0;
	y = -80.0;
	projection(x, y);
	EXPECT_GT(x, 0.0);
	// North, away from the pole, is to the right there.
	EXPECT_NEAR(NorthAngle(x, y), 90.0, 1e-9);

	x = -120.0;
	y = -71.0;
	projection(x, y);
	inverseProjection(x, y);
	EXPECT_NEAR(x, -120.0, 1e-9);
	EXPECT_NEAR(y, -71.0, 1e-9);
}

TEST(MapProjection, BoxesAboutAPoleAreNotTheirCorners)
{
	ProjectionScope scope(MapProjection::PolarStereographicNorth);
	const double radius = 2.0 * std::tan(5.0 * Pi / 180.0);   // of 80N

	// The cap north of 80N is a disc about the origin, though its corners are one point.
	MBR cap(-180.0, 80.0, 180.0, 90.0);
	projection(cap);
	EXPECT_NEAR(cap.xmin, -radius, 1e-12);
	EXPECT_NEAR(cap.xmax, radius, 1e-12);
	EXPECT_NEAR(cap.ymin, -radius, 1e-12);
	EXPECT_NEAR(cap.ymax, radius, 1e-12);

	// A world box over the pole holds every longitude, up to the pole.
	MBR overPole(-0.01, -0.01, 0.02, 0.01);
	inverseProjection(overPole);
	EXPECT_EQ(overPole.xmin, -180.0);
	EXPECT_EQ(overPole.xmax, 180.0);
	EXPECT_NEAR(overPole.ymax, 90.0, 1e-9);
	EXPECT_LT(overPole.ymin, 90.0);

	// One beside the pole holds the longitudes and latitudes of what is in it.
	MBR world(30.0, 70.0, 60.0, 80.0);
	projection(world);
	inverseProjection(world);
	EXPECT_LE(world.xmin, 30.0 + 1e-9);
	EXPECT_GE(world.xmax, 60.0 - 1e-9);
	EXPECT_LE(world.ymin, 70.0 + 1e-9);
	EXPECT_GE(world.ymax, 80.0 - 1e-9);
	EXPECT_GT(world.xmin, -180.0);
	EXPECT_LT(world.xmax, 180.0);

	// One over the meridian of 180 degrees holds both of its ends.
	MBR dateLine(170.0, 70.0, 190.0, 80.0);
	projection(dateLine);
	inverseProjection(dateLine);
	EXPECT_EQ(dateLine.xmin, -180.0);
	EXPECT_EQ(dateLine.xmax, 180.0);
}

TEST(MapProjection, TheScaleIsThatOfTheGroundAtTheCentreOfTheView)
{
	// The same 0.2 degrees of longitude are half as long on the ground at 60N as at the equator:
	// a screen that shows them is at twice the scale.
	const auto scaleOf = [](double latitude) {
		Scaler scaler;
		scaler.SetScreen(0, 0, 999, 599);
		double west = 10.0;
		double south = latitude;
		double east = 10.2;
		double north = latitude;
		projection(west, south);
		projection(east, north);
		scaler.SetMap(west, south - 0.001, east, north + 0.001);
		return scaler.GetCurrentScale();
	};
	{
		ProjectionScope scope(MapProjection::Mercator);
		EXPECT_NEAR(static_cast<double>(scaleOf(60.0)) / scaleOf(0.0), 0.5, 0.01);

		// SetScale keeps the centre and gives the scale asked for.
		Scaler scaler;
		scaler.SetScreen(0, 0, 999, 599);
		double x = 129.0;
		double y = 35.0;
		projection(x, y);
		scaler.SetMap(x - 0.01, y - 0.01, x + 0.01, y + 0.01);
		scaler.SetScale(50000);
		EXPECT_NEAR(scaler.GetCurrentScale(), 50000, 5);
		EXPECT_NEAR((scaler.mxMin + scaler.mxMax) / 2, x, 1e-12);
		EXPECT_NEAR((scaler.myMin + scaler.myMax) / 2, y, 1e-12);
	}
	{
		ProjectionScope scope(MapProjection::PolarStereographicNorth);
		Scaler scaler;
		scaler.SetScreen(0, 0, 999, 599);
		const MBR limits = ProjectionLimits();
		EXPECT_EQ(scaler.mxMinLimit, limits.xmin);
		double x = 0.0;
		double y = 89.0;
		projection(x, y);
		scaler.SetMap(x - 0.01, y - 0.01, x + 0.01, y + 0.01);
		scaler.SetScale(50000);
		EXPECT_NEAR(scaler.GetCurrentScale(), 50000, 5);
	}
}

TEST(MapProjection, TheScaleIsCountedWithThePixelsOfTheDisplay)
{
	// The size of a pixel is one for the process: the test leaves 38 behind.
	struct DotsScope
	{
		~DotsScope() { SetDotsPerCM(38.0); }
	} scope;

	Scaler scaler;
	scaler.SetScreen(0, 0, 999, 599);
	double x = -1.31;
	double y = 50.77;
	projection(x, y);
	scaler.SetMap(x - 0.0001, y - 0.0001, x + 0.0001, y + 0.0001);
	EXPECT_EQ(GetDotsPerCM(), 38.0);
	const double before = scaler.GetCurrentScale();

	// The same view on a display of finer pixels is a smaller picture: a larger denominator.
	SetDotsPerCM(49.7);
	scaler.UpdateScale();
	EXPECT_NEAR(scaler.GetCurrentScale() / before, 49.7 / 38.0, 0.001);

	// The scale asked for is the scale given, whatever the pixels.
	scaler.SetScale(10000);
	EXPECT_NEAR(scaler.GetCurrentScale(), 10000, 2);
	const double widthOnTheGround = (scaler.mxMax - scaler.mxMin) / ProjectionScaleFactor(x, y) * 6378.1 * 1000.0;
	EXPECT_NEAR(widthOnTheGround, 1000.0 / 49.7 / 100.0 * 10000.0, 1.0);

	// A value that is not above zero is not taken.
	SetDotsPerCM(0.0);
	SetDotsPerCM(-5.0);
	EXPECT_EQ(GetDotsPerCM(), 49.7);
}

// The viewer keeps the pixels of its display with its other settings.
TEST(MapProjection, ThePixelsOfTheDisplayAreKeptWithTheSettings)
{
	struct DotsScope
	{
		~DotsScope() { SetDotsPerCM(38.0); }
	} scope;

	const auto path = std::filesystem::temp_directory_path() / "OpenS100Tests" / "settings_dots.txt";
	std::filesystem::create_directories(path.parent_path());

	SetDotsPerCM(49.7);
	ASSERT_TRUE(ENCCommon::Save(path.wstring()));
	SetDotsPerCM(38.0);
	ASSERT_TRUE(ENCCommon::Open(path.wstring()));
	EXPECT_NEAR(GetDotsPerCM(), 49.7, 1e-6);
}

// A turned view (Scaler::SetRotationDegree): the picture is turned clockwise about the centre
// of the screen, and the two directions of the transform undo each other.
TEST(ScalerRotation, TurnsThePictureClockwiseAboutTheCentreOfTheScreen)
{
	ProjectionScope scope(MapProjection::Mercator);
	Scaler scaler;
	scaler.SetScreen(0, 0, 1000, 600);
	double x = 129.0;
	double y = 35.0;
	projection(x, y);
	scaler.SetMap(x - 0.01, y - 0.006, x + 0.01, y + 0.006);

	// Unturned: a point north of the centre is straight up.
	float sx = 0;
	float sy = 0;
	scaler.WorldToDevice_F(x, y + 0.001, &sx, &sy);
	const float up = 300 - sy;
	EXPECT_NEAR(sx, 500, 1e-3);
	EXPECT_GT(up, 10);

	// Turned 90 degrees, north is to the right; the centre stays.
	scaler.SetRotationDegree(90);
	scaler.WorldToDevice_F(x, y, &sx, &sy);
	EXPECT_NEAR(sx, 500, 1e-3);
	EXPECT_NEAR(sy, 300, 1e-3);
	scaler.WorldToDevice_F(x, y + 0.001, &sx, &sy);
	EXPECT_NEAR(sx, 500 + up, 1e-2);
	EXPECT_NEAR(sy, 300, 1e-2);
	EXPECT_NEAR(scaler.NorthOnScreen(x, y), 90, 1e-12);

	// With rotate false the screen is as it would be with north up.
	scaler.WorldToDevice_F(x, y + 0.001, &sx, &sy, false);
	EXPECT_NEAR(sx, 500, 1e-3);
	EXPECT_NEAR(sy, 300 - up, 1e-2);

	// The degrees are kept from 0 to 359.
	scaler.SetRotationDegree(-30);
	EXPECT_EQ(scaler.GetRotationDegree(), 330);
	scaler.Rotate(40);
	EXPECT_EQ(scaler.GetRotationDegree(), 10);
	scaler.SetRotationDegree(360);
	EXPECT_EQ(scaler.GetRotationDegree(), 0);
}

TEST(ScalerRotation, ScreenToMapUndoesMapToScreen)
{
	ProjectionScope scope(MapProjection::Mercator);
	Scaler scaler;
	scaler.SetScreen(0, 0, 1000, 600);
	double x = 129.0;
	double y = 35.0;
	projection(x, y);
	scaler.SetMap(x - 0.01, y - 0.006, x + 0.01, y + 0.006);
	const double pixel = 0.02 / 1000;

	for (int degrees : { 0, 37, 90, 180, 233, 330 })
	{
		scaler.SetRotationDegree(degrees);
		for (const auto& [px, py] : { std::pair<long, long>{ 0, 0 }, { 1000, 600 }, { 123, 456 }, { 500, 300 } })
		{
			double mx = 0;
			double my = 0;
			scaler.DeviceToWorld(px, py, &mx, &my);
			float sx = 0;
			float sy = 0;
			scaler.WorldToDevice_F(mx, my, &sx, &sy);
			EXPECT_NEAR(sx, px, 1e-2) << degrees;
			EXPECT_NEAR(sy, py, 1e-2) << degrees;

			// What the view shows holds every point of the screen.
			const MBR map = scaler.GetMap();
			EXPECT_GE(mx, map.xmin - pixel) << degrees;
			EXPECT_LE(mx, map.xmax + pixel) << degrees;
			EXPECT_GE(my, map.ymin - pixel) << degrees;
			EXPECT_LE(my, map.ymax + pixel) << degrees;
		}
	}

	// A point of the map put at a point of the screen is there, turned or not; and a rectangle
	// of the screen made the view keeps its middle.
	scaler.SetRotationDegree(37);
	scaler.MoveMap(200, 100, x, y);
	float sx = 0;
	float sy = 0;
	scaler.WorldToDevice_F(x, y, &sx, &sy);
	EXPECT_NEAR(sx, 200, 1e-2);
	EXPECT_NEAR(sy, 100, 1e-2);

	double middleX = 0;
	double middleY = 0;
	scaler.DeviceToWorld(300, 200, &middleX, &middleY);
	scaler.SetMapFromScreen(200, 140, 400, 260);
	scaler.WorldToDevice_F(middleX, middleY, &sx, &sy);
	EXPECT_NEAR(sx, 500, 0.5);
	EXPECT_NEAR(sy, 300, 0.5);
}

// The projections added to those three (GeoMetryLibrary/ChartProjection.h): what each tells the
// code that draws, and the equirectangular and transverse Mercator projections.

TEST(ChartProjection, EachSaysWhatTheDrawingCodeAsksOfIt)
{
	const auto mercator = MakeProjection(MapProjection::Mercator);
	EXPECT_TRUE(mercator->IsConformal());
	EXPECT_TRUE(mercator->DrawsRhumbLinesStraight());
	EXPECT_TRUE(mercator->HasStraightGraticule());
	EXPECT_NEAR(mercator->WrapPeriod(), 2 * Pi, 1e-15);
	EXPECT_FALSE(mercator->IsPolar());

	for (const auto kind : { MapProjection::PolarStereographicNorth, MapProjection::PolarStereographicSouth })
	{
		const auto polar = MakeProjection(kind);
		EXPECT_EQ(polar->Kind(), kind);
		EXPECT_TRUE(polar->IsConformal());
		EXPECT_FALSE(polar->DrawsRhumbLinesStraight());
		EXPECT_FALSE(polar->HasStraightGraticule());
		EXPECT_EQ(polar->WrapPeriod(), 0);
		EXPECT_TRUE(polar->IsPolar());
	}

	const auto equirectangular = MakeProjection(MapProjection::Equirectangular);
	EXPECT_FALSE(equirectangular->IsConformal());
	EXPECT_FALSE(equirectangular->DrawsRhumbLinesStraight());
	EXPECT_TRUE(equirectangular->HasStraightGraticule());
	EXPECT_NEAR(equirectangular->WrapPeriod(), 2 * Pi, 1e-15);
	EXPECT_FALSE(equirectangular->IsPolar());

	const auto transverse = MakeProjection(MapProjection::TransverseMercator);
	EXPECT_TRUE(transverse->IsConformal());
	EXPECT_FALSE(transverse->DrawsRhumbLinesStraight());
	EXPECT_FALSE(transverse->HasStraightGraticule());
	EXPECT_EQ(transverse->WrapPeriod(), 0);
	EXPECT_FALSE(transverse->IsPolar());
}

TEST(ChartProjection, OnlyAProjectionAboutAPoleIsPolar)
{
	{
		ProjectionScope scope(MapProjection::Equirectangular);
		EXPECT_EQ(GetMapProjection(), MapProjection::Equirectangular);
		EXPECT_FALSE(IsPolarProjection());
	}
	{
		ProjectionScope scope(MapProjection::TransverseMercator);
		EXPECT_FALSE(IsPolarProjection());
	}
	EXPECT_EQ(GetMapProjection(), MapProjection::Mercator);
}

TEST(ChartProjection, EquirectangularIsLinearInLongitudeAndLatitude)
{
	ProjectionScope scope(MapProjection::Equirectangular);

	// A degree is as wide as it is tall, everywhere: the picture of EPSG:4326.
	for (double latitude = -90; latitude <= 90; latitude += 7.5)
	{
		for (double longitude = -180; longitude <= 180; longitude += 11.25)
		{
			double x = longitude;
			double y = latitude;
			projection(x, y);
			EXPECT_NEAR(x, longitude * Pi / 180.0, 1e-15);
			EXPECT_NEAR(y, latitude * Pi / 180.0, 1e-15);
			inverseProjection(x, y);
			EXPECT_NEAR(x, longitude, 1e-12);
			EXPECT_NEAR(y, latitude, 1e-12);
		}
	}

	// The whole world, to the poles.
	const MBR limits = ProjectionLimits();
	EXPECT_NEAR(limits.xmin, -Pi, 1e-15);
	EXPECT_NEAR(limits.xmax, Pi, 1e-15);
	EXPECT_NEAR(limits.ymin, -Pi / 2, 1e-15);
	EXPECT_NEAR(limits.ymax, Pi / 2, 1e-15);

	// A box of longitudes and latitudes is its corners, and back.
	MBR box(120.0, 30.0, 135.0, 40.0);
	projection(box);
	EXPECT_NEAR(box.xmin, 120.0 * Pi / 180.0, 1e-15);
	EXPECT_NEAR(box.ymax, 40.0 * Pi / 180.0, 1e-15);
	inverseProjection(box);
	EXPECT_NEAR(box.xmin, 120.0, 1e-12);
	EXPECT_NEAR(box.ymin, 30.0, 1e-12);
	EXPECT_NEAR(box.xmax, 135.0, 1e-12);
	EXPECT_NEAR(box.ymax, 40.0, 1e-12);
}

TEST(ChartProjection, EquirectangularEnlargesTheGroundToTheEastOnly)
{
	ProjectionScope scope(MapProjection::Equirectangular);
	const ChartProjection& chart = CurrentProjection();

	double x = 129.0;
	double y = 60.0;
	projection(x, y);

	// North is up everywhere.
	EXPECT_EQ(NorthAngle(x, y), 0);

	// At 60 degrees a degree of longitude is half as long on the ground as one of latitude.
	const ProjectionFrame frame = chart.Frame(x, y);
	EXPECT_NEAR(frame.eastX, 2.0, 1e-12);
	EXPECT_NEAR(frame.eastY, 0.0, 1e-12);
	EXPECT_NEAR(frame.northX, 0.0, 1e-12);
	EXPECT_NEAR(frame.northY, 1.0, 1e-12);
	EXPECT_NEAR(chart.ScaleFactorAlong(x, y, 1, 0), 2.0, 1e-12);
	EXPECT_NEAR(chart.ScaleFactorAlong(x, y, 0, 1), 1.0, 1e-12);
	EXPECT_NEAR(chart.ScaleFactorAlong(x, y, 0, -5), 1.0, 1e-12);
	// The one factor there is to ask for is that along the chart's x.
	EXPECT_NEAR(ProjectionScaleFactor(x, y), 2.0, 1e-12);

	// The four cardinal bearings are where they are on the ground; one between them is not.
	EXPECT_NEAR(chart.BearingAngle(x, y, 0), 0, 1e-12);
	EXPECT_NEAR(chart.BearingAngle(x, y, 90), 90, 1e-12);
	EXPECT_NEAR(chart.BearingAngle(x, y, 180), 180, 1e-12);
	EXPECT_NEAR(chart.BearingAngle(x, y, 270), 270, 1e-12);
	EXPECT_NEAR(chart.BearingAngle(x, y, 45), std::atan2(2.0, 1.0) * 180.0 / Pi, 1e-12);
	// A greater bearing is a greater angle, round the turn and past it.
	double before = chart.BearingAngle(x, y, -30);
	for (double bearing = -29; bearing <= 400; bearing += 1)
	{
		const double angle = chart.BearingAngle(x, y, bearing);
		EXPECT_GT(angle, before);
		EXPECT_LT(std::fabs(angle - bearing), 90);
		before = angle;
	}

	// On the equator the projection is conformal at the point.
	EXPECT_NEAR(chart.BearingAngle(0, 0, 45), 45, 1e-12);
	EXPECT_NEAR(chart.ScaleFactorAlong(0, 0, 1, 1), 1.0, 1e-12);
}

TEST(ChartProjection, TransverseMercatorIsTrueAlongItsCentralMeridian)
{
	const auto chart = MakeTransverseMercatorProjection(129.0);

	// On the central meridian: x is 0, the scale is that of UTM, and north is up.
	double x = 129.0;
	double y = 45.0;
	chart->Forward(x, y);
	EXPECT_NEAR(x, 0, 1e-12);
	// The meridian of the WGS 84 ellipsoid from the equator to 45 degrees is 4 984 944.38 m.
	EXPECT_NEAR(y * 6378100.0, 4984944.38 * 0.9996, 0.01);
	EXPECT_NEAR(chart->ScaleFactor(x, y), 0.9996, 1e-12);
	EXPECT_NEAR(chart->NorthAngle(x, y), 0, 1e-9);

	// East of it in the northern hemisphere the meridians lean towards it: north is to the left
	// of up, and the ground is enlarged more.
	x = 132.0;
	y = 45.0;
	chart->Forward(x, y);
	EXPECT_GT(x, 0);
	EXPECT_LT(chart->NorthAngle(x, y), -1.0);
	EXPECT_GT(chart->NorthAngle(x, y), -3.0);
	EXPECT_GT(chart->ScaleFactor(x, y), 0.9996);

	// There and back, to 30 degrees either side.
	for (double latitude = -89; latitude <= 89; latitude += 8.9)
	{
		for (double longitude = 99.5; longitude <= 158.5; longitude += 5.9)
		{
			double wx = longitude;
			double wy = latitude;
			chart->Forward(wx, wy);
			const MBR limits = chart->Limits();
			EXPECT_GE(wx, limits.xmin - 1e-12);
			EXPECT_LE(wx, limits.xmax + 1e-12);
			EXPECT_GE(wy, limits.ymin - 1e-12);
			EXPECT_LE(wy, limits.ymax + 1e-12);
			chart->Inverse(wx, wy);
			EXPECT_NEAR(wx, longitude, 1e-8);
			EXPECT_NEAR(wy, latitude, 1e-9);
		}
	}

	// A position further off is brought to the edge.
	double far = 129.0 + 75.0;
	double edge = 129.0 + 30.0;
	double farY = 10.0;
	double edgeY = 10.0;
	chart->Forward(far, farY);
	chart->Forward(edge, edgeY);
	EXPECT_NEAR(far, edge, 1e-12);

	// The zone of a longitude: 52 is from 126 to 132 degrees east, about 129.
	const auto zone = MakeUtmProjection(127.3);
	x = 129.0;
	y = 35.0;
	zone->Forward(x, y);
	EXPECT_NEAR(x, 0, 1e-12);
	// A zone over the meridian of 180 degrees gives longitudes counted on from its middle.
	const auto last = MakeUtmProjection(179.0);
	x = -179.5;
	y = 10.0;
	last->Forward(x, y);
	last->Inverse(x, y);
	EXPECT_NEAR(x, 180.5, 1e-8);
}

TEST(ChartProjection, ABoxInTransverseMercatorIsNotItsCorners)
{
	const auto chart = MakeTransverseMercatorProjection(129.0);

	// The parallels bow away from the equator off the central meridian, and the meridians are
	// widest apart at the box's side nearest the equator.
	MBR box(124.0, 30.0, 134.0, 40.0);
	chart->ForwardBox(box);
	for (double latitude = 30; latitude <= 40; latitude += 0.5)
	{
		for (double longitude = 124; longitude <= 134; longitude += 0.5)
		{
			double x = longitude;
			double y = latitude;
			chart->Forward(x, y);
			EXPECT_TRUE(box.PtInMBR(x, y)) << longitude << ", " << latitude;
		}
	}
	double cornerX = 134.0;
	double cornerY = 40.0;
	chart->Forward(cornerX, cornerY);
	EXPECT_GT(box.xmax, cornerX);

	// Back: the box of longitudes and latitudes holds the one it came from.
	chart->InverseBox(box);
	EXPECT_LE(box.xmin, 124.0);
	EXPECT_GE(box.xmax, 134.0);
	EXPECT_LE(box.ymin, 30.0);
	EXPECT_GE(box.ymax, 40.0);

	// A box of the world over the pole holds the pole and every longitude.
	double poleX = 129.0;
	double poleY = 90.0;
	chart->Forward(poleX, poleY);
	MBR overPole(poleX - 0.01, poleY - 0.01, poleX + 0.01, poleY + 0.01);
	chart->InverseBox(overPole);
	EXPECT_EQ(overPole.ymax, 90.0);
	EXPECT_NEAR(overPole.xmax - overPole.xmin, 360.0, 1e-9);
}

TEST(ChartProjection, TheFrameCountedFromTheProjectionIsTheOneItGives)
{
	// What a projection that says nothing of its frame gets, against what these five say.
	const std::shared_ptr<const ChartProjection> charts[] = {
		MakeMercatorProjection(),
		MakePolarStereographicProjection(true),
		MakePolarStereographicProjection(false),
		MakeEquirectangularProjection(),
		MakeTransverseMercatorProjection(129.0) };
	const double positions[][2] = { { 127.0, 35.0 }, { 140.0, 62.0 }, { 115.0, -41.0 }, { 133.5, 5.0 } };
	for (const auto& chart : charts)
	{
		for (const auto& position : positions)
		{
			if (chart->IsPolar() && (chart->Kind() == MapProjection::PolarStereographicNorth) != (position[1] > 0))
			{
				continue;
			}
			double x = position[0];
			double y = position[1];
			chart->Forward(x, y);
			const ProjectionFrame given = chart->Frame(x, y);
			const ProjectionFrame counted = chart->ChartProjection::Frame(x, y);
			// The frame is counted on a sphere of the earth's radius; the transverse Mercator
			// is on the ellipsoid, where a degree is up to seven thousandths shorter.
			const double near = chart->Kind() == MapProjection::TransverseMercator ? 8e-3 : 1e-6;
			EXPECT_NEAR(given.eastX, counted.eastX, near) << static_cast<int>(chart->Kind());
			EXPECT_NEAR(given.eastY, counted.eastY, near) << static_cast<int>(chart->Kind());
			EXPECT_NEAR(given.northX, counted.northX, near) << static_cast<int>(chart->Kind());
			EXPECT_NEAR(given.northY, counted.northY, near) << static_cast<int>(chart->Kind());
			// And the angle of north and the scale factor that come of it.
			EXPECT_NEAR(chart->NorthAngle(x, y), chart->ChartProjection::NorthAngle(x, y), 1e-6) << static_cast<int>(chart->Kind());
			if (chart->IsConformal())
			{
				EXPECT_NEAR(chart->ScaleFactor(x, y), std::hypot(counted.northX, counted.northY), near) << static_cast<int>(chart->Kind());
				EXPECT_NEAR(chart->BearingAngle(x, y, 77.0), 77.0 + chart->NorthAngle(x, y), 1e-12);
			}
		}
	}
}

TEST(ChartProjection, ALongRhumbLineGetsPointsWhereItIsNotStraight)
{
	{
		ProjectionScope scope(MapProjection::Mercator);
		EXPECT_TRUE(RhumbLinePointsBetween(120, 10, 150, 50).empty());
	}
	ProjectionScope scope(MapProjection::Equirectangular);
	// Short, or over the meridian of 180 degrees the short way: none.
	EXPECT_TRUE(RhumbLinePointsBetween(120, 10, 121, 11).empty());
	EXPECT_TRUE(RhumbLinePointsBetween(170, 10, -170, 20).empty());
	// Long in latitude alone as well as in longitude.
	EXPECT_FALSE(RhumbLinePointsBetween(120, 10, 121, 50).empty());
	const auto points = RhumbLinePointsBetween(120, 10, 150, 50);
	ASSERT_EQ(points.size(), 19u);
	// On the rhumb line: straight in Mercator's northing, and so not in latitude.
	const auto northing = [](double latitude) { return std::log(std::tan(Pi / 4 + latitude * Pi / 360.0)); };
	for (const auto& point : points)
	{
		const double t = (point.first - 120) / 30;
		EXPECT_NEAR(northing(point.second), northing(10) + (northing(50) - northing(10)) * t, 1e-12);
	}
	// Half way along it is past the middle latitude: the northing grows faster towards the pole.
	EXPECT_GT(points[9].second, 31.0);
}

TEST(ChartProjection, TheScaleOfAnEquirectangularViewIsThatFromEastToWest)
{
	ProjectionScope scope(MapProjection::Equirectangular);

	Scaler scaler;
	scaler.SetScreen(0, 0, 1000, 600);
	double x = 129.0;
	double y = 60.0;
	projection(x, y);
	scaler.SetMap(x, y, x, y);
	scaler.SetScale(100000);
	EXPECT_NEAR(scaler.GetCurrentScale(), 100000, 1);

	// The width of the view on the ground, at 60 degrees: half its width in longitude.
	const double widthOnTheGround = (scaler.mxMax - scaler.mxMin) * 0.5 * 6378.1 * 1000;
	const double widthOfTheScreen = scaler.GetScreenWidth() / GetDotsPerCM() / 100.0;
	EXPECT_NEAR(widthOnTheGround / widthOfTheScreen, 100000, 2);

	// A pixel is as many degrees of latitude as of longitude: nothing is stretched.
	double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
	scaler.DeviceToWorld(100, 100, &x0, &y0);
	scaler.DeviceToWorld(300, 300, &x1, &y1);
	inverseProjection(x0, y0);
	inverseProjection(x1, y1);
	EXPECT_NEAR(x1 - x0, y0 - y1, 1e-12);

	// A bearing on the screen: the chart's angle, turned with the view.
	EXPECT_NEAR(scaler.BearingOnScreen(x, y, 45), std::atan2(2.0, 1.0) * 180.0 / Pi, 1e-12);
	scaler.SetRotationDegree(90);
	EXPECT_NEAR(scaler.BearingOnScreen(x, y, 45), std::atan2(2.0, 1.0) * 180.0 / Pi + 90, 1e-12);
	// The scale is that from east to west however the view is turned.
	scaler.UpdateScale();
	EXPECT_NEAR(scaler.GetCurrentScale(), 100000, 1);
	scaler.SetRotationDegree(0);

	// On a conformal projection a bearing is turned by where north is.
	SetMapProjection(MapProjection::PolarStereographicNorth);
	x = 90.0;
	y = 80.0;
	projection(x, y);
	EXPECT_NEAR(scaler.BearingOnScreen(x, y, 30), 30 + scaler.NorthOnScreen(x, y), 1e-12);
}

TEST(ChartProjection, AProjectionMadeWithMoreThanItsKindIsKept)
{
	SetMapProjection(MakeTransverseMercatorProjection(129.0));
	EXPECT_EQ(GetMapProjection(), MapProjection::TransverseMercator);
	double x = 129.0;
	double y = 35.0;
	projection(x, y);
	EXPECT_NEAR(x, 0, 1e-12);

	// Setting the kind it already is does not put it back about Greenwich.
	SetMapProjection(MapProjection::TransverseMercator);
	x = 129.0;
	y = 35.0;
	projection(x, y);
	EXPECT_NEAR(x, 0, 1e-12);

	// Nothing is not a projection.
	SetMapProjection(std::shared_ptr<const ChartProjection>());
	EXPECT_EQ(GetMapProjection(), MapProjection::TransverseMercator);

	SetMapProjection(MapProjection::Mercator);
	EXPECT_EQ(GetMapProjection(), MapProjection::Mercator);
}

// The vessel of the update status reports is kept with the settings; a name has spaces.
TEST(Settings, TheVesselIsKeptWithTheSettings)
{
	struct VesselScope
	{
		~VesselScope() { ENCCommon::VESSEL_NAME.clear(); ENCCommon::VESSEL_IDENTIFIER.clear(); }
	} scope;

	const auto path = std::filesystem::temp_directory_path() / "OpenS100Tests" / "settings_vessel.txt";
	std::filesystem::create_directories(path.parent_path());

	ENCCommon::VESSEL_NAME = "MV Sea Explorer";
	ENCCommon::VESSEL_IDENTIFIER = "IMO 9074729";
	ASSERT_TRUE(ENCCommon::Save(path.wstring()));
	ENCCommon::VESSEL_NAME = "other";
	ENCCommon::VESSEL_IDENTIFIER.clear();
	ASSERT_TRUE(ENCCommon::Open(path.wstring()));
	EXPECT_EQ(ENCCommon::VESSEL_NAME, "MV Sea Explorer");
	EXPECT_EQ(ENCCommon::VESSEL_IDENTIFIER, "IMO 9074729");

	// Nothing set is nothing read.
	ENCCommon::VESSEL_NAME.clear();
	ASSERT_TRUE(ENCCommon::Save(path.wstring()));
	ENCCommon::VESSEL_NAME = "other";
	ASSERT_TRUE(ENCCommon::Open(path.wstring()));
	EXPECT_EQ(ENCCommon::VESSEL_NAME, "");
}
