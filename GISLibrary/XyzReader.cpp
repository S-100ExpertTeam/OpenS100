#include "stdafx.h"
#include "XyzReader.h"

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <istream>
#include <optional>
#include <string>

namespace
{
	// A number that is the whole of the text.
	std::optional<double> Number(const std::string& text)
	{
		if (text.empty())
		{
			return std::nullopt;
		}
		char* end = nullptr;
		const double value = std::strtod(text.c_str(), &end);
		if (end != text.c_str() + text.size() || !std::isfinite(value))
		{
			return std::nullopt;
		}
		return value;
	}

	struct Coordinate
	{
		double degrees = 0;
		char hemisphere = 0;   // 'N', 'S', 'E', 'W', or 0 when the text does not say
	};

	// Degrees, or degrees-minutes[-seconds], with or without the letter of the hemisphere.
	std::optional<Coordinate> ReadCoordinate(std::string text)
	{
		Coordinate result;

		auto letter = [](char c) -> char
		{
			const char upper = (char)std::toupper((unsigned char)c);
			return upper == 'N' || upper == 'S' || upper == 'E' || upper == 'W' ? upper : 0;
		};
		if (!text.empty() && letter(text.back()))
		{
			result.hemisphere = letter(text.back());
			text.pop_back();
		}
		else if (!text.empty() && letter(text.front()))
		{
			result.hemisphere = letter(text.front());
			text.erase(0, 1);
		}

		if (auto value = Number(text))
		{
			result.degrees = *value;
		}
		else
		{
			bool negative = false;
			if (!text.empty() && (text.front() == '-' || text.front() == '+'))
			{
				negative = text.front() == '-';
				text.erase(0, 1);
			}

			double parts[3] = { 0, 0, 0 };
			int count = 0;
			size_t begin = 0;
			while (begin <= text.size())
			{
				const size_t end = text.find('-', begin);
				const auto part = Number(text.substr(begin, end == std::string::npos ? std::string::npos : end - begin));
				if (!part || *part < 0 || count == 3)
				{
					return std::nullopt;
				}
				parts[count++] = *part;
				if (end == std::string::npos)
				{
					break;
				}
				begin = end + 1;
			}
			if (count < 2 || parts[1] >= 60 || parts[2] >= 60)
			{
				return std::nullopt;
			}
			result.degrees = parts[0] + parts[1] / 60 + parts[2] / 3600;
			if (negative)
			{
				result.degrees = -result.degrees;
			}
		}

		if (result.hemisphere == 'S' || result.hemisphere == 'W')
		{
			result.degrees = -result.degrees;
		}
		return result;
	}

	std::vector<std::string> Values(const std::string& line)
	{
		std::vector<std::string> values;
		std::string value;
		for (const char c : line)
		{
			if (c == ' ' || c == '\t' || c == ',' || c == ';' || c == '\r')
			{
				if (!value.empty())
				{
					values.push_back(value);
					value.clear();
				}
			}
			else
			{
				value += c;
			}
		}
		if (!value.empty())
		{
			values.push_back(value);
		}
		return values;
	}
}

namespace GISLibrary
{
	XyzResult ReadXyz(std::istream& text, XyzOrder order)
	{
		XyzResult result;
		std::string line;
		bool first = true;
		while (std::getline(text, line))
		{
			if (first)
			{
				first = false;
				if (line.rfind("\xEF\xBB\xBF", 0) == 0)
				{
					line.erase(0, 3);
				}
			}

			const auto values = Values(line);
			if (values.empty() || values[0][0] == '#' || values[0].rfind("//", 0) == 0)
			{
				continue;
			}

			const auto a = values.size() >= 3 ? ReadCoordinate(values[0]) : std::nullopt;
			const auto b = values.size() >= 3 ? ReadCoordinate(values[1]) : std::nullopt;
			const auto depth = values.size() >= 3 ? Number(values[2]) : std::nullopt;
			if (!a || !b || !depth)
			{
				result.skipped++;
				continue;
			}

			auto isLat = [](const Coordinate& c) { return c.hemisphere == 'N' || c.hemisphere == 'S'; };
			auto isLon = [](const Coordinate& c) { return c.hemisphere == 'E' || c.hemisphere == 'W'; };
			bool latFirst = order == XyzOrder::LatLonDepth;
			if (isLat(*a) || isLon(*b))
			{
				latFirst = true;
			}
			if (isLon(*a) || isLat(*b))
			{
				// Two latitudes, or two longitudes, are no position.
				if (isLat(*a) || isLon(*b))
				{
					result.skipped++;
					continue;
				}
				latFirst = false;
			}

			XyzPoint point;
			point.lat = latFirst ? a->degrees : b->degrees;
			point.lon = latFirst ? b->degrees : a->degrees;
			point.depth = *depth;
			if (point.lat < -90 || point.lat > 90 || point.lon < -180 || point.lon > 180)
			{
				result.skipped++;
				continue;
			}
			result.points.push_back(point);
		}
		return result;
	}

	XyzResult ReadXyzFile(const std::filesystem::path& path, XyzOrder order)
	{
		std::ifstream file(path);
		if (!file)
		{
			return {};
		}
		return ReadXyz(file, order);
	}
}
