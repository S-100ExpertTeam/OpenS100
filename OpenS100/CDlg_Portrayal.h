#pragma once
#include "afxdialogex.h"


// CDlg_Portrayal dialog

class CDlg_Portrayal : public CDialogEx
{
	DECLARE_DYNAMIC(CDlg_Portrayal)

public:
	CDlg_Portrayal(CWnd* pParent = nullptr);   // standard constructor
	virtual ~CDlg_Portrayal();

// Dialog data
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_CDlg_Portrayal };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
	void AdjustLayout();
	void InitPortrayalCataloguePropertyGrid();

	DECLARE_MESSAGE_MAP()
public:
	afx_msg void OnBnClickedOk();
	afx_msg void OnBnClickedCancel();
	afx_msg void OnSize(UINT nType, int cx, int cy);
	virtual BOOL OnInitDialog();
	CListCtrl listPC;
	CMFCPropertyGridCtrl portrayalCataloguePropertyGrid;
};
