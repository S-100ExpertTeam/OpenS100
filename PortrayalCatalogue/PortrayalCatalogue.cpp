#include "stdafx.h"
#include <set>
#include "PortrayalCatalogue.h"
#include "S100_PointInstruction.h"
#include "S100_LineInstruction.h"
#include "S100_AreaInstruction.h"
#include "S100_TextInstruction.h"
#include "S100_ColorFill.h"
#include "S100_ColorProfiles.h"

#include <cstring>
#include <filesystem>
#include <vector>
#include <string>

namespace
{
	// <catalogue folder>/<folder>/<file name>, with the platform's separator.
	std::wstring ResourcePath(const std::string& rootPath, const wchar_t* folder, const std::wstring& fileName)
	{
		return (std::filesystem::path(toWide(rootPath)) / folder / fileName).wstring();
	}
}

PortrayalCatalogue::PortrayalCatalogue() = default;

PortrayalCatalogue::PortrayalCatalogue(std::unique_ptr<Portrayal::ResourceStore> _resources)
	: resources(std::move(_resources))
{
}

PortrayalCatalogue::~PortrayalCatalogue()
{
	Delete();
}

bool PortrayalCatalogue::Read(std::wstring path) { return Open(path); }
bool PortrayalCatalogue::Read(const std::string& path) { return Open(toWide(path)); }
bool PortrayalCatalogue::Open(const std::string& path) { return Open(toWide(path)); }

bool PortrayalCatalogue::Open(std::wstring path)
{
	if (ReadPortrayalCatalogueByPugiXML(path)) {
		OpenSVG();
		OpenLineStyle();
		OpenAreaFill();
		OpenColorProfile();
		return true;
	}

	return false;
}

void PortrayalCatalogue::Delete()
{
	// A line style is kept under its identifier and under its names: it is freed once.
	std::set<S100_LineStyleBase*> owned;
	for (auto i = s100_lineStyles.begin(); i != s100_lineStyles.end(); i++)
	{
		owned.insert(i->second);
	}
	for (auto* lineStyle : owned)
	{
		delete lineStyle;
	}
	s100_lineStyles.clear();

	resources.reset();

	// What others made from the contents so far is no longer of this catalogue.
	life = std::make_shared<const int>(0);
}

std::weak_ptr<const void> PortrayalCatalogue::Lifetime() const
{
	return life;
}

bool PortrayalCatalogue::ReadPortrayalCatalogueByPugiXML(std::wstring& path)
{
	if (!path.empty())
	{
		auto itor = path.find_last_of(L"\\/");
		rootPath = toUtf8(path.substr(0, ++itor));
		catalogPath = toUtf8(path);

		pugi::xml_document doc;
		pugi::xml_parse_result result = doc.load_file(path.c_str());

		if (pugi::status_ok != result.status) {
			return false;
		}

		pugi::xml_node displayList = doc.first_child();

		auto productId = displayList.attribute("productId");
		if (productId)
		{
			product = productId.value();
		}

		auto versionId = displayList.attribute("version");
		if (versionId)
		{
			version.setSource(versionId.value());
		}

		GetContents(displayList);
	}
	else
	{
		return false;
	}

	GetLineStylesByPugiXml();

	return true;
}

void PortrayalCatalogue::GetContents(pugi::xml_node& node)
{
	if (!node)
	{
		return;
	}

	for (pugi::xml_node instruction = node.first_child(); instruction; instruction = instruction.next_sibling())
	{
		const pugi::char_t* instructionName = instruction.name();

		if (!strcmp(instructionName, "pixmaps"))
		{
		}
		else if (!strcmp(instructionName, "colorProfiles"))
		{
			colorProfiles.GetContents(instruction);
		}
		else if (!strcmp(instructionName, "symbols"))
		{
			symbols.GetContents(instruction);
		}
		else if (!strcmp(instructionName, "styleSheets"))
		{
		}
		else if (!strcmp(instructionName, "lineStyles"))
		{
			lineStyles.GetContents(instruction);
		}
		else if (!strcmp(instructionName, "areaFills"))
		{
			areaFills.GetContents(instruction);
		}
		else if (!strcmp(instructionName, "fonts"))
		{
		}
		else if (!strcmp(instructionName, "viewingGroups"))
		{
			viewingGroups.GetContents(instruction);
		}
		else if (!strcmp(instructionName, "foundationMode"))
		{
			foundationMode.GetContents(instruction, &viewingGroups);
		}
		else if (!strcmp(instructionName, "viewingGroupLayers"))
		{
			viewingGroupLayers.GetContents(instruction);
		}
		else if (!strcmp(instructionName, "displayModes"))
		{
			displayModes.GetContents(instruction);
		}
		else if (!strcmp(instructionName, "displayPlanes"))
		{
			displayPlanes.GetContents(instruction);
		}
		else if (!strcmp(instructionName, "context"))
		{
			context.GetContents(instruction);
		}
		else if (!strcmp(instructionName, "rules"))
		{
			rules.GetContents(instruction);
		}
	}
}

void PortrayalCatalogue::SetRootPath(const std::string& value)  { rootPath = value; }
void PortrayalCatalogue::SetRootPath(const std::wstring& value) { rootPath = toUtf8(value); }
void PortrayalCatalogue::SetProduct(const std::string& value)   { product = value; }
void PortrayalCatalogue::SetProduct(const std::wstring& value)  { product = toUtf8(value); }
void PortrayalCatalogue::SetVersion(const std::string& value)   { version.setSource(value); }
void PortrayalCatalogue::SetVersion(const std::wstring& value)  { version.setSource(toUtf8(value)); }

void PortrayalCatalogue::SetRules(S100_Rules* value)                         { rules = *value; }
void PortrayalCatalogue::SetFoundationMode(FoundationMode* value)             { foundationMode = *value; }
void PortrayalCatalogue::SetViewingGroupLayers(ViewingGroupLayers* value)     { viewingGroupLayers = *value; }
void PortrayalCatalogue::SetVewingGroups(ViewingGroups* value)                { viewingGroups = *value; }
void PortrayalCatalogue::SetDisplaModes(DisplayModes* value)                  { displayModes = *value; }
void PortrayalCatalogue::SetDisplayPlanes(DisplayPlanes* value)               { displayPlanes = *value; }
void PortrayalCatalogue::SetContext(Context* value)                           { context = *value; }
void PortrayalCatalogue::SetColorProfiles(S100_ColorProfiles* value)          { colorProfiles = *value; }
void PortrayalCatalogue::SetAreaFills(S100_AreaFills* value)                  { areaFills = *value; }

void PortrayalCatalogue::SetLineStyles(const std::string& key, S100_LineStyleBase* value)  { s100_lineStyles.insert({ key, value }); }
void PortrayalCatalogue::SetLineStyles(const std::wstring& key, S100_LineStyleBase* value) { s100_lineStyles.insert({ toUtf8(key), value }); }

void PortrayalCatalogue::SetCurrentPaletteName(const std::string& paletteName)
{
	currentPalette = paletteName;
	if (resources)
	{
		resources->ChangePalette(toWide(paletteName));
	}
}

void PortrayalCatalogue::SetCurrentPaletteName(const std::wstring& paletteName)
{
	SetCurrentPaletteName(toUtf8(paletteName));
}


std::string  PortrayalCatalogue::GetRootPath()  { return rootPath; }
std::wstring PortrayalCatalogue::GetRootPathW() { return toWide(rootPath); }
std::string  PortrayalCatalogue::GetProduct()   { return product; }
std::wstring PortrayalCatalogue::GetProductW()  { return toWide(product); }
std::string  PortrayalCatalogue::getProduct() const { return product; }
std::string  PortrayalCatalogue::GetVersion()   { return version.getSource(); }
std::wstring PortrayalCatalogue::GetVersionW()  { return toWide(version.getSource()); }
Version      PortrayalCatalogue::getVersion() const { return version; }

S100_Rules*         PortrayalCatalogue::GetRules()             { return &rules; }
ViewingGroups*      PortrayalCatalogue::GetViewingGroups()     { return &viewingGroups; }
FoundationMode*     PortrayalCatalogue::GetFoundationMode()    { return &foundationMode; }
ViewingGroupLayers* PortrayalCatalogue::GetViewingGroupLayers(){ return &viewingGroupLayers; }
DisplayModes*       PortrayalCatalogue::GetDisplaModes()       { return &displayModes; }
DisplayPlanes*      PortrayalCatalogue::GetDisplayPlanes()     { return &displayPlanes; }
Context*            PortrayalCatalogue::GetContext()           { return &context; }
S100_ColorProfiles* PortrayalCatalogue::GetColorProfiles()     { return &colorProfiles; }
S100_AreaFills*     PortrayalCatalogue::GetAreaFills()         { return &areaFills; }
S100_Symbols*       PortrayalCatalogue::GetSymbols()           { return &symbols; }

S100_LineStyleBase* PortrayalCatalogue::GetLineStyles(const std::string& key)  { return s100_lineStyles[key]; }
S100_LineStyleBase* PortrayalCatalogue::GetLineStyles(const std::wstring& key) { return s100_lineStyles[toUtf8(key)]; }

std::unordered_map<std::string, S100_LineStyleBase*> PortrayalCatalogue::GetLineStyles() { return s100_lineStyles; }
std::vector<S100_LineStyleBase*>* PortrayalCatalogue::GetLineStylesVector() { return &s100_lineStyle_vec; }
S100_LineStyles* PortrayalCatalogue::GetTreeLineStyles() { return &lineStyles; }

S100_RuleFile* PortrayalCatalogue::GetMainRules(const std::string& key)  { return mainRules[key]; }
S100_RuleFile* PortrayalCatalogue::GetMainRules(const std::wstring& key) { return mainRules[toUtf8(key)]; }
std::unordered_map<std::string, S100_RuleFile*> PortrayalCatalogue::GetMainRules() { return mainRules; }

void PortrayalCatalogue::GetLineStylesByPugiXml()
{
	auto lineStyleFiles = lineStyles.GetLineStyleFiles();

	for (auto itor = lineStyleFiles.begin(); itor != lineStyleFiles.end(); itor++)
	{
		ExternalFile* lineStyleFile = itor->second;
		std::wstring path = ResourcePath(rootPath, L"LineStyles", lineStyleFile->GetFileNameW());

		if (!path.empty())
		{
			pugi::xml_document doc;
			pugi::xml_parse_result result = doc.load_file(path.c_str());

			if (!result)
			{
				continue;
			}

			for (pugi::xml_node instruction = doc.first_child(); instruction; instruction = instruction.next_sibling())
			{
				std::string instructionName = instruction.name();

				if (instructionName.find("lineStyle") != std::string::npos)
				{
					S100_LineStyle* lineStyle = new S100_LineStyle();
					lineStyle->GetContents(instruction);

					std::vector<S100_Description*>* vecDescription = lineStyleFile->GetDescription();
					for (int i = 0; i < (int)vecDescription->size(); i++)
						s100_lineStyles[vecDescription->at(i)->Getname()] = lineStyle;
					// The rules name a line style by its identifier in the catalogue (S-128:
					// "ElePrd01" for the style whose name is "ElectronicProduct01").
					if (!lineStyleFile->GetId().empty())
						s100_lineStyles.try_emplace(lineStyleFile->GetId(), lineStyle);
				}
				else if (instructionName.find("compositeLineStyle") != std::string::npos)
				{
					S100_CompositeLineStyle* cls = new S100_CompositeLineStyle();
					cls->GetContents(instruction);

					std::vector<S100_Description*>* vecDescription = lineStyleFile->GetDescription();
					for (int i = 0; i < (int)vecDescription->size(); i++)
						s100_lineStyles[vecDescription->at(i)->Getname()] = cls;
					if (!lineStyleFile->GetId().empty())
						s100_lineStyles.try_emplace(lineStyleFile->GetId(), cls);
				}
			}
		}
	}
}

std::string  PortrayalCatalogue::GetMainRuleFilePath()
{
	auto itor = mainRules.begin();
	if (itor == mainRules.end())
		return "";
	return toUtf8(ResourcePath(rootPath, L"Rules", toWide(itor->first)));
}

std::wstring PortrayalCatalogue::GetMainRuleFilePathW()
{
	return toWide(GetMainRuleFilePath());
}

S100_RuleFile* PortrayalCatalogue::GetMainRuleFile()
{
	auto ruleFiles = rules.GetRuleFiles();
	for (auto itor = ruleFiles.begin(); itor != ruleFiles.end(); itor++)
	{
		S100_RuleFile* rf = itor->second;
		if (true == rf->IsTopLevelTemplate())
		{
			return rf;
		}
	}

	return nullptr;
}

std::string  PortrayalCatalogue::GetCurrentPaletteName()  { return currentPalette; }
std::wstring PortrayalCatalogue::GetCurrentPaletteNameW() { return toWide(currentPalette); }

Portrayal::ResourceStore* PortrayalCatalogue::GetResources() { return resources.get(); }

bool PortrayalCatalogue::OpenSVG()
{
	if (!resources)
	{
		return true;
	}

	auto symbol = symbols.GetSymbolsVector();
	for (auto i = symbol->begin(); i != symbol->end(); i++)
	{
		auto result = resources->AddSymbol(ResourcePath(rootPath, L"Symbols", (*i)->GetFileNameW()));
		if (result == false)
		{
			return false;
		}
	}

	return true;
}

bool PortrayalCatalogue::HasSymbol(std::wstring fileName)
{
	return resources && resources->HasSymbol(fileName);
}

bool PortrayalCatalogue::OpenLineStyle()
{
	if (!resources)
	{
		return true;
	}

	auto line = lineStyles.GetLineStyleFilesVector();
	for (auto i = line->begin(); i != line->end(); i++)
	{
		auto result = resources->AddLineStyle(ResourcePath(rootPath, L"LineStyles", (*i)->GetFileNameW()));
		if (result == false)
		{
			return false;
		}
	}

	return true;
}

bool PortrayalCatalogue::OpenAreaFill()
{
	if (!resources)
	{
		return true;
	}

	auto area = areaFills.GetAreaFillFilesVecter();
	for (auto i = area->begin(); i != area->end(); i++)
	{
		auto result = resources->AddAreaFill(ResourcePath(rootPath, L"AreaFills", (*i)->GetFileNameW()));
		if (result == false)
		{
			return false;
		}
	}

	return true;
}

bool PortrayalCatalogue::OpenColorProfile()
{
	if (!resources)
	{
		return true;
	}

	auto colorProfile = colorProfiles.GetColorProfilesVector();
	for (auto i = colorProfile->begin(); i != colorProfile->end(); i++)
	{
		auto result = resources->AddColorProfile((*i)->GetIdW(), ResourcePath(rootPath, L"ColorProfiles", (*i)->GetFileNameW()));
		if (result == false)
		{
			return false;
		}
	}

	return true;
}

Portrayal::FileFormat PortrayalCatalogue::GetRuleFileFormat()
{
	auto topLevelTemplate = GetMainRuleFile();
	if (topLevelTemplate)
	{
		return topLevelTemplate->GetFileFormat();
	}

	return Portrayal::FileFormat::none;
}

std::string PortrayalCatalogue::GetCataloguePathAsString()
{
	return catalogPath;
}

void PortrayalCatalogue::ChangePalette(const std::string& paletteName)
{
	SetCurrentPaletteName(paletteName);
}
