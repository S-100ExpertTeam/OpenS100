#pragma once
// What is drawn of own ship and of the AIS targets, in positions: a view projects them and
// draws them (GISLibrary/ShipLayer). After the symbols of IEC 62288 and the S-52
// presentation library for own ship and AIS targets:
//   own ship   a double circle with a beam line, or its outline to scale once that is larger;
//              a heading line to the edge of the chart; a course and speed vector with a
//              mark at every minute
//   target     a triangle along its heading (its course without one), or its outline to scale
//              once that is larger; a heading line with the turn flagged at its end; a dashed
//              course and speed vector. A sleeping target is a smaller triangle and no more,
//              a lost one is crossed out, a dangerous one is drawn heavy in the danger
//              colour, the selected one has the corners of a square about it.
// A portrayal catalogue of S-101 holds no symbols for these: they are lines of the colours
// SHIPS (own ship), ARPAT (targets) and DNGHL (danger).
//
// The outline and the first design of own ship are from opens100-web
// packages/core/src/own-ship.ts and packages/openlayers/src/own-ship-layer.ts.
#include "Ship.h"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace s100::ship
{
	struct ShipSceneOptions
	{
		// How long ahead the course and speed vectors reach; 0 for none.
		double vectorMinutes = 6.0;
		// Under this speed a ship lies still: no vector.
		double minimumVectorSpeed = 0.05;
		// The names of the activated targets (the MMSI of one without a name).
		bool labels = true;
	};

	struct ShipFigure
	{
		bool ownShip = false;
		std::uint32_t mmsi = 0;

		Position position;
		// The way the symbol points: the heading, else the course, else none - a target
		// without either points up.
		std::optional<double> direction;
		bool hasHeading = false;

		// A position one nautical mile dead ahead, for the heading line; there with a heading.
		std::optional<Position> ahead;
		// The hull to scale, a closed ring from the stem clockwise; empty when the size or
		// the heading is not known.
		std::vector<Position> outline;
		// The course and speed vector: where it ends, and where it is after every whole minute.
		std::optional<Position> vectorEnd;
		std::vector<Position> vectorMarks;
		// The turn: +1 to starboard, -1 to port, 0 none or not known.
		int turn = 0;

		bool sleeping = false;
		bool lost = false;
		bool dangerous = false;
		bool selected = false;
		std::string label;
	};

	// The hull of a ship as a closed ring of six positions from the stem clockwise: a bow of
	// a third of the length and a square stern. `position` is `toBow` from the stem and
	// `toPort` from the port side.
	[[nodiscard]] std::vector<Position> HullOutline(Position position, double heading, double toBow, double toStern, double toPort, double toStarboard);

	// Where a ship is after so many minutes on its course at its speed; none without them.
	[[nodiscard]] std::optional<Position> PredictedPosition(Position position, const Motion& motion, double minutes);

	// The figures of the targets in the order of the table, the dangerous ones after the
	// others, and own ship last: it is drawn over them.
	[[nodiscard]] std::vector<ShipFigure> BuildShipScene(const OwnShip* own, std::span<const AisTarget> targets,
		std::optional<std::uint32_t> selected = std::nullopt, const ShipSceneOptions& options = {});

	// The figure of own ship; none without a position.
	[[nodiscard]] std::optional<ShipFigure> OwnShipFigure(const OwnShip& own, const ShipSceneOptions& options = {});
	// The figure of a target; none without a position.
	[[nodiscard]] std::optional<ShipFigure> TargetFigure(const AisTarget& target, bool selected, const ShipSceneOptions& options = {});
}
