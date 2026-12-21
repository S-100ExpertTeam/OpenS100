#pragma once
// Own ship and the ships around it, as a chart display needs them: where own ship is and how
// it moves, the AIS targets that were heard, which of them are lost, selected or dangerous,
// and how close each will come.
//
// The values come from sensors (Nmea.h reads NMEA 0183 and AIS sentences) or from whoever
// fills them in. What is drawn of them is in ShipScene.h. Nothing here knows a renderer, a
// dataset or a port: an application reads its serial line, file or socket and hands the text
// over.
//
// Angles are degrees clockwise from true north, speeds are knots, lengths are metres, rates
// of turn are degrees a minute (to starboard positive), times are seconds on any clock that
// only goes forward.
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace s100::ship
{
	struct Position
	{
		double lon = 0.0;   // degrees, east positive
		double lat = 0.0;   // degrees, north positive
		friend bool operator==(const Position&, const Position&) = default;
	};

	// How a ship moves over the ground. A value that no sensor gave is not there.
	struct Motion
	{
		std::optional<double> heading;       // where the bow points
		std::optional<double> course;        // course over ground
		std::optional<double> speed;         // speed over ground
		std::optional<double> rateOfTurn;
	};

	// The ship the display is on. `position` is the middle of the hull.
	struct OwnShip
	{
		Position position;
		bool hasPosition = false;
		Motion motion;
		double length = 0.0;    // 0: not known, own ship is drawn as its symbol at every scale
		double beam = 0.0;
		double time = 0.0;      // of the last position
	};

	// A ship heard on AIS. `position` is where its antenna is; the four distances say where
	// the hull is about it.
	struct AisTarget
	{
		std::uint32_t mmsi = 0;
		std::string name;
		std::string callSign;
		Position position;
		bool hasPosition = false;
		Motion motion;
		int navigationalStatus = 15;   // ITU-R M.1371: 0 under way using engine ... 15 not defined
		int shipType = 0;              // ITU-R M.1371 type of ship and cargo; 0 not available
		double toBow = 0.0;
		double toStern = 0.0;
		double toPort = 0.0;
		double toStarboard = 0.0;
		bool classB = false;
		double time = 0.0;             // of the last report of any kind

		// What the display knows of it.
		bool activated = true;         // false: a sleeping target, drawn small and without its vector
		bool lost = false;             // not heard for too long
		bool dangerous = false;        // will come nearer than the limits allow

		[[nodiscard]] double Length() const { return toBow + toStern; }
		[[nodiscard]] double Beam() const { return toPort + toStarboard; }
	};

	// The nearest two ships will come to each other on their present courses and speeds.
	struct ClosestApproach
	{
		double distance = 0.0;   // metres at the closest point of approach
		double time = 0.0;       // seconds until then; negative when it is past
		double range = 0.0;      // metres now
		double bearing = 0.0;    // of the target from own ship now
	};

	// None when a position, a course or a speed is missing on either side.
	[[nodiscard]] std::optional<ClosestApproach> ApproachOf(const OwnShip& own, const AisTarget& target);

	// A report of where a target is, as an AIS position report gives it.
	struct TargetPosition
	{
		std::uint32_t mmsi = 0;
		Position position;
		bool hasPosition = false;
		Motion motion;
		std::optional<int> navigationalStatus;
		bool classB = false;
	};

	// A report of what a target is, as the static and voyage data of AIS give it. A field
	// that was not in the report is left as it is in the table.
	struct TargetParticulars
	{
		std::uint32_t mmsi = 0;
		std::optional<std::string> name;
		std::optional<std::string> callSign;
		std::optional<int> shipType;
		bool hasDimensions = false;
		double toBow = 0.0;
		double toStern = 0.0;
		double toPort = 0.0;
		double toStarboard = 0.0;
		bool classB = false;
	};

	struct TargetLimits
	{
		// A target not heard for this long is lost, and for this long is taken off the table.
		double lostAfter = 360.0;
		double removedAfter = 720.0;
		// A target that will pass nearer than this, within this time, is dangerous.
		double closestApproach = 926.0;      // half a nautical mile
		double timeToClosestApproach = 720.0;
		// Whether a target that is heard for the first time is activated.
		bool activateNew = true;
	};

	// The targets that are heard, by MMSI, in the order they were first heard.
	class TargetTable
	{
	public:
		TargetLimits limits;

		void Report(const TargetPosition& report, double now);
		void Report(const TargetParticulars& report, double now);

		// Marks the lost targets, takes away those lost for too long, and marks the dangerous
		// ones against own ship (none without own ship). True when anything changed.
		bool Update(double now, const OwnShip* own = nullptr);

		[[nodiscard]] std::span<const AisTarget> Targets() const { return targets; }
		[[nodiscard]] const AisTarget* Find(std::uint32_t mmsi) const;
		[[nodiscard]] std::size_t Size() const { return targets.size(); }

		// The target the user chose; nullopt for none. A target that is taken away is not
		// selected any more.
		void Select(std::optional<std::uint32_t> mmsi);
		[[nodiscard]] std::optional<std::uint32_t> Selected() const { return selected; }

		bool Activate(std::uint32_t mmsi, bool activated);
		void ActivateAll(bool activated);

		void Remove(std::uint32_t mmsi);
		void Clear();

	private:
		AisTarget& Slot(std::uint32_t mmsi, bool classB);

		std::vector<AisTarget> targets;
		std::optional<std::uint32_t> selected;
	};

	// "under way using engine" for 0 ...; "not defined" for a status outside the table.
	[[nodiscard]] const char* NavigationalStatusName(int status);

	// "cargo", "tanker", "passenger" ... for a type of ship and cargo; "" when it says nothing.
	[[nodiscard]] const char* ShipTypeName(int shipType);
}
