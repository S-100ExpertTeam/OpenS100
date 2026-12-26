#include "stdafx.h"
#include "ViewingDate.h"

#include "../GeoMetryLibrary/ENCCommon.h"
#include "../GeoMetryLibrary/Scaler.h"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <variant>

namespace
{
	bool IsDate(int year, int month, int day)
	{
		if (year < 1 || month < 1 || month > 12 || day < 1)
		{
			return false;
		}
		static const int days[] = { 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
		if (day > days[month - 1])
		{
			return false;
		}
		const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
		return month != 2 || day < 29 || leap;
	}

	// One end of a period: a whole date, or a month and a day of every year.
	struct End
	{
		bool given = false;
		bool everyYear = false;
		int value = 0;   // yyyymmdd, or mmdd
	};

	// Nothing for an end that is not there; `readable` is cleared for one that is not a date.
	End EndOf(const std::optional<S100_TM_Instant>& instant, bool& readable)
	{
		End end;
		if (!instant)
		{
			return end;
		}
		std::string text;
		if (const auto* string = std::get_if<std::string>(&*instant))
		{
			text = *string;
		}
		else if (const auto* number = std::get_if<int>(&*instant))
		{
			text = std::to_string(*number);
		}
		else
		{
			readable = false;
			return end;
		}
		std::string digits;
		bool dashes = false;
		for (const char character : text)
		{
			if (character >= '0' && character <= '9')
			{
				digits.push_back(character);
			}
			else if (character == '-' && digits.empty())
			{
				dashes = true;
			}
			else if (character != '-' && character != ' ')
			{
				// An end without a limit is written as an infinity.
				return End{};
			}
		}
		if (digits.empty())
		{
			return end;
		}
		if (digits.size() == 8 && !dashes)
		{
			end.given = true;
			end.value = std::stoi(digits);
		}
		else if (digits.size() == 4 && dashes)
		{
			end.given = true;
			end.everyYear = true;
			end.value = std::stoi(digits);
		}
		else
		{
			readable = false;
		}
		return end;
	}

	// Days from one date to another, near enough to tell a year from less.
	int RoughDays(int from, int to)
	{
		const auto count = [](int date) { return (date / 10000) * 372 + ((date / 100) % 100) * 31 + date % 100; };
		return count(to) - count(from);
	}

	// Whether a month and day lies in a stretch of the year, which may run over the new year.
	bool InYear(int value, int from, int to)
	{
		return from <= to ? (from <= value && value <= to) : (value >= from || value <= to);
	}
}

namespace GISLibrary
{
	int TodayDate()
	{
		const std::time_t now = std::time(nullptr);
		std::tm local{};
#ifdef _WIN32
		localtime_s(&local, &now);
#else
		localtime_r(&now, &local);
#endif
		return (local.tm_year + 1900) * 10000 + (local.tm_mon + 1) * 100 + local.tm_mday;
	}

	std::optional<int> ParseViewingDate(const std::string& text)
	{
		std::string digits;
		for (const char character : text)
		{
			if (character >= '0' && character <= '9')
			{
				digits.push_back(character);
			}
			else if (character != '-' && character != '.' && character != '/' && character != ' ')
			{
				return std::nullopt;
			}
		}
		if (digits.size() != 8)
		{
			return std::nullopt;
		}
		const int date = std::stoi(digits);
		if (!IsDate(date / 10000, (date / 100) % 100, date % 100))
		{
			return std::nullopt;
		}
		return date;
	}

	ViewingDates ViewingDatesOf(int selectedFrom, int selectedTo, int today)
	{
		ViewingDates dates;
		// One date selected is that date alone.
		dates.from = selectedFrom > 0 ? selectedFrom : (selectedTo > 0 ? selectedTo : today);
		dates.to = selectedTo > 0 ? selectedTo : (selectedFrom > 0 ? selectedFrom : today);
		if (dates.from > dates.to)
		{
			std::swap(dates.from, dates.to);
		}
		return dates;
	}

	ViewingDates CurrentViewingDates()
	{
		return ViewingDatesOf(ENCCommon::VIEWING_DATE_FROM, ENCCommon::VIEWING_DATE_TO, TodayDate());
	}

	bool ValidWithin(std::span<const S100_TM_Period> periods, const ViewingDates& dates)
	{
		if (periods.empty())
		{
			return true;
		}
		for (const S100_TM_Period& period : periods)
		{
			bool readable = true;
			const End begin = EndOf(period.begin, readable);
			const End end = EndOf(period.end, readable);
			if (!readable)
			{
				return true;
			}
			if (begin.everyYear || end.everyYear)
			{
				if (!begin.everyYear || !end.everyYear)
				{
					return true;   // half of a season: not something to hide a feature for
				}
				if (RoughDays(dates.from, dates.to) >= 366)
				{
					return true;
				}
				const int from = dates.from % 10000;
				const int to = dates.to % 10000;
				if (InYear(begin.value, from, to) || InYear(from, begin.value, end.value))
				{
					return true;
				}
				continue;
			}
			if ((!begin.given || begin.value <= dates.to) && (!end.given || end.value >= dates.from))
			{
				return true;
			}
		}
		return false;
	}

	std::string ViewingDateText(int date)
	{
		static const char* months[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
		const int month = (date / 100) % 100;
		char text[32];
		std::snprintf(text, sizeof(text), "%02d %s %04d", date % 100, month >= 1 && month <= 12 ? months[month - 1] : "???", date / 10000);
		return text;
	}

	std::string ViewingDateIndication(const ViewingDates& dates, int today)
	{
		if (dates.from <= today && today <= dates.to)
		{
			return {};
		}
		if (dates.from == dates.to)
		{
			return "Display Not Current Time - Display is based on date " + ViewingDateText(dates.from);
		}
		return "Display Not Current Time - Display is based on viewing date range from " + ViewingDateText(dates.from)
			+ " to " + ViewingDateText(dates.to);
	}

	void DrawViewingDateIndication(s100::render::IRenderer& renderer, Scaler& scaler, const std::string& indication)
	{
		if (indication.empty())
		{
			return;
		}
		renderer.SetTransform({});
		s100::render::TextFont font;
		font.size = 16.0f;
		const s100::render::SizeF size = renderer.MeasureText(indication, font);
		const float width = size.width + 24.0f;
		const float height = 28.0f;
		const float left = (std::max)(0.0f, (static_cast<float>(scaler.GetScreenWidth()) - width) / 2.0f);
		const float top = 6.0f;

		s100::render::Path box;
		s100::render::PathFigure outline;
		outline.start = { left, top };
		outline.lines = { { left + width, top }, { left + width, top + height }, { left, top + height } };
		outline.closed = true;
		box.figures.push_back(std::move(outline));
		s100::render::Fill paper;
		paper.color = { 1.0f, 0.93f, 0.55f, 0.96f };
		renderer.FillPath(box, paper);
		s100::render::Stroke edge;
		edge.width = 1.5f;
		renderer.StrokePath(box, { 0.55f, 0.35f, 0.0f, 1.0f }, edge);
		renderer.FillText(indication, { left + 12.0f, top + 5.0f }, font, { 0.1f, 0.1f, 0.1f, 1.0f });
	}
}
