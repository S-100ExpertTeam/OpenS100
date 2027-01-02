#include "pch.h"
#include "UpdateStatusReportDlg.h"

#include "resource.h"
#include "../GISLibrary/UpdateReport.h"
#include "../SystemDatabase/SystemDatabase.h"

#include <fstream>

BEGIN_MESSAGE_MAP(UpdateStatusReportDlg, CDialogEx)
	ON_BN_CLICKED(IDC_BUTTON_SAVE_REPORT, &UpdateStatusReportDlg::OnSave)
END_MESSAGE_MAP()

UpdateStatusReportDlg::UpdateStatusReportDlg(std::string report, CWnd* parent)
	: CDialogEx(IDD_DIALOG_UPDATE_STATUS, parent), report_(std::move(report))
{
}

BOOL UpdateStatusReportDlg::OnInitDialog()
{
	CDialogEx::OnInitDialog();
	// The columns line up in a font of fixed pitch.
	font_.CreatePointFont(100, L"Consolas");
	if (CWnd* text = GetDlgItem(IDC_EDIT_UPDATE_STATUS))
	{
		text->SetFont(&font_);
		text->SetWindowText(CString(CA2W(report_.c_str(), CP_UTF8)));
	}
	if (CWnd* close = GetDlgItem(IDOK))
	{
		close->SetFocus();
		return FALSE;
	}
	return TRUE;
}

void UpdateStatusReportDlg::OnSave()
{
	CFileDialog dialog(FALSE, L"txt", L"update-status-report.txt", OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY,
		L"Text files (*.txt)|*.txt|All Files (*.*)|*.*||", this);
	if (dialog.DoModal() != IDOK)
	{
		return;
	}
	std::ofstream file(std::wstring(dialog.GetPathName()), std::ios::binary);
	file << report_;
	if (!file)
	{
		AfxMessageBox(L"The report could not be saved.");
	}
}

void ShowUpdateStatusReport(CWnd* parent, const s100::sdb::SystemDatabase& database, const s100::sdb::ResourceStore& store,
	s100::sdb::UpdateReportKind kind,
	const s100::route::Route* route, double corridorMiles)
{
	using namespace s100::sdb;
	const UpdateReportRequest request = GISLibrary::RequestUpdateReport(database, store, kind, route, corridorMiles);
	const auto datasets = database.datasets().all();
	UpdateStatusReportDlg dialog(FormatUpdateStatusReport(MakeUpdateStatusReport(datasets, request)), parent);
	dialog.DoModal();
}
