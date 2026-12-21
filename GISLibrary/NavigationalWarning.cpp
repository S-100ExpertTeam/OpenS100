#include "stdafx.h"
#include "NavigationalWarning.h"

#include "GF_ComplexAttributeType.h"
#include "GF_FeatureType.h"
#include "GF_InformationType.h"
#include "GF_ObjectType.h"
#include "S100SpatialObject.h"

#include <pugixml.hpp>

#include <algorithm>
#include <cwchar>
#include <cstdlib>
#include <cwctype>

namespace
{
	using namespace GISLibrary;

	std::wstring wide(const std::string& text)
	{
		return pugi::as_wide(text);
	}

	std::string trimmed(const std::string& text)
	{
		const auto first = text.find_first_not_of(" \t\r\n");
		if (first == std::string::npos)
		{
			return {};
		}
		return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
	}

	bool sameText(const std::wstring& a, const std::wstring& b)
	{
		return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(),
			[](wchar_t x, wchar_t y) { return std::towlower(x) == std::towlower(y); });
	}

	bool contains(const std::wstring& text, const wchar_t* part)
	{
		std::wstring lower = text;
		std::transform(lower.begin(), lower.end(), lower.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
		return lower.find(part) != std::wstring::npos;
	}

	// The first value of a simple attribute of a complex one; empty when it has none.
	std::string valueOf(GF::ComplexAttributeType& attribute, const char* code)
	{
		const auto values = attribute.getAttributeValues(code);
		return values.empty() ? std::string() : trimmed(values.front());
	}

	std::string valueOf(GF::ObjectType& object, const char* code)
	{
		for (auto attribute : object.attributes)
		{
			if (attribute->IsSimple() && attribute->GetCode() == code)
			{
				return trimmed(attribute->GetValue());
			}
		}
		return {};
	}

	// A text given in several languages (complex attributes with "language" and "text"): the
	// English one, else the first.
	template <typename Owner>
	std::wstring textOf(Owner& owner, const char* code)
	{
		std::wstring first;
		for (int i = 0;; i++)
		{
			auto found = owner.getComplexAttribute(code, i);
			if (!found)
			{
				break;
			}
			const std::wstring text = wide(valueOf(**found, "text"));
			if (text.empty())
			{
				continue;
			}
			const std::wstring language = wide(valueOf(**found, "language"));
			if (sameText(language, L"eng") || sameText(language, L"en"))
			{
				return text;
			}
			if (first.empty())
			{
				first = text;
			}
		}
		return first;
	}

	WarningIdentifier identifierOf(GF::ComplexAttributeType& series)
	{
		WarningIdentifier identifier;
		identifier.nameOfSeries = wide(valueOf(series, "nameOfSeries"));
		identifier.nationality = wide(valueOf(series, "nationality"));
		identifier.agency = wide(valueOf(series, "agencyResponsibleForProduction"));
		identifier.warningType = wide(valueOf(series, "warningType"));
		identifier.number = std::atoi(valueOf(series, "warningNumber").c_str());
		identifier.year = std::atoi(valueOf(series, "year").c_str());
		return identifier;
	}

	// referenceCategory, by its label or its code in the feature catalogue.
	WarningReferenceCategory categoryOf(const std::string& value)
	{
		const std::wstring text = wide(value);
		if (contains(text, L"cancel") || text == L"1")
		{
			return WarningReferenceCategory::Cancellation;
		}
		if (contains(text, L"force") || text == L"3")
		{
			return WarningReferenceCategory::InForce;
		}
		if (contains(text, L"reference") || text == L"2")
		{
			return WarningReferenceCategory::Reference;
		}
		return WarningReferenceCategory::Unknown;
	}

	bool isTrue(const std::string& value)
	{
		return value == "true" || value == "1";
	}

	// Days since 1970-01-01 of a date of the Gregorian calendar.
	long long daysFromCivil(int year, int month, int day)
	{
		year -= month <= 2 ? 1 : 0;
		const long long era = (year >= 0 ? year : year - 399) / 400;
		const long long yearOfEra = year - era * 400;
		const long long dayOfYear = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
		const long long dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
		return era * 146097 + dayOfEra - 719468;
	}

	// The number written by the digits of a part of a text; false when one of them is no digit.
	bool number(const std::string& text, std::size_t from, std::size_t count, int& value)
	{
		if (from + count > text.size())
		{
			return false;
		}
		value = 0;
		for (std::size_t i = from; i < from + count; i++)
		{
			if (text[i] < '0' || text[i] > '9')
			{
				return false;
			}
			value = value * 10 + (text[i] - '0');
		}
		return true;
	}

	// "hh:mm" or "hh:mm:ss", with or without "Z" after it.
	bool timeOfDay(const std::string& text, int& seconds)
	{
		int hour = 0;
		int minute = 0;
		int second = 0;
		if (!number(text, 0, 2, hour) || text.size() < 5 || text[2] != ':' || !number(text, 3, 2, minute))
		{
			return false;
		}
		if (text.size() >= 8 && text[5] == ':' && !number(text, 6, 2, second))
		{
			return false;
		}
		if (hour > 24 || minute > 59 || second > 60)
		{
			return false;
		}
		seconds = hour * 3600 + minute * 60 + second;
		return true;
	}
}

namespace GISLibrary
{
	bool WarningIdentifier::SameWarning(const WarningIdentifier& other) const
	{
		if (number != other.number || year != other.year || !sameText(nameOfSeries, other.nameOfSeries))
		{
			return false;
		}
		return nationality.empty() || other.nationality.empty() || sameText(nationality, other.nationality);
	}

	std::wstring WarningIdentifier::Text() const
	{
		wchar_t year2[8] = {};
		std::swprintf(year2, 8, L"%02d", year);
		return nameOfSeries + (nameOfSeries.empty() ? L"" : L" ") + std::to_wstring(number) + L"/" + year2;
	}

	std::vector<WarningIdentifier> NavigationalWarning::Cancelled() const
	{
		std::vector<WarningIdentifier> cancelled;
		for (const WarningReference& reference : references)
		{
			if (reference.category == WarningReferenceCategory::Cancellation)
			{
				cancelled.insert(cancelled.end(), reference.warnings.begin(), reference.warnings.end());
			}
		}
		return cancelled;
	}

	std::optional<std::time_t> WarningTime(const std::string& date, const std::string& timeOfDayText)
	{
		const std::string text = trimmed(date);
		int year = 0;
		int month = 0;
		int day = 0;
		std::size_t used = 0;
		if (text.size() >= 10 && text[4] == '-' && text[7] == '-' && number(text, 0, 4, year) && number(text, 5, 2, month) && number(text, 8, 2, day))
		{
			used = 10;
		}
		else if (number(text, 0, 4, year) && number(text, 4, 2, month) && number(text, 6, 2, day))
		{
			used = 8;
		}
		else
		{
			return std::nullopt;
		}
		if (month < 1 || month > 12 || day < 1 || day > 31)
		{
			return std::nullopt;
		}

		int seconds = 0;
		const std::string rest = trimmed(text.substr(used));
		if (!rest.empty())
		{
			// "T08:00:00", " 08:00:00", "T080000" is not written by the datasets seen.
			if (!timeOfDay(rest[0] == 'T' ? rest.substr(1) : rest, seconds))
			{
				return std::nullopt;
			}
		}
		else if (!trimmed(timeOfDayText).empty() && !timeOfDay(trimmed(timeOfDayText), seconds))
		{
			return std::nullopt;
		}
		return static_cast<std::time_t>(daysFromCivil(year, month, day) * 86400 + seconds);
	}

	std::wstring WarningTimeText(const std::optional<std::time_t>& time)
	{
		if (!time)
		{
			return {};
		}
		long long days = static_cast<long long>(*time) / 86400;
		long long seconds = static_cast<long long>(*time) % 86400;
		if (seconds < 0)
		{
			seconds += 86400;
			days--;
		}
		// The date of a count of days (the inverse of daysFromCivil).
		days += 719468;
		const long long era = (days >= 0 ? days : days - 146096) / 146097;
		const long long dayOfEra = days - era * 146097;
		const long long yearOfEra = (dayOfEra - dayOfEra / 1460 + dayOfEra / 36524 - dayOfEra / 146096) / 365;
		const long long dayOfYear = dayOfEra - (365 * yearOfEra + yearOfEra / 4 - yearOfEra / 100);
		const long long monthIndex = (5 * dayOfYear + 2) / 153;
		const int day = static_cast<int>(dayOfYear - (153 * monthIndex + 2) / 5 + 1);
		const int month = static_cast<int>(monthIndex < 10 ? monthIndex + 3 : monthIndex - 9);
		const int year = static_cast<int>(yearOfEra + era * 400 + (month <= 2 ? 1 : 0));

		wchar_t text[32] = {};
		std::swprintf(text, 32, L"%04d-%02d-%02d %02d:%02d", year, month, day, static_cast<int>(seconds / 3600), static_cast<int>(seconds % 3600 / 60));
		return text;
	}

	std::optional<NavigationalWarning> WarningOf(S100SpatialObject& dataset)
	{
		GF::InformationType* preamble = nullptr;
		std::vector<GF::InformationType*> references;
		const int informationCount = dataset.GetInformationCount();
		for (int i = 0; i < informationCount; i++)
		{
			auto information = dataset.GetInformationTypeByIndex(i);
			if (!information)
			{
				continue;
			}
			const std::wstring code = dataset.GetInformationTypeCodeByID(information->GetID());
			if (code == L"NavwarnPreamble" && !preamble)
			{
				preamble = information;
			}
			else if (code == L"References")
			{
				references.push_back(information);
			}
		}
		if (!preamble)
		{
			return std::nullopt;
		}

		NavigationalWarning warning;
		warning.dataset = dataset.GetFileName();
		if (auto series = preamble->getComplexAttribute("messageSeriesIdentifier", 0))
		{
			warning.identifier = identifierOf(**series);
		}
		warning.title = textOf(*preamble, "navwarnTitle");
		warning.typeGeneral = wide(valueOf(*preamble, "navwarnTypeGeneral"));
		warning.published = WarningTime(valueOf(*preamble, "publicationTime"));
		warning.cancellation = WarningTime(valueOf(*preamble, "cancellationDate"));
		if (auto area = preamble->getComplexAttribute("generalArea", 0))
		{
			warning.generalArea = textOf(**area, "locationName");
			if (warning.generalArea.empty())
			{
				warning.generalArea = wide(valueOf(**area, "localityIdentifier"));
			}
		}

		for (auto information : references)
		{
			WarningReference reference;
			reference.category = categoryOf(valueOf(*information, "referenceCategory"));
			reference.noMessageOnHand = isTrue(valueOf(*information, "noMessageOnHand"));
			for (int i = 0;; i++)
			{
				auto series = information->getComplexAttribute("messageSeriesIdentifier", i);
				if (!series)
				{
					break;
				}
				reference.warnings.push_back(identifierOf(**series));
			}
			warning.references.push_back(std::move(reference));
		}

		bool openEnded = false;
		const int featureCount = dataset.GetFeatureCount();
		for (int i = 0; i < featureCount; i++)
		{
			auto feature = dataset.GetFeatureTypeByIndex(i);
			if (!feature || dataset.GetFeatureTypeCodeByID(feature->GetID()) != L"NavwarnPart")
			{
				continue;
			}
			warning.parts++;
			if (warning.text.empty())
			{
				if (auto information = feature->getComplexAttribute("warningInformation", 0))
				{
					warning.text = textOf(**information, "information");
				}
			}

			bool ended = false;
			for (int range = 0;; range++)
			{
				auto dates = feature->getComplexAttribute("fixedDateRange", range);
				if (!dates)
				{
					break;
				}
				const auto start = WarningTime(valueOf(**dates, "dateStart"), valueOf(**dates, "timeOfDayStart"));
				if (start && (!warning.start || *start < *warning.start))
				{
					warning.start = start;
				}
				// An end with no time of day holds to the end of its day.
				std::string endOfDay = valueOf(**dates, "timeOfDayEnd");
				if (endOfDay.empty())
				{
					endOfDay = "23:59:59";
				}
				const auto end = WarningTime(valueOf(**dates, "dateEnd"), endOfDay);
				if (end)
				{
					ended = true;
					if (!warning.end || *end > *warning.end)
					{
						warning.end = end;
					}
				}
			}
			openEnded = openEnded || !ended;
		}
		if (openEnded)
		{
			warning.end.reset();
		}
		return warning;
	}

	const wchar_t* WarningStateName(WarningState state)
	{
		switch (state)
		{
		case WarningState::InForce: return L"In force";
		case WarningState::NotYetInForce: return L"Not yet in force";
		case WarningState::Expired: return L"Expired";
		default: return L"Cancelled";
		}
	}

	bool WarningList::Add(NavigationalWarning warning)
	{
		if (Find(warning.identifier))
		{
			return false;
		}
		entries_.push_back({ .warning = std::move(warning), .cancelledBy = std::nullopt });
		cancel();
		return true;
	}

	bool WarningList::Remove(const std::wstring& dataset)
	{
		const auto found = std::find_if(entries_.begin(), entries_.end(), [&](const Entry& entry) { return entry.warning.dataset == dataset; });
		if (found == entries_.end())
		{
			return false;
		}
		entries_.erase(found);
		cancel();
		return true;
	}

	void WarningList::Clear()
	{
		entries_.clear();
	}

	const WarningList::Entry* WarningList::Find(const WarningIdentifier& identifier) const
	{
		const auto found = std::find_if(entries_.begin(), entries_.end(), [&](const Entry& entry) { return entry.warning.identifier.SameWarning(identifier); });
		return found == entries_.end() ? nullptr : &*found;
	}

	// Who cancels whom, taken again from what is listed.
	void WarningList::cancel()
	{
		for (Entry& entry : entries_)
		{
			entry.cancelledBy.reset();
		}
		for (const Entry& canceller : entries_)
		{
			for (const WarningIdentifier& cancelled : canceller.warning.Cancelled())
			{
				for (Entry& entry : entries_)
				{
					if (&entry != &canceller && entry.warning.identifier.SameWarning(cancelled))
					{
						entry.cancelledBy = canceller.warning.identifier;
					}
				}
			}
		}
	}

	WarningState WarningList::StateOf(const Entry& entry, std::time_t now)
	{
		const NavigationalWarning& warning = entry.warning;
		if (entry.cancelledBy || (warning.cancellation && *warning.cancellation <= now))
		{
			return WarningState::Cancelled;
		}
		if (warning.end && *warning.end < now)
		{
			return WarningState::Expired;
		}
		if ((warning.start && *warning.start > now) || (!warning.start && warning.published && *warning.published > now))
		{
			return WarningState::NotYetInForce;
		}
		return WarningState::InForce;
	}

	int WarningList::InForce(std::time_t now) const
	{
		return static_cast<int>(std::count_if(entries_.begin(), entries_.end(), [now](const Entry& entry) { return StateOf(entry, now) == WarningState::InForce; }));
	}
}
