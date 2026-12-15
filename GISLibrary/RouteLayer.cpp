#include "stdafx.h"
#include "RouteLayer.h"

#include "ColorPalette.h"

#include "../GeoMetryLibrary/GeoCommonFuc.h"
#include "../GeoMetryLibrary/Scaler.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <sstream>

namespace
{
	using s100::render::ColorF;
	using s100::render::IRenderer;
	using s100::render::Path;
	using s100::render::PathFigure;
	using s100::render::PointF;
	using s100::render::Stroke;
	using s100::render::TextFont;
	using s100::render::TransformStep;
	using s100::route::Position;
	using s100::route::RouteRgb;
	using s100::route::RouteSceneItem;
	using s100::route::RouteSceneKind;

	ColorF Ink(RouteRgb colour, float alpha = 1.0f)
	{
		return { colour.r / 255.0f, colour.g / 255.0f, colour.b / 255.0f, alpha };
	}

	RouteRgb Rgb(const ColorF& colour)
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

	// A line of so many pixels of ink and gap; solid when no dash is given.
	Stroke Line(float width, const float* dash = nullptr)
	{
		Stroke stroke;
		stroke.width = width;
		if (dash && width > 0.0f)
		{
			// A stroke's dashes are in multiples of its width.
			stroke.dashes = { dash[0] / width, dash[1] / width };
		}
		return stroke;
	}

	void StrokeLine(IRenderer& renderer, Scaler& scaler, const std::vector<Position>& positions, const ColorF& colour, const Stroke& stroke)
	{
		if (positions.size() < 2)
		{
			return;
		}
		PathFigure figure;
		figure.start = OnScreen(scaler, positions.front());
		figure.lines.reserve(positions.size() - 1);
		for (std::size_t i = 1; i < positions.size(); i++)
		{
			figure.lines.push_back(OnScreen(scaler, positions[i]));
		}
		Path path;
		path.figures.push_back(std::move(figure));
		renderer.SetTransform({});
		renderer.StrokePath(path, colour, stroke);
	}

	// A disc about a point: filled, then its rim stroked. (A backend fills figures of lines only.)
	void Disc(IRenderer& renderer, PointF at, float radius, const ColorF& fill, const ColorF& rim, float rimWidth)
	{
		renderer.SetTransform({ TransformStep::Translate(at.x, at.y) });
		if (fill.a > 0.0f)
		{
			constexpr int sides = 24;
			PathFigure figure;
			figure.start = { radius, 0.0f };
			for (int i = 1; i < sides; i++)
			{
				const double angle = 2.0 * std::numbers::pi * i / sides;
				figure.lines.push_back({ static_cast<float>(radius * std::cos(angle)), static_cast<float>(radius * std::sin(angle)) });
			}
			figure.closed = true;
			Path disc;
			disc.figures.push_back(std::move(figure));
			s100::render::Fill wash;
			wash.color = fill;
			wash.smooth = true;
			renderer.FillPath(disc, wash);
		}
		Path ring;
		ring.arcs.push_back({ radius, 0.0f, 360.0f });
		renderer.StrokePath(ring, rim, Line(rimWidth));
	}

	std::vector<std::string> Lines(const std::string& text)
	{
		std::vector<std::string> lines;
		std::istringstream stream(text);
		for (std::string line; std::getline(stream, line);)
		{
			lines.push_back(line);
		}
		return lines;
	}

	// A line of text over a pale copy of itself, so that it reads over a chart.
	void Text(IRenderer& renderer, const std::string& text, PointF topLeft, const TextFont& font, const ColorF& colour, const ColorF& halo)
	{
		static constexpr float around[][2] = { { -1.0f, 0.0f }, { 1.0f, 0.0f }, { 0.0f, -1.0f }, { 0.0f, 1.0f } };
		for (const auto& offset : around)
		{
			renderer.FillText(text, { topLeft.x + offset[0], topLeft.y + offset[1] }, font, halo);
		}
		renderer.FillText(text, topLeft, font, colour);
	}

	// Lines of text centred on x, the first with its top at y. The transform in force is kept.
	void CentredText(IRenderer& renderer, const std::string& text, float x, float y, const TextFont& font, const ColorF& colour, const ColorF& halo)
	{
		for (const std::string& line : Lines(text))
		{
			const auto size = renderer.MeasureText(line, font);
			Text(renderer, line, { x - size.width / 2.0f, y }, font, colour, halo);
			y += size.height;
		}
	}
}

namespace GISLibrary
{
	s100::route::RouteColours RouteColoursOf(const s100::render::ColorPalette& palette, bool alternate)
	{
		auto colours = s100::route::FallbackRouteColours(alternate);
		const auto take = [&palette](const char* token, RouteRgb& colour)
		{
			const std::wstring name(token, token + std::char_traits<char>::length(token));
			if (palette.Has(name))
			{
				colour = Rgb(palette.Color(name));
			}
		};
		take(alternate ? s100::route::kRouteTokenAlternate : s100::route::kRouteTokenPlanned, colours.route);
		take(s100::route::kRouteTokenLimit, colours.limit);
		take(s100::route::kRouteTokenLabel, colours.label);
		return colours;
	}

	void DrawRoute(IRenderer& renderer, Scaler& scaler, std::span<const RouteSceneItem> scene, const RouteDrawOptions& options)
	{
		const auto& style = options.style;
		const ColorF route = Ink(options.colours.route);
		const ColorF limitInk = Ink(options.colours.limit);
		const ColorF label = Ink(options.colours.label);
		const ColorF halo = Ink(options.colours.halo, 0.85f);
		TextFont font;
		font.size = style.textSize;

		for (const RouteSceneItem& item : scene)
		{
			if (item.positions.empty())
			{
				continue;
			}
			switch (item.kind)
			{
			case RouteSceneKind::Limit:
				StrokeLine(renderer, scaler, item.positions, Ink(options.colours.limit, style.limitAlpha), Line(style.limitWidth, style.limitDash));
				break;
			case RouteSceneKind::Leg:
			{
				const bool active = options.activeLeg == item.index;
				StrokeLine(renderer, scaler, item.positions, Ink(options.colours.halo, style.casingAlpha), Line(style.casingWidth));
				StrokeLine(renderer, scaler, item.positions, route, Line(active ? style.activeLegWidth : style.legWidth, style.legDash));
				break;
			}
			case RouteSceneKind::Turn:
				StrokeLine(renderer, scaler, item.positions, Ink(options.colours.route, style.turnAlpha), Line(style.turnWidth, style.turnDash));
				break;
			case RouteSceneKind::LegLabel:
			{
				if (!options.labels)
				{
					break;
				}
				// Along the leg, its course above the line and the rest below.
				double x = item.positions[0].lon;
				double y = item.positions[0].lat;
				projection(x, y);
				const float turn = static_cast<float>(s100::route::LegLabelRotation(item.bearing, scaler.NorthOnScreen(x, y)));
				const PointF at = OnScreen(scaler, item.positions[0]);
				renderer.SetTransform({ TransformStep::RotateAbout(turn, at.x, at.y) });
				const auto upper = renderer.MeasureText(item.upper, font);
				Text(renderer, item.upper, { at.x - upper.width / 2.0f, at.y - style.labelOffset - upper.height / 2.0f }, font, label, halo);
				const auto lower = renderer.MeasureText(item.lower, font);
				Text(renderer, item.lower, { at.x - lower.width / 2.0f, at.y + style.labelOffset - lower.height / 2.0f }, font, label, halo);
				break;
			}
			case RouteSceneKind::Waypoint:
			{
				const bool selected = options.selected == item.index;
				const PointF at = OnScreen(scaler, item.positions[0]);
				if (selected)
				{
					Disc(renderer, at, style.selectedRingRadius, { 0.0f, 0.0f, 0.0f, 0.0f }, Ink(options.colours.route, style.selectedRingAlpha), style.selectedRingWidth);
				}
				Disc(renderer, at, selected ? style.selectedWaypointRadius : style.waypointRadius, Ink(options.colours.halo, style.waypointFillAlpha),
					route, selected ? style.selectedWaypointWidth : style.waypointWidth);
				if (options.labels)
				{
					renderer.SetTransform({});
					CentredText(renderer, s100::route::WaypointLabel(item.index, item.name), at.x, at.y + style.waypointLabelOffset, font, label, halo);
				}
				break;
			}
			case RouteSceneKind::ActionRadius:
			{
				PathFigure figure;
				figure.start = OnScreen(scaler, item.positions.front());
				for (std::size_t i = 1; i < item.positions.size(); i++)
				{
					figure.lines.push_back(OnScreen(scaler, item.positions[i]));
				}
				figure.closed = true;
				Path ring;
				ring.figures.push_back(std::move(figure));
				renderer.SetTransform({});
				s100::render::Fill wash;
				wash.color = Ink(options.colours.limit, style.actionRadiusFillAlpha);
				wash.smooth = true;
				renderer.FillPath(ring, wash);
				renderer.StrokePath(ring, Ink(options.colours.limit, 0.8f), Line(style.actionRadiusWidth, style.actionRadiusDash));
				break;
			}
			case RouteSceneKind::ActionPoint:
			{
				const PointF at = OnScreen(scaler, item.positions[0]);
				Disc(renderer, at, style.actionPointRadius, Ink(options.colours.halo, 0.6f), limitInk, 2.0f);
				if (options.labels)
				{
					renderer.SetTransform({});
					CentredText(renderer, item.name.empty() ? item.action : item.action + "\n" + item.name, at.x, at.y + style.waypointLabelOffset, font, limitInk, halo);
				}
				break;
			}
			}
		}
		renderer.SetTransform({});
	}

	void DrawRouteGuide(IRenderer& renderer, Scaler& scaler, const s100::route::RouteEditGuide& guide, const RouteDrawOptions& options)
	{
		const auto& style = options.style;
		const PointF to = OnScreen(scaler, guide.to);
		if (guide.from)
		{
			const std::vector<Position> line{ *guide.from, guide.to };
			StrokeLine(renderer, scaler, line, Ink(options.colours.halo, 0.8f), Line(style.guideWidth + 2.0f));
			StrokeLine(renderer, scaler, line, Ink(options.colours.route, 0.9f), Line(style.guideWidth, style.guideDash));
		}
		Disc(renderer, to, style.guideRadius, Ink(options.colours.halo, 0.7f), Ink(options.colours.route), 2.0f);

		// What is read at the pointer, above it.
		TextFont font;
		font.size = style.textSize;
		renderer.SetTransform({});
		const auto lines = Lines(guide.tip);
		float height = 0.0f;
		for (const auto& line : lines)
		{
			height += renderer.MeasureText(line, font).height;
		}
		CentredText(renderer, guide.tip, to.x, to.y - 14.0f - height, font, Ink(options.colours.label), Ink(options.colours.halo, 0.85f));
	}

	s100::route::RouteProjection RouteProjectionOf(Scaler& scaler)
	{
		return [&scaler](Position position) -> std::optional<s100::route::RoutePixel>
		{
			const PointF point = OnScreen(scaler, position);
			if (!std::isfinite(point.x) || !std::isfinite(point.y))
			{
				return std::nullopt;
			}
			return s100::route::RoutePixel{ point.x, point.y };
		};
	}

	Position RoutePositionAt(Scaler& scaler, double deviceX, double deviceY)
	{
		double x = 0.0;
		double y = 0.0;
		scaler.DeviceToWorld(std::lround(deviceX), std::lround(deviceY), &x, &y);
		inverseProjection(x, y);
		Position position;
		position.lon = x;
		position.lat = y;
		return position;
	}
}
