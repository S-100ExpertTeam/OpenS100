#include "pch.h"
#include "framework.h"
#include "afxwinappex.h"
#include "afxdialogex.h"
#include "OpenS100.h"
#include "../GISLibrary/SystemDatabaseSession.h"
#include "MainFrm.h"
#include "OpenS100Doc.h"
#include "OpenS100View.h"

#include "../GeoMetryLibrary/ENCCommon.h"
#include "../GeoMetryLibrary/GeoCommonFuc.h"

#include "../GISLibrary/GISLibrary.h"

#include "../PortrayalCatalogue/PortrayalCatalogue.h"

#include "../FeatureCatalog/S100_TM_Instant.h"

#define _CRTDBG_MAP_ALLOC
#include <cstdlib>
#include <crtdbg.h>
#include <direct.h>
#include <fstream>
#include <iostream>
#include <filesystem>

#ifdef _DEBUG
#define DBG_NEW new ( _NORMAL_BLOCK , __FILE__ , __LINE__ )
#else
#define DBG_NEW new
#endif

#ifdef _DEBUG

#define new DEBUG_NEW

#undef THIS_FILE

static char THIS_FILE[] = __FILE__;

#endif


BEGIN_MESSAGE_MAP(COpenS100App, CWinAppEx)
	ON_COMMAND(ID_APP_ABOUT, &COpenS100App::OnAppAbout)
	ON_COMMAND(ID_FILE_NEW, &CWinAppEx::OnFileNew)
	ON_COMMAND(ID_FILE_OPEN, &CWinAppEx::OnFileOpen)
	ON_COMMAND(ID_FILE_PRINT_SETUP, &CWinAppEx::OnFilePrintSetup)
END_MESSAGE_MAP()

COpenS100App::COpenS100App() noexcept
{
	m_bHiColorIcons = TRUE;
	pView = nullptr;

	m_dwRestartManagerSupportFlags = AFX_RESTART_MANAGER_SUPPORT_ALL_ASPECTS;
#ifdef _MANAGED
	System::Windows::Forms::Application::SetUnhandledExceptionMode(System::Windows::Forms::UnhandledExceptionMode::ThrowException);
#endif
	
	SetAppID(_T("OpenS100.AppID.NoVersion"));
}


COpenS100App::~COpenS100App()
{
	delete gisLib;
	gisLib = nullptr;

	if (gisLib2) {
		delete gisLib2;
		gisLib2 = nullptr;
	}
}

COpenS100App theApp;


BOOL COpenS100App::InitInstance()
{

	INITCOMMONCONTROLSEX InitCtrls;
	InitCtrls.dwSize = sizeof(InitCtrls);
	InitCtrls.dwICC = ICC_WIN95_CLASSES;
	InitCommonControlsEx(&InitCtrls);

	CWinAppEx::InitInstance();


	if (!AfxOleInit())
	{
		AfxMessageBox(IDP_OLE_INIT_FAILED);
		return FALSE;
	}

	AfxEnableControlContainer();

	EnableTaskbarInteraction(FALSE);

	SetRegistryKey(_T("create by local application"));
	LoadStdProfileSettings(4);  


	CWinAppEx::CleanState();


	InitContextMenuManager();

	InitKeyboardManager();

	InitTooltipManager();
	CMFCToolTipInfo ttParams;
	ttParams.m_bVislManagerTheme = TRUE;
	theApp.GetTooltipManager()->SetTooltipParams(AFX_TOOLTIP_TYPE_ALL,
		RUNTIME_CLASS(CMFCToolTipCtrl), &ttParams);

	CSingleDocTemplate* pDocTemplate;
	pDocTemplate = new CSingleDocTemplate(
		IDR_MAINFRAME,
		RUNTIME_CLASS(COpenS100Doc),
		RUNTIME_CLASS(CMainFrame),       
		RUNTIME_CLASS(COpenS100View));
	if (!pDocTemplate)
		return FALSE;
	AddDocTemplate(pDocTemplate);


	CCommandLineInfo cmdInfo;
	ParseCommandLine(cmdInfo);



	if (!ProcessShellCommand(cmdInfo))
		return FALSE;
	 
	
	m_pMainWnd->SetWindowTextW(L"OpenS100");

	m_pMainWnd->ShowWindow(SW_SHOW);
	m_pMainWnd->UpdateWindow();

	CMainFrame* pMain = (CMainFrame*)AfxGetMainWnd();
	COpenS100View* pView = (COpenS100View*)pMain->GetActiveView();

	// The viewer outlines the installed datasets until the settings say otherwise: they are
	// drawn only where the view is, so it would not be seen where they are.
	ENCCommon::SHOW_DATASET_COVERAGE = true;
	LoadSettings();

	pView->OpenWorldMap();

	InitStartingLocation();
	
	return TRUE;
}

int COpenS100App::ExitInstance()
{
	systemDatabase.reset();   // takes its chart layer out of the layer manager

	AfxOleTerm(FALSE);

	return CWinAppEx::ExitInstance();
}


class CAboutDlg : public CDialogEx
{
public:
	CAboutDlg() noexcept;

#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_ABOUTBOX };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    

protected:
	DECLARE_MESSAGE_MAP()
};

CAboutDlg::CAboutDlg() noexcept : CDialogEx(IDD_ABOUTBOX)
{
}

void CAboutDlg::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
}

BEGIN_MESSAGE_MAP(CAboutDlg, CDialogEx)
END_MESSAGE_MAP()

void COpenS100App::OnAppAbout()
{
	CAboutDlg aboutDlg;
	aboutDlg.DoModal();
}

void COpenS100App::PreLoadState()
{
	BOOL bNameValid;
	CString strName;
	bNameValid = strName.LoadString(IDS_EDIT_MENU);
	ASSERT(bNameValid);
	GetContextMenuManager()->AddMenu(strName, IDR_POPUP_EDIT);
	bNameValid = strName.LoadString(IDS_EXPLORER);
	ASSERT(bNameValid);
	GetContextMenuManager()->AddMenu(strName, IDR_POPUP_EXPLORER);
}

void COpenS100App::LoadCustomState()
{
}

void COpenS100App::SaveCustomState()
{
}

void COpenS100App::LoadSettings()
{
	bool bOpen = ENCCommon::Open(L"..\\ProgramData\\data\\settings.txt");
	if (bOpen == false)
		return;

	gisLib->ChangeDisplayFont();
	gisLib->GetLayerManager()->ChangeS100ColorPalette((GeoMetryLibrary::ColorTable)ENCCommon::m_eColorTable);

	if (gisLib2) {
		gisLib2->ChangeDisplayFont();
		gisLib2->GetLayerManager()->ChangeS100ColorPalette((GeoMetryLibrary::ColorTable)ENCCommon::m_eColorTable);
	}
	
	return;
}

void COpenS100App::InitStartingLocation()
{
	CRect rect;
	pView->GetClientRect(rect);

	CString strScale = L"10000000";
	CString strMox = L"126.5";
	CString strMoy = L"36.5";

	CStdioFile file;
	if (file.Open(_T("..\\ProgramData\\data\\init.txt"), CFile::modeRead))
	{
		file.ReadString(strScale);
		file.ReadString(strMox);
		file.ReadString(strMoy);
		file.Close();
	}
	else if (systemDatabase)
	{
		// No view was saved yet: the view shows the installed charts.
		MBR extent;
		bool any = false;
		for (const auto& dataset : systemDatabase->database().datasets().all())
		{
			if (dataset.bounds)
			{
				MBR box(dataset.bounds->minX, dataset.bounds->minY, dataset.bounds->maxX, dataset.bounds->maxY);
				projection(box);
				extent.CalcMBR(box);
				any = true;
			}
		}
		if (any)
		{
			if (extent.IsEmpty())
			{
				extent.Extent(0.001);
			}
			gisLib->SetMap(extent);
			if (gisLib2)
			{
				gisLib2->SetMap(extent);
			}
			return;
		}
	}

	double scale = _wtof(strScale);
	if (scale < 1000)
	{
		scale = 1000;
	}

	double mox = _wtof(strMox);
	double moy = _wtof(strMoy);

	gisLib->SetScale((int)scale);
	projection(mox, moy);
	gisLib->MoveMap(rect.Width() / 2, rect.Height() / 2, mox, moy);

	if (gisLib2) {
		gisLib2->SetScale((int)scale);
		gisLib2->MoveMap(rect.Width() / 2, rect.Height() / 2, mox, moy);
	}
}

void COpenS100App::MapRefresh()
{
	if (pView)
	{
		pView->MapRefresh();
	}
}

// Save txt whenever the setting changes.
void COpenS100App::SaveSettings()
{
	std::filesystem::create_directories(L"..\\ProgramData\\data");
	ENCCommon::Save(L"..\\ProgramData\\data\\settings.txt");
} 