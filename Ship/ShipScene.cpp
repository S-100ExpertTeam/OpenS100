#include "ShipScene.h"

#include "../LatLonUtility/Geodesy.h"

#include <cmath>
#include <numbers>

namespace s100::ship
{
	namespace
	{
		Position Along(Position from, double bearing, double metres)
		{
			const auto to = s100::geodesy::RhumbDirect({ from.lat, from.lon }, s100::geodesy::NormalizeBearing(bearing), metres);
			return { to.lon, to.lat };
		}

		// A position so far to starboard and ahead of another, on a heading.
		Position Offset(Position from, double heading, double starboard, double ahead)
		{
			const double distance = std::hypot(starboard, ahead);
			if (distance <= 0.0)
			{
				return from;
			}
			return Along(from, heading + std::atan2(starboard, ahead) * 180.0 / std::numbers::pi, distance);
		}

		void Vector(ShipFigure& figure, const Motion& motion, const ShipSceneOptions& options)
		{
			if (options.vectorMinutes <= 0.0 || !motion.speed || *motion.speed < options.minimumVectorSpeed)
			{
				return;
			}
			figure.vectorEnd = PredictedPosition(figure.position, motion, options.vectorMinutes);
			if (!figure.vectorEnd)
			{
				return;
			}
			for (int minute = 1; minute <= static_cast<int>(std::floor(options.vectorMinutes)); minute++)
			{
				if (const auto mark = PredictedPosition(figure.position, motion, minute))
				{
					figure.vectorMarks.push_back(*mark);
				}
			}
		}

		void Direction(ShipFigure& figure, const Motion& motion)
		{
			if (motion.heading)
			{
				figure.direction = s100::geodesy::NormalizeBearing(*motion.heading);
				figure.hasHeading = true;
				figure.ahead = Along(figure.position, *motion.heading, s100::geodesy::kMetresPerNauticalMile);
			}
			else if (motion.course)
			{
				figure.direction = s100::geodesy::NormalizeBearing(*motion.course);
			}
			if (motion.rateOfTurn && std::fabs(*motion.rateOfTurn) >= 1.0)
			{
				figure.turn = *motion.rateOfTurn > 0.0 ? 1 : -1;
			}
		}
	}

	std::vector<Position> HullOutline(Position position, double heading, double toBow, double toStern, double toPort, double toStarboard)
	{
		const double length = toBow + toStern;
		const double shoulder = toBow - length / 3.0;
		const double centre = (toStarboard - toPort) / 2.0;
		std::vector<Position> ring;
		ring.reserve(6);
		ring.push_back(Offset(position, heading, centre, toBow));
		ring.push_back(Offset(position, heading, toStarboard, shoulder));
		ring.push_back(Offset(position, heading, toStarboard, -toStern));
		ring.push_back(Offset(position, heading, -toPort, -toStern));
		ring.push_back(Offset(position, heading, -toPort, shoulder));
		ring.push_back(ring.front());
		return ring;
	}

	std::optional<Position> PredictedPosition(Position position, const Motion& motion, double minutes)
	{
		if (!motion.course || !motion.speed)
		{
			return std::nullopt;
		}
		return Along(position, *motion.course, *motion.speed * s100::geodesy::kMetresPerNauticalMile * minutes / 60.0);
	}

	std::optional<ShipFigure> OwnShipFigure(const OwnShip& own, const ShipSceneOptions& options)
	{
		if (!own.hasPosition)
		{
			return std::nullopt;
		}
		ShipFigure figure;
		figure.ownShip = true;
		figure.position = own.position;
		Direction(figure, own.motion);
		if (own.motion.heading && own.length > 0.0 && own.beam > 0.0)
		{
			figure.outline = HullOutline(own.position, *own.motion.heading, own.length / 2.0, own.length / 2.0, own.beam / 2.0, own.beam / 2.0);
		}
		Vector(figure, own.motion, options);
		return figure;
	}

	std::optional<ShipFigure> TargetFigure(const AisTarget& target, bool selected, const ShipSceneOptions& options)
	{
		if (!target.hasPosition)
		{
			return std::nullopt;
		}
		ShipFigure figure;
		figure.mmsi = target.mmsi;
		figure.position = target.position;
		figure.sleeping = !target.activated;
		figure.lost = target.lost;
		figure.dangerous = target.dangerous;
		figure.selected = selected;
		Direction(figure, target.motion);

		// A sleeping target is its small triangle; a lost one is where it was last heard, with
		// nothing that says where it goes.
		const bool whole = target.activated || selected || target.dangerous;
		if (!whole || target.lost)
		{
			figure.ahead.reset();
			figure.turn = 0;
		}
		else
		{
			if (target.motion.heading && target.Length() > 0.0 && target.Beam() > 0.0)
			{
				figure.outline = HullOutline(target.position, *target.motion.heading, target.toBow, target.toStern, target.toPort, target.toStarboard);
			}
			Vector(figure, target.motion, options);
		}
		if (options.labels && whole)
		{
			figure.label = target.name.empty() ? std::to_string(target.mmsi) : target.name;
		}
		return figure;
	}

	std::vector<ShipFigure> BuildShipScene(const OwnShip* own, std::span<const AisTarget> targets,
		std::optional<std::uint32_t> selected, const ShipSceneOptions& options)
	{
		std::vector<ShipFigure> scene;
		scene.reserve(targets.size() + 1);
		for (const bool dangerous : { false, true })
		{
			for (const AisTarget& target : targets)
			{
				if (target.dangerous != dangerous)
				{
					continue;
				}
				if (auto figure = TargetFigure(target, selected == target.mmsi, options))
				{
					scene.push_back(std::move(*figure));
				}
			}
		}
		if (own)
		{
			if (auto figure = OwnShipFigure(*own, options))
			{
				scene.push_back(std::move(*figure));
			}
		}
		return scene;
	}
}
