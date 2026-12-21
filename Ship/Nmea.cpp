#include "Nmea.h"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace s100::ship
{
	namespace
	{
		std::optional<double> Number(std::string_view text)
		{
			if (text.empty())
			{
				return std::nullopt;
			}
			double value = 0.0;
			const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
			if (result.ec != std::errc() || result.ptr != text.data() + text.size() || !std::isfinite(value))
			{
				return std::nullopt;
			}
			return value;
		}

		// "ddmm.mmmm" with "N" or "S", "dddmm.mmmm" with "E" or "W".
		std::optional<double> Angle(std::string_view text, std::string_view hemisphere)
		{
			const auto value = Number(text);
			if (!value || hemisphere.size() != 1 || *value < 0.0)
			{
				return std::nullopt;
			}
			const double degrees = std::floor(*value / 100.0);
			const double minutes = *value - degrees * 100.0;
			if (minutes >= 60.0)
			{
				return std::nullopt;
			}
			const double angle = degrees + minutes / 60.0;
			switch (hemisphere[0])
			{
			case 'N': case 'E': return angle;
			case 'S': case 'W': return -angle;
			default: return std::nullopt;
			}
		}

		bool Place(OwnShip& own, std::string_view lat, std::string_view ns, std::string_view lon, std::string_view ew, double now)
		{
			const auto latitude = Angle(lat, ns);
			const auto longitude = Angle(lon, ew);
			if (!latitude || !longitude || std::fabs(*latitude) > 90.0 || std::fabs(*longitude) > 180.0)
			{
				return false;
			}
			own.position = { *longitude, *latitude };
			own.hasPosition = true;
			own.time = now;
			return true;
		}

		std::vector<std::string_view> Fields(std::string_view body)
		{
			std::vector<std::string_view> fields;
			std::size_t from = 0;
			while (true)
			{
				const std::size_t comma = body.find(',', from);
				fields.push_back(body.substr(from, comma == std::string_view::npos ? std::string_view::npos : comma - from));
				if (comma == std::string_view::npos)
				{
					break;
				}
				from = comma + 1;
			}
			return fields;
		}

		std::string_view Field(const std::vector<std::string_view>& fields, std::size_t index)
		{
			return index < fields.size() ? fields[index] : std::string_view();
		}

		// ---- the bits of an AIS message ----

		class Bits
		{
		public:
			explicit Bits(std::string_view payload)
			{
				bits.reserve(payload.size() * 6);
				for (const char c : payload)
				{
					int value = c - 48;
					if (value > 40)
					{
						value -= 8;
					}
					if (value < 0 || value > 63)
					{
						good = false;
						value = 0;
					}
					for (int bit = 5; bit >= 0; bit--)
					{
						bits.push_back(((value >> bit) & 1) != 0);
					}
				}
			}

			[[nodiscard]] bool Good() const { return good; }
			[[nodiscard]] std::size_t Size() const { return bits.size(); }

			// Bits past the end read as 0.
			[[nodiscard]] std::uint32_t Unsigned(std::size_t from, std::size_t count) const
			{
				std::uint32_t value = 0;
				for (std::size_t i = 0; i < count; i++)
				{
					value = (value << 1) | (from + i < bits.size() && bits[from + i] ? 1u : 0u);
				}
				return value;
			}

			[[nodiscard]] std::int32_t Signed(std::size_t from, std::size_t count) const
			{
				const std::uint32_t value = Unsigned(from, count);
				const std::uint32_t sign = 1u << (count - 1);
				return (value & sign) ? static_cast<std::int32_t>(value) - static_cast<std::int32_t>(sign << 1) : static_cast<std::int32_t>(value);
			}

			// Six bits a character; '@' and what follows it, and the blanks at the end, are left off.
			[[nodiscard]] std::string Text(std::size_t from, std::size_t characters) const
			{
				std::string text;
				for (std::size_t i = 0; i < characters; i++)
				{
					const std::uint32_t value = Unsigned(from + i * 6, 6);
					if (value == 0)
					{
						break;
					}
					text.push_back(static_cast<char>(value < 32 ? value + 64 : value));
				}
				while (!text.empty() && text.back() == ' ')
				{
					text.pop_back();
				}
				return text;
			}

		private:
			std::vector<bool> bits;
			bool good = true;
		};

		// Longitude and latitude in 1/10000 minute; 181 and 91 degrees say "not available".
		bool PlaceOf(const Bits& bits, std::size_t lonAt, TargetPosition& report)
		{
			const double lon = bits.Signed(lonAt, 28) / 600000.0;
			const double lat = bits.Signed(lonAt + 28, 27) / 600000.0;
			if (std::fabs(lon) > 180.0 || std::fabs(lat) > 90.0)
			{
				return false;
			}
			report.position = { lon, lat };
			report.hasPosition = true;
			return true;
		}

		void MotionOf(const Bits& bits, std::size_t sogAt, std::size_t cogAt, std::size_t headingAt, Motion& motion)
		{
			const std::uint32_t sog = bits.Unsigned(sogAt, 10);
			if (sog < 1023)
			{
				motion.speed = sog / 10.0;
			}
			const std::uint32_t cog = bits.Unsigned(cogAt, 12);
			if (cog < 3600)
			{
				motion.course = cog / 10.0;
			}
			const std::uint32_t heading = bits.Unsigned(headingAt, 9);
			if (heading < 360)
			{
				motion.heading = heading;
			}
		}

		void DimensionsOf(const Bits& bits, std::size_t at, TargetParticulars& report)
		{
			report.toBow = bits.Unsigned(at, 9);
			report.toStern = bits.Unsigned(at + 9, 9);
			report.toPort = bits.Unsigned(at + 18, 6);
			report.toStarboard = bits.Unsigned(at + 24, 6);
			// All four 0: the reference point and the size are not known.
			report.hasDimensions = report.toBow + report.toStern > 0.0 && report.toPort + report.toStarboard > 0.0;
		}
	}

	bool NmeaChecksumOk(std::string_view sentence)
	{
		const std::size_t star = sentence.rfind('*');
		if (sentence.size() < 4 || star == std::string_view::npos || star + 3 > sentence.size())
		{
			return false;
		}
		unsigned char sum = 0;
		for (std::size_t i = 1; i < star; i++)
		{
			sum ^= static_cast<unsigned char>(sentence[i]);
		}
		unsigned int said = 0;
		const auto result = std::from_chars(sentence.data() + star + 1, sentence.data() + star + 3, said, 16);
		return result.ec == std::errc() && result.ptr == sentence.data() + star + 3 && said == sum;
	}

	std::string NmeaSentence(std::string_view body, char start)
	{
		unsigned char sum = 0;
		for (const char c : body)
		{
			sum ^= static_cast<unsigned char>(c);
		}
		char end[4];
		std::snprintf(end, sizeof(end), "*%02X", static_cast<unsigned int>(sum));
		std::string sentence(1, start);
		sentence += body;
		sentence += end;
		return sentence;
	}

	AisMessage DecodeAis(std::string_view payload)
	{
		AisMessage message;
		const Bits bits(payload);
		if (!bits.Good() || bits.Size() < 38)
		{
			return message;
		}
		const int type = static_cast<int>(bits.Unsigned(0, 6));
		const std::uint32_t mmsi = bits.Unsigned(8, 30);
		message.position.mmsi = mmsi;
		message.particulars.mmsi = mmsi;

		switch (type)
		{
		case 1: case 2: case 3:
		{
			if (bits.Size() < 137)
			{
				return message;
			}
			TargetPosition& report = message.position;
			report.navigationalStatus = static_cast<int>(bits.Unsigned(38, 4));
			// The rate of turn as 4.733 times the square root of the degrees a minute; -128
			// says "not available", and 127 either way "more than 5 degrees in 30 seconds".
			const std::int32_t rot = bits.Signed(42, 8);
			if (rot > -127 && rot < 127)
			{
				const double rate = (rot / 4.733) * (rot / 4.733);
				report.motion.rateOfTurn = rot < 0 ? -rate : rate;
			}
			PlaceOf(bits, 61, report);
			MotionOf(bits, 50, 116, 128, report.motion);
			message.isPosition = true;
			break;
		}
		case 18: case 19:
		{
			if (bits.Size() < 133)
			{
				return message;
			}
			TargetPosition& report = message.position;
			report.classB = true;
			PlaceOf(bits, 57, report);
			MotionOf(bits, 46, 112, 124, report.motion);
			message.isPosition = true;
			if (type == 19 && bits.Size() >= 301)
			{
				TargetParticulars& particulars = message.particulars;
				particulars.classB = true;
				particulars.name = bits.Text(143, 20);
				particulars.shipType = static_cast<int>(bits.Unsigned(263, 8));
				DimensionsOf(bits, 271, particulars);
				message.isParticulars = true;
			}
			break;
		}
		case 5:
		{
			if (bits.Size() < 270)
			{
				return message;
			}
			TargetParticulars& report = message.particulars;
			report.callSign = bits.Text(70, 7);
			report.name = bits.Text(112, 20);
			report.shipType = static_cast<int>(bits.Unsigned(232, 8));
			DimensionsOf(bits, 240, report);
			message.isParticulars = true;
			break;
		}
		case 24:
		{
			if (bits.Size() < 160)
			{
				return message;
			}
			TargetParticulars& report = message.particulars;
			report.classB = true;
			const std::uint32_t part = bits.Unsigned(38, 2);
			if (part == 0)
			{
				report.name = bits.Text(40, 20);
			}
			else if (part == 1)
			{
				report.shipType = static_cast<int>(bits.Unsigned(40, 8));
				report.callSign = bits.Text(90, 7);
				DimensionsOf(bits, 132, report);
			}
			else
			{
				return message;
			}
			message.isParticulars = true;
			break;
		}
		default:
			return message;
		}

		message.type = type;
		return message;
	}

	NmeaReader::NmeaReader(OwnShip* ownShip, TargetTable* table)
		: own(ownShip), targets(table)
	{
	}

	void NmeaReader::Feed(std::string_view text, double now)
	{
		pending.append(text);
		std::size_t from = 0;
		while (true)
		{
			const std::size_t end = pending.find('\n', from);
			if (end == std::string::npos)
			{
				break;
			}
			Read(std::string_view(pending).substr(from, end - from), now);
			from = end + 1;
		}
		pending.erase(0, from);
		// A line that never ends is not a sentence: the longest is 82 characters.
		if (pending.size() > 4096)
		{
			pending.clear();
		}
	}

	bool NmeaReader::Read(std::string_view sentence, double now)
	{
		// What a logger put in front, and the end of the line.
		const std::size_t start = sentence.find_first_of("$!");
		if (start == std::string_view::npos)
		{
			return false;
		}
		sentence.remove_prefix(start);
		while (!sentence.empty() && (sentence.back() == '\r' || sentence.back() == '\n' || sentence.back() == ' '))
		{
			sentence.remove_suffix(1);
		}

		const std::size_t star = sentence.rfind('*');
		if (star != std::string_view::npos)
		{
			if (!NmeaChecksumOk(sentence))
			{
				counts.badChecksum++;
				return false;
			}
			sentence = sentence.substr(0, star);
		}
		if (sentence.size() < 6)
		{
			counts.notUnderstood++;
			return false;
		}

		const bool encapsulated = sentence[0] == '!';
		const auto fields = Fields(sentence.substr(1));
		const std::string_view type = fields[0].size() >= 5 ? fields[0].substr(fields[0].size() - 3) : std::string_view();

		bool read = false;
		if (encapsulated)
		{
			if (type == "VDM" || type == "VDO")
			{
				return ReadAis(fields, type == "VDO", now);
			}
		}
		else if (own == nullptr)
		{
		}
		else if (type == "RMC")
		{
			// Time, status, latitude, N/S, longitude, E/W, speed, course ...
			if (Field(fields, 2) == "A" && Place(*own, Field(fields, 3), Field(fields, 4), Field(fields, 5), Field(fields, 6), now))
			{
				own->motion.speed = Number(Field(fields, 7));
				own->motion.course = Number(Field(fields, 8));
				read = true;
			}
		}
		else if (type == "GGA")
		{
			// Time, latitude, N/S, longitude, E/W, quality (0: no fix) ...
			read = Field(fields, 6) != "0" && Place(*own, Field(fields, 2), Field(fields, 3), Field(fields, 4), Field(fields, 5), now);
		}
		else if (type == "GLL")
		{
			// Latitude, N/S, longitude, E/W, time, status
			read = Field(fields, 6) != "V" && Place(*own, Field(fields, 1), Field(fields, 2), Field(fields, 3), Field(fields, 4), now);
		}
		else if (type == "VTG")
		{
			// Course true, T, course magnetic, M, speed, N, speed, K
			const auto course = Number(Field(fields, 1));
			const auto speed = Number(Field(fields, 5));
			if (course || speed)
			{
				if (course) { own->motion.course = course; }
				if (speed) { own->motion.speed = speed; }
				read = true;
			}
		}
		else if (type == "HDT" || type == "THS")
		{
			if (const auto heading = Number(Field(fields, 1)); heading && (type == "HDT" || Field(fields, 2) != "V"))
			{
				own->motion.heading = heading;
				read = true;
			}
		}
		else if (type == "ROT")
		{
			if (const auto rate = Number(Field(fields, 1)); rate && Field(fields, 2) != "V")
			{
				own->motion.rateOfTurn = rate;
				read = true;
			}
		}

		if (read)
		{
			counts.sentences++;
			counts.ownShip++;
		}
		else
		{
			counts.notUnderstood++;
		}
		return read;
	}

	bool NmeaReader::ReadAis(const std::vector<std::string_view>& fields, bool ownMessage, double now)
	{
		// Number of parts, this part, sequence, channel, payload, fill bits.
		const auto total = Number(Field(fields, 1));
		const auto number = Number(Field(fields, 2));
		if (!total || !number || *total < 1 || *number < 1 || *number > *total || Field(fields, 5).empty())
		{
			counts.notUnderstood++;
			return false;
		}

		std::string payload(Field(fields, 5));
		if (*total > 1)
		{
			const std::string key = std::string(Field(fields, 3)) + "/" + std::string(Field(fields, 4)) + (ownMessage ? "/O" : "/M");
			Parts& waiting = parts[key];
			if (static_cast<int>(*number) == 1)
			{
				waiting = Parts();
			}
			if (static_cast<int>(*number) != waiting.next)
			{
				// A part went missing: the message is given up.
				parts.erase(key);
				counts.notUnderstood++;
				return false;
			}
			waiting.payload += payload;
			waiting.next++;
			if (*number < *total)
			{
				return true;
			}
			payload = waiting.payload;
			parts.erase(key);
		}

		const AisMessage message = DecodeAis(payload);
		if (message.type == 0)
		{
			counts.notUnderstood++;
			return false;
		}

		if (ownMessage)
		{
			// What own ship's transponder says of own ship.
			if (own == nullptr)
			{
				return false;
			}
			if (message.isPosition && message.position.hasPosition)
			{
				own->position = message.position.position;
				own->hasPosition = true;
				own->time = now;
				own->motion = message.position.motion;
			}
			if (message.isParticulars && message.particulars.hasDimensions)
			{
				own->length = message.particulars.toBow + message.particulars.toStern;
				own->beam = message.particulars.toPort + message.particulars.toStarboard;
			}
			counts.sentences++;
			counts.ownShip++;
			return true;
		}

		if (targets == nullptr)
		{
			return false;
		}
		if (message.isPosition)
		{
			targets->Report(message.position, now);
		}
		if (message.isParticulars)
		{
			targets->Report(message.particulars, now);
		}
		counts.sentences++;
		counts.targets++;
		return true;
	}
}
