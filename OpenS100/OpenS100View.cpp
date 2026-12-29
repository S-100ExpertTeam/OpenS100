#include "pch.h"
#include "framework.h"
#ifndef SHARED_HANDLERS
#include "OpenS100.h"
#endif

#include "OpenS100Doc.h"
#include "OpenS100View.h"
#include "../GISLibrary/SkiaViewFrame.h"
#include "DeviceContextTarget.h"
#include "../GISLibrary/FeatureHighlight.h"
#include "../RenderSkia/SkiaFonts.h"
#include "../GISLibrary/PortrayalRenderCache.h"
#include "MainFrm.h"
#include "DialogViewNoGeometry.h"
#include "DialogViewInformationType.h"
#include "DialogDockLayerManager.h"
#include "ConfigrationDlg.h"
#include "DialogDockCurrentSelection.h"
#include "TestGISLibrary.h"

#include "../GISLibrary/GISLibrary.h"
#include "../GISLibrary/Layer.h"
#include "../GISLibrary/R_FeatureRecord.h"
#include "../GISLibrary/CodeWithNumericCode.h"
#include "../GISLibrary/S101Creator.h"
#include "../GISLibrary/S100Layer.h"
#include "../GISLibrary/SPoint.h"
#include "../GISLibrary/SMultiPoint.h"
#include "../GISLibrary/SCompositeCurve.h"
#include "../GISLibrary/SSurface.h"
#include "../GISLibrary/SGeometricFuc.h"
#include "../GISLibrary/ExchangeCatalogue.h"

#include "../GISLibrary/IC_InteroperabilityCatalogue.h"
#include "../GISLibrary/TranslationPackageType.h"

#include "../GeoMetryLibrary/GeometricFuc.h"
#include "../GeoMetryLibrary/GeoCommonFuc.h"
#include "../GeoMetryLibrary/Scaler.h"
#include "../GeoMetryLibrary/GeoPolyline.h"

#include "../LatLonUtility/LatLonUtility.h"

#include "../FeatureCatalog/FeatureCatalogue.h"

#include "../PortrayalCatalogue/PortrayalCatalogue.h"


#include <atomic>
#include <locale>        
#include <codecvt>       
#include <iomanip>
#include <cmath>
#include <fstream>
#include <crtdbg.h>
#include <iostream>
#include <vector>
#include <future>

#include "../LatLonUtility/Logger.h"
#include "../PortrayalCatalogue/AlertCatalog.h"
#include <sqlite3.h>


#include "../GISLibrary/Permit.h"
#include "DialogDatasetManager.h"

#include "LegacyDatasetManager.h"
#include "DatasetManagerUi.h"
#include "../GISLibrary/DatasetOpening.h"
#include "../GISLibrary/SystemDatabaseSession.h"
#include "../GISLibrary/LayerContainer.h"
#include "../GISLibrary/CoverageDataset.h"
#include "../GISLibrary/FeaturePick.h"
#include "../GISLibrary/CatalogManager.h"
#include "../GISLibrary/ChartFurniture.h"
#include "../GISLibrary/ColorPalette.h"
#include "../GISLibrary/ViewingDate.h"
#include "../GISLibrary/Chart1.h"
#include "../GISLibrary/SystemDatabaseSession.h"
#include "UpdateStatusReportDlg.h"
#include "../GISLibrary/AlertDisplayList.h"


using namespace LatLonUtility;

class CMainFrame;

IMPLEMENT_DYNCREATE(COpenS100View, CView)

namespace
{
	// Posted by the worker thread that opens charts when one is ready; one message is on its
	// way at most, however many charts finish before the view draws.
	const UINT WM_CHARTS_READY = WM_APP + 101;
	std::atomic<bool> chartsReadyPosted{ false };
}

BEGIN_MESSAGE_MAP(COpenS100View, CView)
	ON_COMMAND(ID_FILE_PRINT, &CView::OnFilePrint)
	ON_COMMAND(ID_FILE_PRINT_DIRECT, &CView::OnFilePrint)
	ON_COMMAND(ID_FILE_PRINT_PREVIEW, &COpenS100View::OnFilePrintPreview)
	ON_WM_CONTEXTMENU()
	ON_WM_RBUTTONUP()
	ON_COMMAND(T1, Load100File)
	ON_COMMAND(T2, RemoveLoadFile)
	ON_COMMAND(T3, MapPlus)
	ON_COMMAND(T4, MapMinus)
	ON_COMMAND(T5, MapDragSize)
	ON_COMMAND(T6, MapFill)
	ON_COMMAND(T11, MapTurnLeft)
	ON_COMMAND(T12, MapTurnRight)
	ON_COMMAND(T13, MapNorthUp)
	ON_UPDATE_COMMAND_UI(T13, OnUpdateMapNorthUp)
	ON_COMMAND(T7, NoGeometry)
	ON_COMMAND(T8, NoGeometryInfo)
	ON_COMMAND(T9, Setting)
	ON_COMMAND(T10, DatasetManager)
	ON_WM_CREATE()
	ON_WM_MBUTTONDOWN()
	ON_WM_MBUTTONUP()
	ON_WM_LBUTTONDOWN()
	ON_WM_LBUTTONUP()
	ON_WM_MOUSEMOVE()
	ON_WM_SIZE()
	ON_WM_MOUSEWHEEL()
	ON_WM_NCMOUSEHOVER()
	ON_WM_MOUSELEAVE()
	ON_WM_KEYDOWN()
	ON_WM_TIMER()
	ON_MESSAGE(WM_CHARTS_READY, &COpenS100View::OnChartsReady)
END_MESSAGE_MAP()



void LogCallback(const std::string& message, LogLevel level) {
	OutputDebugStringA(message.c_str());
}

COpenS100View::COpenS100View() 
{
	//Logger::GetInstance().Subscribe(LogLevel::Error, LogCallback, "Error1");
	//Logger::GetInstance().Subscribe(LogLevel::Debug, LogCallback, "Debug1");
	//Logger::GetInstance().Subscribe(LogLevel::General, LogCallback, "General1");

	theApp.pView = this;

	//S100::IC_InteroperabilityCatalogue* item = new S100::IC_InteroperabilityCatalogue();
	//item->Open("../ic.xml");

	////auto pc = new PortrayalCatalogue();
	////pc->Open(L"../pc.xml");

	//delete item;
	//delete ex;

	//S100::AlertCatalog* alt = new S100::AlertCatalog();
	//alt->Open("../AlertCatalog-S101.xml");

 //   S100::ExchangeCatalogue* ex = new S100::ExchangeCatalogue();
	//ex->Open("C:/Users/insu/Downloads/S100_ROOT_2025-07-04/S100_ROOT/CATALOG.XML");


	//S100::ExchangeCatalogue* ex = new S100::ExchangeCatalogue();
	//ex->Open("C:/Users/isbaek/Desktop/S100TestSet/S-101-Test-Datasets-main/S100_ROOT/CATALOG.XML");
	//ex->Save("C:/Users/isbaek/Desktop/S100TestSet/S-101-Test-Datasets-main/S100_ROOT/CATALOG1.XML");


	//S100::Permit* pm = new S100::Permit();
	//pm->Open("../PERMIT.XML");
	//delete pm;
}

COpenS100View::~COpenS100View()
{
	// Nothing is opened for a view that is gone.
	GISLibrary::BackgroundOpening::Disable();

	SaveLastPosScale();
	theApp.SaveSettings();

	DeleteDCs();

	CoUninitialize();

	if (dialogNoGeometry)
	{
		delete dialogNoGeometry;
		dialogNoGeometry = nullptr;
	}

	if (dialogInformationType)
	{
		delete dialogInformationType;
		dialogInformationType = nullptr;
	}

	if (s101Creator)
	{
		delete s101Creator;
		s101Creator = nullptr;
	}
}

void COpenS100View::SaveLastPosScale()
{
	double scale = theApp.gisLib->GetCurrentScale();
	int sox = theApp.gisLib->GetCenterXScreen();
	int soy = theApp.gisLib->GetCenterYScreen();

	MBR mbr;
	theApp.gisLib->GetMap(&mbr);

	double mox = (mbr.xmax + mbr.xmin) / 2;
	double moy = (mbr.ymax + mbr.ymin) / 2;

	inverseProjection(mox, moy);

	CString strScale;
	CString strSox;
	CString strSoy;

	strScale.Format(_T("%lf\n"), scale);
	strSox.Format(_T("%lf\n"), mox);
	strSoy.Format(_T("%lf\n"), moy);

	CStdioFile file;
	if (file.Open(_T("../ProgramData/data/init.txt"), CFile::modeWrite | CFile::modeCreate))
	{
		file.WriteString(strScale);
		file.WriteString(strSox);
		file.WriteString(strSoy);
	}
}

BOOL COpenS100View::PreCreateWindow(CREATESTRUCT& cs)
{

	return CView::PreCreateWindow(cs);
}

void COpenS100View::OnDraw(CDC* pDC)
{
	COpenS100Doc* pDoc = GetDocument();
	ASSERT_VALID(pDoc);
	if (!pDoc)
	{
		return;
	}

	if (!pDC->GetSafeHdc())
	{
		return;
	}

	CRect rect;
	GetClientRect(&rect);
	theApp.gisLib->SetViewMBR(ScreenRect{ rect.left, rect.top, rect.right, rect.bottom });
	if (theApp.gisLib2) {
		theApp.gisLib2->SetViewMBR(ScreenRect{ rect.left, rect.top, rect.right, rect.bottom });
	}

	CreateDCs(pDC, rect);

	if (m_bMoveStart)
	{
		transDC.FillSolidRect(rect, RGB(0xD3, 0xD3, 0xD3));

		// Draw the latest screen according to panning, excluding the elements that need to be fixed.
		transDC.BitBlt(rect.left - (m_sp.x - m_ep.x), rect.top - (m_sp.y - m_ep.y), rect.Width(), rect.Height(), &mem_dc, 0, 0, SRCCOPY);

		// Draw a picture on the view of the completed screen.
		pDC->BitBlt(rect.left, rect.top, rect.Width(), rect.Height(), &transDC, 0, 0, SRCCOPY);
	}
	else
	{
		if (m_bMapRefesh) // Re-drawing part with MapRefresh() (Including Invalidate())
		{
			//std::future<void> drawResult = std::async(std::launch::async, [this, rect]() {
			//	DrawFromMapRefresh(&map_dc, (CRect&)rect);

			//	m_strFormatedScale = CString(theApp.gisLib->GetScaler()->GetFormattedScale().c_str());

			//	mem_dc.BitBlt(rect.left, rect.top, rect.Width(), rect.Height(), &map_dc, 0, 0, SRCCOPY);
			//});

			//drawResult.get();
			//Invalidate();

			

			DrawFromMapRefresh(&map_dc, (CRect&)rect);

		/*	if (m_Ex) {
				m_Ex->DrawCoverage(theApp.gisLib->D2.pRT, theApp.gisLib->D2.pD2Factory, theApp.gisLib->GetScaler(), 0, 0);
			}*/

			m_strFormatedScale = CString(theApp.gisLib->GetScaler()->GetFormattedScale().c_str());
		}

		mem_dc.BitBlt(rect.left, rect.top, rect.Width(), rect.Height(), &map_dc, 0, 0, SRCCOPY);

		// The part where I draw again with Invalidate.
		DrawFromInvalidate(&mem_dc, rect);

		pDC->BitBlt(rect.left, rect.top, rect.Width(), rect.Height(), &mem_dc, 0, 0, SRCCOPY);
	}
}

void COpenS100View::OnSize(UINT nType, int cx, int cy)
{
	CView::OnSize(nType, cx, cy);

	CRect viewRect;
	GetClientRect(viewRect);

	theApp.gisLib->SetScreen(ScreenRect{ viewRect.left, viewRect.top, viewRect.right, viewRect.bottom });
	
	if (theApp.gisLib2) {
		theApp.gisLib2->SetScreen(ScreenRect{ viewRect.left, viewRect.top, viewRect.right, viewRect.bottom });
	}

	DeleteDCs();

	m_bMapRefesh = true;
}

void COpenS100View::OnFilePrintPreview()
{
#ifndef SHARED_HANDLERS
	AFXPrintPreview(this);
#endif
}

BOOL COpenS100View::OnPreparePrinting(CPrintInfo* pInfo)
{
	return DoPreparePrinting(pInfo);
}

void COpenS100View::OnBeginPrinting(CDC* /*pDC*/, CPrintInfo* /*pInfo*/)
{
}

void COpenS100View::OnEndPrinting(CDC* /*pDC*/, CPrintInfo* /*pInfo*/)
{
}

void COpenS100View::OnRButtonUp(UINT /* nFlags */, CPoint point)
{
	if (manualUpdates.RightClick(*theApp.gisLib, *this, point))
	{
		return;
	}
	if (routePlan.RightClick(*theApp.gisLib, *this, point))
	{
		Invalidate(FALSE);
		return;
	}
	s100EditRender.SelectByScreen(point.x, point.y);
	Invalidate();
	//ClientToScreen(&point);
	//OnContextMenu(this, point);
}

void COpenS100View::OnContextMenu(CWnd* /* pWnd */, CPoint point)
{
#ifndef SHARED_HANDLERS
	theApp.GetContextMenuManager()->ShowPopupMenu(IDR_POPUP_EDIT, point.x, point.y, this, TRUE);
#endif
}

#ifdef _DEBUG
void COpenS100View::AssertValid() const
{
	CView::AssertValid();
}

void COpenS100View::Dump(CDumpContext& dc) const
{
	CView::Dump(dc);
}

COpenS100Doc* COpenS100View::GetDocument() const 
{
	ASSERT(m_pDocument->IsKindOf(RUNTIME_CLASS(COpenS100Doc)));
	return (COpenS100Doc*)m_pDocument;
}
#endif //_DEBUG

void COpenS100View::Load100File()
{
	//load file
	TCHAR BASED_CODE szFilter[] = _T("All supported files (*.000, *.gml, *.h5, *.shp, *.xml)|*.000;*.gml;*.h5;*.shp;*.xml|")
		_T("All Files (*.*)|*.*||");
	CFileDialog dlg(TRUE, NULL, NULL, OFN_READONLY | OFN_FILEMUSTEXIST | OFN_ALLOWMULTISELECT, 
		szFilter, this);

	std::vector<std::wstring> failedFiles;

	if (dlg.DoModal() == IDOK)
	{
		POSITION pos = dlg.GetStartPosition();
		while (pos)
		{
			CString filePath = dlg.GetNextPathName(pos);
			if (false == theApp.gisLib->AddLayer(std::wstring(filePath)))
			{
				failedFiles.push_back(std::wstring(filePath));
			}
			theApp.m_pDockablePaneLayerManager.UpdateList();	
		}

		MapRefresh();

		if (failedFiles.size() > 0)
		{
			std::wstring message = L"Failed to load the following files:\n";
			for (auto file : failedFiles)
			{
				// An S-57 cell has the extension of an S-101 one, and is the chart most people have: say why.
				const bool s57 = LayerManager::CheckFileType(file) == S100_FileType::FILE_S_57;
				message += file + (s57 ? L" (an S-57 ENC: OpenS100 reads S-100 datasets, not S-57)\n" : L"\n");
			}
			AfxMessageBox(message.c_str());
		}
	}
}

// Trash button
void COpenS100View::RemoveLoadFile()
{
	int selectedLayerIndex = theApp.m_pDockablePaneLayerManager.pDlg->GetSelectedLayerIndex();

	if (selectedLayerIndex < 0)
	{
		AfxMessageBox(L"Select a layer first.");
		return;
	}
	if (theApp.m_pDockablePaneLayerManager.pDlg->IsSystemDatabaseDatasetSelected())
	{
		AfxMessageBox(L"This dataset is drawn from the System Database. Remove it in the Dataset Manager.");
		return;
	}

	auto lm = theApp.gisLib->GetLayerManager();
	lm->DeleteLayer(selectedLayerIndex);
	theApp.m_pDockablePaneLayerManager.DeleteLayer();
	ClearPickReport();
	MapRefresh();
}

void COpenS100View::MapPlus()
{
	CRect rect;
	GetClientRect(rect);
	theApp.gisLib->ZoomIn(ZOOM_FACTOR, rect.Width() / 2, rect.Height() / 2);
	if (theApp.gisLib2) {
		theApp.gisLib2->ZoomIn(ZOOM_FACTOR, rect.Width() / 2, rect.Height() / 2);
	}
	MapRefresh();
}

void COpenS100View::MapMinus()
{
	CRect rect;
	GetClientRect(rect);
	theApp.gisLib->ZoomOut(ZOOM_FACTOR, rect.Width() / 2, rect.Height() / 2);
	if (theApp.gisLib2) {
		theApp.gisLib2->ZoomOut(ZOOM_FACTOR, rect.Width() / 2, rect.Height() / 2);
	}
	MapRefresh();
}

void COpenS100View::TurnMap(int degrees)
{
	for (CGISLibraryApp* gis : { theApp.gisLib, theApp.gisLib2 })
	{
		if (!gis)
		{
			continue;
		}
		auto scaler = gis->GetScaler();
		scaler->SetRotationDegree(degrees == 0 ? 0 : scaler->GetRotationDegree() + degrees);
	}
	MapRefresh();
	ShowViewStatus();
}

void COpenS100View::MapTurnLeft()
{
	TurnMap(-10);
}

void COpenS100View::MapTurnRight()
{
	TurnMap(10);
}

void COpenS100View::MapNorthUp()
{
	TurnMap(0);
}

void COpenS100View::OnUpdateMapNorthUp(CCmdUI* pCmdUI)
{
	// There is something to put back only when the chart is turned.
	pCmdUI->Enable(theApp.gisLib && theApp.gisLib->GetScaler()->GetRotationDegree() != 0);
}

void COpenS100View::ShowViewStatus()
{
	CString text;
	text.Format(_T("%s , %s , %s"), m_strFormatedScale, m_strFormatedLatitude, m_strFormatedLongitude);
	const int turn = theApp.gisLib ? theApp.gisLib->GetScaler()->GetRotationDegree() : 0;
	if (turn != 0)
	{
		// North is this far clockwise from up.
		CString north;
		north.Format(_T(" , North %d\x00B0"), turn);
		text += north;
	}
	if (auto* frame = dynamic_cast<CMainFrame*>(AfxGetMainWnd()))
	{
		frame->SetMessageText(text);
	}
}

void COpenS100View::MapDragSize()
{
	(m_Icon == ZOOM_AREA) ? m_Icon = MOVE : m_Icon = ZOOM_AREA;
}

void COpenS100View::MapFill()
{
	int selectedLayerIndex = theApp.m_pDockablePaneLayerManager.pDlg->GetSelectedLayerIndex();

	if (selectedLayerIndex < 0)
	{
		AfxMessageBox(L"Select a layer first.");
		return;
	}

	auto lm = theApp.gisLib->GetLayerManager();

	Layer *layer = theApp.m_pDockablePaneLayerManager.pDlg->GetSelectedLayer();
	if (nullptr == layer)
	{
		return;
	}

	auto layerMBR = layer->GetMBR();
	if (layerMBR.IsEmpty())
	{
		layerMBR.Extent(0.001);
	}

	theApp.gisLib->SetMap(layerMBR);
	if (theApp.gisLib2) {
		theApp.gisLib2->SetMap(layerMBR);
	}

	MapRefresh();
}

void COpenS100View::NoGeometry()
{
	auto layer = GetCurrentLayer();
	if (layer == nullptr)
	{
		AfxMessageBox(L"Select a layer first.");
		return;
	}

	S101Cell* cell = (S101Cell*)layer->m_spatialObject;

	if (nullptr == dialogNoGeometry)
	{
		dialogNoGeometry = new CDialogViewNoGeometry(this);
		dialogNoGeometry->Create(IDD_DIALOG_NOGEOMETRY);
	}

	dialogNoGeometry->SetNoGeometryFeatureList(cell);
	dialogNoGeometry->ShowWindow(SW_SHOW);
}

void COpenS100View::NoGeometryInfo()
{
	auto layer = GetCurrentLayer();
	if (layer == nullptr)
	{
		AfxMessageBox(L"Select a layer first.");
		return;
	}

	auto s100so = (S100SpatialObject*)layer->m_spatialObject;

	if (nullptr == dialogInformationType)
	{
		dialogInformationType = new CDialogViewInformationType(this);
		dialogInformationType->Create(IDD_DIALOG_INFORMATIONTYPE);
	}

	dialogInformationType->SetInformationFeatureList(s100so);
	dialogInformationType->ShowWindow(SW_SHOW);
}

void COpenS100View::Setting()
{
	CConfigrationDlg dlg(this);

	auto fc = theApp.gisLib->GetCatalogManager()->getFC("S-101");

	if (m_systemFontList.size() == 0)
	{
		// The families the display can write in.
		for (const std::string& family : s100::render::SkiaFonts::SystemFamilies())
		{
			m_systemFontList.push_back(CString(pugi::as_wide(family).c_str()));
		}
	}

	dlg.GetConfigPage1()->SetFontList(m_systemFontList);
	dlg.DoModal();

	// The layers may have been opened again (another projection) and the safety contour changed:
	// the manual updates are made again.
	if (manualUpdates.Updates().DisplayedCount() > 0)
	{
		manualUpdates.Sync(*theApp.gisLib);
		theApp.m_pDockablePaneLayerManager.UpdateList();
		MapRefresh();
	}
}


void COpenS100View::DatasetManager()
{
	DialogDatasetManager dlg;
	dlg.ct = theApp.gisLib->GetCatalogManager();
	dlg.DoModal();
}


void COpenS100View::MapRefresh()
{
	m_bMapRefesh = true;
	Invalidate(FALSE);
}

void COpenS100View::OpenWorldMap()
{
	theApp.gisLib->AddBackgroundLayer(_T("../ProgramData/World/World.shp"));
	//theApp.gisLib2->AddBackgroundLayer(_T("../ProgramData/World/World.shp"));

	MapRefresh();
}

LRESULT COpenS100View::OnChartsReady(WPARAM /*wParam*/, LPARAM /*lParam*/)
{
	chartsReadyPosted = false;
	// While the chart is dragged the picture before is moved about; it is drawn anew, with
	// the charts that came, when the drag ends.
	if (!m_bMoveStart)
	{
		MapRefresh();
	}
	return 0;
}

int COpenS100View::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if (CView::OnCreate(lpCreateStruct) == -1)
		return -1;

	// The charts of the System Database and of exchange sets are opened by a worker thread, so
	// the window goes on answering while they load; the view draws again when one is ready.
	GISLibrary::BackgroundOpening::Enable([window = GetSafeHwnd()]() {
		if (!chartsReadyPosted.exchange(true))
		{
			if (!::PostMessage(window, WM_CHARTS_READY, 0, 0))
			{
				chartsReadyPosted = false;
			}
		}
	});

	auto cm = theApp.gisLib->GetCatalogManager();

	// The System Database: no dataset or catalogue is read here. Its chart layer selects the
	// datasets each view needs (S-98 E-1.3) and opens only those.
	try
	{
		theApp.systemDatabase = std::make_unique<GISLibrary::SystemDatabaseSession>(GISLibrary::SystemDatabaseSession::defaultRoot());
		// The old Dataset Manager's list is installed once; the user hears of it only when
		// something could not be installed.
		const auto migrated = MigrateLegacyDatasetManager(*theApp.systemDatabase, L"..\\TEMP\\DatasetManager.db");
		if (migrated && std::ranges::any_of(*migrated, [](const auto& result) { return result.outcome == s100::sdb::ImportOutcome::Rejected; }))
		{
			DatasetManagerUi::Report(this, *migrated);
		}
		// A new System Database has no catalogue: the ones supplied with the program are
		// installed, so that charts can be drawn without anything being added by hand.
		{
			CWaitCursor wait;
			theApp.systemDatabase->installSuppliedCatalogues(L"..\\ProgramData");
			// And the sample charts, when the program was delivered with some.
			theApp.systemDatabase->installSuppliedDatasets(L"..\\ProgramData\\SampleCharts");
		}
		theApp.systemDatabase->attach(*theApp.gisLib->GetLayerManager(), *cm);
	}
	catch (const std::exception& e)
	{
		theApp.systemDatabase.reset();
		const std::wstring message = L"The System Database could not be opened:\n" + DatasetManagerUi::Widen(e.what());
		AfxMessageBox(message.c_str(), MB_ICONERROR);
	}

	// The manual updates of the mariner: a layer of their own over the charts.
	manualUpdates.onChanged = [this]()
	{
		theApp.m_pDockablePaneLayerManager.UpdateList();
		ClearPickReport();
		MapRefresh();
	};
	manualUpdates.Open(*theApp.gisLib, L"..\\ProgramData\\ManualUpdates", L"..\\ProgramData\\data\\manual_updates.xml");

	return 0;
}


void COpenS100View::CreateDCs(CDC* pDC, CRect& rect)
{
	if (!mem_dc.GetSafeHdc())
	{
		if (mem_dc.CreateCompatibleDC(pDC))
		{
			if (memBitmap.CreateCompatibleBitmap(pDC, rect.Width(), rect.Height()))
			{
				CBitmap* pOldBitmap = mem_dc.SelectObject(&memBitmap);
				if (pOldBitmap != NULL)
					pOldBitmap->DeleteObject();
			}
			mem_dc.SetBkMode(TRANSPARENT);
		}
	}

	if (!transDC.GetSafeHdc())
	{
		if (transDC.CreateCompatibleDC(pDC))
		{
			if (transBitmap.CreateCompatibleBitmap(pDC, rect.Width(), rect.Height()))
			{
				CBitmap* pOldBitmap = transDC.SelectObject(&transBitmap);
				if (pOldBitmap != NULL)
					pOldBitmap->DeleteObject();
			}
			transDC.SetBkMode(TRANSPARENT);
		}
	}

	if (!map_dc.GetSafeHdc())
	{
		if (map_dc.CreateCompatibleDC(pDC))
		{
			if (mapBitmap.CreateCompatibleBitmap(pDC, rect.Width(), rect.Height()))
			{
				CBitmap* pOldBitmap = map_dc.SelectObject(&mapBitmap);
				if (pOldBitmap != NULL)
					pOldBitmap->DeleteObject();
			}
			map_dc.SetBkMode(TRANSPARENT);
		}
	}
}

void COpenS100View::DeleteDCs()
{
	if (mem_dc.GetSafeHdc())
	{
		mem_dc.DeleteDC();
		memBitmap.DeleteObject();
	}

	if (transDC.GetSafeHdc())
	{
		transDC.DeleteDC();
		transBitmap.DeleteObject();
	}

	if (map_dc.GetSafeHdc())
	{
		map_dc.DeleteDC();
		mapBitmap.DeleteObject();
	}
}


void COpenS100View::OnMButtonDown(UINT nFlags, CPoint point)
{
	CView::OnMButtonDown(nFlags, point);
}


void COpenS100View::OnMButtonUp(UINT nFlags, CPoint point)
{
	//s100EditRender.UpdatePoint(point.x, point.y, theApp.gisLib->GetLayerManager());
	MapRefresh();
	CView::OnMButtonUp(nFlags, point);
}


void COpenS100View::OnLButtonDown(UINT nFlags, CPoint point)
{
	SetCapture();

	CRect cr;
	GetClientRect(&cr);
	theApp.gisLib->DeviceToWorld(cr.Width() / 2, cr.Height() / 2, &moveMX, &moveMY);
	if (theApp.gisLib2) {
		theApp.gisLib2->DeviceToWorld(cr.Width() / 2, cr.Height() / 2, &moveMX2, &moveMY2);
	}

	m_sp = point;
	m_ep = point;
	isMoved = false;

	if (m_Icon == MOVE && routePlan.ButtonDown(*theApp.gisLib, point))
	{
		routeDragging = true;
		CView::OnLButtonDown(nFlags, point);
		return;
	}

	switch (m_Icon)
	{
	case ZOOM_AREA:
		m_ptStartZoomArea = point;
		m_bZoomArea = true;
		SetCursor(AfxGetApp()->LoadCursor(IDC_CURSOR_ZOOM_AREA));
		break;
	}

	CView::OnLButtonDown(nFlags, point);
}


void COpenS100View::OnLButtonUp(UINT nFlags, CPoint point)
{
	ReleaseCapture();

	if (routeDragging)
	{
		routeDragging = false;
		routePlan.DragEnd(*theApp.gisLib, point);
		Invalidate(FALSE);
		CView::OnLButtonUp(nFlags, point);
		return;
	}

	CRect cr;
	GetClientRect(&cr);

	CPoint calc_point = point;

	int dx = point.x - m_sp.x;
	int dy = point.y - m_sp.y;

	calc_point.x = dx + calc_point.x;
	calc_point.y = dy + calc_point.y;

	if (!(
		(m_Icon == ZOOM_AREA) ||
		(m_Icon == DISTANCE) ||
		(m_Icon == MEASURE_AREA)
		))
	{
		// A click on the chart is the route's while one is laid, and on a waypoint of it.
		// While a manual update is added the click is its; otherwise the route's first, then
		// that of a manual update under it.
		if (isMoved == false
			&& !(manualUpdates.Adding() && manualUpdates.Click(*theApp.gisLib, *this, point))
			&& !routePlan.Click(*theApp.gisLib, point)
			&& !manualUpdates.Click(*theApp.gisLib, *this, point))
		{
			SetPick();
			PickReport(calc_point);
		}
	}

	if (isMoved == true)
	{
		::SetCursor(AfxGetApp()->LoadStandardCursor(IDC_ARROW));
		theApp.gisLib->MoveMap(cr.Width() / 2 + dx, cr.Height() / 2 + dy, moveMX, moveMY);
		
		if (theApp.gisLib2) {
			theApp.gisLib2->MoveMap(cr.Width() / 2 + dx, cr.Height() / 2 + dy, moveMX2, moveMY2);
		}

		MapRefresh();
	}
	else
	{
		switch (m_Icon)
		{
		case MOVE:
			break;
		case ZOOM_AREA:
		{
			m_Icon = MOVE;
			m_bZoomArea = false;
			// Where the button was let go, as the rectangle was drawn: calc_point is a drag further on.
			m_ptEndZoomArea = point;

			if ((m_ptStartZoomArea.x != m_ptEndZoomArea.x) &&
				(m_ptStartZoomArea.y != m_ptEndZoomArea.y))
			{
				// The rectangle of the screen becomes the view, whichever way the chart is turned.
				theApp.gisLib->GetScaler()->SetMapFromScreen(
					(std::min)(m_ptStartZoomArea.x, m_ptEndZoomArea.x), (std::min)(m_ptStartZoomArea.y, m_ptEndZoomArea.y),
					(std::max)(m_ptStartZoomArea.x, m_ptEndZoomArea.x), (std::max)(m_ptStartZoomArea.y, m_ptEndZoomArea.y));

				CRect viewRect;
				GetClientRect(viewRect);

				theApp.gisLib->SetScreen(ScreenRect{ viewRect.left, viewRect.top, viewRect.right, viewRect.bottom });
				theApp.gisLib->ZoomOut(0, viewRect.Width() / 2, viewRect.Height() / 2);
				theApp.gisLib->UpdateScale();

				theApp.gisLib->AdjustScreenMap();

				MapRefresh();
			}
			break;
		}
		}
	}

	Invalidate(FALSE);
	m_bMoveStart = FALSE;
	isMoved = false;

	CView::OnLButtonUp(nFlags, point);
}


void COpenS100View::OnMouseMove(UINT nFlags, CPoint point)
{
	this->SetFocus();
	m_ptCurrent = point;

	/*
	** Display the latitude value of the current mouse pointer position.
	*/
	double curLat, curLong;
	theApp.gisLib->DeviceToWorld(point.x, point.y, &curLong, &curLat);
	inverseProjection(curLong, curLat);

	// The X coordinate values are modified to be included within the ranges of (-180 and 180).
	if (curLong < -180) {
		curLong += 360;
	}

	if (curLong > 180) {
		curLong -= 360;
	}

	m_strLatitude.Format(_T("Lat : %lf"), curLat);
	m_strLongitude.Format(_T("Lon : %lf"), curLong);

	double degree, minute, second;

	degree = (int)curLong;
	minute = (curLong - degree) * 60;
	second = second = (minute - (int)minute) * 60;

	CString strLon = m_strLongitude;
	if (degree>=0) 
	{
		strLon.Format(_T("%3d-%.3lf(E)"), std::abs((int)degree),std::fabs(minute));
	}
	else {
		strLon.Format(_T("%3d-%.3lf(W)"), std::abs((int)degree), std::fabs(minute));
	}
	m_strFormatedLongitude = strLon;
	
	//====================================================================================
	// The X coordinate values are modified to be included within the ranges of (-180 and 180).
	if (curLat < -180) {
		curLat += 360;
	}

	if (curLat > 180) {
		curLat -= 360;
	}

	degree = (int)curLat;

	minute = (curLat - degree) * 60;

	second = (minute - (int)minute) * 60;


	CString strLat = m_strLatitude;
	if (degree>=0)
	{
		strLat.Format(_T("%2d-%.3lf(N)"), std::abs((int)degree), std::fabs(minute));
	}
	else {
		strLat.Format(_T("%2d-%.3lf(S)"), std::abs((int)degree), std::fabs(minute));
	}
	m_strFormatedLatitude = strLat;


	
	
	ShowViewStatus();


	CFont mFont3;

	//Create a font.
	mFont3.CreateFontW(
		20, // height font
		8, // width font
		0, // Print angle.
		0, // angle from the baseline.
		FW_HEAVY, // Thickness of letters.
		FALSE, // Italic
		FALSE, // underline
		FALSE, // cancle line
		DEFAULT_CHARSET, // character set 

		OUT_DEFAULT_PRECIS, // print precision.
		CLIP_CHARACTER_PRECIS, // Clipping precision.
		PROOF_QUALITY, // text quality.
		DEFAULT_PITCH, // font Pitch
		_T("Consolas") // font
	);

	AfxGetMainWnd()->SetFont(&mFont3);

	if (routeDragging)
	{
		routePlan.DragMove(*theApp.gisLib, point);
		Invalidate(FALSE);
		CView::OnMouseMove(nFlags, point);
		return;
	}
	if (!(nFlags & MK_LBUTTON))
	{
		routePlan.PointerMove(*theApp.gisLib, point);
	}
	if (manualUpdates.PointerMove(point))
	{
		Invalidate(FALSE);
	}

	m_ep = point;
	
	if (!(beModifyWaypoint ||
		ZOOM_AREA == m_Icon
		))
	{
		if (abs(m_sp.x - m_ep.x) + abs(m_sp.y - m_ep.y) > 3)
		{
			isMoved = true;
		}

		if ((nFlags & MK_LBUTTON))
		{
			m_bMoveStart = TRUE;
			::SetCursor(AfxGetApp()->LoadCursor(IDC_CUR_GRAB));
			Invalidate(FALSE);
		}
	}

	else
	{
		switch (m_Icon)
		{
		case MOVE:
			break;
		case DISTANCE:
			Invalidate(FALSE);
			break;
		case ZOOM_AREA:
		{
			if (m_bZoomArea)
			{
				m_ptEndZoomArea = point;
				Invalidate(FALSE);
			}
			SetCursor(AfxGetApp()->LoadCursor(IDC_CURSOR_ZOOM_AREA));
			break;
		}
		}
	}
	UpdateData(FALSE);
	Invalidate(FALSE);

	CView::OnMouseMove(nFlags, point);
}


void COpenS100View::DrawZoomArea(CDC* pDC)
{
	if (!m_bZoomArea)
	{
		return;
	}


	CRect rect;

	if (m_ptStartZoomArea.x < m_ptEndZoomArea.x)
	{
		rect.left = m_ptStartZoomArea.x;
		rect.right = m_ptEndZoomArea.x;
	}
	else
	{
		rect.left = m_ptEndZoomArea.x;
		rect.right = m_ptStartZoomArea.x;
	}

	if (m_ptStartZoomArea.y < m_ptEndZoomArea.y)
	{
		rect.top = m_ptStartZoomArea.y;
		rect.bottom = m_ptEndZoomArea.y;
	}
	else
	{
		rect.top = m_ptEndZoomArea.y;
		rect.bottom = m_ptStartZoomArea.y;
	}

	CPen newPen;
	CBrush newBrush;
	newPen.CreatePen(PS_DASH, 1, RGB(255, 51, 51));
	newBrush.CreateStockObject(NULL_BRUSH);

	CPen *oldPen = pDC->SelectObject(&newPen);
	CBrush *oldBrush = pDC->SelectObject(&newBrush);

	pDC->Rectangle(rect);

	pDC->SelectObject(oldPen);
	pDC->SelectObject(oldBrush);
}


void COpenS100View::DrawFromMapRefresh(CDC* pDC, CRect& rect)
{
	pDC->FillSolidRect(&rect, RGB(255, 255, 255));

	HDC hdc = pDC->GetSafeHdc();

	DrawOnDeviceContext(*theApp.gisLib, hdc);

	if (theApp.gisLib2) {
		DrawOnDeviceContext(*theApp.gisLib2, hdc);
	}

	m_bMapRefesh = false;

	// The legend is of the chart that is in use at its position now.
	UpdateLegend();

	// The cells on the chart are what a planned route is checked against.
	routePlan.ChartsMayHaveChanged(*theApp.gisLib);

	// The System Database chart picks its datasets while drawing; the layer list shows them.
	if (auto* layerList = theApp.m_pDockablePaneLayerManager.pDlg; layerList && layerList->GetSafeHwnd())
	{
		layerList->RefreshIfChanged();
	}

	DrawDepthIndications(pDC, rect);
}

// S-98 Appendix D indications for the S-102 depths on screen: the permanent WLA indication
// (D-2.5, D-2.6) and why WLA could not be applied, and that uncertainty is applied (D-1.5). And
// for S-111: that it is not drawn because it has no record at the time set (S-111 9.4), or that
// what is drawn is not the record of the system clock: one chosen in the settings, or the first
// record of data that has none at the system clock.
void COpenS100View::DrawDepthIndications(CDC* pDC, const CRect& rect)
{
	using GISLibrary::CoverageDataset;
	using s100::coverage::WlaIssue;
	using s100::coverage::WlaMethod;
	const auto& settings = CoverageDataset::GetDepthSettings();
	const bool wlaOn = settings.adjustment.wla.kind != WlaMethod::Kind::Off;
	const CoverageDataset::WlaStatus status = wlaOn ? CoverageDataset::CurrentWlaStatus() : CoverageDataset::WlaStatus{};
	std::vector<std::string> texts;
	const auto& display = CoverageDataset::GetDisplaySettings();
	const auto currents = CoverageDataset::CurrentDisplayTimeStatus();
	if (currents.withoutRecord > 0)
	{
		const auto span = CoverageDataset::DisplayTimeSpan();
		const std::string records = span ? " (records " + s100::coverage::formatWlaDateTime(span->first) + " to "
			+ s100::coverage::formatWlaDateTime(span->second) + " UTC)" : std::string();
		texts.push_back("S-111 not shown: no record at "
			+ (display.time ? s100::coverage::formatWlaDateTime(*display.time) + " UTC" : std::string("the system clock")) + records);
	}
	if (currents.firstRecordShown)
	{
		texts.push_back("S-111 at its first record, " + s100::coverage::formatWlaDateTime(*currents.firstRecordShown)
			+ " UTC: no record at the system clock");
	}
	if (display.time && currents.datasets > currents.withoutRecord)
	{
		texts.push_back("S-111 at " + s100::coverage::formatWlaDateTime(*display.time) + " UTC, not the system clock");
	}
	if (wlaOn)
	{
		if (status.applied > 0)
		{
			texts.push_back(s100::coverage::wlaIndication(settings.adjustment.wla).value_or(""));
		}
		if (!CoverageDataset::WaterLevelTimeSpan())
		{
			texts.push_back("Water level needs S-104");
		}
		if (status.issues.contains(WlaIssue::IncompatibleDatums))
		{
			texts.push_back(settings.adjustment.ignoreIncompatibleDatums ? "Incompatible datums (ignored for testing)"
				: "Incompatible datums: S-102 " + s100::coverage::verticalDatumName(status.s102Datum) + ", S-104 "
					+ s100::coverage::verticalDatumName(status.s104Datum));
		}
		if (status.issues.contains(WlaIssue::TimeNotCovered))
		{
			texts.push_back("No water level: S-104 does not cover this time");
		}
	}
	if (settings.adjustment.uncertainty)
	{
		texts.push_back("Depths less vertical uncertainty");
	}

	const int oldMode = pDC->SetBkMode(OPAQUE);
	const COLORREF oldBack = pDC->SetBkColor(RGB(255, 255, 255));
	const COLORREF oldText = pDC->SetTextColor(RGB(0, 0, 0));
	int y = rect.bottom - 24;
	for (auto text = texts.rbegin(); text != texts.rend(); ++text)
	{
		if (text->empty()) continue;
		const std::wstring line = DatasetManagerUi::Widen(*text);
		pDC->TextOutW(rect.left + 8, y, line.c_str(), static_cast<int>(line.size()));
		y -= 20;
	}
	pDC->SetTextColor(oldText);
	pDC->SetBkColor(oldBack);
	pDC->SetBkMode(oldMode);
}

// The coverage pick report (opens100-web viewer-ol pick-report-view): a mark at the picked point
// and, beside it, a section per dataset with its values (S-98 D-2 item 3b where WLA applies).
void COpenS100View::DrawCoveragePickReport(CDC* pDC, const CRect& rect)
{
	if (coveragePick.empty())
	{
		return;
	}
	double x = coveragePickAt.lon;
	double y = coveragePickAt.lat;
	projection(x, y);
	long px = 0;
	long py = 0;
	theApp.gisLib->WorldToDevice(x, y, &px, &py);

	std::vector<std::pair<std::wstring, bool>> lines;   // text, heading
	for (const auto& section : coveragePick)
	{
		lines.emplace_back(DatasetManagerUi::Widen(section.product + "  " + section.dataset), true);
		if (!section.title.empty())
		{
			lines.emplace_back(DatasetManagerUi::Widen(section.title), false);
		}
		for (const auto& [name, value] : section.rows)
		{
			lines.emplace_back(DatasetManagerUi::Widen(name + ": " + value), false);
		}
	}

	CFont* oldFont = static_cast<CFont*>(pDC->SelectStockObject(DEFAULT_GUI_FONT));
	const int lineHeight = pDC->GetTextExtent(L"Ag", 2).cy + 2;
	int width = 0;
	for (const auto& [text, heading] : lines)
	{
		width = (std::max)(width, static_cast<int>(pDC->GetTextExtent(text.c_str(), static_cast<int>(text.size())).cx));
	}
	const int pad = 6;
	CRect box(0, 0, width + 2 * pad, static_cast<int>(lines.size()) * lineHeight + 2 * pad);
	// Below and right of the point, moved back inside the view where it would leave it.
	box.OffsetRect(px + 12, py + 12);
	if (box.right > rect.right) box.OffsetRect(-(box.Width() + 24), 0);
	if (box.bottom > rect.bottom) box.OffsetRect(0, -(box.Height() + 24));
	box.OffsetRect((std::max)(0L, rect.left - box.left), (std::max)(0L, rect.top - box.top));

	CPen pen(PS_SOLID, 2, RGB(255, 0, 255));
	CPen* oldPen = pDC->SelectObject(&pen);
	pDC->MoveTo(px - 8, py);
	pDC->LineTo(px + 9, py);
	pDC->MoveTo(px, py - 8);
	pDC->LineTo(px, py + 9);
	pDC->SelectObject(oldPen);

	pDC->FillSolidRect(box, RGB(255, 255, 255));
	CBrush frame(RGB(96, 96, 96));
	pDC->FrameRect(box, &frame);
	const int oldMode = pDC->SetBkMode(TRANSPARENT);
	int ty = box.top + pad;
	for (const auto& [text, heading] : lines)
	{
		pDC->SetTextColor(heading ? RGB(0, 70, 140) : RGB(0, 0, 0));
		pDC->TextOutW(box.left + pad, ty, text.c_str(), static_cast<int>(text.size()));
		ty += lineHeight;
	}
	pDC->SetBkMode(oldMode);
	pDC->SelectObject(oldFont);
}

void COpenS100View::DrawFromInvalidate(CDC* pDC, CRect& rect)
{
	HDC hdc = pDC->GetSafeHdc();

	DrawZoomArea(pDC);
	routePlan.Draw(*theApp.gisLib, hdc, rect);
	manualUpdates.Draw(*theApp.gisLib, hdc);
	DrawPickReport(hdc);
	DrawCoveragePickReport(pDC, rect);
	DrawChartFurniture(hdc);
	DrawLegend(hdc);

	
}

Layer* COpenS100View::GetCurrentLayer()
{
	return theApp.m_pDockablePaneLayerManager.pDlg->GetSelectedLayer();
}

BOOL COpenS100View::OnMouseWheel(UINT nFlags, short zDelta, CPoint pt)
{
	if ((CWnd*)this != GetFocus())
	{
		return TRUE;
	}

	// When raising the mouse, => Zoom in.
	if (zDelta > 0)
	{
		theApp.gisLib->ZoomIn(ZOOM_FACTOR, m_ptCurrent.x, m_ptCurrent.y);
		theApp.gisLib->AdjustScreenMap();
		if (theApp.gisLib2) {
			theApp.gisLib2->ZoomIn(ZOOM_FACTOR, m_ptCurrent.x, m_ptCurrent.y);
			theApp.gisLib2->AdjustScreenMap();
		}
	}
	// When you lower the mouse wheel => Zoom out.
	else
	{
		theApp.gisLib->ZoomOut(ZOOM_FACTOR, m_ptCurrent.x, m_ptCurrent.y);
		theApp.gisLib->AdjustScreenMap();
		if (theApp.gisLib2) {
			theApp.gisLib2->ZoomOut(ZOOM_FACTOR, m_ptCurrent.x, m_ptCurrent.y);
			theApp.gisLib2->AdjustScreenMap();
		}
	}

	MapRefresh();

	m_strFormatedScale = CString(theApp.gisLib->GetScaler()->GetFormattedScale().c_str());
	ShowViewStatus();

	return CView::OnMouseWheel(nFlags, zDelta, pt);
}

void COpenS100View::DrawPickReport(HDC& _hdc, int offsetX, int offsetY)
{
	if (encPick == nullptr)
	{
		return;
	}

	auto frPick = encPick->GetFeatureType(pugi::as_utf8(featurePick));
	if (!frPick || frPick->IsNoGeometry())
	{
		return;
	}

	// A layer of its own over the map: the geometry in red, and the vertices of an S-101 feature.
	auto scaler = theApp.gisLib->GetScaler();
	auto& frame = GISLibrary::SkiaViewFrame::Shared();
	if (!frame.Begin(*scaler))
	{
		return;
	}
	if (auto* renderer = frame.Renderer(nullptr))
	{
		GISLibrary::DrawFeatureHighlight(*renderer, *scaler, frPick->GetGeometry(), static_cast<float>(offsetX), static_cast<float>(offsetY));
		if (encPick->GetProductNumber() == 101)
		{
			s100EditRender.Set((S101Cell*)encPick, scaler, (R_FeatureRecord*)frPick, renderer);
			s100EditRender.ShowPoint();
			s100EditRender.renderer = nullptr;
		}
	}
	frame.End(&SharedDeviceContextTarget(_hdc));
}

void COpenS100View::UpdateLegend()
{
	if (!legendOn || !theApp.gisLib)
	{
		return;
	}
	auto scaler = theApp.gisLib->GetScaler();
	// The ENC in use at the position: the topmost that has data there.
	double x = legendLon;
	double y = legendLat;
	projection(x, y);
	long deviceX = 0;
	long deviceY = 0;
	scaler->WorldToDevice(x, y, &deviceX, &deviceY);
	const auto area = GISLibrary::pickArea(*scaler, deviceX, deviceY);
	S100SpatialObject* chart = nullptr;
	auto& layers = theApp.gisLib->GetLayerManager()->layers;
	for (auto layer = layers.rbegin(); layer != layers.rend() && !chart; ++layer)
	{
		if (!*layer || !(*layer)->IsOn())
		{
			continue;
		}
		for (const auto& picked : GISLibrary::PickFeatures(*layer, area))
		{
			if (picked.dataset && picked.dataset->GetProductNumber() == 101 && !picked.features.empty())
			{
				chart = picked.dataset;
				break;
			}
		}
	}
	GISLibrary::LegendDisplay display;
	display.scale = scaler->GetCurrentScale();
	display.safetyContour = ENCCommon::SAFETY_CONTOUR;
	display.projection = GISLibrary::ProjectionNameOf(GetMapProjection());
	legend = GISLibrary::ChartLegendOf(chart, legendLon, legendLat, display);
}

namespace
{
	// Where the Chart 1 datasets are looked for: where they are installed, then the sample data
	// of a source tree.
	std::vector<GISLibrary::Chart1Page> Chart1Pages()
	{
		for (const wchar_t* folder : { L"..\\ProgramData\\Chart1", L"..\\SampleData\\chart1" })
		{
			auto pages = GISLibrary::Chart1PagesIn(folder);
			if (!pages.empty())
			{
				return pages;
			}
		}
		return {};
	}
}

void COpenS100View::UpdateStatusReportMenu()
{
	if (!theApp.systemDatabase)
	{
		AfxMessageBox(L"The System Database is not open: there is nothing to report.");
		return;
	}
	const s100::route::Route* route = routePlan.CurrentRoute();
	const UINT alongRoute = (route && route->size() >= 2) ? 0 : MF_GRAYED;
	CMenu menu;
	menu.CreatePopupMenu();
	menu.AppendMenu(MF_STRING, 1, L"ENC Update Status Report: System Database");
	menu.AppendMenu(MF_STRING | alongRoute, 2, L"ENC Update Status Report: along the route");
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, 3, L"ENP Update Status Report: System Database");
	menu.AppendMenu(MF_STRING | alongRoute, 4, L"ENP Update Status Report: along the route");

	CPoint at;
	::GetCursorPos(&at);
	CRect window;
	GetWindowRect(&window);
	if (!window.PtInRect(at))
	{
		at = window.TopLeft() + CSize(40, 40);
	}
	const UINT chosen = static_cast<UINT>(menu.TrackPopupMenu(TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN, at.x, at.y, this));
	if (chosen < 1 || chosen > 4)
	{
		return;
	}
	const auto kind = chosen <= 2 ? s100::sdb::UpdateReportKind::Enc : s100::sdb::UpdateReportKind::Enp;
	try
	{
		CWaitCursor wait;
		ShowUpdateStatusReport(this, theApp.systemDatabase->database(), theApp.systemDatabase->store(), kind, chosen % 2 == 0 ? route : nullptr,
			ENCCommon::ROUTE_CHECK_DISTANCE);
	}
	catch (const std::exception& error)
	{
		AfxMessageBox(CString(L"The report could not be made: ") + CString(CA2W(error.what(), CP_UTF8)));
	}
}

void COpenS100View::Chart1Menu()
{
	const auto pages = Chart1Pages();
	if (pages.empty())
	{
		AfxMessageBox(L"No ECDIS Chart 1 datasets were found.\n\n"
			L"Copy the Chart 1 datasets of the IHO S-164 test data (101AA005C1AB1.000 and the others) to ProgramData\\Chart1.");
		return;
	}
	CMenu menu;
	menu.CreatePopupMenu();
	const UINT first = 1;
	for (std::size_t i = 0; i < pages.size(); i++)
	{
		if (pages[i].colourTest && i > 0)
		{
			menu.AppendMenu(MF_SEPARATOR);
		}
		const std::wstring text = pugi::as_wide(pages[i].title + "\t" + pages[i].name);
		const bool open = std::filesystem::path(chart1Open) == std::filesystem::absolute(pages[i].path);
		menu.AppendMenu(MF_STRING | (open ? MF_CHECKED : 0), first + static_cast<UINT>(i), text.c_str());
	}
	const UINT close = first + static_cast<UINT>(pages.size());
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING | (chart1Open.empty() ? MF_GRAYED : 0), close, L"Close ECDIS Chart 1");

	CPoint at;
	::GetCursorPos(&at);
	CRect window;
	GetWindowRect(&window);
	if (!window.PtInRect(at))
	{
		at = window.TopLeft() + CSize(40, 40);
	}
	const UINT chosen = static_cast<UINT>(menu.TrackPopupMenu(TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN, at.x, at.y, this));
	if (chosen == close)
	{
		CloseChart1();
	}
	else if (chosen >= first && chosen < close)
	{
		OpenChart1Page(std::filesystem::absolute(pages[chosen - first].path).wstring());
	}
}

void COpenS100View::OpenChart1Page(const std::wstring& path)
{
	if (!theApp.gisLib || path == chart1Open)
	{
		return;
	}
	// The view the mariner was at is kept for when Chart 1 is closed.
	if (!chart1ViewKept)
	{
		theApp.gisLib->GetMap(&chart1ViewBefore);
		chart1ViewKept = true;
	}
	if (!chart1Open.empty())
	{
		theApp.gisLib->DeleteLayer(chart1Open);
		chart1Open.clear();
	}
	CWaitCursor wait;
	if (!theApp.gisLib->AddLayer(path))
	{
		theApp.m_pDockablePaneLayerManager.UpdateList();
		MapRefresh();
		AfxMessageBox((L"The Chart 1 dataset could not be read:\n" + path).c_str());
		return;
	}
	chart1Open = path;
	theApp.m_pDockablePaneLayerManager.UpdateList();

	auto* layers = theApp.gisLib->GetLayerManager();
	Layer* layer = layers->LayerCount() > 0 ? layers->GetLayer(layers->LayerCount() - 1) : nullptr;
	if (layer)
	{
		// The page fills the view at the scale it is made for (S-98 18.6.1).
		MBR area = layer->GetMBR();
		if (area.IsEmpty())
		{
			area.Extent(0.001);
		}
		theApp.gisLib->SetMap(area);
		int optimum = 0;
		if (auto* dataset = dynamic_cast<S100SpatialObject*>(layer->m_spatialObject))
		{
			for (const auto& coverage : s100::alert::AlertCoverageOf(*dataset))
			{
				optimum = optimum == 0 ? coverage.scale : (std::min)(optimum, coverage.scale);
			}
		}
		if (optimum > 0)
		{
			theApp.gisLib->SetScale(optimum);
		}
	}
	MapRefresh();
}

void COpenS100View::CloseChart1()
{
	if (!theApp.gisLib || chart1Open.empty())
	{
		return;
	}
	theApp.gisLib->DeleteLayer(chart1Open);
	chart1Open.clear();
	theApp.m_pDockablePaneLayerManager.UpdateList();
	if (chart1ViewKept)
	{
		theApp.gisLib->SetMap(chart1ViewBefore);
		chart1ViewKept = false;
	}
	MapRefresh();
}

void COpenS100View::DrawLegend(HDC& _hdc)
{
	if (!legendOn || !theApp.gisLib)
	{
		return;
	}
	auto scaler = theApp.gisLib->GetScaler();
	auto& frame = GISLibrary::SkiaViewFrame::Shared();
	if (!frame.Begin(*scaler))
	{
		return;
	}
	if (auto* renderer = frame.Renderer(nullptr))
	{
		GISLibrary::DrawChartLegend(*renderer, *scaler, legend, legendLon, legendLat);
	}
	frame.End(&SharedDeviceContextTarget(_hdc));
}

void COpenS100View::DrawChartFurniture(HDC& _hdc)
{
	if (!theApp.gisLib)
	{
		return;
	}
	auto scaler = theApp.gisLib->GetScaler();
	// The symbol and the colours are those of the ENC portrayal catalogue, in the palette in use.
	auto* catalogues = theApp.gisLib->GetCatalogManager();
	PortrayalCatalogue* portrayal = catalogues ? catalogues->getPC("S-101") : nullptr;
	static GISLibrary::ChartFurnitureStyle style;
	static std::string styleOf;
	static PortrayalCatalogue* styleFrom = nullptr;
	if (!portrayal)
	{
		style = {};
		styleOf.clear();
	}
	else if (const std::string palette = portrayal->GetCurrentPaletteName(); styleFrom != portrayal || styleOf != palette)
	{
		s100::render::ColorPalette colours;
		style = colours.Read(*portrayal, palette) ? GISLibrary::ChartFurnitureStyleOf(colours) : GISLibrary::ChartFurnitureStyle{};
		style.northArrowSymbol = "NORTHAR1";
		styleOf = palette;
	}
	styleFrom = portrayal;

	auto& frame = GISLibrary::SkiaViewFrame::Shared();
	if (!frame.Begin(*scaler))
	{
		return;
	}
	if (auto* renderer = frame.Renderer(portrayal))
	{
		GISLibrary::DrawScaleBar(*renderer, *scaler, style);
		GISLibrary::DrawNorthArrow(*renderer, *scaler, style);
		// While the chart is not that of today, it says so (S-98 11.7.2).
		GISLibrary::DrawViewingDateIndication(*renderer, *scaler,
			GISLibrary::ViewingDateIndication(GISLibrary::CurrentViewingDates(), GISLibrary::TodayDate()));
		if (blackAdjustOn)
		{
			GISLibrary::DrawBlackAdjustSymbol(*renderer, *scaler);
		}
	}
	frame.End(&SharedDeviceContextTarget(_hdc));
}

void COpenS100View::ClearPickReport()
{
	SetPick();
	coveragePick.clear();
}

void COpenS100View::PickReport(CPoint _point)
{
	// The coverage values under the point, from every coverage drawn there, whichever layer is selected.
	{
		double lon = 0;
		double lat = 0;
		theApp.gisLib->DeviceToWorld(_point.x, _point.y, &lon, &lat);
		inverseProjection(lon, lat);
		const bool shown = !coveragePick.empty();
		coveragePickAt = { .lon = lon, .lat = lat };
		coveragePick = GISLibrary::CoverageDataset::PickAllAt(coveragePickAt);
		if (shown || !coveragePick.empty())
		{
			Invalidate(FALSE);
		}
	}

	auto layerCount = theApp.gisLib->GetLayerManager()->LayerCount();

	if (1 == layerCount)
	{
		PickReport(_point, 0);
	}
	else
	{
		auto selectedLayerIndex = theApp.m_pDockablePaneLayerManager.pDlg->GetSelectedLayerIndex();

		if (selectedLayerIndex < 0 || selectedLayerIndex >> theApp.gisLib->GetLayerManager()->LayerCount())
		{
			return;
		}

		PickReport(_point, selectedLayerIndex);
	}
}

void COpenS100View::PickReport(CPoint _point, int layerIndex)
{
	const auto area = GISLibrary::pickArea(*theApp.gisLib->GetScaler(), _point.x, _point.y);
	const auto datasets = GISLibrary::PickFeatures(theApp.gisLib->GetLayerManager()->GetLayer(layerIndex), area);

	// The list inserts at its top: from the bottom dataset up, so that the topmost is listed first.
	bool first = true;
	for (auto dataset = datasets.rbegin(); dataset != datasets.rend(); ++dataset)
	{
		std::vector<GISLibrary::SelectionRow> rows;
		for (const auto& feature : dataset->features)
		{
			rows.push_back(GISLibrary::SelectionRowOf(*dataset->dataset, feature));
		}
		theApp.m_DockablePaneCurrentSelection.UpdateListTest(rows, dataset->dataset, !first);
		first = false;
	}
}

void COpenS100View::ESC()
{
	SetPick();
	coveragePick.clear();

	MapRefresh(); 
}

namespace
{
	// The timer that sails the simulated own ship of a monitored route.
	constexpr UINT_PTR kRouteMonitorTimer = 0x5201;
	constexpr UINT kRouteMonitorTimerMilliseconds = 200;
}

void COpenS100View::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent == kRouteMonitorTimer)
	{
		if (!routePlan.Monitoring())
		{
			KillTimer(kRouteMonitorTimer);
		}
		else if (routePlan.Tick(kRouteMonitorTimerMilliseconds / 1000.0))
		{
			Invalidate(FALSE);
		}
		return;
	}
	CView::OnTimer(nIDEvent);
}

void COpenS100View::OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags)
{
	// Escape, Enter and Backspace are those of a manual update while one is added.
	if (manualUpdates.Key(*theApp.gisLib, *this, nChar))
	{
		CView::OnKeyDown(nChar, nRepCnt, nFlags);
		return;
	}
	switch (nChar)
	{
	case VK_LEFT:
		theApp.gisLib->MoveMap(-10, 0);
		MapRefresh();
		break;
	case VK_RIGHT:
		theApp.gisLib->MoveMap(10, 0);
		MapRefresh();
		break;
	case VK_UP:
		theApp.gisLib->MoveMap(0, -10);
		MapRefresh();
		break;
	case VK_DOWN:
		theApp.gisLib->MoveMap(0, 10);
		MapRefresh();
		break;
	case VK_ESCAPE:
		if (routePlan.Key(*theApp.gisLib, s100::route::RouteEditKey::Escape))
		{
			Invalidate(FALSE);
			break;
		}
		ESC();
		break;
	case VK_BACK:
		if (routePlan.Key(*theApp.gisLib, s100::route::RouteEditKey::Backspace))
		{
			Invalidate(FALSE);
		}
		break;
	case 'R':
		// R lays a route (or stops laying it); with Shift the route is taken off.
		if (::GetKeyState(VK_SHIFT) < 0)
		{
			routePlan.Clear(*theApp.gisLib);
		}
		else
		{
			routePlan.ToggleLaying(*theApp.gisLib);
		}
		Invalidate(FALSE);
		break;
	case 'E':
		// E lists the manual updates: the symbols to add, and those there are.
		manualUpdates.Menu(*theApp.gisLib, *this);
		break;
	case '1':
		// 1 lists the pages of ECDIS Chart 1 and the colour test diagram.
		Chart1Menu();
		break;
	case 'S':
		// S lists the Update Status Reports.
		UpdateStatusReportMenu();
		break;
	case 'B':
		// B shows the black-adjust symbol and takes it off.
		blackAdjustOn = !blackAdjustOn;
		Invalidate(FALSE);
		break;
	case 'L':
		// L shows the legend of the chart where the pointer is; with Shift it is taken off.
		if (::GetKeyState(VK_SHIFT) < 0)
		{
			legendOn = false;
			legend.clear();
		}
		else if (theApp.gisLib)
		{
			CRect client;
			GetClientRect(&client);
			const CPoint at = client.PtInRect(m_ptCurrent) ? m_ptCurrent : client.CenterPoint();
			theApp.gisLib->GetScaler()->DeviceToWorld(at.x, at.y, &legendLon, &legendLat);
			inverseProjection(legendLon, legendLat);
			legendOn = true;
			UpdateLegend();
		}
		Invalidate(FALSE);
		break;
	case 'U':
		// U turns the Uncertainty selector of the route check on and off.
		if (routePlan.HasRoute())
		{
			ENCCommon::ROUTE_CHECK_UNCERTAINTY = !ENCCommon::ROUTE_CHECK_UNCERTAINTY;
			Invalidate(FALSE);
		}
		break;
	case 'M':
		// M sails the route with a simulated own ship and monitors it; M again stops.
		if (routePlan.ToggleMonitoring(*theApp.gisLib))
		{
			if (routePlan.Monitoring())
			{
				SetTimer(kRouteMonitorTimer, kRouteMonitorTimerMilliseconds, nullptr);
			}
			else
			{
				KillTimer(kRouteMonitorTimer);
			}
			Invalidate(FALSE);
		}
		break;
	case VK_ADD:
		MapPlus();
		MapRefresh();
		break;
	case VK_SUBTRACT:
		MapMinus();
		MapRefresh();
		break;
	case VK_PRIOR:
		theApp.gisLib->ZoomIn(ZOOM_FACTOR);
		MapRefresh();
		break;
	case VK_NEXT:
		theApp.gisLib->ZoomOut(ZOOM_FACTOR);
		MapRefresh();
		break;
	case VK_HOME:
		MapTurnLeft();
		break;
	case VK_END:
		MapTurnRight();
		break;
	case VK_F1:
		PointFeatureList();
		break;
	case VK_F2:
		LineFeatureList();
		break;
	case VK_F3:
		AreaFeatureList();
		break;
	case VK_F4:
		//CopyLayer();
		//TestGISLibrary::TestCreateNewCode();
		theApp.gisLib->GetLayerManager()->SetS100Scale(80000);
		break;
	case VK_F5:
		TestGISLibrary::TestSave();
		break;
	case VK_F6:
		TestGISLibrary::TestSave();
		break;
	case VK_DELETE:
		if (routePlan.Key(*theApp.gisLib, s100::route::RouteEditKey::Delete))
		{
			Invalidate(FALSE);
			break;
		}
		DeleteSelectedFeature();
		MapRefresh();
		break;
	case 'N':
		TestGISLibrary::CreateNewLayer();
		theApp.m_pDockablePaneLayerManager.UpdateList();
		MapRefresh();
		break;
	case 'C':
		TestGISLibrary::CopySelectedFeatureToNewLayer();
		theApp.m_pDockablePaneLayerManager.UpdateList();
		MapRefresh();
		break;
	case 'O':
		TestGISLibrary::OffFeature();
		MapRefresh();
		break;
	}

	CView::OnKeyDown(nChar, nRepCnt, nFlags);
}

void COpenS100View::PointFeatureList()
{
	if (theApp.gisLib)
	{
		auto fc = theApp.gisLib->GetCatalogManager()->getFC("S-101");
		std::vector<FeatureType*> features;
		fc->GetPointFeatures(features);

		OutputDebugString(L"Name, Code, Definition, Alias\n");

		for (auto i = features.begin(); i != features.end(); i++)
		{
			CString name = (*i)->GetNameW().c_str();
			CString code = (*i)->GetCodeW().c_str();
			CString definition = (*i)->GetDefinitionW().c_str();
			auto alias = (*i)->GetAlias();

			CString str;
			str.Format(L"%s, %s, %s, ", name, code, definition);

			int cntAlias = (*i)->GetAliasCount();
			for (int j = 0; j < cntAlias; j++) {
				if (j == 0)
				{
					str.AppendFormat(L"%s", (*i)->GetAliasW(j).c_str());
				}
				else
				{
					str.AppendFormat(L";%s", (*i)->GetAliasW(j).c_str());
				}
			}

			OutputDebugString(str + L"\n");
		}
	}
}

void COpenS100View::LineFeatureList()
{
	if (theApp.gisLib)
	{
		auto fc = theApp.gisLib->GetCatalogManager()->getFC();
		std::vector<FeatureType*> features;
		fc->GetLineFeatures(features);

		OutputDebugString(L"Name, Code, Definition, Alias\n");

		for (auto i = features.begin(); i != features.end(); i++)
		{
			CString name = (*i)->GetNameW().c_str();
			CString code = (*i)->GetCodeW().c_str();
			CString definition = (*i)->GetDefinitionW().c_str();
			auto alias = (*i)->GetAlias();

			CString str;
			str.Format(L"%s, %s, %s, ", name, code, definition);

			int cntAlias = (*i)->GetAliasCount();
			for (int j = 0; j < cntAlias; j++) {
				if (j == 0)
				{
					str.AppendFormat(L"%s", (*i)->GetAliasW(j).c_str());
				}
				else
				{
					str.AppendFormat(L";%s", (*i)->GetAliasW(j).c_str());
				}
			}

			OutputDebugString(str + L"\n");
		}
	}
}

void COpenS100View::AreaFeatureList()
{
	if (theApp.gisLib)
	{
		auto fc = theApp.gisLib->GetCatalogManager()->getFC();
		std::vector<FeatureType*> features;
		fc->GetAreaFeatures(features);

		OutputDebugString(L"Name, Code, Definition, Alias\n");

		for (auto i = features.begin(); i != features.end(); i++)
		{
			CString name = (*i)->GetNameW().c_str();
			CString code = (*i)->GetCodeW().c_str();
			CString definition = (*i)->GetDefinitionW().c_str();
			auto alias = (*i)->GetAlias();

			CString str;
			str.Format(L"%s, %s, %s, ", name, code, definition);

			int cntAlias = (*i)->GetAliasCount();
			for (int j = 0; j < cntAlias; j++) {
				if (j == 0)
				{
					str.AppendFormat(L"%s", (*i)->GetAliasW(j).c_str());
				}
				else
				{
					str.AppendFormat(L";%s", (*i)->GetAliasW(j).c_str());
				}
			}

			OutputDebugString(str + L"\n");
		}
	}
}

void COpenS100View::CopyLayer()
{
	auto layer1 = (S100Layer*)theApp.gisLib->GetLayer(0);
	auto layer2 = (S100Layer*)theApp.gisLib->GetLayer(1);

	auto enc1 = (S101Cell*)layer1->GetSpatialObject();
	auto enc2 = (S101Cell*)layer2->GetSpatialObject();

	S101Creator creator(layer1->GetFeatureCatalog(), enc1);

	auto enc2Features = enc2->GetVecFeature();
	for (auto i = enc2Features.begin(); i != enc2Features.end(); i++)
	{
		auto feature = *i;
		auto newFeature = creator.AddFeature(std::wstring(enc2->m_dsgir.GetFeatureCode(feature->GetNumericCode())));
		if (feature->geometry)
		{
			unsigned char* wkb = nullptr;
			int sizeWKB = 0;
			if (feature->geometry->ExportToWkb(&wkb, &sizeWKB))
			{
				if (feature->geometry->GetType() == SGeometryType::Point)
				{
					creator.SetPointGeometry(newFeature, wkb, sizeWKB);
				}
			}
		}
	}

	enc1->Save(L"..\\TEMP\\edit.000");
}

void COpenS100View::DeleteSelectedFeature()
{
	auto key = theApp.m_DockablePaneCurrentSelection.pDlg->GetSelectedRecordName();
	RecordName selectedRecordName(key);
	s101Creator->DeleteFeature(selectedRecordName.RCID);
	theApp.gisLib->S101RebuildPortrayal();
	theApp.m_DockablePaneCurrentSelection.RemoveAll();
	SetPick(nullptr, nullptr);
}

void COpenS100View::SetPick(S100SpatialObject* enc, std::wstring featureID)
{
	encPick = enc;
	featurePick = featureID;
	
	if (enc && enc->GetProductNumber() == 101)
	{
		if (s101Creator == nullptr)
			s101Creator = new S101Creator((S101Cell*)enc);
		s101Creator->Set(theApp.gisLib->GetCatalogManager()->getFC(), (S101Cell*)enc);
	}
	//else
	//{
	//	s101Creator->Set(nullptr, nullptr);
	//}
}


std::wstring COpenS100View::utf8_to_wstring(const std::string& str) {
#ifdef _WIN32
	int size_needed = MultiByteToWideChar(CP_UTF8, 0, str.c_str(), (int)str.size(), NULL, 0);
	std::wstring wstrTo(size_needed, 0);
	MultiByteToWideChar(CP_UTF8, 0, str.c_str(), (int)str.size(), &wstrTo[0], size_needed);
	return wstrTo;
#else
	std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> converter;
	return converter.from_bytes(str);
#endif
}

std::string COpenS100View::wstring_to_utf8(const std::wstring& wstr) {
#ifdef _WIN32
	int size_needed = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), (int)wstr.size(), NULL, 0, NULL, NULL);
	std::string strTo(size_needed, 0);
	WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), (int)wstr.size(), &strTo[0], size_needed, NULL, NULL);
	return strTo;
#else
	std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> converter;
	return converter.to_bytes(wstr);
#endif
}

void COpenS100View::print_utf8(const std::string& str) {
#ifdef _WIN32
	// Windows console doesn't handle UTF-8 well by default, so we convert to wide string
	std::wcout << utf8_to_wstring(str);
#else
	// On Unix-like systems, UTF-8 output is usually well supported
	std::cout << str;
#endif
}

void COpenS100View::debug_print_utf8(const std::string& str) {
#ifdef _WIN32
	// Windows console doesn't handle UTF-8 well by default, so we convert to wide string
	OutputDebugStringW(utf8_to_wstring(str).c_str());
#else
	// On Unix-like systems, UTF-8 output is usually well supported
	std::cerr << str;
#endif
}

//std::wstring COpenS100View::utf8_to_wstring(const std::string& str) {
//	std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> converter;
//	return converter.from_bytes(str);
//}
//
//std::string COpenS100View::wstring_to_utf8(const std::wstring& wstr) {
//	std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> converter;
//	return converter.to_bytes(wstr);
//}
//
//void COpenS100View::print_utf8(const std::string& str) {
//#ifdef _WIN32
//	// Windows console doesn't handle UTF-8 well by default, so we convert to wide string
//	std::wcout << utf8_to_wstring(str);
//#else
//	// On Unix-like systems, UTF-8 output is usually well supported
//	std::cout << str;
//#endif
//}


void COpenS100View::OnInitialUpdate()
{
	CView::OnInitialUpdate();

	theApp.m_pDockablePaneLayerManager.UpdateList();


	TranslationPackageType* translationPackage = new TranslationPackageType;
	if (translationPackage->LoadFromFile("..\\pizza_fc_de.xml"))
	{
		debug_print_utf8("Language: " + translationPackage->Language + "\n");
		debug_print_utf8("Issue Date: " + translationPackage->IssueDate + "\n");
		debug_print_utf8("Issue Time: " + translationPackage->IssueTime + "\n");
		/*print_utf8("Responsible Party: " + translationPackage->ResponsibleParty + "\n");*/

		for (const auto& sourceFile : translationPackage->SourceFiles) {
			debug_print_utf8("Source File Identifier: " + sourceFile.Header.ResourceIdentifier + "\n");
			for (const auto& id : sourceFile.Header.Identifications) {
				debug_print_utf8("  Path: " + id.Path + ", Value: " + id.Value + "\n");
			}
			for (const auto& item : sourceFile.TranslationItems) {
				debug_print_utf8("  Translation Item Path: " + item.Path + "\n");
				debug_print_utf8("    Original: " + item.Original + "\n");
				debug_print_utf8("    Status: " + item.ItemStatus.toString() + "\n");
				debug_print_utf8("    Translation: " + item.Translation + "\n");
			}
		}
	}
	else {
		debug_print_utf8("Failed to load language pack.\n");
	}

}
