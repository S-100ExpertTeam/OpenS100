#include "stdafx.h"
#include "ChartFurniture.h"

#include "ColorPalette.h"

#include "../GeoMetryLibrary/GeoCommonFuc.h"
#include "../GeoMetryLibrary/Scaler.h"

#include <cmath>
#include <numbers>

namespace
{
	using s100::render::ColorF;
	using s100::render::IRenderer;
	using s100::render::Path;
	using s100::render::PathFigure;
	using s100::render::PointF;
	using s100::render::Stroke;

	// Millimetres, as the symbols of the catalogue have them.
	constexpr double kInFromBorder = 3.0;       // S-98 11.9.1
	constexpr double kBarWidth = 1.28;          // the stroke of SCALEB10 and SCALEB11
	constexpr double kArrowClearOfBar = 1.5;
	constexpr double kArrowLeft = 1.93;         // the box of NORTHAR1 about its pivot
	constexpr double kArrowUp = 8.25;
	constexpr double kArrowStroke = 0.64;
	constexpr double kMetresToAMile = 1852.0;

	double PixelsPerMillimetre()
	{
		return GetDotsPerCM() / 10.0;
	}

	PathFigure Line(PointF from, PointF to)
	{
		PathFigure figure;
		figure.start = from;
		figure.lines = { to };
		return figure;
	}
}

namespace GISLibrary
{
	ChartFurnitureStyle ChartFurnitureStyleOf(const s100::render::ColorPalette& palette)
	{
		ChartFurnitureStyle style;
		const auto take = [&palette](const wchar_t* token, ColorF& colour) {
			if (palette.Has(token))
			{
				colour = palette.Color(token);
			}
		};
		take(L"CHGRD", style.scaleBarDark);
		take(L"SCLBR", style.scaleBarLight);
		take(L"SNDG2", style.latitudeDark);
		take(L"SNDG1", style.latitudeLight);
		take(L"SCLBR", style.northArrow);
		return style;
	}

	ScaleBarLayout ScaleBarOf(double scale, double pixelsPerMillimetre, double viewHeight)
	{
		ScaleBarLayout layout;
		layout.latitudeScale = scale >= 80000.0;
		layout.miles = layout.latitudeScale ? 10.0 : 1.0;
		layout.parts = layout.latitudeScale ? 5 : 10;
		layout.width = static_cast<float>(kBarWidth * pixelsPerMillimetre);
		layout.x = static_cast<float>((kInFromBorder + kBarWidth / 2.0) * pixelsPerMillimetre);
		layout.bottom = static_cast<float>(viewHeight - kInFromBorder * pixelsPerMillimetre);
		if (scale > 0.0)
		{
			layout.length = static_cast<float>(layout.miles * kMetresToAMile * 1000.0 / scale * pixelsPerMillimetre);
		}
		return layout;
	}

	PointF NorthArrowPlaceOf(double pixelsPerMillimetre)
	{
		return { static_cast<float>((kInFromBorder + kBarWidth + kArrowClearOfBar + kArrowLeft) * pixelsPerMillimetre),
			static_cast<float>((kInFromBorder + kArrowUp) * pixelsPerMillimetre) };
	}

	double NorthOnScreen(Scaler& scaler)
	{
		// A step north on the chart from the middle of the view, as long as a hundred pixels.
		const long x = scaler.GetScreenWidth() / 2;
		const long y = scaler.GetScreenHeight() / 2;
		double mx = 0.0, my = 0.0, ox = 0.0, oy = 0.0;
		scaler.DeviceToWorld(x, y, &mx, &my);
		scaler.DeviceToWorld(x, y - 100, &ox, &oy);
		const double step = std::hypot(ox - mx, oy - my);
		if (!(step > 0.0))
		{
			return 0.0;
		}
		float fromX = 0.0f, fromY = 0.0f, toX = 0.0f, toY = 0.0f;
		scaler.WorldToDevice_F(mx, my, &fromX, &fromY);
		scaler.WorldToDevice_F(mx, my + step, &toX, &toY);
		const double degrees = std::atan2(static_cast<double>(toX - fromX), -static_cast<double>(toY - fromY)) * 180.0 / std::numbers::pi;
		return degrees < 0.0 ? degrees + 360.0 : degrees;
	}

	void DrawScaleBar(IRenderer& renderer, Scaler& scaler, const ChartFurnitureStyle& style)
	{
		const ScaleBarLayout layout = ScaleBarOf(scaler.GetCurrentScale(), PixelsPerMillimetre(), scaler.GetScreenHeight());
		if (!(layout.length > 0.0f))
		{
			return;
		}
		renderer.SetTransform({});
		Stroke stroke;
		stroke.width = layout.width;
		// From the bottom up, as the symbols are: SCLBR first in the scale bar, SNDG2 in the
		// latitude scale. What is above the view is not drawn.
		const float part = layout.length / static_cast<float>(layout.parts);
		for (int i = 0; i < layout.parts; ++i)
		{
			const float from = layout.bottom - part * static_cast<float>(i);
			const float to = from - part;
			if (from < 0.0f)
			{
				break;
			}
			const bool first = i % 2 == 0;
			const ColorF& colour = layout.latitudeScale ? (first ? style.latitudeDark : style.latitudeLight)
				: (first ? style.scaleBarLight : style.scaleBarDark);
			Path path;
			path.figures.push_back(Line({ layout.x, from }, { layout.x, to }));
			renderer.StrokePath(path, colour, stroke);
		}
	}

	void DrawNorthArrow(IRenderer& renderer, Scaler& scaler, const ChartFurnitureStyle& style)
	{
		const double perMillimetre = PixelsPerMillimetre();
		const PointF at = NorthArrowPlaceOf(perMillimetre);
		const double north = NorthOnScreen(scaler);
		renderer.SetTransform({});
		if (!style.northArrowSymbol.empty())
		{
			renderer.DrawSymbol(style.northArrowSymbol, at, static_cast<float>(north), static_cast<float>(perMillimetre));
			return;
		}

		// The lines of NORTHAR1 about its pivot, in millimetres, y down.
		const double turn = north * std::numbers::pi / 180.0;
		const auto place = [&](double x, double y) {
			const double turnedX = x * std::cos(turn) - y * std::sin(turn);
			const double turnedY = x * std::sin(turn) + y * std::cos(turn);
			return PointF{ at.x + static_cast<float>(turnedX * perMillimetre), at.y + static_cast<float>(turnedY * perMillimetre) };
		};
		Stroke stroke;
		stroke.width = static_cast<float>(kArrowStroke * perMillimetre);
		Path lines;
		lines.figures.push_back(Line(place(0.0, 6.75), place(0.0, -8.25)));
		PathFigure letter;   // the N
		letter.start = place(-1.75, 1.62);
		letter.lines = { place(-1.75, -1.69), place(1.62, 1.62), place(1.62, -1.63) };
		lines.figures.push_back(std::move(letter));
		renderer.StrokePath(lines, style.northArrow, stroke);

		PathFigure head;
		head.start = place(-1.93, -4.3);
		head.lines = { place(1.62, -4.3), place(-0.05, -8.22) };
		head.closed = true;
		Path filled;
		filled.figures.push_back(std::move(head));
		s100::render::Fill fill;
		fill.color = style.northArrow;
		renderer.FillPath(filled, fill);
	}
}
