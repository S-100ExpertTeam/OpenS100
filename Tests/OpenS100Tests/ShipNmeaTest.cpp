// NMEA 0183 and AIS sentences read into own ship and the targets (Ship/Nmea.h).
#include <gtest/gtest.h>

#include "../Ship/Nmea.h"

#include <cstdint>
#include <string>
#include <vector>

using namespace s100::ship;

namespace
{
	// The bits of a message put together, to say in the armour of AIS.
	class Message
	{
	public:
		Message& Put(std::uint32_t value, int count)
		{
			for (int bit = count - 1; bit >= 0; bit--)
			{
				bits.push_back(((value >> bit) & 1u) != 0);
			}
			return *this;
		}

		Message& PutSigned(std::int32_t value, int count)
		{
			return Put(static_cast<std::uint32_t>(value) & ((count == 32) ? 0xffffffffu : ((1u << count) - 1u)), count);
		}

		Message& PutText(const std::string& text, int characters)
		{
			for (int i = 0; i < characters; i++)
			{
				const char c = i < static_cast<int>(text.size()) ? text[i] : '@';
				Put(static_cast<std::uint32_t>(c >= 64 ? c - 64 : c), 6);
			}
			return *this;
		}

		[[nodiscard]] std::string Payload() const
		{
			std::string payload;
			for (std::size_t at = 0; at < bits.size(); at += 6)
			{
				int value = 0;
				for (std::size_t i = 0; i < 6; i++)
				{
					value = (value << 1) | (at + i < bits.size() && bits[at + i] ? 1 : 0);
				}
				payload.push_back(static_cast<char>(value < 40 ? value + 48 : value + 56));
			}
			return payload;
		}

	private:
		std::vector<bool> bits;
	};

	// A position report of a class A station.
	std::string ClassA(std::uint32_t mmsi, double lon, double lat, double sog, double cog, int heading, int rot, int status)
	{
		Message message;
		message.Put(1, 6).Put(0, 2).Put(mmsi, 30).Put(static_cast<std::uint32_t>(status), 4).PutSigned(rot, 8)
			.Put(static_cast<std::uint32_t>(sog * 10.0 + 0.5), 10).Put(1, 1)
			.PutSigned(static_cast<std::int32_t>(lon * 600000.0), 28).PutSigned(static_cast<std::int32_t>(lat * 600000.0), 27)
			.Put(static_cast<std::uint32_t>(cog * 10.0 + 0.5), 12).Put(static_cast<std::uint32_t>(heading), 9).Put(30, 6).Put(0, 2).Put(0, 3).Put(0, 1).Put(0, 19);
		return message.Payload();
	}
}

TEST(ShipNmea, ChecksTheChecksum)
{
	EXPECT_TRUE(NmeaChecksumOk("!AIVDM,1,1,,A,13aEOK?P00PD2wVMdLDRhgvL289?,0*26"));
	EXPECT_FALSE(NmeaChecksumOk("!AIVDM,1,1,,A,13aEOK?P00PD2wVMdLDRhgvL289?,0*27"));
	EXPECT_FALSE(NmeaChecksumOk("!AIVDM,1,1,,A,13aEOK?P00PD2wVMdLDRhgvL289?,0"));
	EXPECT_FALSE(NmeaChecksumOk("$*"));
	EXPECT_EQ(NmeaSentence("AIVDM,1,1,,A,13aEOK?P00PD2wVMdLDRhgvL289?,0", '!'), "!AIVDM,1,1,,A,13aEOK?P00PD2wVMdLDRhgvL289?,0*26");
	EXPECT_TRUE(NmeaChecksumOk(NmeaSentence("GPHDT,274.07,T")));
}

TEST(ShipNmea, ReadsOwnShipFromThePositionSensorAndTheCompass)
{
	OwnShip own;
	NmeaReader reader(&own, nullptr);

	EXPECT_TRUE(reader.Read(NmeaSentence("GPRMC,123519,A,3724.000,N,12636.000,E,12.5,084.4,230394,003.1,W"), 100.0));
	ASSERT_TRUE(own.hasPosition);
	EXPECT_NEAR(own.position.lat, 37.4, 1e-9);
	EXPECT_NEAR(own.position.lon, 126.6, 1e-9);
	EXPECT_DOUBLE_EQ(*own.motion.speed, 12.5);
	EXPECT_DOUBLE_EQ(*own.motion.course, 84.4);
	EXPECT_DOUBLE_EQ(own.time, 100.0);
	EXPECT_FALSE(own.motion.heading);

	EXPECT_TRUE(reader.Read(NmeaSentence("HEHDT,086.2,T"), 101.0));
	EXPECT_DOUBLE_EQ(*own.motion.heading, 86.2);
	EXPECT_TRUE(reader.Read(NmeaSentence("TIROT,-12.5,A"), 101.0));
	EXPECT_DOUBLE_EQ(*own.motion.rateOfTurn, -12.5);
	EXPECT_TRUE(reader.Read(NmeaSentence("GPVTG,090.0,T,093.1,M,10.2,N,18.9,K,A"), 102.0));
	EXPECT_DOUBLE_EQ(*own.motion.course, 90.0);
	EXPECT_DOUBLE_EQ(*own.motion.speed, 10.2);

	// South and west are negative.
	EXPECT_TRUE(reader.Read(NmeaSentence("GPGGA,123519,3354.500,S,01825.250,W,1,08,0.9,5.4,M,46.9,M,,"), 103.0));
	EXPECT_NEAR(own.position.lat, -33.908333333, 1e-8);
	EXPECT_NEAR(own.position.lon, -18.420833333, 1e-8);
	EXPECT_TRUE(reader.Read("$GPGLL,3724.000,N,12636.000,E,123520,A", 104.0));
	EXPECT_NEAR(own.position.lon, 126.6, 1e-9);

	EXPECT_EQ(reader.Counted().ownShip, 6);
	EXPECT_EQ(reader.Counted().sentences, 6);
}

TEST(ShipNmea, LeavesOutWhatIsVoidWrongOrNotKnown)
{
	OwnShip own;
	NmeaReader reader(&own, nullptr);

	// A void fix, no fix, a wrong checksum, a sentence that is not read, and no sentence.
	EXPECT_FALSE(reader.Read(NmeaSentence("GPRMC,123519,V,3724.000,N,12636.000,E,12.5,084.4,230394,003.1,W"), 1.0));
	EXPECT_FALSE(reader.Read(NmeaSentence("GPGGA,123519,3724.000,N,12636.000,E,0,00,,,M,,M,,"), 1.0));
	EXPECT_FALSE(reader.Read("$GPRMC,123519,A,3724.000,N,12636.000,E,12.5,084.4,230394,003.1,W*00", 1.0));
	EXPECT_FALSE(reader.Read(NmeaSentence("GPGSV,3,1,11,03,03,111,00,04,15,270,00,06,01,010,00,13,06,292,00"), 1.0));
	EXPECT_FALSE(reader.Read("hello", 1.0));
	// Minutes over sixty and a latitude past the pole are no position.
	EXPECT_FALSE(reader.Read(NmeaSentence("GPRMC,123519,A,3774.000,N,12636.000,E,12.5,084.4,230394,,"), 1.0));
	EXPECT_FALSE(reader.Read(NmeaSentence("GPRMC,123519,A,9124.000,N,12636.000,E,12.5,084.4,230394,,"), 1.0));

	EXPECT_FALSE(own.hasPosition);
	EXPECT_EQ(reader.Counted().badChecksum, 1);
	EXPECT_EQ(reader.Counted().sentences, 0);
}

TEST(ShipNmea, ReadsSentencesThatComeInPieces)
{
	OwnShip own;
	NmeaReader reader(&own, nullptr);
	const std::string text = NmeaSentence("GPRMC,123519,A,3724.000,N,12636.000,E,12.5,084.4,230394,003.1,W") + "\r\n" + NmeaSentence("HEHDT,086.2,T") + "\r\n";

	reader.Feed(text.substr(0, 20), 5.0);
	EXPECT_FALSE(own.hasPosition);
	reader.Feed(text.substr(20, 60), 5.0);
	EXPECT_TRUE(own.hasPosition);
	EXPECT_FALSE(own.motion.heading);
	reader.Feed(text.substr(80), 5.0);
	EXPECT_DOUBLE_EQ(*own.motion.heading, 86.2);
}

TEST(ShipNmea, DecodesAPositionReportOfAClassAStation)
{
	const AisMessage message = DecodeAis("13aEOK?P00PD2wVMdLDRhgvL289?");
	EXPECT_EQ(message.type, 1);
	ASSERT_TRUE(message.isPosition);
	EXPECT_EQ(message.position.mmsi, 244670316u);
	EXPECT_EQ(*message.position.navigationalStatus, 15);
	EXPECT_NEAR(message.position.position.lon, 4.379285, 1e-6);
	EXPECT_NEAR(message.position.position.lat, 51.89475, 1e-6);
	EXPECT_DOUBLE_EQ(*message.position.motion.speed, 0.0);
	EXPECT_DOUBLE_EQ(*message.position.motion.course, 70.6);
	// 511 and -128: no heading and no rate of turn.
	EXPECT_FALSE(message.position.motion.heading);
	EXPECT_FALSE(message.position.motion.rateOfTurn);
	EXPECT_FALSE(message.position.classB);
}

TEST(ShipNmea, DecodesWhatItIsToldInTheArmourOfAis)
{
	// A rate of turn of 10 degrees a minute to port is said as -4.733 * sqrt(10) = -15.
	const AisMessage message = DecodeAis(ClassA(440123456, 126.6, 37.4, 12.3, 271.5, 270, -15, 0));
	ASSERT_TRUE(message.isPosition);
	EXPECT_EQ(message.position.mmsi, 440123456u);
	EXPECT_NEAR(message.position.position.lon, 126.6, 2e-6);
	EXPECT_NEAR(message.position.position.lat, 37.4, 2e-6);
	EXPECT_DOUBLE_EQ(*message.position.motion.speed, 12.3);
	EXPECT_DOUBLE_EQ(*message.position.motion.course, 271.5);
	EXPECT_DOUBLE_EQ(*message.position.motion.heading, 270.0);
	EXPECT_NEAR(*message.position.motion.rateOfTurn, -10.04, 0.01);
	EXPECT_EQ(*message.position.navigationalStatus, 0);

	// West and south, and "not available" for the place.
	const AisMessage west = DecodeAis(ClassA(1, -70.25, -33.5, 0.0, 0.0, 511, -128, 5));
	EXPECT_NEAR(west.position.position.lon, -70.25, 2e-6);
	EXPECT_NEAR(west.position.position.lat, -33.5, 2e-6);
	const AisMessage nowhere = DecodeAis(ClassA(1, 181.0, 91.0, 102.3, 360.0, 511, -128, 5));
	EXPECT_TRUE(nowhere.isPosition);
	EXPECT_FALSE(nowhere.position.hasPosition);
	EXPECT_FALSE(nowhere.position.motion.speed);
	EXPECT_FALSE(nowhere.position.motion.course);
}

TEST(ShipNmea, DecodesAClassBStationAndItsStaticData)
{
	const AisMessage position = DecodeAis("B52K>;h00Fc>jpUlNV@ikwpUoP06");
	EXPECT_EQ(position.type, 18);
	ASSERT_TRUE(position.isPosition);
	EXPECT_TRUE(position.position.classB);
	EXPECT_EQ(position.position.mmsi, 338087471u);
	EXPECT_NEAR(position.position.position.lon, -74.072132, 1e-6);
	EXPECT_NEAR(position.position.position.lat, 40.68454, 1e-6);
	EXPECT_DOUBLE_EQ(*position.position.motion.speed, 0.1);
	EXPECT_DOUBLE_EQ(*position.position.motion.course, 79.6);

	const AisMessage name = DecodeAis("H42O55i18tMET00000000000000");
	EXPECT_EQ(name.type, 24);
	ASSERT_TRUE(name.isParticulars);
	EXPECT_EQ(name.particulars.mmsi, 271041815u);
	EXPECT_EQ(*name.particulars.name, "PROGUY");
	EXPECT_FALSE(name.particulars.callSign);

	const AisMessage rest = DecodeAis("H42O55lti4hhhilD3nink000?050");
	ASSERT_TRUE(rest.isParticulars);
	EXPECT_EQ(*rest.particulars.shipType, 60);
	EXPECT_EQ(*rest.particulars.callSign, "TC6163");
	EXPECT_TRUE(rest.particulars.hasDimensions);
	EXPECT_DOUBLE_EQ(rest.particulars.toStern, 15.0);
	EXPECT_DOUBLE_EQ(rest.particulars.toStarboard, 5.0);
}

TEST(ShipNmea, DoesNotReadAMessageItDoesNotKnowOrThatIsCutShort)
{
	EXPECT_EQ(DecodeAis("").type, 0);
	EXPECT_EQ(DecodeAis("13aEOK?P00").type, 0);
	EXPECT_EQ(DecodeAis("13aEOK?P00PD2wVMdLDRhgvL289\x7f").type, 0);
	// Message 4, a base station.
	EXPECT_EQ(DecodeAis("403OviQuMGCqWrRO9>E6fE700@GO").type, 0);
}

TEST(ShipNmea, PutsTheTargetsItHearsOnTheTable)
{
	OwnShip own;
	TargetTable table;
	NmeaReader reader(&own, &table);

	EXPECT_TRUE(reader.Read("!AIVDM,1,1,,A,13aEOK?P00PD2wVMdLDRhgvL289?,0*26", 10.0));
	// The static data come in two sentences.
	EXPECT_TRUE(reader.Read("!AIVDM,2,1,3,B,55P5TL01VIaAL@7WKO@mBplU@<PDhh000000001S;AJ::4A80?4i@E53,0*3E", 11.0));
	EXPECT_EQ(table.Size(), 1u);
	EXPECT_TRUE(reader.Read("!AIVDM,2,2,3,B,1@0000000000000,2*55", 11.0));
	ASSERT_EQ(table.Size(), 2u);

	const AisTarget* first = table.Find(244670316);
	ASSERT_NE(first, nullptr);
	EXPECT_TRUE(first->hasPosition);
	EXPECT_DOUBLE_EQ(first->time, 10.0);

	const AisTarget* second = table.Find(369190000);
	ASSERT_NE(second, nullptr);
	EXPECT_EQ(second->name, "MT.MITCHELL");
	EXPECT_EQ(second->callSign, "WDA9674");
	EXPECT_EQ(second->shipType, 99);
	EXPECT_DOUBLE_EQ(second->Length(), 180.0);
	EXPECT_DOUBLE_EQ(second->Beam(), 20.0);
	EXPECT_FALSE(second->hasPosition);

	EXPECT_EQ(reader.Counted().targets, 2);
	EXPECT_FALSE(own.hasPosition);
}

TEST(ShipNmea, GivesUpAMessageWithAPartMissing)
{
	TargetTable table;
	NmeaReader reader(nullptr, &table);
	// The second part without the first, and a second part of another message.
	EXPECT_FALSE(reader.Read("!AIVDM,2,2,3,B,1@0000000000000,2*55", 1.0));
	EXPECT_TRUE(reader.Read("!AIVDM,2,1,3,B,55P5TL01VIaAL@7WKO@mBplU@<PDhh000000001S;AJ::4A80?4i@E53,0*3E", 2.0));
	EXPECT_FALSE(reader.Read(NmeaSentence("AIVDM,3,3,3,B,1@0000000000000,2", '!'), 2.0));
	EXPECT_EQ(table.Size(), 0u);
}

TEST(ShipNmea, ReadsOwnShipFromItsOwnTransponder)
{
	OwnShip own;
	TargetTable table;
	NmeaReader reader(&own, &table);
	EXPECT_TRUE(reader.Read(NmeaSentence("AIVDO,1,1,,," + ClassA(440123456, 126.6, 37.4, 12.3, 271.5, 270, 0, 0) + ",0", '!'), 7.0));
	EXPECT_TRUE(own.hasPosition);
	EXPECT_NEAR(own.position.lon, 126.6, 2e-6);
	EXPECT_DOUBLE_EQ(*own.motion.heading, 270.0);
	EXPECT_DOUBLE_EQ(*own.motion.rateOfTurn, 0.0);
	EXPECT_EQ(table.Size(), 0u);
	EXPECT_EQ(reader.Counted().ownShip, 1);
}
