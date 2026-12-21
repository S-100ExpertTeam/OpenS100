#include "stdafx.h"
#include "ShipLayer.h"

#include "ColorPalette.h"

#include "../GeoMetryLibrary/GeoCommonFuc.h"
#include "../GeoMetryLibrary/Scaler.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>

namespace
{
	using s100::render::ColorF;
	using s100::render::IRenderer;
	using s100::render::Path;
	using s100::render::PathFigure;
	using s100::render::PointF;
	using s100::render::Stroke;
	using s100::render::TextFont;
	using s100::ship::Position;
	using s100::ship::ShipFigure;
	using s100::ship::ShipRgb;
	using s100::ship::ShipStyle;

	ColorF Ink(ShipRgb colour, float alpha = 1.0f)
	{
		return { colour.r / 255.0f, colour.g / 255.0f, colour.b / 255.0f, alpha };
	}

	ShipRgb Rgb(const ColorF& colour)
	{
		const auto part = [](float value) { return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f)); };
		return { part(colour.r), part(colour.g), part(colour.b) };
	}

	PointF OnScreen(Scaler& scaler, Position position)
	{
		double x = position.lon;
		double y = position.lat;
		projection(x, y);
		PointF point;
		scaler.WorldToDevice_F(x, y, &point.x, &point.y);
		return point;
	}

	// The way a bearing points on the screen, as a step of one pixel: up for north on a chart
	// with north up.
	PointF Forward(Scaler& scaler, Position position, double bearing)
	{
		double x = position.lon;
		double y = position.lat;
		projection(x, y);
		const double angle = (bearing + scaler.NorthOnScreen(x, y)) * std::numbers::pi / 180.0;
		return { static_cast<float>(std::sin(angle)), static_cast<float>(-std::cos(angle)) };
	}

	PointF Starboard(PointF forward)
	{
		return { -forward.y, forward.x };
	}

	PointF Move(PointF from, PointF direction, float distance)
	{
		return { from.x + direction.x * distance, from.y + direction.y * distance };
	}

	float Distance(PointF a, PointF b)
	{
		return std::hypot(a.x - b.x, a.y - b.y);
	}

	Stroke Line(float width, const float* dash = nullptr)
	{
		Stroke stroke;
		stroke.width = (std::max)(width, 1.0f);
		if (dash)
		{
			// A stroke's dashes are in multiples of its width, and their round ends reach half
			// a width into the gap on either side: the gap is as much wider.
			stroke.dashes = { dash[0] / stroke.width, (dash[1] + stroke.width) / stroke.width };
		}
		return stroke;
	}

	void StrokePoints(IRenderer& renderer, std::initializer_list<PointF> points, bool closed, const ColorF& colour, const Stroke& stroke)
	{
		PathFigure figure;
		figure.start = *points.begin();
		figure.lines.assign(points.begin() + 1, points.end());
		figure.closed = closed;
		Path path;
		path.figures.push_back(std::move(figure));
		renderer.StrokePath(path, colour, stroke);
	}

	void StrokeRing(IRenderer& renderer, const std::vector<PointF>& ring, const ColorF& colour, const Stroke& stroke)
	{
		PathFigure figure;
		figure.start = ring.front();
		figure.lines.assign(ring.begin() + 1, ring.end());
		figure.closed = true;
		Path path;
		path.figures.push_back(std::move(figure));
		renderer.StrokePath(path, colour, stroke);
	}

	void Circle(IRenderer& renderer, PointF at, float radius, const ColorF& colour, const Stroke& stroke)
	{
		renderer.SetTransform({ s100::render::TransformStep::Translate(at.x, at.y) });
		Path ring;
		ring.arcs.push_back({ radius, 0.0f, 360.0f });
		renderer.StrokePath(ring, colour, stroke);
		renderer.SetTransform({});
	}

	std::vector<PointF> OutlineOnScreen(Scaler& scaler, const ShipFigure& figure)
	{
		std::vector<PointF> ring;
		ring.reserve(figure.outline.size());
		for (const Position& position : figure.outline)
		{
			ring.push_back(OnScreen(scaler, position));
		}
		// The ring is closed by its last position: the renderer closes the figure itself.
		if (ring.size() > 1)
		{
			ring.pop_back();
		}
		return ring;
	}

	// From the stem to the middle of the stern, in pixels; 0 without an outline.
	float LengthOnScreen(const std::vector<PointF>& ring)
	{
		if (ring.size() < 5)
		{
			return 0.0f;
		}
		const PointF stern{ (ring[2].x + ring[3].x) / 2.0f, (ring[2].y + ring[3].y) / 2.0f };
		return Distance(ring[0], stern);
	}

	void Vector(IRenderer& renderer, Scaler& scaler, const ShipFigure& figure, PointF at, const ColorF& colour, const Stroke& stroke, float mark, float minimumSpacing)
	{
		if (!figure.vectorEnd)
		{
			return;
		}
		const PointF end = OnScreen(scaler, *figure.vectorEnd);
		const float length = Distance(at, end);
		if (length < 1.0f)
		{
			return;
		}
		StrokePoints(renderer, { at, end }, false, colour, stroke);

		// A mark across the vector at every minute, where they are far enough apart to be told.
		if (mark <= 0.0f || figure.vectorMarks.empty() || length / static_cast<float>(figure.vectorMarks.size()) < minimumSpacing)
		{
			return;
		}
		const PointF along{ (end.x - at.x) / length, (end.y - at.y) / length };
		const PointF across = Starboard(along);
		Stroke solid;
		solid.width = stroke.width;
		for (const Position& position : figure.vectorMarks)
		{
			const PointF point = OnScreen(scaler, position);
			StrokePoints(renderer, { Move(point, across, -mark / 2.0f), Move(point, across, mark / 2.0f) }, false, colour, solid);
		}
	}

	void DrawOwnShip(IRenderer& renderer, Scaler& scaler, const ShipFigure& figure, const GISLibrary::ShipDrawOptions& options)
	{
		const ShipStyle& style = options.style;
		const float mm = style.pixelsPerMillimetre;
		const ColorF colour = Ink(options.colours.ownShip);
		const PointF at = OnScreen(scaler, figure.position);
		const PointF forward = figure.direction ? Forward(scaler, figure.position, *figure.direction) : PointF{ 0.0f, -1.0f };

		// The heading line, to the edge of the chart and past it.
		if (figure.hasHeading)
		{
			StrokePoints(renderer, { at, Move(at, forward, 16384.0f) }, false, colour, Line(style.headingLineWidth * mm));
		}
		Vector(renderer, scaler, figure, at, colour, Line(style.vectorWidth * mm), style.vectorMark * mm, style.minimumMarkSpacing * mm);

		const auto ring = OutlineOnScreen(scaler, figure);
		if (LengthOnScreen(ring) >= style.ownShipOuterDiameter * mm)
		{
			StrokeRing(renderer, ring, colour, Line(style.ownShipWidth * mm));
			return;
		}
		const Stroke stroke = Line(style.ownShipWidth * mm);
		const PointF across = Starboard(forward);
		StrokePoints(renderer, { Move(at, across, -style.ownShipBeamLine * mm / 2.0f), Move(at, across, style.ownShipBeamLine * mm / 2.0f) }, false, colour, stroke);
		Circle(renderer, at, style.ownShipOuterDiameter * mm / 2.0f, colour, stroke);
		Circle(renderer, at, style.ownShipInnerDiameter * mm / 2.0f, colour, stroke);
	}

	void DrawTarget(IRenderer& renderer, Scaler& scaler, const ShipFigure& figure, const GISLibrary::ShipDrawOptions& options)
	{
		const ShipStyle& style = options.style;
		const float mm = style.pixelsPerMillimetre;
		const ColorF colour = Ink(figure.dangerous ? options.colours.danger : options.colours.target);
		const Stroke stroke = Line((figure.dangerous ? style.dangerousWidth : style.targetWidth) * mm);
		const PointF at = OnScreen(scaler, figure.position);
		const PointF forward = figure.direction ? Forward(scaler, figure.position, *figure.direction) : PointF{ 0.0f, -1.0f };
		const PointF across = Starboard(forward);

		if (figure.ahead)
		{
			const PointF end = Move(at, forward, style.targetHeadingLine * mm);
			StrokePoints(renderer, { at, end }, false, colour, stroke);
			if (figure.turn != 0)
			{
				StrokePoints(renderer, { end, Move(end, across, style.turnFlag * mm * static_cast<float>(figure.turn)) }, false, colour, stroke);
			}
		}

		const float dash[2] = { style.targetVectorDash[0] * mm, style.targetVectorDash[1] * mm };
		Stroke dashed = Line(stroke.width, dash);
		Vector(renderer, scaler, figure, at, colour, dashed, 0.0f, 0.0f);

		const float length = (figure.sleeping ? style.sleepingLength : style.targetLength) * mm;
		const float base = (figure.sleeping ? style.sleepingBase : style.targetBase) * mm;
		const auto ring = OutlineOnScreen(scaler, figure);
		if (LengthOnScreen(ring) > length)
		{
			StrokeRing(renderer, ring, colour, stroke);
		}
		else
		{
			const PointF stern = Move(at, forward, -length / 2.0f);
			StrokePoints(renderer, { Move(at, forward, length / 2.0f), Move(stern, across, base / 2.0f), Move(stern, across, -base / 2.0f) }, true, colour, stroke);
		}

		if (figure.lost)
		{
			// Crossed out, across the way it pointed.
			const float half = style.lostCross * mm / 2.0f;
			const Stroke heavy = Line(style.dangerousWidth * mm);
			const PointF one{ (forward.x + across.x) * 0.7071f, (forward.y + across.y) * 0.7071f };
			const PointF other{ (forward.x - across.x) * 0.7071f, (forward.y - across.y) * 0.7071f };
			StrokePoints(renderer, { Move(at, one, -half), Move(at, one, half) }, false, colour, heavy);
			StrokePoints(renderer, { Move(at, other, -half), Move(at, other, half) }, false, colour, heavy);
		}

		if (figure.selected)
		{
			// The corners of a square about it, upright on the screen.
			const float half = style.selectionSquare * mm / 2.0f;
			const float corner = style.selectionCorner * mm;
			const Stroke square = Line(style.selectionWidth * mm);
			for (const float sx : { -1.0f, 1.0f })
			{
				for (const float sy : { -1.0f, 1.0f })
				{
					const PointF c{ at.x + sx * half, at.y + sy * half };
					StrokePoints(renderer, { { c.x - sx * corner, c.y }, c, { c.x, c.y - sy * corner } }, false, colour, square);
				}
			}
		}

		if (options.labels && !figure.label.empty())
		{
			TextFont font;
			font.size = style.textSize * mm;
			const auto size = renderer.MeasureText(figure.label, font);
			// Clear of the square about the selected one.
			const float aside = figure.selected ? (std::max)(style.labelOffset, style.selectionSquare / 2.0f + 1.0f) : style.labelOffset;
			const PointF topLeft{ at.x + aside * mm, at.y - size.height / 2.0f };
			const ColorF halo = Ink(options.colours.halo, 0.85f);
			static constexpr float around[][2] = { { -1.0f, 0.0f }, { 1.0f, 0.0f }, { 0.0f, -1.0f }, { 0.0f, 1.0f } };
			for (const auto& offset : around)
			{
				renderer.FillText(figure.label, { topLeft.x + offset[0], topLeft.y + offset[1] }, font, halo);
			}
			renderer.FillText(figure.label, topLeft, font, colour);
		}
	}
}

namespace GISLibrary
{
	s100::ship::ShipColours ShipColoursOf(const s100::render::ColorPalette& palette)
	{
		s100::ship::ShipColours colours;
		const auto take = [&palette](const char* token, ShipRgb& colour)
		{
			const std::wstring name(token, token + std::char_traits<char>::length(token));
			if (palette.Has(name))
			{
				colour = Rgb(palette.Color(name));
			}
		};
		take(s100::ship::kShipTokenOwnShip, colours.ownShip);
		take(s100::ship::kShipTokenTarget, colours.target);
		take(s100::ship::kShipTokenDanger, colours.danger);
		return colours;
	}

	void DrawShips(IRenderer& renderer, Scaler& scaler, std::span<const ShipFigure> scene, const ShipDrawOptions& options)
	{
		renderer.SetTransform({});
		for (const ShipFigure& figure : scene)
		{
			if (figure.ownShip)
			{
				DrawOwnShip(renderer, scaler, figure, options);
			}
			else
			{
				DrawTarget(renderer, scaler, figure, options);
			}
		}
		renderer.SetTransform({});
	}

	std::optional<std::uint32_t> ShipTargetAt(Scaler& scaler, std::span<const ShipFigure> scene, double deviceX, double deviceY, double withinPixels)
	{
		std::optional<std::uint32_t> found;
		double nearest = withinPixels;
		for (const ShipFigure& figure : scene)
		{
			if (figure.ownShip)
			{
				continue;
			}
			const PointF at = OnScreen(scaler, figure.position);
			const double distance = std::hypot(at.x - deviceX, at.y - deviceY);
			if (distance <= nearest)
			{
				nearest = distance;
				found = figure.mmsi;
			}
		}
		return found;
	}

	bool ShipDrawnToScale(Scaler& scaler, const ShipFigure& figure, const ShipStyle& style)
	{
		const float length = LengthOnScreen(OutlineOnScreen(scaler, figure));
		const float mm = style.pixelsPerMillimetre;
		if (figure.ownShip)
		{
			return length >= style.ownShipOuterDiameter * mm;
		}
		return length > (figure.sleeping ? style.sleepingLength : style.targetLength) * mm;
	}
}
