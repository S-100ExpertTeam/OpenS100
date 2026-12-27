#include "pch.h"
#include "UpdateStatusReportDlg.h"

#include "resource.h"
#include "../GeoMetryLibrary/ENCCommon.h"
#include "../GISLibrary/S128Catalogue.h"
#include "../GISLibrary/ViewingDate.h"
#include "../SystemDatabase/SystemDatabase.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>

namespace
{
	std::string DateText(int date)
	{
		char text[16];
		std::snprintf(text, sizeof(text), "%04d-%02d-%02d", date / 10000, (date / 100) % 100, date % 100);
		return text;
	}

	std::string WaypointText(const s100::route::Waypoint& waypoint, std::size_t number)
	{
		const auto& at = waypoint.position;
		char place[64];
		std::snprintf(place, sizeof(place), "%.4f%c %.4f%c", std::abs(at.lat), at.lat < 0 ? 'S' : 'N', std::abs(at.lon), at.lon < 0 ? 'W' : 'E');
		const std::string name = waypoint.name && !waypoint.name->empty() ? *waypoint.name : "WP " + std::to_string(number);
		return name + "  " + place;
	}
}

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
	UpdateReportRequest request;
	request.kind = kind;
	request.reportDate = DateText(GISLibrary::TodayDate());
	request.vesselName = ENCCommon::VESSEL_NAME;
	request.identifier = ENCCommon::VESSEL_IDENTIFIER;
	// What the data servers have issued: the S-128 datasets installed.
	request.reference = GISLibrary::InstalledUpdateReference(database, store);

	if (route && route->size() >= 2)
	{
		UpdateReportRoute along;
		along.startWaypoint = WaypointText(route->front(), 1);
		along.endWaypoint = WaypointText(route->back(), route->size());
		const auto nameOf = [&](const s100::route::Waypoint& waypoint, std::size_t number) {
			return waypoint.name && !waypoint.name->empty() ? *waypoint.name : "WP " + std::to_string(number);
		};
		along.name = nameOf(route->front(), 1) + " - " + nameOf(route->back(), route->size());

		// The corridor of each leg, as its box; a dataset is on the route when the box of one
		// of its coverages meets one of them.
		std::vector<BoundingBox> legs;
		for (std::size_t i = 1; i < route->size(); ++i)
		{
			const auto& from = (*route)[i - 1].position;
			const auto& to = (*route)[i].position;
			const double north = corridorMiles / 60.0;
			const double steepest = (std::min)(89.0, (std::max)(std::abs(from.lat), std::abs(to.lat)));
			const double east = north / std::cos(steepest * 3.14159265358979323846 / 180.0);
			legs.push_back({ (std::min)(from.lon, to.lon) - east, (std::min)(from.lat, to.lat) - north,
				(std::max)(from.lon, to.lon) + east, (std::max)(from.lat, to.lat) + north });
		}
		for (const DataCoverageRecord& coverage : database.coverages().active())
		{
			const BoundingBox& box = coverage.bounds;
			if (std::any_of(legs.begin(), legs.end(), [&](const BoundingBox& leg) {
				return box.minX <= leg.maxX && box.maxX >= leg.minX && box.minY <= leg.maxY && box.maxY >= leg.minY;
			}))
			{
				along.datasets.insert(coverage.datasetId);
			}
		}
		request.route = std::move(along);
	}

	const auto datasets = database.datasets().all();
	UpdateStatusReportDlg dialog(FormatUpdateStatusReport(MakeUpdateStatusReport(datasets, request)), parent);
	dialog.DoModal();
}
