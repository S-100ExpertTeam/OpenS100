// A route drawn on the renderer of a view (GISLibrary/RouteLayer.h).
#include <gtest/gtest.h>

#include "../GISLibrary/RouteLayer.h"
#include "../GeoMetryLibrary/GeoCommonFuc.h"
#include "../GeoMetryLibrary/Scaler.h"
#include "RouteTestSupport.h"

#include <cmath>
#include <string>
#include <vector>

using namespace s100::route;
using namespace route_test;

namespace
{
	// Counts what is drawn and keeps the text.
	class CountingRenderer : public s100::render::IRenderer
	{
	public:
		int strokes = 0;
		int dashed = 0;
		int fills = 0;
		int transforms = 0;
		bool finite = true;
		std::vector<std::string> texts;
		s100::render::Transform transform;

		const void* Backend() const override { return this; }

		void SetTransform(const s100::render::Transform& changed) override
		{
			transforms++;
			transform = changed;
		}

		void StrokePath(const s100::render::Path& path, const s100::render::ColorF&, const s100::render::Stroke& stroke) override
		{
			strokes++;
			dashed += stroke.dashes.empty() ? 0 : 1;
			Check(path);
		}

		std::unique_ptr<s100::render::RetainedPath> Retain(const s100::render::Path&) override { return nullptr; }
		void StrokePath(const s100::render::RetainedPath&, const s100::render::ColorF&, const s100::render::Stroke&) override {}

		void FillPath(const s100::render::Path& path, const s100::render::Fill&) override
		{
			fills++;
			Check(path);
		}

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

	private:
		void Check(const s100::render::Path& path)
		{
			for (const auto& figure : path.figures)
			{
				finite = finite && std::isfinite(figure.start.x) && std::isfinite(figure.start.y);
				for (const auto& point : figure.lines)
				{
					finite = finite && std::isfinite(point.x) && std::isfinite(point.y);
				}
			}
		}
	};

	const Position kOrigin = At(37, 126.5);

	Route Dogleg()
	{
		return { StartAt(kOrigin), MiddleAt(Offset(kOrigin, 5, 0), 0.5), EndAt(Offset(kOrigin, 5, 5)) };
	}

	// A view of the waters about the route, 1000 by 600 pixels.
	void Look(Scaler& scaler)
	{
		double west = 126.4;
		double south = 36.95;
		double east = 126.7;
		double north = 37.15;
		projection(west, south);
		projection(east, north);
		scaler.SetScreen(0, 0, 1000, 600);
		scaler.SetMap(west, south, east, north);
	}

	int Count(const std::vector<std::string>& texts, const std::string& text)
	{
		return static_cast<int>(std::count(texts.begin(), texts.end(), text));
	}
}

TEST(RouteLayer, DrawsEveryItemOfTheScene)
{
	Scaler scaler;
	Look(scaler);
	const auto scene = BuildRouteScene(Dogleg());
	CountingRenderer renderer;
	GISLibrary::DrawRoute(renderer, scaler, scene);

	// Five lines of limits, each leg cased and drawn, the turn, and the rim of each waypoint.
	EXPECT_EQ(renderer.strokes, 5 + 2 * 2 + 1 + 3);
	EXPECT_EQ(renderer.fills, 3);
	EXPECT_TRUE(renderer.finite);
	// Each text over four copies of itself.
	EXPECT_EQ(Count(renderer.texts, "WP 1"), 5);
	EXPECT_EQ(Count(renderer.texts, "WP 3"), 5);
	EXPECT_EQ(Count(renderer.texts, "000\xC2\xB0"), 5);
	EXPECT_EQ(renderer.texts.size(), (3u + 2u * 2u) * 5u);
	// The transform is left as it was found.
	EXPECT_TRUE(renderer.transform.empty());
}

TEST(RouteLayer, LeavesTheLabelsOutWhenAskedAndRingsTheSelectedWaypoint)
{
	Scaler scaler;
	Look(scaler);
	const auto scene = BuildRouteScene(Dogleg());
	GISLibrary::RouteDrawOptions options;
	options.labels = false;
	options.selected = 1;
	CountingRenderer renderer;
	GISLibrary::DrawRoute(renderer, scaler, scene, options);
	EXPECT_TRUE(renderer.texts.empty());
	EXPECT_EQ(renderer.strokes, 5 + 2 * 2 + 1 + 3 + 1);
}

TEST(RouteLayer, DrawsAnActionPointAndItsRing)
{
	Scaler scaler;
	Look(scaler);
	ActionPoint report;
	report.position = Offset(kOrigin, 2, 0);
	report.requiredAction = "Report";
	report.name = "VTS";
	report.radius = 1.0;
	const std::vector points{ report };
	const auto scene = BuildRouteScene(Route{}, points);
	EXPECT_TRUE(scene.empty());   // no route, nothing drawn

	const auto withRoute = BuildRouteScene(Dogleg(), points);
	CountingRenderer plain;
	GISLibrary::DrawRoute(plain, scaler, BuildRouteScene(Dogleg()));
	CountingRenderer renderer;
	GISLibrary::DrawRoute(renderer, scaler, withRoute);
	EXPECT_EQ(renderer.strokes - plain.strokes, 2);   // the ring and the rim of the mark
	EXPECT_EQ(renderer.fills - plain.fills, 2);
	EXPECT_EQ(Count(renderer.texts, "Report"), 5);
	EXPECT_EQ(Count(renderer.texts, "VTS"), 5);
}

TEST(RouteLayer, DrawsTheGuideOfARouteBeingLaid)
{
	Scaler scaler;
	Look(scaler);
	RouteEditGuide guide;
	guide.from = kOrigin;
	guide.to = Offset(kOrigin, 3, 2);
	guide.tip = "3.61 NM  034\n37 03.000 N";
	CountingRenderer renderer;
	GISLibrary::DrawRouteGuide(renderer, scaler, guide);
	EXPECT_EQ(renderer.strokes, 3);   // the line cased and dashed, the ring at the pointer
	EXPECT_EQ(renderer.dashed, 1);
	EXPECT_EQ(renderer.fills, 1);
	EXPECT_EQ(Count(renderer.texts, "3.61 NM  034"), 5);
	EXPECT_EQ(Count(renderer.texts, "37 03.000 N"), 5);

	// Before the first waypoint there is no line.
	guide.from.reset();
	CountingRenderer first;
	GISLibrary::DrawRouteGuide(first, scaler, guide);
	EXPECT_EQ(first.strokes, 1);
}

TEST(RouteLayer, SaysWhereAPositionIsInTheViewAndWhatIsAtAPixel)
{
	Scaler scaler;
	Look(scaler);
	const auto project = GISLibrary::RouteProjectionOf(scaler);
	const auto origin = project(kOrigin);
	const auto north = project(Offset(kOrigin, 5, 0));
	const auto east = project(Offset(kOrigin, 0, 5));
	ASSERT_TRUE(origin && north && east);
	EXPECT_LT(north->y, origin->y);
	EXPECT_NEAR(north->x, origin->x, 0.5);
	EXPECT_GT(east->x, origin->x);
	EXPECT_NEAR(east->y, origin->y, 0.5);

	// A pixel is some 0.0003 degrees across in this view.
	const Position back = GISLibrary::RoutePositionAt(scaler, north->x, north->y);
	EXPECT_NEAR(back.lat, Offset(kOrigin, 5, 0).lat, 5e-4);
	EXPECT_NEAR(back.lon, kOrigin.lon, 5e-4);
}
