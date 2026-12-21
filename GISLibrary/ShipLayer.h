#pragma once
// Own ship and the AIS targets drawn over the chart: the figures of a ship scene
// (Ship/ShipScene.h) on the renderer of a view, in device pixels, with the values of
// Ship/ShipStyle.h. Over the chart and the route.
//
// A view keeps own ship and the table of targets (Ship/Ship.h), asks for their scene and
// hands it here every time it draws. The colours are those of the chart's palette where it
// has the tokens (SHIPS, ARPAT, DNGHL).
#include "IRenderer.h"

#include "../Ship/ShipScene.h"
#include "../Ship/ShipStyle.h"

#include <cstdint>
#include <optional>
#include <span>

class Scaler;

namespace s100::render
{
	class ColorPalette;
}

namespace GISLibrary
{
	struct ShipDrawOptions
	{
		s100::ship::ShipColours colours;
		s100::ship::ShipStyle style;
		bool labels = true;
	};

	// The colours of ships in a palette: its tokens where the palette has them, the fallback
	// colours for the rest.
	[[nodiscard]] s100::ship::ShipColours ShipColoursOf(const s100::render::ColorPalette& palette);

	// Draws the figures of a ship scene in their order.
	void DrawShips(s100::render::IRenderer& renderer, Scaler& scaler,
		std::span<const s100::ship::ShipFigure> scene, const ShipDrawOptions& options = {});

	// The target whose position is nearest to a pixel of the view, within so many pixels;
	// none when there is none. Own ship is not a target.
	[[nodiscard]] std::optional<std::uint32_t> ShipTargetAt(Scaler& scaler, std::span<const s100::ship::ShipFigure> scene,
		double deviceX, double deviceY, double withinPixels = 12.0);

	// Whether the hull of a figure is drawn to scale in the view: its outline is there and is
	// longer on the screen than its symbol.
	[[nodiscard]] bool ShipDrawnToScale(Scaler& scaler, const s100::ship::ShipFigure& figure, const s100::ship::ShipStyle& style = {});
}
