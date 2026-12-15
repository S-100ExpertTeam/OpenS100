#include "stdafx.h"
#include "ChartMeasure.h"

#include "../GeoMetryLibrary/GeoCommonFuc.h"
#include "../GeoMetryLibrary/Scaler.h"

#include <cmath>
#include <format>

namespace
{
	using s100::geodesy::LengthUnit;
	using s100::geodesy::Position;
	using s100::render::ColorF;
	using s100::render::IRenderer;
	using s100::render::Path;
	using s100::render::PathFigure;
	using s100::render::PointF;
	using s100::render::Stroke;
	using s100::render::TransformStep;

	// Crimson, as the viewer has drawn its measurements.
	const ColorF kInk{ 220.0f / 255.0f, 20.0f / 255.0f, 60.0f / 255.0f, 1.0f };
	const ColorF kWash{ 220.0f / 255.0f, 20.0f / 255.0f, 60.0f / 255.0f, 0.25f };
	constexpr float kLineWidth = 3.0f;
	constexpr float kDotRadius = 4.0f;
	constexpr float kTextSize = 14.0f;

	PointF OnScreen(Scaler& scaler, Position position)
	{
		double x = position.lon;
		double y = position.lat;
		projection(x, y);
		PointF point;
		scaler.WorldToDevice_F(x, y, &point.x, &point.y);
		return point;
	}

	std::vector<PointF> OnScreen(Scaler& scaler, std::span<const Position> positions, std::optional<Position> next)
	{
		std::vector<PointF> points;
		points.reserve(positions.size() + 1);
		for (const Position& position : positions)
		{
			points.push_back(OnScreen(scaler, position));
		}
		if (next)
		{
			points.push_back(OnScreen(scaler, *next));
		}
		return points;
	}

	Stroke Line()
	{
		Stroke stroke;
		stroke.width = kLineWidth;
		return stroke;
	}

	void StrokeLine(IRenderer& renderer, const std::vector<PointF>& points, bool closed)
	{
		if (points.size() < 2)
		{
			return;
		}
		PathFigure figure;
		figure.start = points.front();
		figure.lines.assign(points.begin() + 1, points.end());
		figure.closed = closed;
		Path path;
		path.figures.push_back(std::move(figure));
		renderer.SetTransform({});
		renderer.StrokePath(path, kInk, Line());
	}

	// A ring about a position. (A backend fills figures of lines only, so the mark is stroked.)
	void Dot(IRenderer& renderer, PointF at)
	{
		Path ring;
		ring.arcs.push_back({ kDotRadius, 0.0f, 360.0f });
		renderer.SetTransform({ TransformStep::Translate(at.x, at.y) });
		Stroke stroke;
		stroke.width = 2.0f;
		renderer.StrokePath(ring, kInk, stroke);
	}

	void Label(IRenderer& renderer, PointF at, const std::string& text)
	{
		s100::render::TextFont font;
		font.size = kTextSize;
		renderer.SetTransform({});
		renderer.FillText(text, { at.x + 6.0f, at.y + 4.0f }, font, kInk);
	}
}

namespace GISLibrary
{
	std::vector<MeasuredLeg> MeasureLine(std::span<const Position> positions)
	{
		std::vector<MeasuredLeg> legs;
		double total = 0.0;
		for (std::size_t i = 1; i < positions.size(); ++i)
		{
			const auto course = s100::geodesy::RhumbInverse(positions[i - 1], positions[i]);
			total += course.distance;
			legs.push_back({ .distance = course.distance, .bearing = course.bearing, .total = total });
		}
		return legs;
	}

	double MeasureArea(std::span<const Position> ring)
	{
		return s100::geodesy::PolygonArea(ring);
	}

	std::string FormatMeasuredLength(double metres, LengthUnit unit)
	{
		const double value = s100::geodesy::FromMetres(metres, unit);
		switch (unit)
		{
		case LengthUnit::Kilometre:    return std::format("{:.2f} km", value);
		case LengthUnit::NauticalMile: return std::format("{:.2f} NM", value);
		case LengthUnit::Metre:
		default:                       return std::format("{:.2f} m", value);
		}
	}

	std::string FormatMeasuredArea(double squareMetres)
	{
		constexpr double squareKilometre = 1'000'000.0;
		if (squareMetres < squareKilometre)
		{
			return std::format("{:.2f} m\u00b2", squareMetres);
		}
		const double value = squareMetres / squareKilometre;
		return value < 10.0 ? std::format("{:.3f} km\u00b2", value) : std::format("{:.2f} km\u00b2", value);
	}

	std::string FormatMeasuredBearing(double degrees)
	{
		int whole = static_cast<int>(std::lround(s100::geodesy::NormalizeBearing(degrees)));
		if (whole == 360)
		{
			whole = 0;
		}
		return std::format("{:03d}\u00b0", whole);
	}

	void DrawMeasuredLine(IRenderer& renderer, Scaler& scaler, std::span<const Position> positions,
		LengthUnit unit, std::optional<Position> next)
	{
		if (positions.empty())
		{
			return;
		}

		const auto points = OnScreen(scaler, positions, next);
		StrokeLine(renderer, points, false);
		for (std::size_t i = 0; i < positions.size(); ++i)
		{
			Dot(renderer, points[i]);
		}

		const auto legs = MeasureLine(positions);
		for (std::size_t i = 0; i < legs.size(); ++i)
		{
			Label(renderer, points[i + 1], FormatMeasuredLength(legs[i].total, unit));
		}

		if (next)
		{
			// The leg being laid: how far and which way from the last position.
			const auto course = s100::geodesy::RhumbInverse(positions.back(), *next);
			Label(renderer, points.back(),
				FormatMeasuredLength(course.distance, unit) + "  " + FormatMeasuredBearing(course.bearing));
		}
	}

	void DrawMeasuredArea(IRenderer& renderer, Scaler& scaler, std::span<const Position> ring,
		std::optional<Position> next)
	{
		if (ring.empty())
		{
			return;
		}

		std::vector<Position> corners(ring.begin(), ring.end());
		if (next)
		{
			corners.push_back(*next);
		}
		const auto points = OnScreen(scaler, corners, std::nullopt);
		if (corners.size() < 3)
		{
			StrokeLine(renderer, points, false);
			return;
		}

		PathFigure figure;
		figure.start = points.front();
		figure.lines.assign(points.begin() + 1, points.end());
		figure.closed = true;
		Path path;
		path.figures.push_back(std::move(figure));
		renderer.SetTransform({});
		s100::render::Fill wash;
		wash.color = kWash;
		wash.smooth = true;
		renderer.FillPath(path, wash);
		renderer.StrokePath(path, kInk, Line());

		// The middle of the polygon as it lies on the screen.
		std::vector<double> xs;
		std::vector<double> ys;
		for (const PointF& point : points)
		{
			xs.push_back(point.x);
			ys.push_back(point.y);
		}
		const auto middle = s100::geodesy::PolygonCentroid(xs, ys);   // lon receives x, lat receives y
		Label(renderer, { static_cast<float>(middle.lon), static_cast<float>(middle.lat) },
			FormatMeasuredArea(MeasureArea(corners)));
	}
}
