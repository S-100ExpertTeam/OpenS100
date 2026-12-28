#include "stdafx.h"
#include "ColorPalette.h"

#include "../PortrayalCatalogue/ExternalFile.h"
#include "../PortrayalCatalogue/PortrayalCatalogue.h"
#include "../PortrayalCatalogue/S100_ColorProfile.h"
#include "../PortrayalCatalogue/S100_ColorProfiles.h"
#include "../PortrayalCatalogue/S100_Item.h"
#include "../PortrayalCatalogue/S100_Palette.h"
#include "../PortrayalCatalogue/S100_SRGB.h"

#include <cctype>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>

namespace s100::render
{
	bool ColorPalette::Read(PortrayalCatalogue& catalogue, const std::string& palette)
	{
		colors.clear();

		auto files = catalogue.GetColorProfiles()->GetColorProfilesVector();
		if (!files)
		{
			return false;
		}
		for (auto file : *files)
		{
			const auto path = std::filesystem::path(catalogue.GetRootPathW()) / L"ColorProfiles" / file->GetFileNameW();

			S100_ColorProfile profile;
			if (!profile.ReadFile(path.wstring()))
			{
				continue;
			}
			const auto palettes = profile.Getpalettes();
			const auto found = palettes.find(palette);
			if (found == palettes.end() || !found->second)
			{
				continue;
			}
			for (const auto& [token, item] : found->second->GetItem())
			{
				if (!item || !item->GetSRGB())
				{
					continue;
				}
				auto srgb = item->GetSRGB();
				colors[item->GetTokenW()] = GISLibrary::ColorF{
					static_cast<float>(srgb->GetRed() / 255.0),
					static_cast<float>(srgb->GetGreen() / 255.0),
					static_cast<float>(srgb->GetBlue() / 255.0),
					1.0f };
			}
			return true;
		}
		return ReadStyleSheet(catalogue, palette);
	}

	// A catalogue without a colour profile (the Manual Updates catalogue of S-98) has its
	// colours only in the style sheets of its symbols: Symbols/daySvgStyle.css for Day, with
	// ".fCHCOR {fill:#E38039}" for the token CHCOR.
	bool ColorPalette::ReadStyleSheet(PortrayalCatalogue& catalogue, const std::string& palette)
	{
		std::string name = palette;
		for (char& c : name)
		{
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}
		const auto path = std::filesystem::path(catalogue.GetRootPathW()) / L"Symbols" / (name + "SvgStyle.css");
		std::ifstream file(path, std::ios::binary);
		if (!file)
		{
			return false;
		}
		std::stringstream text;
		text << file.rdbuf();
		const std::string css = text.str();

		static const std::regex rule(R"(\.f([A-Za-z0-9_]+)\s*\{\s*fill\s*:\s*#([0-9A-Fa-f]{6}))");
		for (std::sregex_iterator it(css.begin(), css.end(), rule), end; it != end; ++it)
		{
			const std::string token = (*it)[1];
			const unsigned long rgb = std::stoul((*it)[2], nullptr, 16);
			colors[std::wstring(token.begin(), token.end())] = GISLibrary::ColorF{
				static_cast<float>(((rgb >> 16) & 0xFF) / 255.0),
				static_cast<float>(((rgb >> 8) & 0xFF) / 255.0),
				static_cast<float>((rgb & 0xFF) / 255.0),
				1.0f };
		}
		return !colors.empty();
	}

	GISLibrary::ColorF ColorPalette::Color(const std::wstring& token) const
	{
		const auto found = colors.find(token);
		return found == colors.end() ? GISLibrary::ColorF{} : found->second;
	}
}
