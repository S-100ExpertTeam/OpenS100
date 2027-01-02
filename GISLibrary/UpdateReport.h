#pragma once
// What the ECDIS Update Status Report (S-98 Appendix C) is asked for: the System Database against
// the S-128 datasets installed in it, as a whole or along a route. The report itself is
// SystemDatabase/UpdateStatusReport.h.
#include "../Route/Route.h"
#include "../SystemDatabase/UpdateStatusReport.h"

namespace s100::sdb
{
	class ResourceStore;
	class SystemDatabase;
}

namespace GISLibrary
{
	// Dated today, with the vessel of the settings (ENCCommon). With a route of two waypoints or
	// more, of the datasets with a coverage whose box meets the box of a leg, `corridorMiles`
	// wider on every side.
	[[nodiscard]] s100::sdb::UpdateReportRequest RequestUpdateReport(const s100::sdb::SystemDatabase& database,
		const s100::sdb::ResourceStore& store, s100::sdb::UpdateReportKind kind, const s100::route::Route* route = nullptr,
		double corridorMiles = 0.0);
}
