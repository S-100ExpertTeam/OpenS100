#pragma once
// How own ship and the AIS targets look, as values: the colour tokens of a chart's palette
// they are drawn in and what is drawn where no palette has them, and the sizes of the
// symbols. The sizes are millimetres on the screen, as IEC 62288 and S-52 give them; a view
// says how many of its pixels a millimetre is.
#include <cstdint>

namespace s100::ship
{
	struct ShipRgb
	{
		std::uint8_t r = 0;
		std::uint8_t g = 0;
		std::uint8_t b = 0;
		friend bool operator==(const ShipRgb&, const ShipRgb&) = default;
	};

	// The colour tokens of an S-101 portrayal catalogue ships are drawn in.
	inline constexpr const char* kShipTokenOwnShip = "SHIPS";
	inline constexpr const char* kShipTokenTarget = "ARPAT";
	inline constexpr const char* kShipTokenDanger = "DNGHL";

	struct ShipColours
	{
		ShipRgb ownShip{ 0, 0, 0 };
		ShipRgb target{ 39, 145, 56 };
		ShipRgb danger{ 237, 31, 36 };
		ShipRgb halo{ 255, 255, 255 };   // behind the texts, so that they read over a chart
	};

	struct ShipStyle
	{
		// Pixels of the view in a millimetre: 96 to the inch unless the view says otherwise.
		float pixelsPerMillimetre = 96.0f / 25.4f;

		// Own ship: two circles and a beam line, until the outline is longer than the circle.
		float ownShipOuterDiameter = 6.0f;
		float ownShipInnerDiameter = 3.0f;
		float ownShipBeamLine = 10.0f;
		float ownShipWidth = 0.6f;
		float headingLineWidth = 0.3f;
		float vectorWidth = 0.6f;
		float vectorMark = 2.0f;           // across the vector, at every minute
		float minimumMarkSpacing = 1.0f;   // marks nearer than this are left off

		// A target: a triangle, until the outline is longer than it.
		float targetLength = 6.0f;
		float targetBase = 3.0f;
		float sleepingLength = 4.5f;
		float sleepingBase = 2.2f;
		float targetWidth = 0.3f;
		float dangerousWidth = 0.9f;
		float targetHeadingLine = 12.0f;   // from the middle of the triangle
		float turnFlag = 2.0f;
		float targetVectorDash[2] = { 3.0f, 1.0f };
		float lostCross = 7.0f;            // the length of each stroke
		float selectionSquare = 9.0f;      // the side of the square about the selected target
		float selectionCorner = 2.5f;      // of each of its corners
		float selectionWidth = 0.6f;

		float textSize = 3.2f;
		float labelOffset = 4.5f;          // of the label, to the right of the target
	};
}
