#pragma once
// Date-dependent features (S-98 11.7). A feature with a fixedDateRange or a periodicDateRange is
// drawn only while it is in force: the portrayal rules give the periods as the time validity of
// what they draw (S-100 Part 9a: Date and TimeValid), and a view leaves out the instructions
// whose periods do not meet the dates it is looking at.
//
// The dates are today, or the date or the range of dates the mariner selected
// (ENCCommon::VIEWING_DATE_FROM, VIEWING_DATE_TO) to see the chart as it will be when the ship
// is there. While those do not include today the view says so (11.7.2): an indication that
// begins "Display Not Current Time".
//
// A date is held as a number, 20130102 for 2 January 2013. A period of the rules is fixed
// ("20130101") or comes round every year ("--0401", "----0401": the first of April).
#include "IRenderer.h"

#include "../FeatureCatalog/S100_TM_Period.h"

#include <optional>
#include <span>
#include <string>

class Scaler;

namespace GISLibrary
{
	struct ViewingDates
	{
		int from = 0;
		int to = 0;

		friend bool operator==(const ViewingDates&, const ViewingDates&) = default;
	};

	// The date of the clock, in local time.
	[[nodiscard]] int TodayDate();

	// "20130102", "2013-01-02" or "2013.01.02" to 20130102; nothing for what is not a date.
	[[nodiscard]] std::optional<int> ParseViewingDate(const std::string& text);

	// The dates a view looks at: what was selected, today for what was not, the earlier first.
	[[nodiscard]] ViewingDates ViewingDatesOf(int selectedFrom, int selectedTo, int today);
	// Those of the settings and of the clock.
	[[nodiscard]] ViewingDates CurrentViewingDates();

	// Whether something with these periods of validity is in force on any of the dates. No
	// period: always. A period that cannot be read does not hide anything.
	[[nodiscard]] bool ValidWithin(std::span<const S100_TM_Period> periods, const ViewingDates& dates);

	// "02 Jan 2013".
	[[nodiscard]] std::string ViewingDateText(int date);

	// The indication of 11.7.2; empty while the dates include today.
	[[nodiscard]] std::string ViewingDateIndication(const ViewingDates& dates, int today);

	// The indication along the top of the view, in the middle.
	void DrawViewingDateIndication(s100::render::IRenderer& renderer, Scaler& scaler, const std::string& indication);
}
