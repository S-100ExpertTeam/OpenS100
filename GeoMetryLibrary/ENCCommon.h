#pragma once

#include <set>
#include <string>
#include "Enum_ColorTable.h"
#include "Enum_DisplayModeTable.h"

class ENCCommon
{
public:
	static bool	TEXTOUT;

	static bool	FULL_SECTORS;

	// Whether the coverage of every installed dataset is outlined on the chart, at any scale, so
	// that it is seen where the datasets are (SystemDatabaseChart). The outlines are left out
	// while the view shows at least one dataset.
	static bool SHOW_DATASET_COVERAGE;
	// Whether anything is drawn under the charts: the area of no data and the land of the
	// background map (LayerManager::DrawBackground). Off, the charts are on an empty view.
	static bool SHOW_BACKGROUND;
	// The viewing groups switched off. What is in any of them is not drawn (S-100 Part 9,
	// 9-11.1.3), whatever the display mode.
	static std::set<int> HIDDEN_VIEWING_GROUPS;
	// How far either side of a planned route its check looks, in nautical miles: the
	// user-specified distance of S-98 11.9.6, and the cross-track limit of the route's legs.
	static double ROUTE_CHECK_DISTANCE;
	static bool ROUTE_CHECK_UNCERTAINTY;

	// The date, or the first and the last date, the chart is looked at for (S-98 11.7), as
	// 20130102 for 2 January 2013: date-dependent features are shown as they are in force
	// then. 0 is today. Not kept in the settings file: a view starts with today's chart.
	static int VIEWING_DATE_FROM;
	static int VIEWING_DATE_TO;

	// The name of the vessel and its identifier (as an IMO number), in UTF-8: the header of
	// the ECDIS Update Status Report (S-98 Appendix C).
	static std::string VESSEL_NAME;
	static std::string VESSEL_IDENTIFIER;

	// if true then apply scale min 
	static bool APPLY_SCALE_MIN;

	static double SAFETY_CONTOUR;			// unit : meter (optional)
	static double SHALLOW_CONTOUR;			// unit : meter [IMP PS [3]]
	static double DEEP_CONTOUR;				// unit : meter (optional)

	static int DISPLAY_FONT_SIZE;

	static std::string DISPLAY_FONT_NAME;
	static std::wstring getDisplayFontNameW();

	static GeoMetryLibrary::DisplayModeTable DISPLAY_MODE;
	static GeoMetryLibrary::ColorTable m_eColorTable;

	static float DISPLAY_SYMBOL_SCALE;

	// true:  center Point(fluid)
	// false: All AREA center point(fixed)
	static bool AREA_SYMBOL_DYNAMIC_POSITION_MODE;

	static bool Show_INFORM01; //inform01 show / hide

public:
	static bool Save(std::string filePath);
	static bool Save(std::wstring filePath);
	static bool Open(std::string filePath);
	static bool Open(std::wstring filePath);
};
