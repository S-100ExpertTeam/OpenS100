#include "pch.h"
#include "OpenS100.h"
#include "DialogViewNoGeometry.h"
#include "afxdialogex.h"
#include "resource.h"

#include "../GISLibrary/S100Layer.h"
#include "../GISLibrary/S100_GF.h"
#include "../GISLibrary/FeaturePick.h"

#include "../FeatureCatalog/FeatureCatalogue.h"

#include <string>
#include <algorithm>


IMPLEMENT_DYNAMIC(CDialogViewNoGeometry, CDialogEx)

BEGIN_MESSAGE_MAP(CDialogViewNoGeometry, CDialogEx)
	ON_BN_CLICKED(IDOK, &CDialogViewNoGeometry::OnBnClickedOk)
END_MESSAGE_MAP()

CDialogViewNoGeometry::CDialogViewNoGeometry(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_DIALOG_NOGEOMETRY, pParent)
{

}

CDialogViewNoGeometry::~CDialogViewNoGeometry()
{

}

void CDialogViewNoGeometry::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_LIST_NOGEOMETRY, m_ViewListNoGeometry);
}

void CDialogViewNoGeometry::SetNoGeometryFeatureList(S100SpatialObject* s100so)
{
	this->s100so = s100so;

	ngflist.clear();

	auto fc = ((S100Layer*)s100so->m_pLayer)->GetFeatureCatalog();
	if (nullptr == fc)
	{
		return;
	}

	auto cnt = s100so->GetFeatureCount();
	for (int i = 0; i < cnt; i++)
	{
		auto feature = s100so->GetFeatureTypeByIndex(i);

		if (feature && feature->IsNoGeometry())
		{
			auto code = s100so->GetFeatureTypeCodeByID(feature->GetIDAsInteger());

			auto featureType = fc->GetFeatureType(code);

			if (featureType)
			{
				CFeatureCodeString cs;
				cs._name = featureType->GetCodeAsWString();
				cs._id = feature->GetIDAsWString().c_str();
				cs._fr = feature;
				ngflist.push_back(cs);
			}
		}
	}

	sort(ngflist.begin(), ngflist.end());

	InitNonGeometryList();
}

BOOL CDialogViewNoGeometry::OnInitDialog()
{
	CDialogEx::OnInitDialog();

	CRect listRect;
	m_ViewListNoGeometry.GetWindowRect(listRect);
	m_ViewListNoGeometry.SetExtendedStyle(LVS_EX_FULLROWSELECT);
	m_ViewListNoGeometry.InsertColumn(0, _T("ID"), LVCFMT_CENTER, (int)(listRect.Width()*0.20));
	m_ViewListNoGeometry.InsertColumn(1, _T("Name"), LVCFMT_LEFT, (int)(listRect.Width()*0.30));
	m_ViewListNoGeometry.InsertColumn(2, _T("Relation Cnt"), LVCFMT_LEFT, (int)(listRect.Width()*0.50));

	return true;
}

void CDialogViewNoGeometry::InitNonGeometryList()
{
	m_ViewListNoGeometry.DeleteAllItems();
	int iItem = 0;
	for (auto fni = ngflist.begin(); fni != ngflist.end(); fni++)
	{
		CFeatureCodeString* cs = &(*fni);
		LVITEM lvi;
		lvi.mask = /*LVIF_IMAGE | */LVIF_TEXT;
		lvi.iItem = iItem;
		lvi.iSubItem = 0;
		lvi.pszText = (LPTSTR)(LPCTSTR)(cs->_name.c_str());
		lvi.lParam = (LPARAM)cs->_fr;
		BOOL ret = 0;

		CString id = cs->_id;
		int indexItem = m_ViewListNoGeometry.InsertItem(&lvi);
		std::wstring CntCount = std::to_wstring(cs->_fr->GetFeatureRelationCount() + cs->_fr->GetInformationRelationCount());

		m_ViewListNoGeometry.SetItemText(indexItem, 0, id);
		m_ViewListNoGeometry.SetItemText(indexItem, 1, cs->_name.c_str());
		m_ViewListNoGeometry.SetItemText(indexItem, 2, CntCount.c_str());

		iItem++;
	}
}

void CDialogViewNoGeometry::OnBnClickedOk()
{
	// The features selected here are added to the Current Selection list.
	std::vector<GISLibrary::SelectionRow> rows;
	POSITION pos = m_ViewListNoGeometry.GetFirstSelectedItemPosition();
	while (pos && s100so)
	{
		const int idx = m_ViewListNoGeometry.GetNextSelectedItem(pos);
		const std::wstring id(m_ViewListNoGeometry.GetItemText(idx, 0));
		if (auto row = GISLibrary::FeatureSelectionRow(*s100so, id))
		{
			rows.push_back(std::move(*row));
		}
	}
	if (!rows.empty())
	{
		theApp.m_DockablePaneCurrentSelection.UpdateListTest(rows, s100so, true);
	}
	CDialogEx::OnOK();
}