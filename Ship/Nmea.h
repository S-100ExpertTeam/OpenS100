#pragma once
// NMEA 0183 (IEC 61162-1) sentences read into own ship and the table of AIS targets.
//
// From a position sensor, a compass and a rate-of-turn indicator, of any talker:
//   RMC  position, speed and course over ground (a void fix is no position)
//   GGA, GLL  position
//   VTG  course and speed over ground
//   HDT, THS  true heading
//   ROT  rate of turn
// From an AIS receiver, VDM (other ships) and VDO (own ship), of one or more parts, with
// the messages of ITU-R M.1371:
//   1, 2, 3   position report of a class A station
//   5         static and voyage data: name, call sign, type, dimensions
//   18, 19    position report of a class B station (19 with name, type and dimensions)
//   24        static data of a class B station, part A (name) and part B (the rest)
// A sentence with a wrong checksum is not read. One without a checksum is.
//
// Text goes in as it comes off a line, in pieces of any size; the times are the caller's.
#include "Ship.h"

#include <map>
#include <string>
#include <string_view>

namespace s100::ship
{
	// Whether the two digits after '*' are the exclusive-or of what is between the first
	// character and the '*'. False for a sentence without a checksum.
	[[nodiscard]] bool NmeaChecksumOk(std::string_view sentence);

	// "$GPRMC,...*hh" for the text between '$' or '!' and '*' ("GPRMC,..."), with `start` in
	// front.
	[[nodiscard]] std::string NmeaSentence(std::string_view body, char start = '$');

	// The message a payload of AIS holds, read into a report. The payload is the armoured
	// text of all parts of the message, one after the other.
	struct AisMessage
	{
		int type = 0;                       // 0: not a message that is read here
		bool isPosition = false;
		TargetPosition position;
		bool isParticulars = false;
		TargetParticulars particulars;
	};
	[[nodiscard]] AisMessage DecodeAis(std::string_view payload);

	class NmeaReader
	{
	public:
		// What the sentences are read into. Either may be nullptr: what is for it is skipped.
		NmeaReader(OwnShip* own, TargetTable* targets);

		// Text off the line, at the time `now`. Sentences end with a line feed; what is left
		// of a piece waits for the next.
		void Feed(std::string_view text, double now);

		// One sentence, with or without the end of its line. True when it was read into
		// something.
		bool Read(std::string_view sentence, double now);

		// What went through, for a status line.
		struct Counts
		{
			int sentences = 0;        // read into something
			int notUnderstood = 0;    // a sentence or a message that is not read here
			int badChecksum = 0;
			int ownShip = 0;          // sentences that changed own ship
			int targets = 0;          // messages that went to the table
		};
		[[nodiscard]] const Counts& Counted() const { return counts; }

	private:
		bool ReadAis(const std::vector<std::string_view>& fields, bool own, double now);

		OwnShip* own = nullptr;
		TargetTable* targets = nullptr;
		std::string pending;
		// The parts of a message that are waiting for the rest, by sequence and channel.
		struct Parts
		{
			int next = 1;
			std::string payload;
		};
		std::map<std::string, Parts> parts;
		Counts counts;
	};
}
