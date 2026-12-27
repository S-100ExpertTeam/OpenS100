#pragma once
// The ECDIS Update Status Report on the screen (S-98 Appendix C): what is installed in the
// System Database and whether it is up to date, as text in columns that can be saved.
#include "../Route/Route.h"
#include "../SystemDatabase/UpdateStatusReport.h"

#include <string>

namespace s100::sdb
{
	class ResourceStore;
	class SystemDatabase;
}

class UpdateStatusReportDlg : public CDialogEx
{
public:
	UpdateStatusReportDlg(std::string report, CWnd* parent = nullptr);

protected:
	BOOL OnInitDialog() override;
	afx_msg void OnSave();
	DECLARE_MESSAGE_MAP()

private:
	std::string report_;
	CFont font_;
};

// Makes the report of a kind and shows it: of the whole database, or with a route of the
// datasets whose coverage the route meets within `corridorMiles` either side.
void ShowUpdateStatusReport(CWnd* parent, const s100::sdb::SystemDatabase& database, const s100::sdb::ResourceStore& store,
	s100::sdb::UpdateReportKind kind,
	const s100::route::Route* route, double corridorMiles);
