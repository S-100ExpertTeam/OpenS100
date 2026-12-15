// Ported from web-ecdis frontend/src/domain/route/RouteExchangeUtils.ts and RouteImport.ts.
#include "RouteFile.h"

#include "RtzReader.h"
#include "RtzWriter.h"
#include "S421Reader.h"
#include "S421Writer.h"

#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <system_error>

namespace s100::route
{
	namespace
	{
		bool isSpace(char c)
		{
			return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v';
		}

		bool isDigit(char c)
		{
			return c >= '0' && c <= '9';
		}

		bool isWordChar(char c)
		{
			return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || isDigit(c) || c == '_';
		}

		char lower(char c)
		{
			return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
		}

		bool startsWithIgnoreCase(std::string_view text, std::string_view prefix)
		{
			if (text.size() < prefix.size())
			{
				return false;
			}
			for (std::size_t i = 0; i < prefix.size(); i++)
			{
				if (lower(text[i]) != lower(prefix[i]))
				{
					return false;
				}
			}
			return true;
		}

		// The value of the `version` attribute in the text between a root element's name and its '>'.
		std::optional<std::string> versionAttribute(std::string_view attributeSource)
		{
			static constexpr std::string_view kName = "version";
			std::size_t from = 0;
			while (true)
			{
				const std::size_t at = attributeSource.find(kName, from);
				if (at == std::string_view::npos)
				{
					return std::nullopt;
				}
				from = at + kName.size();
				if (at > 0 && isWordChar(attributeSource[at - 1]))
				{
					continue;
				}
				std::size_t i = from;
				while (i < attributeSource.size() && isSpace(attributeSource[i]))
				{
					i++;
				}
				if (i >= attributeSource.size() || attributeSource[i] != '=')
				{
					continue;
				}
				i++;
				while (i < attributeSource.size() && isSpace(attributeSource[i]))
				{
					i++;
				}
				if (i >= attributeSource.size() || (attributeSource[i] != '"' && attributeSource[i] != '\''))
				{
					continue;
				}
				const char quote = attributeSource[i];
				const std::size_t end = attributeSource.find(quote, i + 1);
				if (end == std::string_view::npos || end == i + 1)
				{
					continue;
				}
				return std::string(attributeSource.substr(i + 1, end - i - 1));
			}
		}

		// The name of a file, as UTF-8, for a message.
		std::string fileName(const std::filesystem::path& path)
		{
			const auto name = path.filename().u8string();
			return std::string(name.begin(), name.end());
		}

		// Reads `count` digits at `at` as a number and moves past them.
		bool readDigits(std::string_view text, std::size_t& at, std::size_t count, int& value)
		{
			if (at + count > text.size())
			{
				return false;
			}
			int number = 0;
			for (std::size_t i = 0; i < count; i++)
			{
				const char c = text[at + i];
				if (!isDigit(c))
				{
					return false;
				}
				number = number * 10 + (c - '0');
			}
			value = number;
			at += count;
			return true;
		}
	}

	std::string_view StripXmlPrelude(std::string_view xml)
	{
		if (xml.size() >= 3 && xml.substr(0, 3) == "\xEF\xBB\xBF")
		{
			xml.remove_prefix(3);
		}
		while (true)
		{
			while (!xml.empty() && isSpace(xml.front()))
			{
				xml.remove_prefix(1);
			}
			std::string_view terminator;
			if (xml.substr(0, 4) == "<!--")
			{
				terminator = "-->";
			}
			else if (xml.substr(0, 2) == "<?")
			{
				terminator = "?>";
			}
			else if (startsWithIgnoreCase(xml, "<!DOCTYPE"))
			{
				terminator = ">";
			}
			else
			{
				return xml;
			}
			const std::size_t end = xml.find(terminator);
			if (end == std::string_view::npos)
			{
				return {};
			}
			xml.remove_prefix(end + terminator.size());
		}
	}

	RouteFormatResult DetectRouteExchangeFormat(std::string_view xml)
	{
		RouteFormatResult result;
		const std::string_view root = StripXmlPrelude(xml);
		std::size_t nameEnd = 1;
		while (nameEnd < root.size() && (isWordChar(root[nameEnd]) || root[nameEnd] == '.' || root[nameEnd] == '-' || root[nameEnd] == ':'))
		{
			nameEnd++;
		}
		if (root.empty() || root.front() != '<' || nameEnd == 1)
		{
			result.error = "Unsupported route exchange file: XML root element not found.";
			return result;
		}

		const std::string_view qualifiedName = root.substr(1, nameEnd - 1);
		const std::size_t colon = qualifiedName.find(':');
		const std::string_view rootPrefix = colon == std::string_view::npos ? std::string_view{} : qualifiedName.substr(0, colon);
		const std::string_view rootName = exchange::LocalName(qualifiedName);
		const std::size_t close = root.find('>', nameEnd);
		const std::string_view attributeSource = root.substr(nameEnd, close == std::string_view::npos ? std::string_view::npos : close - nameEnd);

		if (rootName == "Dataset")
		{
			// Edition 1 is in the IHO namespace (http://www.iho.int/S421/gml/cs0/1.0) with the S421:
			// prefix; edition 2 has http://www.iec.ch/S421/2.0 as its default namespace.
			const bool isLegacy = exchange::ContainsIgnoreCase(attributeSource, "iho.int/S421/gml")
				|| (rootPrefix == "S421" && !exchange::ContainsIgnoreCase(attributeSource, "iec.ch/S421/"));
			result.format = RouteExchangeFormat{ RouteFileFormat::S421, isLegacy ? "1" : "2" };
			return result;
		}

		if (rootName == "route")
		{
			const auto version = versionAttribute(attributeSource);
			if (version && (*version == "1.0" || *version == "1.2"))
			{
				result.format = RouteExchangeFormat{ RouteFileFormat::Rtz, *version };
				return result;
			}
			result.error = "Unsupported RTZ version. Expected route@version to be 1.0 or 1.2.";
			return result;
		}

		result.error = "Unsupported route exchange root element: " + std::string(rootName) + ".";
		return result;
	}

	std::optional<RouteFileFormat> RouteFileFormatFromExtension(const std::filesystem::path& path)
	{
		const std::string extension = exchange::ToLower(fileName(path.extension()));
		if (extension == ".rtz")
		{
			return RouteFileFormat::Rtz;
		}
		if (extension == ".gml" || extension == ".s421")
		{
			return RouteFileFormat::S421;
		}
		return std::nullopt;
	}

	std::optional<RouteFileFormat> DetectRouteFileFormat(std::string_view xml, const std::filesystem::path& hint)
	{
		if (const auto detected = DetectRouteExchangeFormat(xml))
		{
			return detected.format->format;
		}
		return RouteFileFormatFromExtension(hint);
	}

	RouteReadResult ReadRoutePlan(std::string_view xml)
	{
		const auto detected = DetectRouteExchangeFormat(xml);
		if (!detected)
		{
			RouteReadResult result;
			result.error = detected.error;
			return result;
		}
		return detected.format->format == RouteFileFormat::Rtz ? ReadRtz(xml) : ReadS421(xml);
	}

	RouteReadResult ReadRoutePlanFile(const std::filesystem::path& path)
	{
		RouteReadResult result;
		const auto text = exchange::ReadTextFile(path, result.error);
		if (!text)
		{
			return result;
		}
		if (DetectRouteExchangeFormat(*text))
		{
			return ReadRoutePlan(*text);
		}
		// The content does not say what it is; the reader for what the name says it is tells why.
		const auto hinted = RouteFileFormatFromExtension(path);
		if (!hinted)
		{
			return ReadRoutePlan(*text);
		}
		return *hinted == RouteFileFormat::Rtz ? ReadRtz(*text) : ReadS421(*text);
	}

	std::string WriteRoutePlan(const RoutePlan& plan, RouteFileFormat format)
	{
		return format == RouteFileFormat::Rtz ? WriteRtz(plan) : WriteS421(plan);
	}

	std::string WriteRoutePlanFile(const RoutePlan& plan, const std::filesystem::path& path, std::optional<RouteFileFormat> format)
	{
		if (!format)
		{
			format = RouteFileFormatFromExtension(path);
		}
		if (!format)
		{
			return "Cannot tell the route file format from the name " + fileName(path) + ".";
		}
		return exchange::WriteTextFile(path, WriteRoutePlan(plan, *format));
	}

	namespace exchange
	{
		std::string_view Trim(std::string_view text)
		{
			while (!text.empty() && isSpace(text.front()))
			{
				text.remove_prefix(1);
			}
			while (!text.empty() && isSpace(text.back()))
			{
				text.remove_suffix(1);
			}
			return text;
		}

		std::string_view LocalName(std::string_view name)
		{
			const std::size_t colon = name.rfind(':');
			return colon == std::string_view::npos ? name : name.substr(colon + 1);
		}

		bool ContainsIgnoreCase(std::string_view text, std::string_view part)
		{
			if (part.empty())
			{
				return true;
			}
			for (std::size_t i = 0; i + part.size() <= text.size(); i++)
			{
				if (startsWithIgnoreCase(text.substr(i), part))
				{
					return true;
				}
			}
			return false;
		}

		std::string ToLower(std::string_view text)
		{
			std::string lowered(text);
			for (char& c : lowered)
			{
				c = lower(c);
			}
			return lowered;
		}

		std::optional<double> AsLeadingNumber(std::string_view text)
		{
			text = Trim(text);
			// from_chars takes a minus sign but not a plus sign.
			if (text.size() > 1 && text.front() == '+' && text[1] != '-')
			{
				text.remove_prefix(1);
			}
			double value = 0.0;
			const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
			if (parsed.ec != std::errc{} || !std::isfinite(value))
			{
				return std::nullopt;
			}
			return value;
		}

		std::optional<double> AsNumericValue(std::string_view text)
		{
			text = Trim(text);
			if (text.size() > 1 && text.front() == '+' && text[1] != '-')
			{
				text.remove_prefix(1);
			}
			if (text.empty())
			{
				return std::nullopt;
			}
			double value = 0.0;
			const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
			if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() || !std::isfinite(value))
			{
				return std::nullopt;
			}
			return value;
		}

		std::optional<TimePoint> AsDateValue(std::string_view text)
		{
			using namespace std::chrono;

			text = Trim(text);
			std::size_t at = 0;
			int yearNumber = 0;
			int monthNumber = 0;
			int dayNumber = 0;
			if (!readDigits(text, at, 4, yearNumber) || at >= text.size() || text[at++] != '-'
				|| !readDigits(text, at, 2, monthNumber) || at >= text.size() || text[at++] != '-'
				|| !readDigits(text, at, 2, dayNumber))
			{
				return std::nullopt;
			}
			const year_month_day date{ year{ yearNumber }, month{ static_cast<unsigned>(monthNumber) }, day{ static_cast<unsigned>(dayNumber) } };
			if (!date.ok())
			{
				return std::nullopt;
			}

			int hourNumber = 0;
			int minuteNumber = 0;
			int secondNumber = 0;
			int millisecondNumber = 0;
			int offsetMinutes = 0;
			if (at < text.size())
			{
				if (text[at] != 'T' && text[at] != 't' && text[at] != ' ')
				{
					return std::nullopt;
				}
				at++;
				if (!readDigits(text, at, 2, hourNumber) || at >= text.size() || text[at++] != ':' || !readDigits(text, at, 2, minuteNumber))
				{
					return std::nullopt;
				}
				if (at < text.size() && text[at] == ':')
				{
					at++;
					if (!readDigits(text, at, 2, secondNumber))
					{
						return std::nullopt;
					}
					if (at < text.size() && (text[at] == '.' || text[at] == ','))
					{
						at++;
						int scale = 100;
						std::size_t digits = 0;
						while (at < text.size() && isDigit(text[at]))
						{
							millisecondNumber += (text[at] - '0') * scale;
							scale /= 10;
							digits++;
							at++;
						}
						if (digits == 0)
						{
							return std::nullopt;
						}
					}
				}
				// 24:00:00 is the end of the day; no other hour past 23 is a time.
				const bool endOfDay = hourNumber == 24 && minuteNumber == 0 && secondNumber == 0 && millisecondNumber == 0;
				if ((hourNumber > 23 && !endOfDay) || minuteNumber > 59 || secondNumber > 59)
				{
					return std::nullopt;
				}

				if (at < text.size())
				{
					const char zone = text[at++];
					if (zone == 'Z' || zone == 'z')
					{
						// UTC.
					}
					else if (zone == '+' || zone == '-')
					{
						int offsetHours = 0;
						int offsetRest = 0;
						if (!readDigits(text, at, 2, offsetHours))
						{
							return std::nullopt;
						}
						if (at < text.size())
						{
							if (text[at] == ':')
							{
								at++;
							}
							if (!readDigits(text, at, 2, offsetRest))
							{
								return std::nullopt;
							}
						}
						if (offsetHours > 23 || offsetRest > 59)
						{
							return std::nullopt;
						}
						offsetMinutes = (offsetHours * 60 + offsetRest) * (zone == '-' ? -1 : 1);
					}
					else
					{
						return std::nullopt;
					}
				}
				if (at != text.size())
				{
					return std::nullopt;
				}
			}

			const TimePoint local = TimePoint{ sys_days{ date } } + hours{ hourNumber } + minutes{ minuteNumber } + seconds{ secondNumber } + milliseconds{ millisecondNumber };
			return local - minutes{ offsetMinutes };
		}

		std::string FormatNumber(double value)
		{
			if (std::isnan(value))
			{
				return "NaN";
			}
			if (std::isinf(value))
			{
				return value < 0.0 ? "-INF" : "INF";
			}
			if (value == 0.0)
			{
				return "0";
			}
			// Plain digits wherever JavaScript writes them so; an exponent only for the very large and the very small.
			const double magnitude = std::abs(value);
			const auto format = (magnitude >= 1e21 || magnitude < 1e-6) ? std::chars_format::scientific : std::chars_format::fixed;
			char buffer[96];
			const auto written = std::to_chars(buffer, buffer + sizeof(buffer), value, format);
			if (written.ec != std::errc{})
			{
				return "0";
			}
			return std::string(buffer, written.ptr);
		}

		std::string FormatDateTime(TimePoint time, bool milliseconds)
		{
			using namespace std::chrono;

			const auto dayPoint = floor<days>(time);
			const year_month_day date{ dayPoint };
			const hh_mm_ss<std::chrono::milliseconds> clock{ time - dayPoint };
			char buffer[64];
			int length = std::snprintf(buffer, sizeof(buffer), "%04d-%02u-%02uT%02d:%02d:%02d",
				static_cast<int>(date.year()), static_cast<unsigned>(date.month()), static_cast<unsigned>(date.day()),
				static_cast<int>(clock.hours().count()), static_cast<int>(clock.minutes().count()), static_cast<int>(clock.seconds().count()));
			std::string text(buffer, length > 0 ? static_cast<std::size_t>(length) : 0);
			if (milliseconds)
			{
				length = std::snprintf(buffer, sizeof(buffer), ".%03d", static_cast<int>(clock.subseconds().count()));
				text.append(buffer, length > 0 ? static_cast<std::size_t>(length) : 0);
			}
			text += 'Z';
			return text;
		}

		std::string FormatDate(TimePoint time)
		{
			return FormatDateTime(time).substr(0, 10);
		}

		TimePoint Now()
		{
			return std::chrono::time_point_cast<std::chrono::milliseconds>(std::chrono::system_clock::now());
		}

		double MetersToNm(double meters)
		{
			return meters / s100::geodesy::kMetresPerNauticalMile;
		}

		double NmToMeters(double nauticalMiles)
		{
			return nauticalMiles * s100::geodesy::kMetresPerNauticalMile;
		}

		std::optional<std::string> ReadTextFile(const std::filesystem::path& path, std::string& error)
		{
			std::ifstream file(path, std::ios::binary);
			if (!file)
			{
				error = "Cannot open the route file " + fileName(path) + ".";
				return std::nullopt;
			}
			std::string text{ std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
			if (file.bad())
			{
				error = "Cannot read the route file " + fileName(path) + ".";
				return std::nullopt;
			}
			return text;
		}

		std::string WriteTextFile(const std::filesystem::path& path, std::string_view text)
		{
			std::ofstream file(path, std::ios::binary | std::ios::trunc);
			if (!file)
			{
				return "Cannot open " + fileName(path) + " for writing.";
			}
			file.write(text.data(), static_cast<std::streamsize>(text.size()));
			file.flush();
			if (!file)
			{
				return "Cannot write " + fileName(path) + ".";
			}
			return {};
		}
	}
}
