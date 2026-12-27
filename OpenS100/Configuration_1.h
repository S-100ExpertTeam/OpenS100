#pragma once
#include "resource.h"
#include <vector>

class CConfigrationDlg;
// The dialog displayed on the first tab of the setting window.
class CConfiguration_1 : public CDialogEx
{
	DECLARE_DYNAMIC(CConfiguration_1)

public:
	CConfiguration_1(CWnd* pParent = NULL);
	virtual ~CConfiguration_1();
	
public:
	CConfigrationDlg *m_pParent = nullptr;
	enum { IDD = IDD_DIALOG_CONFIG_1 };

	int m_displayMode = 0;
	int m_colorScheme = 0; //The number of the selected svg file.
	int m_SymbolizedAreaBoundary = 0;

	std::vector<CString> m_fontList;
	CButton m_twoShade;
	CButton m_useNationalObjectName;
	CButton checkBoxIgnoreScaleMin;
	CButton checkBoxShallowPattern;
	CButton checkBoxSimplifyPoint;
	CButton checkBoxShowIsolatedDanger;
	CButton checkBoxSimplifyLine;
	CButton checkBoxFullSector;
	CButton showinform01;
	CEdit	m_safetyDepth;
	CEdit	m_safetyWaterLevel;
	CEdit	m_veryShallowWaterLevel;
	CEdit	m_veryDeepWaterLevel;
	// The chart projection, in the order of MapProjection.
	CComboBox m_projection;
	// The pixels of the display in a centimetre (GetDotsPerCM), which the scale is counted with.
	CEdit m_pixelsPerCm;
	// Whether the installed datasets are outlined on the chart (ENCCommon::SHOW_DATASET_COVERAGE).
	CButton checkBoxDatasetCoverage;
	// Whether the background is drawn under the charts (ENCCommon::SHOW_BACKGROUND).
	CButton checkBoxBackground;
	// How far either side of a planned route its check looks (ENCCommon::ROUTE_CHECK_DISTANCE).
	CEdit m_routeCheckDistance;
	// The Uncertainty selector: the areas checked are made wider by as much as the positions
	// of the chart may be out (ENCCommon::ROUTE_CHECK_UNCERTAINTY).
	CButton checkBoxRouteUncertainty;
	// The date or the range of dates the chart is looked at for (ENCCommon::VIEWING_DATE_FROM,
	// VIEWING_DATE_TO); empty is today.
	CEdit m_viewingDateFrom;
	CEdit m_viewingDateTo;
	// The vessel of the update status reports (ENCCommon::VESSEL_NAME, VESSEL_IDENTIFIER).
	CEdit m_vesselName;
	CEdit m_vesselIdentifier;

public:
	void SetFontList(std::vector<CString> fontList);
	std::vector<CString>* GetFontList();

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
	DECLARE_MESSAGE_MAP()

public:
	virtual BOOL OnInitDialog();
	virtual void OnOK();
	virtual void OnCancel();
	afx_msg void OnClose();
};