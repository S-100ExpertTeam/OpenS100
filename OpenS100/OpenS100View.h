#pragma once

#include "../GISLibrary/S100EditRender.h"
#include "../GISLibrary/S101Creator.h"
#include "../GISLibrary/ExchangeCatalogue.h"
#include "../GISLibrary/CoverageDataset.h"
#include "RoutePlanTool.h"
#include "ManualUpdateTool.h"
#include "../GISLibrary/ChartLegend.h"

class COpenS100Doc;
class Layer;
class R_FeatureRecord;
class NewFeatureManager;
class CDialogViewNoGeometry;
class CDialogViewInformationType;

class COpenS100View : public CView
{
protected: // It is made only by serialization.
	COpenS100View();
	DECLARE_DYNCREATE(COpenS100View)

public:
	COpenS100Doc* GetDocument() const;

public:
	// If the screen movement has started, the initial value is FALSE according to TRUE or FALSE.
	bool m_bMoveStart = false;
	bool m_bMapRefesh = false;
	
	CDC mem_dc;
	CBitmap memBitmap;
	CDC transDC;
	CBitmap transBitmap;
	CDC map_dc;
	CBitmap mapBitmap;

	volatile int m_Icon = 0;

	// Variables used in the screen movement function.
	// screen movement is calculated based on the center point.
	double moveMX = 0.0;
	double moveMY = 0.0;
	double moveMX2 = 0.0;
	double moveMY2 = 0.0;

	// starting and ending points used for the screen movement function.
	CPoint m_sp;
	CPoint m_ep;

	// If the mouse is clicked, TRUE or FALSE.
	CPoint m_ptCurrent; // OnMouseMove's point Save variable

	// Use it to mark the scale and latitude.
	CString	m_strLatitude;
	CString	m_strLongitude;
	CString m_strFormatedScale;
	CString m_strFormatedLatitude;
	CString m_strFormatedLongitude;
	
	bool isMoved = false;

	S100SpatialObject* encPick = nullptr;
	std::wstring featurePick; // selected feature ID
	// The coverage values at the last pick (S-102 depths, ...), drawn in a box by the point.
	std::vector<GISLibrary::CoverageDataset::PickSection> coveragePick;
	s100::coverage::GeoPosition coveragePickAt;

	// Variables related to mouse change points.
	unsigned int modifyWaypointIndex; // The acupuncture point number that's being fixed with the mouse
	bool beModifyWaypoint = false;    // Pointing to whether you're fixing the turning point with a mouse.

	CPoint m_ptStartZoomArea;
	CPoint m_ptEndZoomArea;
	bool m_bZoomArea = false;

	// Modaless dialog
	CDialogViewNoGeometry* dialogNoGeometry = nullptr;
	CDialogViewInformationType* dialogInformationType = nullptr;

	S100EditRender s100EditRender;

	// The route being planned on the chart and what its check found (R lays one).
	RoutePlanTool routePlan;
	// A waypoint or a leg of the route is being dragged: the map stays where it is.
	bool routeDragging = false;
	// The manual updates of the mariner (E lists the symbols to add).
	ManualUpdateTool manualUpdates;
	S101Creator* s101Creator = nullptr;

protected:
	std::vector<CString> m_systemFontList;
	// Generated message map functions

public:
	virtual void OnDraw(CDC* pDC);  
	virtual BOOL PreCreateWindow(CREATESTRUCT& cs);
protected:
	virtual BOOL OnPreparePrinting(CPrintInfo* pInfo);
	virtual void OnBeginPrinting(CDC* pDC, CPrintInfo* pInfo);
	virtual void OnEndPrinting(CDC* pDC, CPrintInfo* pInfo);

public:
	virtual ~COpenS100View();
#ifdef _DEBUG
	virtual void AssertValid() const;
	virtual void Dump(CDumpContext& dc) const;
#endif

protected:

protected:
	afx_msg void OnFilePrintPreview();
	afx_msg void OnRButtonUp(UINT nFlags, CPoint point);
	afx_msg void OnContextMenu(CWnd* pWnd, CPoint point);
	DECLARE_MESSAGE_MAP()

public:

	afx_msg void Load100File(); //Add Layer
	afx_msg void RemoveLoadFile(); //Delete Layer
	afx_msg void MapPlus(); //Layer Zoomin
	afx_msg void MapMinus(); //Layer Zoomout
	afx_msg	void MapDragSize(); //
	afx_msg void MapFill();
	afx_msg void MapTurnLeft();
	afx_msg void MapTurnRight();
	afx_msg void MapNorthUp();
	afx_msg void OnUpdateMapNorthUp(CCmdUI* pCmdUI);
	// Turns the chart of both views by so many degrees clockwise; 0 puts north up again.
	void TurnMap(int degrees);
	// The scale, the position of the pointer and the turn of the chart, on the status bar.
	void ShowViewStatus();

	afx_msg void NoGeometry();
	afx_msg void NoGeometryInfo();

	afx_msg void Setting();
	afx_msg void DatasetManager();

	afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);

	afx_msg void OnMButtonDown(UINT nFlags, CPoint point);
	afx_msg void OnMButtonUp(UINT nFlags, CPoint point);
	afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint point);
	afx_msg void OnMouseMove(UINT nFlags, CPoint point);

	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
	afx_msg void OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags);
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	// Charts the worker thread has opened are ready to be drawn (DatasetOpening.h).
	afx_msg LRESULT OnChartsReady(WPARAM wParam, LPARAM lParam);

public:
	void MapRefresh();
	void OpenWorldMap();

	void CreateDCs(CDC* pDC, CRect& rect);
	void DeleteDCs();

	// Zoom Area
	void DrawZoomArea(CDC* pDC);

	void DrawFromMapRefresh(CDC* pDC, CRect& rect);
	void DrawFromInvalidate(CDC* pDC, CRect& rect);
	// S-98 Appendix D indications for the S-102 depths on screen (WLA, uncertainty).
	void DrawDepthIndications(CDC* pDC, const CRect& rect);
	void DrawCoveragePickReport(CDC* pDC, const CRect& rect);

	Layer* GetCurrentLayer();


	void DrawPickReport(HDC& _hdc, int offsetX = 0, int offsetY = 0);
	// The scale bar (or the latitude scale) and the north arrow, over everything else.
	void DrawChartFurniture(HDC& _hdc);

	// The legend of the chart at a position (S-98 11.10): L shows it for where the pointer is,
	// Shift+L takes it off.
	bool legendOn = false;
	double legendLon = 0.0;
	double legendLat = 0.0;
	std::vector<GISLibrary::LegendItem> legend;
	// Reads the legend again: the position, the charts or the settings changed.
	void UpdateLegend();
	void DrawLegend(HDC& _hdc);

	// ECDIS Chart 1 and the colour test diagram (S-98 18.5, 18.6): the key 1 lists the pages there are
	// and shows the one chosen, at the scale it is made for; the view goes back to where it
	// was when Chart 1 is closed. The datasets are those of the S-164 test data, read from
	// ProgramData\Chart1.
	std::wstring chart1Open;
	bool chart1ViewKept = false;
	MBR chart1ViewBefore;
	void Chart1Menu();
	void OpenChart1Page(const std::wstring& path);
	void CloseChart1();
	// The ECDIS Update Status Reports (S-98 Appendix C): S lists them, of the charts or of the
	// publications, of the whole System Database or of the datasets along the route.
	void UpdateStatusReportMenu();
	// The black-adjust symbol (18.6.4): B shows it and takes it off.
	bool blackAdjustOn = false;
	void ClearPickReport();
	void PickReport(CPoint _point);
	void PickReport(CPoint _point, int layerIndex);


	// It runs at the end and stores the last location and scale.
	void SaveLastPosScale();
	void ESC();
	
	void PointFeatureList();
	void LineFeatureList();
	void AreaFeatureList();
	void CopyLayer();
	void DeleteSelectedFeature();

	void SetPick(S100SpatialObject* enc = nullptr, std::wstring featureID = L"");
	virtual void OnInitialUpdate();


	std::wstring utf8_to_wstring(const std::string& str);
	std::string wstring_to_utf8(const std::wstring& wstr);
	void print_utf8(const std::string& str);
	void debug_print_utf8(const std::string& str);
};


#ifndef _DEBUG  // Debug version of OpenS100View.cpp
inline COpenS100Doc* COpenS100View::GetDocument() const
   { return reinterpret_cast<COpenS100Doc*>(m_pDocument); }
#endif

