#include "stdafx.h"
#include "Chart1.h"

#include "../GeoMetryLibrary/Scaler.h"

#include <algorithm>
#include <cctype>
#include <system_error>

namespace
{
	// The groups of INT1 that Chart 1 has pages for.
	const char* GroupOf(char letter)
	{
		switch (letter)
		{
		case 'A': return "General";
		case 'B': return "Positions, Distances, Directions, Compass";
		case 'C': return "Natural Features";
		case 'D': return "Cultural Features";
		case 'E': return "Landmarks";
		case 'F': return "Ports";
		case 'H': return "Tides, Currents";
		case 'I': return "Depths";
		case 'J': return "Nature of the Seabed";
		case 'K': return "Rocks, Wrecks, Obstructions";
		case 'L': return "Offshore Installations";
		case 'M': return "Tracks, Routes";
		case 'N': return "Areas, Limits";
		case 'P': return "Lights";
		case 'Q': return "Buoys, Beacons";
		case 'R': return "Fog Signals";
		case 'S': return "Radar, Radio, Satellite Navigation Systems";
		case 'T': return "Services";
		case 'U': return "Small Craft Facilities";
		default: return nullptr;
		}
	}
}

namespace GISLibrary
{
	std::string Chart1PageCode(const std::string& datasetName)
	{
		// "101" + producer (4) + "C1" + code (3).
		if (datasetName.size() != 13 || datasetName.compare(0, 3, "101") != 0 || datasetName.compare(8, 2, "C1") != 0)
		{
			return {};
		}
		std::string code = datasetName.substr(10, 3);
		for (char& character : code)
		{
			character = static_cast<char>(std::toupper(static_cast<unsigned char>(character)));
		}
		return code;
	}

	std::string Chart1TitleOf(const std::string& pageCode)
	{
		if (pageCode.empty())
		{
			return {};
		}
		if (pageCode[0] == 'W')
		{
			return "Colour test diagram";
		}
		// The letters are the groups, O fills the code up, a digit numbers the pages of a group.
		std::string letters;
		std::string groups;
		std::string number;
		for (const char character : pageCode)
		{
			if (character >= '0' && character <= '9')
			{
				number = std::string(" (") + character + ")";
				continue;
			}
			const char* group = character == 'O' ? nullptr : GroupOf(character);
			if (character == 'O')
			{
				continue;
			}
			if (!group)
			{
				return pageCode;
			}
			letters += (letters.empty() ? "" : ", ") + std::string(1, character);
			groups += (groups.empty() ? "" : "; ") + std::string(group);
		}
		if (letters.empty())
		{
			return pageCode;
		}
		return letters + "  " + groups + number;
	}

	std::vector<Chart1Page> Chart1PagesIn(const std::filesystem::path& folder)
	{
		std::vector<Chart1Page> pages;
		std::error_code error;
		for (std::filesystem::directory_iterator entry(folder, error), end; !error && entry != end; entry.increment(error))
		{
			if (!entry->is_regular_file(error) || entry->path().extension() != ".000")
			{
				continue;
			}
			const std::string name = entry->path().stem().string();
			const std::string code = Chart1PageCode(name);
			if (code.empty())
			{
				continue;
			}
			Chart1Page page;
			page.path = entry->path();
			page.name = name;
			page.title = Chart1TitleOf(code);
			page.colourTest = code[0] == 'W';
			pages.push_back(std::move(page));
		}
		std::sort(pages.begin(), pages.end(), [](const Chart1Page& a, const Chart1Page& b) {
			if (a.colourTest != b.colourTest)
			{
				return !a.colourTest;
			}
			const std::string codeA = Chart1PageCode(a.name);
			const std::string codeB = Chart1PageCode(b.name);
			return codeA != codeB ? codeA < codeB : a.name < b.name;
		});
		return pages;
	}

	void DrawBlackAdjustSymbol(s100::render::IRenderer& renderer, Scaler& scaler)
	{
		const float perMillimetre = static_cast<float>(GetDotsPerCM() / 10.0);
		const s100::render::PointF centre{ static_cast<float>(scaler.GetScreenWidth()) / 2.0f,
			static_cast<float>(scaler.GetScreenHeight()) / 2.0f };
		renderer.SetTransform({});
		// The symbol is a square of 20 mm; the black around it is what its inner square is told from.
		const float half = 15.0f * perMillimetre;
		s100::render::Path box;
		s100::render::PathFigure outline;
		outline.start = { centre.x - half, centre.y - half };
		outline.lines = { { centre.x + half, centre.y - half }, { centre.x + half, centre.y + half }, { centre.x - half, centre.y + half } };
		outline.closed = true;
		box.figures.push_back(std::move(outline));
		s100::render::Fill black;
		black.color = { 0.0f, 0.0f, 0.0f, 1.0f };
		renderer.FillPath(box, black);
		renderer.DrawSymbol("BLKADJ01", centre, 0.0f, perMillimetre);
	}
}
