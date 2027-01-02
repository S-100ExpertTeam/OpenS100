#include "stdafx.h"
#include "ENCCommon.h"
#include "GeoCommonFuc.h"

#include "TextCodec.h"
#include "StringTokenizer.h"

#include <filesystem>
#include <fstream>
#include <locale>
#include <unordered_map>
#include <cstdio>

namespace
{
	// Shortest text of a double that reads back the same for settings values ("30", "2.5").
	std::string NumberToString(double value)
	{
		char buffer[32];
		std::snprintf(buffer, sizeof(buffer), "%.15g", value);
		return buffer;
	}
}

bool   ENCCommon::TEXTOUT = true;
bool   ENCCommon::APPLY_SCALE_MIN = true;

double ENCCommon::SAFETY_CONTOUR = 30;	// unit : meter
double ENCCommon::SHALLOW_CONTOUR = 10;
double ENCCommon::DEEP_CONTOUR = 30;

bool ENCCommon::FULL_SECTORS = false;
bool ENCCommon::SHOW_DATASET_COVERAGE = false;
bool ENCCommon::SHOW_BACKGROUND = true;
double ENCCommon::ROUTE_CHECK_DISTANCE = 0.5;	// unit : nautical mile
bool ENCCommon::ROUTE_CHECK_UNCERTAINTY = false;	// the Uncertainty selector of S-98 11.9.10
int ENCCommon::VIEWING_DATE_FROM = 0;	// today
int ENCCommon::VIEWING_DATE_TO = 0;
std::set<int> ENCCommon::HIDDEN_VIEWING_GROUPS;
std::string ENCCommon::VESSEL_NAME;
std::string ENCCommon::VESSEL_IDENTIFIER;

bool ENCCommon::Show_INFORM01 = true;

GeoMetryLibrary::DisplayModeTable ENCCommon::DISPLAY_MODE = GeoMetryLibrary::DisplayModeTable::all;
GeoMetryLibrary::ColorTable ENCCommon::m_eColorTable = GeoMetryLibrary::ColorTable::Day; //thema



std::string ENCCommon::DISPLAY_FONT_NAME = "Malgun Gothic";
int ENCCommon::DISPLAY_FONT_SIZE = 15;

float ENCCommon::DISPLAY_SYMBOL_SCALE = 5;

bool   ENCCommon::AREA_SYMBOL_DYNAMIC_POSITION_MODE = true;

#define OVERGROUP_CON1	(viewGroup >= 10000 && viewGroup <= 19999) || (viewGroup >= 40000 && viewGroup <= 49999)
#define OVERGROUP_CON2	viewGroup == 21010
#define OVERGROUP_CON3	viewGroup >= 21020 && viewGroup <= 21060
#define OVERGROUP_CON4	viewGroup >= 22010 && viewGroup <= 22260
#define OVERGROUP_CON5	viewGroup == 23010
#define OVERGROUP_CON6	viewGroup >= 23020 && viewGroup <= 24010 
#define OVERGROUP_CON7	viewGroup >= 25010 && viewGroup <= 25040  
#define OVERGROUP_CON8	viewGroup >= 26010 && viewGroup <= 26050 
#define OVERGROUP_CON9  viewGroup >= 26210 && viewGroup <= 26270 
#define OVERGROUP_CON10 viewGroup >= 27010 && viewGroup <= 27050 
#define OVERGROUP_CON11	viewGroup == 27070
#define OVERGROUP_CON12 viewGroup == 27080
#define OVERGROUP_CON13 viewGroup >= 27210 && viewGroup <= 27230 
#define OVERGROUP_CON14 viewGroup >= 28010 && viewGroup <= 28020 
#define OVERGROUP_CON15 viewGroup >= 52010 && viewGroup <= 52030
#define OVERGROUP_CON16 viewGroup >= 52210 && viewGroup <= 52240
#define OVERGROUP_CON17	viewGroup == 52410 && viewGroup <= 52440
#define OVERGROUP_CON18 viewGroup == 52460
#define OVERGROUP_CON19 viewGroup >= 53010 && viewGroup <= 53080
#define OVERGROUP_CON20 viewGroup >= 54010 && viewGroup <= 54030
#define OVERGROUP_CON21 viewGroup >= 55010 && viewGroup <= 55020
#define OVERGROUP_CON22 viewGroup >= 56000 && viewGroup <= 56999
#define OVERGROUP_CON23 viewGroup >= 31010 && viewGroup <= 31070
#define OVERGROUP_CON24 viewGroup >= 32010 && viewGroup <= 32460
#define OVERGROUP_CON25 viewGroup == 33010 
#define OVERGROUP_CON26 (viewGroup >= 33020 && viewGroup <= 33060) || viewGroup == 31080
#define OVERGROUP_CON27 viewGroup >= 34010 && viewGroup <= 34070
#define OVERGROUP_CON28 viewGroup >= 38010 && viewGroup <= 38210
#define OVERGROUP_CON29 viewGroup >= 61010 && viewGroup <= 61050
#define OVERGROUP_CON30 viewGroup >= 62010 && viewGroup <= 62020
#define OVERGROUP_CON31 true

bool ENCCommon::Save(std::string filePath)
{
#ifdef _WIN32
	// "Korean" is a Windows locale name; std::locale throws on it elsewhere.
	std::locale::global(std::locale("Korean"));
#endif
	std::ofstream ofs;

	const std::filesystem::path target(s100::text::ToWide(filePath));
	if (target.has_parent_path())
	{
		std::error_code ec;
		std::filesystem::create_directories(target.parent_path(), ec);
	}
	ofs.open(target, std::ios::out | std::ios::trunc | std::ios::binary);

	std::string strTrue = "true";
	std::string strFalse = "false";

	std::string t = "*This is comment which is not effective on settings.\n";
	ofs.write(t.c_str(), t.size());

	t = "APPLY_SCALE_MIN\t";
	ENCCommon::APPLY_SCALE_MIN ? t.append(strTrue) : t.append(strFalse);
	t.append("\n");
	ofs.write(t.c_str(), t.size());

	t = "DEEP_CONTOUR\t";
	t.append(NumberToString(ENCCommon::DEEP_CONTOUR));
	t.append("\n");
	ofs.write(t.c_str(), t.size());

	t = "DISPLAY_MODE\t";
	t.append(std::to_string((int)ENCCommon::DISPLAY_MODE));
	t.append("\n");
	ofs.write(t.c_str(), t.size());

	t = "SAFETY_CONTOUR\t";
	t.append(NumberToString(ENCCommon::SAFETY_CONTOUR));
	t.append("\n");
	ofs.write(t.c_str(), t.size());

	t = "SHALLOW_CONTOUR\t";
	t.append(NumberToString(ENCCommon::SHALLOW_CONTOUR));
	t.append("\n");
	ofs.write(t.c_str(), t.size());

	t = "DISPLAY_FONT_NAME\t";
	t.append(ENCCommon::DISPLAY_FONT_NAME);
	t.append("\n");
	ofs.write(t.c_str(), t.size());

	t = "DISPLAY_FONT_SIZE\t";
	t.append(std::to_string(ENCCommon::DISPLAY_FONT_SIZE));
	t.append("\n");
	ofs.write(t.c_str(), t.size());

	// The pixels of the display in a centimetre (GetDotsPerCM), which the scale is counted with.
	t = "DISPLAY_DOTS_PER_CM\t";
	t.append(std::to_string(GetDotsPerCM()));
	t.append("\n");
	ofs.write(t.c_str(), t.size());

	t = "SHOW_DATASET_COVERAGE\t";
	ENCCommon::SHOW_DATASET_COVERAGE ? t.append(strTrue) : t.append(strFalse);
	t.append("\n");
	ofs.write(t.c_str(), t.size());

	t = "SHOW_BACKGROUND\t";
	ENCCommon::SHOW_BACKGROUND ? t.append(strTrue) : t.append(strFalse);
	t.append("\n");
	ofs.write(t.c_str(), t.size());

	t = "ROUTE_CHECK_DISTANCE\t";
	t.append(NumberToString(ENCCommon::ROUTE_CHECK_DISTANCE));
	t.append("\n");
	ofs.write(t.c_str(), t.size());

	// A name is written as it is, to the end of the line.
	t = "VESSEL_NAME\t" + ENCCommon::VESSEL_NAME + "\n";
	ofs.write(t.c_str(), t.size());

	t = "VESSEL_IDENTIFIER\t" + ENCCommon::VESSEL_IDENTIFIER + "\n";
	ofs.write(t.c_str(), t.size());

	t = "ROUTE_CHECK_UNCERTAINTY\t";
	ENCCommon::ROUTE_CHECK_UNCERTAINTY ? t.append(strTrue) : t.append(strFalse);
	t.append("\n");
	ofs.write(t.c_str(), t.size());

	t = "FULL_SECTORS\t";
	ENCCommon::FULL_SECTORS ? t.append(strTrue) : t.append(strFalse);
	t.append("\n");
	ofs.write(t.c_str(), t.size());

	t = "TEXTOUT\t";
	ENCCommon::TEXTOUT ? t.append(strTrue) : t.append(strFalse);
	t.append("\n");
	ofs.write(t.c_str(), t.size());

	//write Setting 
	t = "m_eColorTable\t";
	t.append(std::to_string((int)ENCCommon::m_eColorTable));
	t.append("\n");
	ofs.write(t.c_str(), t.size());

	//Show infor01
	t = "Show_INFORM01\t";
	ENCCommon::Show_INFORM01? t.append(strTrue) : t.append(strFalse);
	t.append("\n");
	ofs.write(t.c_str(), t.size());

	std::unordered_map<int, bool>::iterator oitor;

	t = "OBJECT_SHOW_SETTING_S101_BEGIN\n";
	ofs.write(t.c_str(), t.size());

	t = "OBJECT_SHOW_SETTING_S101_END\n";
	ofs.write(t.c_str(), t.size());

	ofs.close();

	return true;
}

bool ENCCommon::Save(std::wstring filePath)
{
	return Save(s100::text::ToUtf8(filePath));
}

bool ENCCommon::Open(std::string filePath)
{
	std::ifstream ifs;
	ifs.open(filePath, std::ios::in);

	if (!ifs.is_open())
	{
		//OutputDebugString(_T("Can not load (settings.txt)"));
		return false;
	}

	std::string strTrue = "true";
	std::string strFalse = "false";
	std::string strLine;

	while (getline(ifs, strLine))
	{
		std::string opt = strLine.substr(0, 1);
		if (opt.compare("*") == 0)
			continue;

		s100::StringTokenizer tokenizer(strLine, " \t");
		strLine.clear();

		if (tokenizer.hasMoreTokens())
		{
			std::string token = tokenizer.nextToken();

			if (token.compare("APPLY_SCALE_MIN") == 0)
			{
				if (tokenizer.hasMoreTokens())
				{
					token = tokenizer.nextToken();
					if (token.compare(strTrue) == 0)
					{
						ENCCommon::APPLY_SCALE_MIN = true;
					}
					else if (token.compare(strFalse) == 0)
					{
						ENCCommon::APPLY_SCALE_MIN = false;
					}
				}
			}
			else if (token.compare("DEEP_CONTOUR") == 0)
			{
				if (tokenizer.hasMoreTokens())
				{
					token = tokenizer.nextToken();
					ENCCommon::DEEP_CONTOUR = atof(token.c_str());
				}
			}
			else if (token.compare("DISPLAY_MODE") == 0)
			{
				if (tokenizer.hasMoreTokens())
				{
					token = tokenizer.nextToken();
					ENCCommon::DISPLAY_MODE = static_cast<GeoMetryLibrary::DisplayModeTable>(atoi(token.c_str()));
				}
			}
			else if (token.compare("SAFETY_CONTOUR") == 0)
			{
				if (tokenizer.hasMoreTokens())
				{
					token = tokenizer.nextToken();
					ENCCommon::SAFETY_CONTOUR = atof(token.c_str());
				}
			}
			else if (token.compare("DISPLAY_FONT_NAME") == 0)
			{
				if (tokenizer.hasMoreTokens())
				{
					token = tokenizer.nextToken();
					ENCCommon::DISPLAY_FONT_NAME = token;
				}
			}
			else if (token.compare("DISPLAY_FONT_SIZE") == 0)
			{
				if (tokenizer.hasMoreTokens())
				{
					token = tokenizer.nextToken();
					ENCCommon::DISPLAY_FONT_SIZE = atoi(token.c_str());
				}
			}
			else if (token.compare("DISPLAY_DOTS_PER_CM") == 0)
			{
				if (tokenizer.hasMoreTokens())
				{
					token = tokenizer.nextToken();
					// A value that is not above zero is not taken.
					SetDotsPerCM(atof(token.c_str()));
				}
			}
			else if (token.compare("SHOW_DATASET_COVERAGE") == 0)
			{
				if (tokenizer.hasMoreTokens())
				{
					token = tokenizer.nextToken();
					if (token.compare(strTrue) == 0)
					{
						ENCCommon::SHOW_DATASET_COVERAGE = true;
					}
					else if (token.compare(strFalse) == 0)
					{
						ENCCommon::SHOW_DATASET_COVERAGE = false;
					}
				}
			}
			else if (token.compare("VESSEL_NAME") == 0 || token.compare("VESSEL_IDENTIFIER") == 0)
			{
				// The words of the rest of the line, with one space between them.
				std::string& value = token.compare("VESSEL_NAME") == 0 ? ENCCommon::VESSEL_NAME : ENCCommon::VESSEL_IDENTIFIER;
				value.clear();
				while (tokenizer.hasMoreTokens())
				{
					if (!value.empty())
					{
						value += ' ';
					}
					value += tokenizer.nextToken();
				}
			}
			else if (token.compare("ROUTE_CHECK_DISTANCE") == 0)
			{
				if (tokenizer.hasMoreTokens())
				{
					token = tokenizer.nextToken();
					const double distance = atof(token.c_str());
					if (distance >= 0.01 && distance <= 10.0)
					{
						ENCCommon::ROUTE_CHECK_DISTANCE = distance;
					}
				}
			}
			else if (token.compare("ROUTE_CHECK_UNCERTAINTY") == 0)
			{
				if (tokenizer.hasMoreTokens())
				{
					token = tokenizer.nextToken();
					if (token.compare(strTrue) == 0)
					{
						ENCCommon::ROUTE_CHECK_UNCERTAINTY = true;
					}
					else if (token.compare(strFalse) == 0)
					{
						ENCCommon::ROUTE_CHECK_UNCERTAINTY = false;
					}
				}
			}
			else if (token.compare("SHOW_BACKGROUND") == 0)
			{
				if (tokenizer.hasMoreTokens())
				{
					token = tokenizer.nextToken();
					if (token.compare(strTrue) == 0)
					{
						ENCCommon::SHOW_BACKGROUND = true;
					}
					else if (token.compare(strFalse) == 0)
					{
						ENCCommon::SHOW_BACKGROUND = false;
					}
				}
			}
			else if (token.compare("SHALLOW_CONTOUR") == 0)
			{
				if (tokenizer.hasMoreTokens())
				{
					token = tokenizer.nextToken();
					ENCCommon::SHALLOW_CONTOUR = atof(token.c_str());
				}
			}
			else if (token.compare("FULL_SECTORS") == 0)
			{
				if (tokenizer.hasMoreTokens())
				{
					token = tokenizer.nextToken();
					if (token.compare(strTrue) == 0)
					{
						ENCCommon::FULL_SECTORS = true;
					}
					else if (token.compare(strFalse) == 0)
					{
						ENCCommon::FULL_SECTORS = false;
					}
				}
			}
			else if (token.compare("TEXTOUT") == 0)
			{
				if (tokenizer.hasMoreTokens())
				{
					token = tokenizer.nextToken();
					if (token.compare(strTrue) == 0)
					{
						ENCCommon::TEXTOUT = true;
					}
					else if (token.compare(strFalse) == 0)
					{
						ENCCommon::TEXTOUT = false;
					}
				}
			}
			//Load Day Dusk Night.
			else if (token.compare("m_eColorTable") == 0)
			{
				if (tokenizer.hasMoreTokens())
				{
					token = tokenizer.nextToken();
					ENCCommon::m_eColorTable = static_cast<GeoMetryLibrary::ColorTable>(atoi(token.c_str()));

					if (ENCCommon::m_eColorTable == GeoMetryLibrary::ColorTable::Day)
					{
						ENCCommon::m_eColorTable = GeoMetryLibrary::ColorTable::Day;
					}
					else if (ENCCommon::m_eColorTable == GeoMetryLibrary::ColorTable::Dusk)
					{
						ENCCommon::m_eColorTable = GeoMetryLibrary::ColorTable::Dusk;
					}
					else if (ENCCommon::m_eColorTable == GeoMetryLibrary::ColorTable::Night)
					{
						ENCCommon::m_eColorTable = GeoMetryLibrary::ColorTable::Night;
					}
				}
			}
			else if (token.compare("Show_INFORM01")==0) 
			{
				if (tokenizer.hasMoreTokens())
				{
					token = tokenizer.nextToken();
					if (token.compare(strTrue) == 0)
					{
						ENCCommon::Show_INFORM01 = true;
					}
					else  if (token.compare(strFalse) == 0)
					{
						ENCCommon::Show_INFORM01 = false;
					}
				}
			}
			else if (token.compare("OBJECT_SHOW_SETTING_BEGIN") == 0)
			{
				getline(ifs, strLine);
				while (strLine.compare("OBJECT_SHOW_SETTING_END") != 0)
				{
					int objectCode = 0;
					bool objectValue = 0;

					s100::StringTokenizer objectTokenizer(strLine, " \t");

					if (objectTokenizer.hasMoreTokens())
					{
						token = objectTokenizer.nextToken();

						objectCode = atoi(token.c_str());
						if (objectTokenizer.hasMoreTokens())
						{
							token = objectTokenizer.nextToken();

							int value = atoi(token.c_str());

							value ? objectValue = true : objectValue = false;
						}
					}


					getline(ifs, strLine);
				}
			}
		}
	}
	return true;
}

bool ENCCommon::Open(std::wstring filePath)
{
	return Open(s100::text::ToUtf8(filePath));
}

std::wstring ENCCommon::getDisplayFontNameW()
{
	return s100::text::ToWide(DISPLAY_FONT_NAME);
}