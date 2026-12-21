#include "Ship.h"

#include "../LatLonUtility/Geodesy.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace s100::ship
{
	namespace
	{
		constexpr double kMetresPerSecondPerKnot = 1852.0 / 3600.0;

		double Radians(double degrees)
		{
			return degrees * std::numbers::pi / 180.0;
		}
	}

	std::optional<ClosestApproach> ApproachOf(const OwnShip& own, const AisTarget& target)
	{
		if (!own.hasPosition || !target.hasPosition || !own.motion.course || !own.motion.speed
			|| !target.motion.course || !target.motion.speed)
		{
			return std::nullopt;
		}

		// The target from own ship, on a plane about own ship: x east, y north, in metres.
		const auto course = s100::geodesy::GeodesicInverse({ own.position.lat, own.position.lon }, { target.position.lat, target.position.lon });
		const double x = course.distance * std::sin(Radians(course.bearing));
		const double y = course.distance * std::cos(Radians(course.bearing));

		// How the target moves as own ship sees it, in metres a second.
		const double ownSpeed = *own.motion.speed * kMetresPerSecondPerKnot;
		const double targetSpeed = *target.motion.speed * kMetresPerSecondPerKnot;
		const double vx = targetSpeed * std::sin(Radians(*target.motion.course)) - ownSpeed * std::sin(Radians(*own.motion.course));
		const double vy = targetSpeed * std::cos(Radians(*target.motion.course)) - ownSpeed * std::cos(Radians(*own.motion.course));

		ClosestApproach approach;
		approach.range = course.distance;
		approach.bearing = course.bearing;
		const double speed2 = vx * vx + vy * vy;
		if (speed2 < 1e-9)
		{
			// The two keep their distance.
			approach.distance = course.distance;
			approach.time = 0.0;
			return approach;
		}
		approach.time = -(x * vx + y * vy) / speed2;
		approach.distance = std::hypot(x + vx * approach.time, y + vy * approach.time);
		return approach;
	}

	AisTarget& TargetTable::Slot(std::uint32_t mmsi, bool classB)
	{
		for (AisTarget& target : targets)
		{
			if (target.mmsi == mmsi)
			{
				return target;
			}
		}
		AisTarget target;
		target.mmsi = mmsi;
		target.classB = classB;
		target.activated = limits.activateNew;
		targets.push_back(target);
		return targets.back();
	}

	void TargetTable::Report(const TargetPosition& report, double now)
	{
		if (report.mmsi == 0)
		{
			return;
		}
		AisTarget& target = Slot(report.mmsi, report.classB);
		target.time = now;
		target.lost = false;
		target.classB = report.classB;
		if (report.hasPosition)
		{
			target.position = report.position;
			target.hasPosition = true;
		}
		// What a report does not say is not known any more.
		target.motion = report.motion;
		if (report.navigationalStatus)
		{
			target.navigationalStatus = *report.navigationalStatus;
		}
	}

	void TargetTable::Report(const TargetParticulars& report, double now)
	{
		if (report.mmsi == 0)
		{
			return;
		}
		AisTarget& target = Slot(report.mmsi, report.classB);
		target.time = now;
		target.lost = false;
		if (report.name)
		{
			target.name = *report.name;
		}
		if (report.callSign)
		{
			target.callSign = *report.callSign;
		}
		if (report.shipType)
		{
			target.shipType = *report.shipType;
		}
		if (report.hasDimensions)
		{
			target.toBow = report.toBow;
			target.toStern = report.toStern;
			target.toPort = report.toPort;
			target.toStarboard = report.toStarboard;
		}
	}

	bool TargetTable::Update(double now, const OwnShip* own)
	{
		bool changed = false;

		const auto gone = std::remove_if(targets.begin(), targets.end(),
			[&](const AisTarget& target) { return now - target.time > limits.removedAfter; });
		if (gone != targets.end())
		{
			targets.erase(gone, targets.end());
			changed = true;
			if (selected && Find(*selected) == nullptr)
			{
				selected.reset();
			}
		}

		for (AisTarget& target : targets)
		{
			const bool lost = now - target.time > limits.lostAfter;
			bool dangerous = false;
			if (!lost && own)
			{
				if (const auto approach = ApproachOf(*own, target))
				{
					dangerous = approach->distance < limits.closestApproach && approach->time >= 0.0
						&& approach->time <= limits.timeToClosestApproach;
				}
			}
			changed = changed || lost != target.lost || dangerous != target.dangerous;
			target.lost = lost;
			target.dangerous = dangerous;
		}
		return changed;
	}

	const AisTarget* TargetTable::Find(std::uint32_t mmsi) const
	{
		for (const AisTarget& target : targets)
		{
			if (target.mmsi == mmsi)
			{
				return &target;
			}
		}
		return nullptr;
	}

	void TargetTable::Select(std::optional<std::uint32_t> mmsi)
	{
		selected = mmsi && Find(*mmsi) ? mmsi : std::nullopt;
	}

	bool TargetTable::Activate(std::uint32_t mmsi, bool activated)
	{
		for (AisTarget& target : targets)
		{
			if (target.mmsi == mmsi)
			{
				target.activated = activated;
				return true;
			}
		}
		return false;
	}

	void TargetTable::ActivateAll(bool activated)
	{
		for (AisTarget& target : targets)
		{
			target.activated = activated;
		}
	}

	void TargetTable::Remove(std::uint32_t mmsi)
	{
		std::erase_if(targets, [mmsi](const AisTarget& target) { return target.mmsi == mmsi; });
		if (selected == mmsi)
		{
			selected.reset();
		}
	}

	void TargetTable::Clear()
	{
		targets.clear();
		selected.reset();
	}

	const char* NavigationalStatusName(int status)
	{
		static const char* const names[] = {
			"under way using engine", "at anchor", "not under command", "restricted manoeuvrability", "constrained by her draught",
			"moored", "aground", "engaged in fishing", "under way sailing", "reserved", "reserved", "power-driven vessel towing astern",
			"power-driven vessel pushing ahead or towing alongside", "reserved", "AIS-SART, MOB or EPIRB", "not defined" };
		return status >= 0 && status <= 15 ? names[status] : names[15];
	}

	const char* ShipTypeName(int shipType)
	{
		switch (shipType)
		{
		case 30: return "fishing";
		case 31: case 32: return "towing";
		case 33: return "dredging or underwater operations";
		case 34: return "diving operations";
		case 35: return "military operations";
		case 36: return "sailing";
		case 37: return "pleasure craft";
		case 50: return "pilot vessel";
		case 51: return "search and rescue vessel";
		case 52: return "tug";
		case 53: return "port tender";
		case 54: return "anti-pollution vessel";
		case 55: return "law enforcement vessel";
		case 58: return "medical transport";
		default: break;
		}
		switch (shipType / 10)
		{
		case 2: return "wing in ground";
		case 4: return "high speed craft";
		case 6: return "passenger";
		case 7: return "cargo";
		case 8: return "tanker";
		case 9: return "other";
		default: return "";
		}
	}
}
