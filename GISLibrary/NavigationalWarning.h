#pragma once
// Navigational warnings (S-124): what a warning dataset says of itself - its number in its
// series, title, area, when it was published, from when to when it holds, which warnings it
// cancels - and the list of the warnings that are open, with which of them are in force at a
// time. Reading and drawing the dataset is the GML reader's and the portrayal's; this is what
// a list of warnings needs. Names of S-124 edition 2.0.0.
#include <ctime>
#include <optional>
#include <string>
#include <vector>

class S100SpatialObject;

namespace GISLibrary
{
	// messageSeriesIdentifier: a warning is known by its number and year in a series.
	struct WarningIdentifier
	{
		std::wstring nameOfSeries;   // "NAVAREA XI", "AUSCOAST WARNING"
		std::wstring nationality;    // "KR"
		std::wstring agency;         // agencyResponsibleForProduction
		std::wstring warningType;    // "Coastal Navigational Warning"
		int number = 0;
		int year = 0;                // as written, mostly two digits

		// The same number and year in the same series; the nationality has to agree where both
		// give one. Letter case is not looked at.
		[[nodiscard]] bool SameWarning(const WarningIdentifier& other) const;
		// "NAVAREA XI 2/26"
		[[nodiscard]] std::wstring Text() const;
	};

	enum class WarningReferenceCategory { Cancellation, Reference, InForce, Unknown };

	// References: the warnings a warning speaks of, and why.
	struct WarningReference
	{
		WarningReferenceCategory category = WarningReferenceCategory::Unknown;
		bool noMessageOnHand = false;
		std::vector<WarningIdentifier> warnings;
	};

	struct NavigationalWarning
	{
		std::wstring dataset;        // the file name
		WarningIdentifier identifier;
		std::wstring title;          // navwarnTitle, the English one where there are several
		std::wstring generalArea;    // locationName, or the locality identifier
		std::wstring typeGeneral;    // navwarnTypeGeneral
		std::wstring text;           // of the first part that has one
		int parts = 0;
		// Times are UTC, as S-124 gives them.
		std::optional<std::time_t> published;
		std::optional<std::time_t> cancellation;   // cancellationDate: it cancels itself then
		// Over the parts: the earliest start and the latest end. No end when a part has none.
		std::optional<std::time_t> start;
		std::optional<std::time_t> end;
		std::vector<WarningReference> references;

		// The warnings it cancels.
		[[nodiscard]] std::vector<WarningIdentifier> Cancelled() const;
	};

	// What a dataset says of itself; none when it has no warning preamble (not S-124).
	[[nodiscard]] std::optional<NavigationalWarning> WarningOf(S100SpatialObject& dataset);

	// A date or a date and time as S-124 datasets write them: "2026-05-28", "20260528",
	// "2026-05-28T08:00:00", "2026-05-28 08:00:00", with or without "Z"; with a time of day
	// ("09:00", "17:08:00") given apart. None when it is not one of them.
	[[nodiscard]] std::optional<std::time_t> WarningTime(const std::string& date, const std::string& timeOfDay = {});
	// "2026-05-28 08:00" (UTC); empty for none.
	[[nodiscard]] std::wstring WarningTimeText(const std::optional<std::time_t>& time);

	enum class WarningState { InForce, NotYetInForce, Expired, Cancelled };
	[[nodiscard]] const wchar_t* WarningStateName(WarningState state);

	// The warnings that are open. A warning is cancelled by another that names it as cancelled,
	// in whichever order the two come, or by its own cancellation date.
	class WarningList
	{
	public:
		struct Entry
		{
			NavigationalWarning warning;
			std::optional<WarningIdentifier> cancelledBy;
		};

		// False, and nothing added, when a warning of the same number, year and series is listed.
		bool Add(NavigationalWarning warning);
		// The warning of a dataset (by its file name) is taken out; those it cancelled hold again.
		bool Remove(const std::wstring& dataset);
		void Clear();

		[[nodiscard]] const std::vector<Entry>& Entries() const { return entries_; }
		[[nodiscard]] const Entry* Find(const WarningIdentifier& identifier) const;
		[[nodiscard]] static WarningState StateOf(const Entry& entry, std::time_t now);
		// How many are in force at a time.
		[[nodiscard]] int InForce(std::time_t now) const;

	private:
		void cancel();

		std::vector<Entry> entries_;
	};
}
