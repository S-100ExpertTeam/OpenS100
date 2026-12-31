#include "stdafx.h"
#include "Enum_FileFormat.h"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace Portrayal
{
	FileFormat StringToFileFormat(const std::string& value)
	{
		// Catalogues write the format in either case ("LUA", "lua").
		const auto same = [&value](const char* name)
		{
			return value.size() == std::strlen(name) && std::equal(value.begin(), value.end(), name,
				[](unsigned char a, unsigned char b) { return std::toupper(a) == std::toupper(b); });
		};
		int maxindex = (int)FileFormat::LUA + 1;
		for (int i = 0; i < maxindex; i++)
		{
			if (same(FileFormat_String[i]))
			{
				return FileFormat(i);
			}
		}
		return FileFormat::none;
	}

	FileFormat StringToFileFormat(const std::wstring& value)
	{
		auto str = toUtf8(value);
		return StringToFileFormat(str);
	}

	std::string FileFormatToString(FileFormat value)
	{
		int index = (int)value;
		if (index<(int)FileFormat::none ||
			index>(int)FileFormat::LUA)
		{
			return "";
		}
		return FileFormat_String[index];
	}

	std::wstring FileFormatToWString(FileFormat value)
	{
		return toWide(FileFormatToString(value));
	}
}