#include "pch.h"
#include "ConfigrationDlg.h"
#include "OpenS100.h"
#include "OpenS100View.h"
#include "DialogDockLayerManager.h"
#include "DialogDockCurrentSelection.h"

#include "../GeoMetryLibrary/StringTokenizer.h"

#include "../GISLibrary/S100Layer.h"
#include "../GISLibrary/GISLibrary.h"

#include "../PortrayalCatalogue/PortrayalCatalogue.h"

#include "../FeatureCatalog/FeatureCatalogue.h"

#include <fstream>
#include "../GISLibrary/ViewingDate.h"

IMPLEMENT_DYNAMIC(CConfigrationDlg, CDialogEx)

CConfigrationDlg::CConfigrationDlg(CWnd* pParent /*=NULL*/)
	: CDialogEx(CConfigrationDlg::IDD, pParent)
{
	m_config.APPLY_SCALE_MIN = ENCCommon::APPLY_SCALE_MIN;
	m_config.DEEP_CONTOUR = ENCCommon::DEEP_CONTOUR;
	m_config.DISPLAY_MODE = ENCCommon::DISPLAY_MODE;
	m_config.SAFETY_CONTOUR = ENCCommon::SAFETY_CONTOUR;
	m_config.SHALLOW_CONTOUR = ENCCommon::SHALLOW_CONTOUR;
	m_config.FULL_SECTORS = ENCCommon::FULL_SECTORS;
	m_config.TEXTOUT = ENCCommon::TEXTOUT;
	m_config.m_eColorTable = ENCCommon::m_eColorTable;

	m_config.DISPLAY_FONT_NAME = ENCCommon::DISPLAY_FONT_NAME;
	m_config.DISPLAY_FONT_SIZE = ENCCommon::DISPLAY_FONT_SIZE;

	bObjectDisplaySettingChanges = false;
}

CConfigrationDlg::~CConfigrationDlg()
{

}

void CConfigrationDlg::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_CONFIG_TAB, m_tab);
}


BEGIN_MESSAGE_MAP(CConfigrationDlg, CDialogEx)
	ON_NOTIFY(TCN_SELCHANGE, IDC_CONFIG_TAB, &CConfigrationDlg::OnTcnSelchangeConfigTab)
	ON_NOTIFY(TCN_SELCHANGING, IDC_CONFIG_TAB, &CConfigrationDlg::OnTcnSelchangingConfigTab)
	ON_BN_CLICKED(IDOK, &CConfigrationDlg::OnBnClickedOk)
	ON_BN_CLICKED(IDCANCEL, &CConfigrationDlg::OnBnClickedCancel)
	ON_WM_CLOSE()
	ON_BN_CLICKED(IDC_APPLY, &CConfigrationDlg::OnBnClickedApply)
END_MESSAGE_MAP()


// CConfigrationDlg message handlers


BOOL CConfigrationDlg::OnInitDialog()
{
	CDialogEx::OnInitDialog();

	CString strOne = _T("Context Parameter");
	CString strS101 = _T("Features");
	CString strPortrayal = _T("Portrayal");

	m_tab.InsertItem(1, strOne);
	m_tab.InsertItem(2, strS101);
	m_tab.InsertItem(3, strPortrayal);
	m_tab.InsertItem(4, _T("S-102 / S-104 / S-111"));

	CRect r;
	m_tab.GetWindowRect(&r);

	// Main
	mainTab.Create(IDD_DIALOG_CONFIG_1, &m_tab);
	mainTab.ShowWindow(SW_SHOW);
	mainTab.GetWindowRect(&r);
	mainTab.MoveWindow(5, 25, r.Width() - 10, r.Height() - 30);

	// S-101
	s101Tab.Create(IDD_DIALOG_CONFIG_4, &m_tab);
	s101Tab.ShowWindow(SW_HIDE);
	s101Tab.MoveWindow(5, 25, r.Width() - 10, r.Height() - 30);
	s101Tab.m_pParent = this;

	// Portrayal
	portrayalTab.Create(IDD_CDlg_Portrayal, &m_tab);
	portrayalTab.ShowWindow(SW_HIDE);
	portrayalTab.MoveWindow(5, 25, r.Width() - 10, r.Height() - 30);

	// S-102 / S-104: the S-98 Appendix D depth settings
	depthTab.Create(IDD_DIALOG_CONFIG_DEPTH, &m_tab);
	depthTab.ShowWindow(SW_HIDE);
	depthTab.MoveWindow(5, 25, r.Width() - 10, r.Height() - 30);

	m_tab.SetCurSel(0);

	mainTab.m_pParent = this;

	return true;
}


void CConfigrationDlg::OnTcnSelchangeConfigTab(NMHDR *pNMHDR, LRESULT *pResult)
{
	int nTab = m_tab.GetCurSel(); // After the change, the selected tap number

	switch (nTab)
	{
	case 0:
		mainTab.ShowWindow(SW_SHOW);
		break;
	case 1:
		s101Tab.ShowWindow(SW_SHOW);
		break;
	case 2:
		portrayalTab.ShowWindow(SW_SHOW);
		break;
	case 3:
		depthTab.ShowWindow(SW_SHOW);
		break;
	}
	*pResult = 0;
}


void CConfigrationDlg::OnTcnSelchangingConfigTab(NMHDR *pNMHDR, LRESULT *pResult)
{
	int nTab = m_tab.GetCurSel(); // Tab number selected before it changes

	switch (nTab)
	{
	case 0:
		mainTab.ShowWindow(SW_HIDE);
		break;
	case 1:
		s101Tab.ShowWindow(SW_HIDE);
		break;
	case 2:
		portrayalTab.ShowWindow(SW_HIDE);
		break;
	case 3:
		depthTab.ShowWindow(SW_HIDE);
		break;
	}
	*pResult = 0;
}

void CConfigrationDlg::OnBnClickedOk()
{
	OnBnClickedApply();
	CDialogEx::OnOK();
}

void CConfigrationDlg::OnBnClickedCancel()
{
	CDialogEx::OnCancel();
}

void CConfigrationDlg::OnClose()
{
	CDialogEx::OnClose();
}

void CConfigrationDlg::InitControlValues()
{
	mainTab.m_safetyWaterLevel.SetWindowText(_bstr_t(m_config.SAFETY_CONTOUR));
	mainTab.m_veryShallowWaterLevel.SetWindowText(_bstr_t(m_config.SHALLOW_CONTOUR));
	mainTab.m_veryDeepWaterLevel.SetWindowText(_bstr_t(m_config.DEEP_CONTOUR));

	mainTab.m_colorScheme = (int)m_config.m_eColorTable;
	mainTab.m_displayMode = (int)m_config.DISPLAY_MODE;

	std::unordered_map<std::wstring, bool>::iterator fdsitor;

	mainTab.UpdateData(FALSE);
	s101Tab.UpdateData(FALSE);
}

void CConfigrationDlg::OnBnClickedApply()
{
	bool bMapRefresh = false;
	bool bChangeDisplayMode = false;
	bool bRebuildPortrayal = false;

	mainTab.UpdateData();
	s101Tab.UpdateData();

	// The chart projection: every layer is read again in it, so what was picked is gone.
	const int projection = mainTab.m_projection.GetCurSel();
	if (projection >= 0 && static_cast<MapProjection>(projection) != GetMapProjection())
	{
		CWaitCursor wait;
		theApp.pView->ClearPickReport();
		theApp.m_DockablePaneCurrentSelection.pDlg->OnMenuRemoveAll();
		theApp.m_DockablePaneEditWindow.DeleteAllItems();
		theApp.gisLib->SetMapProjection(static_cast<MapProjection>(projection));
		theApp.m_pDockablePaneLayerManager.UpdateList();
		bMapRefresh = true;
	}

	// The pixels of the display in a centimetre: the view stays where it is and its scale is
	// counted again, so what a scale minimum hides changes with it.
	CString pixelsPerCmText;
	mainTab.m_pixelsPerCm.GetWindowText(pixelsPerCmText);
	const double pixelsPerCm = _wtof(pixelsPerCmText);
	if (pixelsPerCm >= 1.0 && pixelsPerCm <= 1000.0)
	{
		if (pixelsPerCm != GetDotsPerCM())
		{
			SetDotsPerCM(pixelsPerCm);
			theApp.gisLib->UpdateScale();
			if (theApp.gisLib2)
			{
				theApp.gisLib2->UpdateScale();
			}
			bMapRefresh = true;
		}
	}
	else
	{
		AfxMessageBox(L"Pixels per cm must be from 1 to 1000 (38 is about 96 dots an inch). It was not changed.");
		pixelsPerCmText.Format(L"%g", GetDotsPerCM());
		mainTab.m_pixelsPerCm.SetWindowText(pixelsPerCmText);
	}

	const bool datasetCoverage = mainTab.checkBoxDatasetCoverage.GetCheck() ? true : false;
	if (ENCCommon::SHOW_DATASET_COVERAGE != datasetCoverage)
	{
		ENCCommon::SHOW_DATASET_COVERAGE = datasetCoverage;
		bMapRefresh = true;
	}

	const bool background = mainTab.checkBoxBackground.GetCheck() ? true : false;
	if (ENCCommon::SHOW_BACKGROUND != background)
	{
		ENCCommon::SHOW_BACKGROUND = background;
		bMapRefresh = true;
	}

	// How far either side of a planned route its check looks: the route on the chart takes it
	// when it is drawn next.
	CString routeCheckDistanceText;
	mainTab.m_routeCheckDistance.GetWindowText(routeCheckDistanceText);
	const double routeCheckDistance = _wtof(routeCheckDistanceText);
	if (routeCheckDistance >= 0.01 && routeCheckDistance <= 10.0)
	{
		if (routeCheckDistance != ENCCommon::ROUTE_CHECK_DISTANCE)
		{
			ENCCommon::ROUTE_CHECK_DISTANCE = routeCheckDistance;
			bMapRefresh = true;
		}
	}
	else
	{
		AfxMessageBox(L"The check distance of a route must be from 0.01 to 10 nautical miles. It was not changed.");
		routeCheckDistanceText.Format(L"%g", ENCCommon::ROUTE_CHECK_DISTANCE);
		mainTab.m_routeCheckDistance.SetWindowText(routeCheckDistanceText);
	}

	const bool routeUncertainty = mainTab.checkBoxRouteUncertainty.GetCheck() ? true : false;
	if (ENCCommon::ROUTE_CHECK_UNCERTAINTY != routeUncertainty)
	{
		ENCCommon::ROUTE_CHECK_UNCERTAINTY = routeUncertainty;
		bMapRefresh = true;
	}

	// The dates the chart is looked at for: empty is today, anything else has to be a date.
	{
		const auto read = [](CEdit& edit, int& date) {
			CString text;
			edit.GetWindowText(text);
			text.Trim();
			if (text.IsEmpty())
			{
				date = 0;
				return true;
			}
			const auto parsed = GISLibrary::ParseViewingDate(std::string(CT2A(text)));
			if (!parsed)
			{
				return false;
			}
			date = *parsed;
			return true;
		};
		int from = 0;
		int to = 0;
		if (read(mainTab.m_viewingDateFrom, from) && read(mainTab.m_viewingDateTo, to))
		{
			if (from != ENCCommon::VIEWING_DATE_FROM || to != ENCCommon::VIEWING_DATE_TO)
			{
				ENCCommon::VIEWING_DATE_FROM = from;
				ENCCommon::VIEWING_DATE_TO = to;
				bMapRefresh = true;
			}
		}
		else
		{
			AfxMessageBox(L"A viewing date is written YYYYMMDD, as 20130102. The viewing dates were not changed.");
		}
	}

	// The vessel of the update status reports.
	{
		const auto read = [](CEdit& edit) {
			CString text;
			edit.GetWindowText(text);
			text.Trim();
			return std::string(CW2A(text, CP_UTF8));
		};
		ENCCommon::VESSEL_NAME = read(mainTab.m_vesselName);
		ENCCommon::VESSEL_IDENTIFIER = read(mainTab.m_vesselIdentifier);
	}

	// S-102 / S-104: the depths are adjusted again and redrawn.
	if (depthTab.Apply())
	{
		bMapRefresh = true;
	}

	CString value;

	m_config.APPLY_SCALE_MIN = mainTab.checkBoxIgnoreScaleMin.GetCheck() ? false : true;
	m_config.FULL_SECTORS = mainTab.checkBoxFullSector.GetCheck() ? true : false;

	mainTab.m_safetyWaterLevel.GetWindowText(value);
	m_config.SAFETY_CONTOUR = _ttoi(value);

	mainTab.m_veryShallowWaterLevel.GetWindowText(value);
	m_config.SHALLOW_CONTOUR = _ttoi(value);

	mainTab.m_veryDeepWaterLevel.GetWindowText(value);
	m_config.DEEP_CONTOUR = _ttof(value);

	// The display font has no field in the dialog: it stays as it was set (the settings file).

	ASSERT(!(mainTab.m_colorScheme < (int)GeoMetryLibrary::ColorTable::Day || mainTab.m_colorScheme >(int)GeoMetryLibrary::ColorTable::Night));

	m_config.m_eColorTable = static_cast<GeoMetryLibrary::ColorTable>(mainTab.m_colorScheme);
	ASSERT(mainTab.m_displayMode == (int)GeoMetryLibrary::DisplayModeTable::base ||
		mainTab.m_displayMode == (int)GeoMetryLibrary::DisplayModeTable::standard ||
		mainTab.m_displayMode == (int)GeoMetryLibrary::DisplayModeTable::all);

	m_config.DISPLAY_MODE = static_cast<GeoMetryLibrary::DisplayModeTable>(mainTab.m_displayMode);

	m_config.Show_INFORM01 = mainTab.showinform01.GetCheck() ? true : false;

	if (ENCCommon::DISPLAY_MODE != m_config.DISPLAY_MODE)
	{
		ENCCommon::DISPLAY_MODE = m_config.DISPLAY_MODE;
		bChangeDisplayMode = true;
		bMapRefresh = true;
	}

	if (ENCCommon::SAFETY_CONTOUR != m_config.SAFETY_CONTOUR)
	{
		ENCCommon::SAFETY_CONTOUR = m_config.SAFETY_CONTOUR;
		theApp.gisLib->S101RebuildPortrayal();
		theApp.pView->MapRefresh();
	}

	if (ENCCommon::SHALLOW_CONTOUR != m_config.SHALLOW_CONTOUR ||
		ENCCommon::DEEP_CONTOUR != m_config.DEEP_CONTOUR)
	{
		ENCCommon::SHALLOW_CONTOUR = m_config.SHALLOW_CONTOUR;
		ENCCommon::DEEP_CONTOUR = m_config.DEEP_CONTOUR;
		bRebuildPortrayal = true;
		bMapRefresh = true;
	}

	if (ENCCommon::m_eColorTable != m_config.m_eColorTable)
	{
		ENCCommon::m_eColorTable = m_config.m_eColorTable;
		bMapRefresh = true;

		auto lm = theApp.gisLib->GetLayerManager();
		if (nullptr != lm)
		{
			if (m_config.m_eColorTable == GeoMetryLibrary::ColorTable::Day)
			{
				lm->ChangeS100ColorPalette(L"Day");
			}
			else if (m_config.m_eColorTable == GeoMetryLibrary::ColorTable::Dusk)
			{
				lm->ChangeS100ColorPalette(L"Dusk");
			}
			else if (m_config.m_eColorTable == GeoMetryLibrary::ColorTable::Night)
			{
				lm->ChangeS100ColorPalette(L"Night");
			}
		}
	}

	if (ENCCommon::APPLY_SCALE_MIN != m_config.APPLY_SCALE_MIN)
	{
		ENCCommon::APPLY_SCALE_MIN = m_config.APPLY_SCALE_MIN;
		bRebuildPortrayal = true;
		bMapRefresh = true;
	}

	if (ENCCommon::FULL_SECTORS != m_config.FULL_SECTORS)
	{
		ENCCommon::FULL_SECTORS = m_config.FULL_SECTORS;
		bRebuildPortrayal = true;
		bMapRefresh = true;
	}

	if (ENCCommon::TEXTOUT != m_config.TEXTOUT)
	{
		ENCCommon::TEXTOUT = m_config.TEXTOUT;
		bMapRefresh = true;
	}

	ENCCommon::DEEP_CONTOUR = m_config.DEEP_CONTOUR;

	std::unordered_map<int, bool>::iterator itor1;
	std::unordered_map<int, bool>::iterator itor2;

	if (ENCCommon::DISPLAY_FONT_NAME.compare(m_config.DISPLAY_FONT_NAME) != 0
		|| ENCCommon::DISPLAY_FONT_SIZE != m_config.DISPLAY_FONT_SIZE)
	{
		ENCCommon::DISPLAY_FONT_NAME = m_config.DISPLAY_FONT_NAME;
		ENCCommon::DISPLAY_FONT_SIZE = m_config.DISPLAY_FONT_SIZE;

		theApp.gisLib->ChangeDisplayFont();
		bMapRefresh = true;
	}

	if (ENCCommon::Show_INFORM01 != m_config.Show_INFORM01)
	{
		ENCCommon::Show_INFORM01 = m_config.Show_INFORM01;
		bMapRefresh = true;
	}

	if (true == bRebuildPortrayal)
	{
		theApp.gisLib->S101RebuildPortrayal();
		theApp.pView->MapRefresh();
	}
	else if (true == bMapRefresh)
	{
		theApp.pView->MapRefresh();
	}

	s101Tab.Apply();

	theApp.SaveSettings();
}

void CConfigrationDlg::SettingLoadFromFile(std::wstring fileName)
{
	std::ifstream ifs;
	ifs.open(fileName, std::ios::in);

	if (!ifs.is_open())
	{
		return;
	}

	std::string strTrue = "true";
	std::string strFalse = "false";
	std::string strLine;

	while (getline(ifs, strLine))
	{
		std::string opt = strLine.substr(0, 1);
		if (opt.compare("*") == 0)
			continue;

		s100::StringTokenizer *pstringTokenizer = new s100::StringTokenizer(strLine, " \t");
		strLine.clear();

		if (pstringTokenizer->hasMoreTokens())
		{
			std::string token = pstringTokenizer->nextToken();

			if (token.compare("APPLY_SCALE_MIN") == 0)
			{
				if (pstringTokenizer->hasMoreTokens())
				{
					token = pstringTokenizer->nextToken();
					if (token.compare(strTrue) == 0)
					{
						m_config.APPLY_SCALE_MIN = true;
					}
					else if (token.compare(strFalse) == 0)
					{
						m_config.APPLY_SCALE_MIN = false;
					}
				}
			}
			else if (token.compare("DEEP_CONTOUR") == 0)
			{
				if (pstringTokenizer->hasMoreTokens())
				{
					token = pstringTokenizer->nextToken();
					m_config.DEEP_CONTOUR = atof(token.c_str());
				}
			}
			else if (token.compare("DISPLAY_MODE") == 0)
			{
				if (pstringTokenizer->hasMoreTokens())
				{
					token = pstringTokenizer->nextToken();
					m_config.DISPLAY_MODE = static_cast<GeoMetryLibrary::DisplayModeTable>(atoi(token.c_str()));
				}
			}
			else if (token.compare("SAFETY_CONTOUR") == 0)
			{
				if (pstringTokenizer->hasMoreTokens())
				{
					token = pstringTokenizer->nextToken();
					m_config.SAFETY_CONTOUR = atof(token.c_str());
				}
			}
			else if (token.compare("SHALLOW_CONTOUR") == 0)
			{
				if (pstringTokenizer->hasMoreTokens())
				{
					token = pstringTokenizer->nextToken();
					m_config.SHALLOW_CONTOUR = atof(token.c_str());
				}
			}
			else if (token.compare("DISPLAY_FONT_NAME") == 0)
			{
				if (pstringTokenizer->hasMoreTokens())
				{
					token = pstringTokenizer->nextToken();

					m_config.DISPLAY_FONT_NAME = token;
				}
			}
			else if (token.compare("DISPLAY_FONT_SIZE") == 0)
			{
				if (pstringTokenizer->hasMoreTokens())
				{
					token = pstringTokenizer->nextToken();
					m_config.DISPLAY_FONT_SIZE = atoi(token.c_str());
				}
			}
			else if (token.compare("FULL_SECTORS") == 0)
			{
				if (pstringTokenizer->hasMoreTokens())
				{
					token = pstringTokenizer->nextToken();
					if (token.compare(strTrue) == 0)
					{
						m_config.FULL_SECTORS = true;
					}
					else if (token.compare(strFalse) == 0)
					{
						m_config.FULL_SECTORS = false;
					}
				}
			}
			else if (token.compare("TEXTOUT") == 0)
			{
				if (pstringTokenizer->hasMoreTokens())
				{
					token = pstringTokenizer->nextToken();
					if (token.compare(strTrue) == 0)
					{
						m_config.TEXTOUT = true;
					}
					else if (token.compare(strFalse) == 0)
					{
						m_config.TEXTOUT = false;
					}
				}
			}
			else if (token.compare("m_eColorTable") == 0)
			{
				if (pstringTokenizer->hasMoreTokens())
				{
					token = pstringTokenizer->nextToken();
					m_config.m_eColorTable = static_cast<GeoMetryLibrary::ColorTable>(atoi(token.c_str()));
				}
			}
			else if (token.compare("OBJECT_SHOW_SETTING_BEGIN") == 0)
			{
				getline(ifs, strLine);
				while (strLine.compare("OBJECT_SHOW_SETTING_END") != 0)
				{
					int objectCode = 0;
					bool objectValue = 0;

					s100::StringTokenizer *pstringTokenizerObjSettings = new s100::StringTokenizer(strLine, " \t");

					if (pstringTokenizerObjSettings->hasMoreTokens())
					{
						token = pstringTokenizerObjSettings->nextToken();

						objectCode = atoi(token.c_str());
						if (pstringTokenizerObjSettings->hasMoreTokens())
						{
							token = pstringTokenizerObjSettings->nextToken();

							int value = atoi(token.c_str());

							value ? objectValue = true : objectValue = false;
						}
					}

					delete pstringTokenizerObjSettings;

					getline(ifs, strLine);
				}
			}
		}
		delete pstringTokenizer;
	}

	InitControlValues();
}

CConfiguration_1* CConfigrationDlg::GetConfigPage1()
{
	return &mainTab;
}