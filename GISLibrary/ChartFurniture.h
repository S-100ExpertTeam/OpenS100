#pragma once
// The IMO presentation elements a chart display always shows (S-98 11.9.1, 11.9.2): the scale
// bar or the latitude scale at the left side of the view, and the north arrow at its top left
// corner. Both are of the Display Base, drawn over everything else.
//
// The scale bar stands for one nautical mile at display scales larger than 1:80,000 (the symbol
// SCALEB10: ten parts, CHGRD and SCLBR in turn); at 1:80,000 and smaller the latitude scale
// stands for ten nautical miles (SCALEB11: five parts, SNDG2 and SNDG1 in turn). The symbols of
// the catalogue are 20 mm high; here the same parts are drawn at the length the display scale
// asks for and at the width of the symbol, which is not stretched with it.
//
// The north arrow is the symbol NORTHAR1 of the catalogue the renderer draws with, turned to
// true north; without that symbol its lines are drawn here.
#include "IRenderer.h"

#include <string>
#include <vector>

class Scaler;

namespace s100::render
{
	class ColorPalette;
}

namespace GISLibrary
{
	struct ChartFurnitureStyle
	{
		// The Day colours of the tokens, for a view without a palette.
		s100::render::ColorF scaleBarDark{ 77 / 255.0f, 77 / 255.0f, 77 / 255.0f, 1.0f };      // CHGRD
		s100::render::ColorF scaleBarLight{ 235 / 255.0f, 125 / 255.0f, 54 / 255.0f, 1.0f };   // SCLBR
		s100::render::ColorF latitudeDark{ 0.0f, 0.0f, 0.0f, 1.0f };                           // SNDG2
		s100::render::ColorF latitudeLight{ 125 / 255.0f, 137 / 255.0f, 140 / 255.0f, 1.0f };  // SNDG1
		s100::render::ColorF northArrow{ 235 / 255.0f, 125 / 255.0f, 54 / 255.0f, 1.0f };      // SCLBR
		// The symbol of the north arrow in the catalogue of the renderer; empty: drawn here.
		std::string northArrowSymbol;
	};

	// The colours in a palette where it has the tokens.
	[[nodiscard]] ChartFurnitureStyle ChartFurnitureStyleOf(const s100::render::ColorPalette& palette);

	// Where the scale bar goes in a view, in device pixels.
	struct ScaleBarLayout
	{
		bool latitudeScale = false;   // ten miles in five parts rather than one mile in ten
		double miles = 1.0;
		float x = 0.0f;               // of the middle of the bar
		float bottom = 0.0f;
		float length = 0.0f;          // upwards from the bottom; may be more than the view is high
		float width = 0.0f;
		int parts = 10;
	};

	// The scale bar of a display scale (its denominator) in a view so many pixels high.
	[[nodiscard]] ScaleBarLayout ScaleBarOf(double scale, double pixelsPerMillimetre, double viewHeight);

	// Where the north arrow goes: its pivot, clear of the scale bar on its inner side.
	[[nodiscard]] s100::render::PointF NorthArrowPlaceOf(double pixelsPerMillimetre);

	// The bearing of true north on the screen at the middle of the view, in degrees clockwise
	// from straight up: 0 in a north-up view.
	[[nodiscard]] double NorthOnScreen(Scaler& scaler);

	void DrawScaleBar(s100::render::IRenderer& renderer, Scaler& scaler, const ChartFurnitureStyle& style = {});
	void DrawNorthArrow(s100::render::IRenderer& renderer, Scaler& scaler, const ChartFurnitureStyle& style = {});
}
