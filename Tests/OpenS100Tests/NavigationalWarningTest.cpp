// Navigational warnings (GISLibrary/NavigationalWarning.h): what an S-124 dataset says of
// itself and the list of the warnings with which of them are in force.
#include <gtest/gtest.h>

#include "TestPaths.h"
#include "FeatureCatalogue.h"
#include "NavigationalWarning.h"
#include "S10XGML.h"

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

namespace
{
	using GISLibrary::NavigationalWarning;
	using GISLibrary::WarningIdentifier;
	using GISLibrary::WarningList;
	using GISLibrary::WarningReferenceCategory;
	using GISLibrary::WarningState;
	using GISLibrary::WarningTime;

	std::time_t at(const char* text)
	{
		const auto time = WarningTime(text);
		EXPECT_TRUE(time.has_value()) << text;
		return time.value_or(0);
	}

	// A warning that cancels AUSCOAST WARNING 142/26, in the shape of the Australian test data.
	const char* const kCancellation = R"(<?xml version="1.0" encoding="UTF-8"?>
<S124:Dataset xmlns:gml="http://www.opengis.net/gml/3.2" xmlns:S100="http://www.iho.int/s100gml/5.0" xmlns:xlink="http://www.w3.org/1999/xlink" xmlns:S124="http://www.iho.int/S124/gml/2.0" gml:id="CANCEL001">
    <S124:members>
        <S124:NavwarnPreamble gml:id="P1">
            <S124:messageSeriesIdentifier>
                <S124:agencyResponsibleForProduction>AU01</S124:agencyResponsibleForProduction>
                <S124:nameOfSeries>AUSCOAST WARNING</S124:nameOfSeries>
                <S124:nationality>AU</S124:nationality>
                <S124:warningNumber>150</S124:warningNumber>
                <S124:warningType>Coastal Navigational Warning</S124:warningType>
                <S124:year>26</S124:year>
            </S124:messageSeriesIdentifier>
            <S124:navwarnTitle>
                <S124:language>eng</S124:language>
                <S124:text>Cancel AUSCOAST WARNING 142/26</S124:text>
            </S124:navwarnTitle>
            <S124:publicationTime>
                <S100:dateTime>2026-04-01T03:00:00Z</S100:dateTime>
            </S124:publicationTime>
            <S124:intService>false</S124:intService>
        </S124:NavwarnPreamble>
        <S124:References gml:id="R1">
            <S124:messageSeriesIdentifier>
                <S124:agencyResponsibleForProduction>AU01</S124:agencyResponsibleForProduction>
                <S124:nameOfSeries>AUSCOAST WARNING</S124:nameOfSeries>
                <S124:nationality>AU</S124:nationality>
                <S124:warningNumber>142</S124:warningNumber>
                <S124:warningType>Coastal Navigational Warning</S124:warningType>
                <S124:year>26</S124:year>
            </S124:messageSeriesIdentifier>
            <S124:noMessageOnHand>false</S124:noMessageOnHand>
            <S124:referenceCategory>Warning Cancellation</S124:referenceCategory>
            <S124:theWarning xlink:href="#P1"/>
        </S124:References>
    </S124:members>
</S124:Dataset>
)";

	class NavigationalWarnings : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			australian = testpaths::tdsRoot() / L"AUS_TDS" / L"AUS_S-124" / L"S-124" / L"124AU01AC14226.gml";
			if (!std::filesystem::exists(australian) || !std::filesystem::exists(testpaths::korS124Gml()))
			{
				GTEST_SKIP() << "reference GML not found: " << australian;
			}
			ASSERT_TRUE(fc.Read((testpaths::repoRoot() / "ProgramData" / "FC" / "S-124_FC.xml").string()));
		}

		std::optional<NavigationalWarning> Read(const std::filesystem::path& path)
		{
			S10XGML gml;
			gml.SetFC(&fc);
			EXPECT_TRUE(gml.Open(path.wstring()));
			return GISLibrary::WarningOf(gml);
		}

		std::filesystem::path Cancellation()
		{
			const auto path = testpaths::tempDir() / L"124AU01AC15026.gml";
			std::ofstream(path, std::ios::binary) << kCancellation;
			return path;
		}

		std::filesystem::path australian;
		FeatureCatalogue fc;
	};
}

TEST(NavigationalWarningTime, ReadsTheDatesAndTimesTheDatasetsWrite)
{
	EXPECT_EQ(WarningTime("1970-01-02"), std::time_t(86400));
	EXPECT_EQ(WarningTime("19700102"), std::time_t(86400));
	EXPECT_EQ(WarningTime("1970-01-01T01:00:00"), std::time_t(3600));
	EXPECT_EQ(WarningTime("1970-01-01T01:00:00Z"), std::time_t(3600));
	EXPECT_EQ(WarningTime("1970-01-01 01:00:30"), std::time_t(3630));
	EXPECT_EQ(WarningTime("1970-01-01", "09:00"), std::time_t(9 * 3600));
	EXPECT_EQ(WarningTime(" 2026-03-19 ", "17:08:00"), WarningTime("2026-03-19T17:08:00"));
	EXPECT_EQ(*WarningTime("2026-03-01") - *WarningTime("2026-02-28"), 86400);
	EXPECT_EQ(*WarningTime("2024-03-01") - *WarningTime("2024-02-28"), 2 * 86400);

	EXPECT_FALSE(WarningTime("").has_value());
	EXPECT_FALSE(WarningTime("soon").has_value());
	EXPECT_FALSE(WarningTime("2026-13-01").has_value());
	EXPECT_FALSE(WarningTime("2026-03-19", "noon").has_value());

	EXPECT_EQ(GISLibrary::WarningTimeText(WarningTime("2026-05-28T08:00:00")), L"2026-05-28 08:00");
	EXPECT_EQ(GISLibrary::WarningTimeText(WarningTime("2024-02-29", "23:59")), L"2024-02-29 23:59");
	EXPECT_EQ(GISLibrary::WarningTimeText(std::nullopt), L"");
}

TEST(NavigationalWarningIdentifier, IsTheNumberAndYearInASeries)
{
	const WarningIdentifier a{ .nameOfSeries = L"NAVAREA XI", .nationality = L"KR", .number = 2, .year = 26 };
	EXPECT_EQ(a.Text(), L"NAVAREA XI 2/26");
	EXPECT_TRUE(a.SameWarning({ .nameOfSeries = L"navarea xi", .nationality = L"", .number = 2, .year = 26 }));
	EXPECT_FALSE(a.SameWarning({ .nameOfSeries = L"NAVAREA XI", .nationality = L"JP", .number = 2, .year = 26 }));
	EXPECT_FALSE(a.SameWarning({ .nameOfSeries = L"NAVAREA XI", .nationality = L"KR", .number = 3, .year = 26 }));
	EXPECT_FALSE(a.SameWarning({ .nameOfSeries = L"NAVAREA XI", .nationality = L"KR", .number = 2, .year = 25 }));
	EXPECT_FALSE(a.SameWarning({ .nameOfSeries = L"NAVAREA X", .nationality = L"KR", .number = 2, .year = 26 }));
}

TEST_F(NavigationalWarnings, ReadsAWarningWhoseValuesAreWrapped)
{
	const auto warning = Read(australian);
	ASSERT_TRUE(warning.has_value());
	EXPECT_EQ(warning->dataset, L"124AU01AC14226.gml");
	EXPECT_EQ(warning->identifier.Text(), L"AUSCOAST WARNING 142/26");
	EXPECT_EQ(warning->identifier.nationality, L"AU");
	EXPECT_EQ(warning->identifier.agency, L"AU01");
	EXPECT_EQ(warning->identifier.warningType, L"Coastal Navigational Warning");
	EXPECT_EQ(warning->typeGeneral, L"Works");
	EXPECT_EQ(warning->generalArea, L"urn:mrn:amsa:navarea-x");
	EXPECT_EQ(warning->parts, 1);
	// <dateStart><S100:date>2026-03-19</S100:date></dateStart> with its time of day; no end.
	EXPECT_EQ(warning->start, WarningTime("2026-03-19T17:08:00"));
	EXPECT_FALSE(warning->end.has_value());
	EXPECT_FALSE(warning->cancellation.has_value());
	// warningInformation/information/text: a complex attribute inside another.
	EXPECT_NE(warning->text.find(L"AUSCOAST WARNING 142/26"), std::wstring::npos);
	EXPECT_TRUE(warning->references.empty());
}

TEST_F(NavigationalWarnings, ReadsTheTitleTheDatesAndTheCancellationDate)
{
	const auto warning = Read(testpaths::korS124Gml());
	ASSERT_TRUE(warning.has_value());
	EXPECT_EQ(warning->identifier.Text(), L"NAVAREA XI 1/26");
	EXPECT_EQ(warning->identifier.nationality, L"KR");
	EXPECT_EQ(warning->title, L"Korea Navigational Warning(No.26-001)");
	EXPECT_EQ(warning->generalArea, L"The east offing of the south");
	EXPECT_EQ(warning->typeGeneral, L"Works");
	EXPECT_EQ(warning->published, WarningTime("2026-05-28T08:00:00"));
	EXPECT_EQ(warning->cancellation, WarningTime("2026-06-06T18:00:00"));
	EXPECT_EQ(warning->start, WarningTime("2026-05-28T09:00:00"));
	EXPECT_EQ(warning->end, WarningTime("2026-06-06T18:00:00"));
}

TEST_F(NavigationalWarnings, ReadsTheWarningsAWarningCancels)
{
	const auto warning = Read(Cancellation());
	ASSERT_TRUE(warning.has_value());
	EXPECT_EQ(warning->identifier.Text(), L"AUSCOAST WARNING 150/26");
	EXPECT_EQ(warning->title, L"Cancel AUSCOAST WARNING 142/26");
	EXPECT_EQ(warning->published, WarningTime("2026-04-01T03:00:00"));
	EXPECT_EQ(warning->parts, 0);
	ASSERT_EQ(warning->references.size(), 1u);
	EXPECT_EQ(warning->references[0].category, WarningReferenceCategory::Cancellation);
	EXPECT_FALSE(warning->references[0].noMessageOnHand);
	const auto cancelled = warning->Cancelled();
	ASSERT_EQ(cancelled.size(), 1u);
	EXPECT_EQ(cancelled[0].Text(), L"AUSCOAST WARNING 142/26");
}

TEST_F(NavigationalWarnings, ADatasetWithoutAPreambleIsNoWarning)
{
	S10XGML empty;
	empty.SetFC(&fc);
	EXPECT_FALSE(GISLibrary::WarningOf(empty).has_value());
}

TEST_F(NavigationalWarnings, AWarningIsCancelledByAnotherInWhicheverOrderTheyCome)
{
	const auto warning = Read(australian);
	const auto cancellation = Read(Cancellation());
	ASSERT_TRUE(warning && cancellation);
	const std::time_t now = at("2026-04-02");

	WarningList list;
	EXPECT_TRUE(list.Add(*warning));
	EXPECT_EQ(WarningList::StateOf(list.Entries()[0], now), WarningState::InForce);
	EXPECT_EQ(list.InForce(now), 1);
	// The same warning again is not listed twice.
	EXPECT_FALSE(list.Add(*warning));
	EXPECT_EQ(list.Entries().size(), 1u);

	EXPECT_TRUE(list.Add(*cancellation));
	ASSERT_EQ(list.Entries().size(), 2u);
	ASSERT_TRUE(list.Entries()[0].cancelledBy.has_value());
	EXPECT_EQ(list.Entries()[0].cancelledBy->Text(), L"AUSCOAST WARNING 150/26");
	EXPECT_EQ(WarningList::StateOf(list.Entries()[0], now), WarningState::Cancelled);
	EXPECT_EQ(WarningList::StateOf(list.Entries()[1], now), WarningState::InForce);
	EXPECT_EQ(list.InForce(now), 1);

	// Without the cancelling warning it holds again.
	EXPECT_TRUE(list.Remove(L"124AU01AC15026.gml"));
	EXPECT_FALSE(list.Remove(L"124AU01AC15026.gml"));
	EXPECT_FALSE(list.Entries()[0].cancelledBy.has_value());

	WarningList reversed;
	EXPECT_TRUE(reversed.Add(*cancellation));
	EXPECT_TRUE(reversed.Add(*warning));
	const auto* found = reversed.Find(warning->identifier);
	ASSERT_NE(found, nullptr);
	EXPECT_TRUE(found->cancelledBy.has_value());

	reversed.Clear();
	EXPECT_TRUE(reversed.Entries().empty());
}

TEST_F(NavigationalWarnings, TheStateFollowsTheDatesOfTheWarning)
{
	const auto warning = Read(testpaths::korS124Gml());
	ASSERT_TRUE(warning.has_value());
	WarningList list;
	ASSERT_TRUE(list.Add(*warning));
	const auto& entry = list.Entries()[0];

	EXPECT_EQ(WarningList::StateOf(entry, at("2026-05-28T08:30:00")), WarningState::NotYetInForce);
	EXPECT_EQ(WarningList::StateOf(entry, at("2026-05-28T09:00:00")), WarningState::InForce);
	EXPECT_EQ(WarningList::StateOf(entry, at("2026-06-06T17:59:00")), WarningState::InForce);
	// Its own cancellation date.
	EXPECT_EQ(WarningList::StateOf(entry, at("2026-06-06T18:00:00")), WarningState::Cancelled);

	// Without a cancellation date it expires after the end of its parts.
	WarningList::Entry ending = entry;
	ending.warning.cancellation.reset();
	EXPECT_EQ(WarningList::StateOf(ending, at("2026-06-06T18:00:00")), WarningState::InForce);
	EXPECT_EQ(WarningList::StateOf(ending, at("2026-06-06T18:00:01")), WarningState::Expired);
	EXPECT_STREQ(GISLibrary::WarningStateName(WarningState::Expired), L"Expired");
}
