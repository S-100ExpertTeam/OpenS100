#include "stdafx.h"
#include "RouteCheckLayer.h"

#include "ColorPalette.h"

#include "../GeoMetryLibrary/GeoCommonFuc.h"
#include "../GeoMetryLibrary/Scaler.h"

#include <cmath>

namespace
{
	using s100::render::ColorF;
	using s100::render::Fill;
	using s100::render::IRenderer;
	using s100::render::Path;
	using s100::render::PathFigure;
	using s100::render::PointF;
	using s100::render::Stroke;
	using s100::render::TransformStep;

	PointF OnScreen(Scaler& scaler, const s100::alert::Position& position)
	{
		double x = position.lon;
		double y = position.lat;
		projection(x, y);
		PointF point;
		scaler.WorldToDevice_F(x, y, &point.x, &point.y);
		return point;
	}

	ColorF Faded(ColorF colour, float alpha)
	{
		colour.a = alpha;
		return colour;
	}

	// The line through the positions; nothing for fewer than two that the view can show.
	bool Figure(Scaler& scaler, const s100::alert::Path& positions, bool closed, PathFigure& figure)
	{
		bool started = false;
		for (const auto& position : positions)
		{
			const PointF point = OnScreen(scaler, position);
			if (!std::isfinite(point.x) || !std::isfinite(point.y))
			{
				continue;
			}
			if (!started)
			{
				figure.start = point;
				started = true;
			}
			else
			{
				figure.lines.push_back(point);
			}
		}
		figure.closed = closed;
		return started && !figure.lines.empty();
	}

	void DrawHighlight(IRenderer& renderer, Scaler& scaler, const s100::alert::Geometry& geometry,
		const GISLibrary::RouteCheckStyle& style, bool alarm)
	{
		const ColorF& colour = alarm ? style.alarm : style.caution;
		switch (geometry.type)
		{
		case s100::alert::GeometryType::Point:
		case s100::alert::GeometryType::MultiPoint:
		{
			Path ring;
			ring.arcs.push_back({ 14.0f, 0.0f, 360.0f });
			Stroke stroke;
			stroke.width = 4.0f;
			for (const auto& position : geometry.positions)
			{
				const PointF at = OnScreen(scaler, position);
				if (!std::isfinite(at.x) || !std::isfinite(at.y))
				{
					continue;
				}
				if (!alarm && !style.indicationSymbol.empty())
				{
					renderer.SetTransform({});
					renderer.DrawSymbol(style.indicationSymbol, at, 0.0f, style.symbolScale);
					continue;
				}
				renderer.SetTransform({ TransformStep::Translate(at.x, at.y) });
				renderer.StrokePath(ring, Faded(colour, 0.85f), stroke);
			}
			renderer.SetTransform({});
			break;
		}
		case s100::alert::GeometryType::Curve:
		{
			Path path;
			for (const auto& segment : geometry.segments)
			{
				PathFigure figure;
				if (Figure(scaler, segment, false, figure))
				{
					path.figures.push_back(std::move(figure));
				}
			}
			if (path.figures.empty())
			{
				break;
			}
			if (alarm)
			{
				// The boundary of a danger highlight.
				Stroke stroke;
				stroke.width = 3.0f;
				renderer.StrokePath(path, Faded(colour, 0.9f), stroke);
			}
			else if (!style.indicationLineStyle.empty())
			{
				for (const PathFigure& figure : path.figures)
				{
					std::vector<PointF> points{ figure.start };
					points.insert(points.end(), figure.lines.begin(), figure.lines.end());
					renderer.StrokeLineStyle(style.indicationLineStyle, points, &colour);
				}
			}
			else
			{
				Stroke stroke;
				stroke.width = 7.0f;
				renderer.StrokePath(path, Faded(colour, 0.55f), stroke);
			}
			break;
		}
		case s100::alert::GeometryType::Surface:
		{
			// Filled and not stroked: the outline of a clipped surface is partly the edge of the
			// corridor, which is no edge of the feature.
			Path path;
			for (const auto& patch : geometry.patches)
			{
				PathFigure exterior;
				if (Figure(scaler, patch.exterior, true, exterior))
				{
					path.figures.push_back(std::move(exterior));
				}
				for (const auto& interior : patch.interiors)
				{
					PathFigure hole;
					if (Figure(scaler, interior, true, hole))
					{
						path.figures.push_back(std::move(hole));
					}
				}
			}
			if (!path.figures.empty())
			{
				Fill fill;
				fill.kind = Fill::Kind::Color;
				fill.color = Faded(colour, alarm ? 0.22f : 0.14f);
				fill.smooth = true;
				renderer.FillPath(path, fill);
			}
			break;
		}
		}
	}
}

namespace GISLibrary
{
	RouteCheckStyle RouteCheckStyleOf(const s100::render::ColorPalette& palette)
	{
		RouteCheckStyle style;
		if (palette.Has(L"DNGHL"))
		{
			style.alarm = palette.Color(L"DNGHL");
		}
		if (palette.Has(L"CHYLW"))
		{
			style.caution = palette.Color(L"CHYLW");
		}
		return style;
	}

	void DrawRouteCheck(IRenderer& renderer, Scaler& scaler, const s100::route::RouteCheckResult& check, const RouteCheckStyle& style)
	{
		renderer.SetTransform({});
		for (const auto& leg : check.legs)
		{
			// Most urgent first in the list: drawn last, over the others.
			for (auto alert = leg.alerts.rbegin(); alert != leg.alerts.rend(); ++alert)
			{
				if (!alert->highlighted)
				{
					continue;
				}
				const bool alarm = alert->highlightStyle == "AlarmHighlight";
				for (const auto& geometry : alert->withinArea)
				{
					DrawHighlight(renderer, scaler, geometry, style, alarm);
				}
			}
		}
	}
}
