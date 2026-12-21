// Own ship and AIS targets drawn on the renderer of a view (GISLibrary/ShipLayer.h).
#include <gtest/gtest.h>

#include "../GISLibrary/ColorPalette.h"
#include "../GISLibrary/ShipLayer.h"
#include "../GeoMetryLibrary/GeoCommonFuc.h"
#include "../GeoMetryLibrary/Scaler.h"

#include <cmath>
#include <string>
#include <vector>

using namespace s100::ship;

namespace
{
	// Keeps what is stroked and the text.
	class KeepingRenderer : public s100::render::IRenderer
	{
	public:
		struct Stroked
		{
			std::size_t points = 0;
			std::size_t arcs = 0;
			bool closed = false;
			bool dashed = false;
			float width = 0.0f;
			s100::render::ColorF colour;
		};
		std::vector<Stroked> strokes;
		std::vector<std::string> texts;
		bool finite = true;

		const void* Backend() const override { return this; }
		void SetTransform(const s100::render::Transform&) override {}

		void StrokePath(const s100::render::Path& path, const s100::render::ColorF& colour, const s100::render::Stroke& stroke) override
		{
			Stroked stroked;
			stroked.arcs = path.arcs.size();
			stroked.dashed = !stroke.dashes.empty();
			stroked.width = stroke.width;
			stroked.colour = colour;
			for (const auto& figure : path.figures)
			{
				stroked.points += 1 + figure.lines.size();
				stroked.closed = stroked.closed || figure.closed;
				finite = finite && std::isfinite(figure.start.x) && std::isfinite(figure.start.y);
				for (const auto& point : figure.lines)
				{
					finite = finite && std::isfinite(point.x) && std::isfinite(point.y);
				}
			}
			strokes.push_back(stroked);
		}

		std::unique_ptr<s100::render::RetainedPath> Retain(const s100::render::Path&) override { return nullptr; }
		void StrokePath(const s100::render::RetainedPath&, const s100::render::ColorF&, const s100::render::Stroke&) override {}
		void FillPath(const s100::render::Path&, const s100::render::Fill&) override {}
		void FillPath(const s100::render::RetainedPath&, const s100::render::Fill&) override {}
		std::unique_ptr<s100::render::RetainedImage> RetainImage(const std::uint8_t*, int, int) override { return nullptr; }
		void DrawImage(const s100::render::RetainedImage&, const s100::render::ImageRect&, const s100::render::ImageRect&) override {}
		void PushClip(const s100::render::Path&) override {}
		void PopClip() override {}
		void StrokeLineStyle(const std::string&, const std::vector<s100::render::PointF>&, const s100::render::ColorF*) override {}
		void DrawSymbol(const std::string&, s100::render::PointF, float, float) override {}

		s100::render::SizeF MeasureText(const std::string& text, const s100::render::TextFont& font) override
		{
			s100::render::SizeF size;
			size.width = font.size * 0.5f * static_cast<float>(text.size());
			size.height = font.size * 1.2f;
			return size;
		}

		void FillText(const std::string& text, s100::render::PointF, const s100::render::TextFont&, const s100::render::ColorF&) override
		{
			texts.push_back(text);
		}

		[[nodiscard]] int Count(std::size_t points, bool closed, bool dashed = false) const
		{
			int count = 0;
			for (const Stroked& stroke : strokes)
			{
				count += stroke.arcs == 0 && stroke.points == points && stroke.closed == closed && stroke.dashed == dashed ? 1 : 0;
			}
			return count;
		}

		[[nodiscard]] int Circles() const
		{
			int count = 0;
			for (const Stroked& stroke : strokes)
			{
				count += stroke.arcs > 0 ? 1 : 0;
			}
			return count;
		}
	};

	const Position kHere{ 126.6, 37.4 };

	// A view about a position, 1000 by 600 pixels, so many degrees of longitude wide.
	void Look(Scaler& scaler, double width)
	{
		double west = kHere.lon - width / 2.0;
		double south = kHere.lat - width * 0.24;
		double east = kHere.lon + width / 2.0;
		double north = kHere.lat + width * 0.24;
		projection(west, south);
		projection(east, north);
		scaler.SetScreen(0, 0, 1000, 600);
		scaler.SetMap(west, south, east, north);
	}

	OwnShip Own()
	{
		OwnShip own;
		own.position = kHere;
		own.hasPosition = true;
		own.motion.heading = 40.0;
		own.motion.course = 45.0;
		own.motion.speed = 12.0;
		own.length = 120.0;
		own.beam = 20.0;
		return own;
	}

	AisTarget Target()
	{
		AisTarget target;
		target.mmsi = 440123456;
		target.name = "HANNARA";
		target.position = { 126.62, 37.41 };
		target.hasPosition = true;
		target.motion.heading = 200.0;
		target.motion.course = 205.0;
		target.motion.speed = 9.0;
		target.motion.rateOfTurn = 15.0;
		target.toBow = 150.0;
		target.toStern = 50.0;
		target.toPort = 15.0;
		target.toStarboard = 15.0;
		return target;
	}
}

TEST(ShipLayer, OwnShipIsItsSymbolOnASmallScaleAndItsOutlineOnALargeOne)
{
	const auto figure = OwnShipFigure(Own());
	ASSERT_TRUE(figure);
	const std::vector<ShipFigure> scene{ *figure };

	// 0.3 degrees in 1000 pixels: the ship is a few pixels long.
	Scaler far;
	Look(far, 0.3);
	EXPECT_FALSE(GISLibrary::ShipDrawnToScale(far, *figure));
	KeepingRenderer small;
	GISLibrary::DrawShips(small, far, scene);
	EXPECT_TRUE(small.finite);
	EXPECT_EQ(small.Circles(), 2);
	// The heading line, the vector, six marks of a minute and the beam line.
	EXPECT_EQ(small.Count(2, false), 9);
	EXPECT_EQ(small.Count(5, true), 0);
	EXPECT_TRUE(small.texts.empty());

	// 0.01 degrees in 1000 pixels: about a metre a pixel.
	Scaler near;
	Look(near, 0.01);
	EXPECT_TRUE(GISLibrary::ShipDrawnToScale(near, *figure));
	KeepingRenderer large;
	GISLibrary::DrawShips(large, near, scene);
	EXPECT_TRUE(large.finite);
	EXPECT_EQ(large.Circles(), 0);
	EXPECT_EQ(large.Count(5, true), 1);
	EXPECT_EQ(large.Count(2, false), 8);
}

TEST(ShipLayer, ATargetIsATriangleWithItsHeadingLineItsTurnAndItsDashedVector)
{
	Scaler scaler;
	Look(scaler, 0.3);
	const auto figure = TargetFigure(Target(), false);
	ASSERT_TRUE(figure);
	EXPECT_FALSE(GISLibrary::ShipDrawnToScale(scaler, *figure));

	KeepingRenderer renderer;
	GISLibrary::DrawShips(renderer, scaler, std::vector<ShipFigure>{ *figure });
	EXPECT_TRUE(renderer.finite);
	EXPECT_EQ(renderer.Count(3, true), 1);
	EXPECT_EQ(renderer.Count(2, false), 2);          // the heading line and the turn
	EXPECT_EQ(renderer.Count(2, false, true), 1);    // the vector
	EXPECT_EQ(renderer.Circles(), 0);
	// The name over its halo.
	ASSERT_EQ(renderer.texts.size(), 5u);
	EXPECT_EQ(renderer.texts.back(), "HANNARA");

	GISLibrary::ShipDrawOptions quiet;
	quiet.labels = false;
	KeepingRenderer unnamed;
	GISLibrary::DrawShips(unnamed, scaler, std::vector<ShipFigure>{ *figure }, quiet);
	EXPECT_TRUE(unnamed.texts.empty());

	// To scale once the hull is longer than the triangle.
	Scaler near;
	Look(near, 0.02);
	EXPECT_TRUE(GISLibrary::ShipDrawnToScale(near, *figure));
	KeepingRenderer large;
	GISLibrary::DrawShips(large, near, std::vector<ShipFigure>{ *figure });
	EXPECT_EQ(large.Count(5, true), 1);
	EXPECT_EQ(large.Count(3, true), 0);
}

TEST(ShipLayer, MarksTheSleepingTheLostTheDangerousAndTheSelected)
{
	Scaler scaler;
	Look(scaler, 0.3);
	const GISLibrary::ShipDrawOptions options;

	AisTarget asleep = Target();
	asleep.activated = false;
	KeepingRenderer sleeping;
	GISLibrary::DrawShips(sleeping, scaler, std::vector<ShipFigure>{ *TargetFigure(asleep, false) });
	ASSERT_EQ(sleeping.strokes.size(), 1u);
	EXPECT_TRUE(sleeping.strokes[0].closed);
	EXPECT_TRUE(sleeping.texts.empty());

	AisTarget gone = Target();
	gone.lost = true;
	KeepingRenderer lost;
	GISLibrary::DrawShips(lost, scaler, std::vector<ShipFigure>{ *TargetFigure(gone, false) });
	// The triangle and the two strokes of the cross.
	EXPECT_EQ(lost.Count(3, true), 1);
	EXPECT_EQ(lost.Count(2, false), 2);
	EXPECT_EQ(lost.strokes.size(), 3u);

	AisTarget near = Target();
	near.dangerous = true;
	KeepingRenderer danger;
	GISLibrary::DrawShips(danger, scaler, std::vector<ShipFigure>{ *TargetFigure(near, true) });
	// The four corners about the selected one.
	EXPECT_EQ(danger.Count(3, false), 4);
	const auto& triangle = danger.strokes[3];
	EXPECT_TRUE(triangle.closed);
	EXPECT_FLOAT_EQ(triangle.colour.r, options.colours.danger.r / 255.0f);
	EXPECT_GT(triangle.width, 2.0f * options.style.targetWidth * options.style.pixelsPerMillimetre);

	KeepingRenderer calm;
	GISLibrary::DrawShips(calm, scaler, std::vector<ShipFigure>{ *TargetFigure(Target(), false) });
	EXPECT_FLOAT_EQ(calm.strokes[0].colour.g, options.colours.target.g / 255.0f);
}

TEST(ShipLayer, FindsTheTargetUnderThePointer)
{
	Scaler scaler;
	Look(scaler, 0.3);
	const OwnShip own = Own();
	TargetTable table;
	TargetPosition one;
	one.mmsi = 1;
	one.position = { 126.62, 37.41 };
	one.hasPosition = true;
	table.Report(one, 0.0);
	TargetPosition two = one;
	two.mmsi = 2;
	two.position = { 126.58, 37.39 };
	table.Report(two, 0.0);
	const auto scene = BuildShipScene(&own, table.Targets());

	double x = 126.62;
	double y = 37.41;
	projection(x, y);
	float sx = 0.0f;
	float sy = 0.0f;
	scaler.WorldToDevice_F(x, y, &sx, &sy);

	EXPECT_EQ(GISLibrary::ShipTargetAt(scaler, scene, sx + 4.0, sy - 3.0), 1u);
	EXPECT_FALSE(GISLibrary::ShipTargetAt(scaler, scene, sx + 40.0, sy));
	// Own ship is in the middle of the view, and is not a target.
	EXPECT_FALSE(GISLibrary::ShipTargetAt(scaler, scene, 500.0, 300.0));
}

TEST(ShipLayer, TakesTheColoursOfThePaletteWhereItHasThem)
{
	s100::render::ColorPalette empty;
	const auto fallback = GISLibrary::ShipColoursOf(empty);
	EXPECT_EQ(fallback.ownShip, (ShipRgb{ 0, 0, 0 }));
	EXPECT_EQ(fallback.danger, (ShipRgb{ 237, 31, 36 }));
}
