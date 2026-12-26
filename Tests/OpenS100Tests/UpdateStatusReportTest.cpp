// The ECDIS Update Status Report (SystemDatabase/UpdateStatusReport.h, S-98 Appendix C).
#include <gtest/gtest.h>

#include "../SystemDatabase/UpdateStatusReport.h"

#include <vector>

using namespace s100::sdb;

namespace
{
	DatasetRecord Dataset(RecordId id, const char* product, const char* name, int edition, int update, const char* issued,
		DatasetFormat format = DatasetFormat::Iso8211)
	{
		DatasetRecord record;
		record.id = id;
		record.product = product;
		record.name = name;
		record.edition = edition;
		record.updateNumber = update;
		record.issueDate = issued;
		record.format = format;
		return record;
	}

	std::vector<DatasetRecord> Installed()
	{
		return {
			Dataset(1, "S-101", "101KR004G3A40", 5, 7, "2026-11-05"),
			Dataset(2, "S-101", "101KR001F0000", 2, 0, "2026-10-01"),
			Dataset(3, "S-101", "101GB005X01SW", 1, 3, "2026-09-12"),
			Dataset(4, "S-102", "102KR00ABCDEF", 3, 0, "2026-08-01", DatasetFormat::Hdf5),
			Dataset(5, "S-124", "124KR00NW0001", 1, 0, "2026-12-20", DatasetFormat::Gml),
			Dataset(6, "S-128", "128KR00CAT001", 1, 0, "2026-12-20", DatasetFormat::Gml),
			Dataset(7, "S-129", "129KR00UKC001", 1, 0, "2026-12-20", DatasetFormat::Gml),
		};
	}

	UpdateReportRequest Request(UpdateReportKind kind = UpdateReportKind::Enc)
	{
		UpdateReportRequest request;
		request.kind = kind;
		request.reportDate = "2026-12-27";
		return request;
	}
}

TEST(UpdateStatusReport, SortsTheProductsIntoTheTwoReports)
{
	EXPECT_TRUE(IsChartProduct("S-101"));
	EXPECT_TRUE(IsChartProduct("S-57"));
	EXPECT_TRUE(IsChartProduct("S-102"));
	EXPECT_TRUE(IsChartProduct("S104"));
	EXPECT_FALSE(IsChartProduct("S-111"));
	EXPECT_FALSE(IsChartProduct("S-124"));
	EXPECT_TRUE(IsReportedProduct("S-124"));
	EXPECT_FALSE(IsReportedProduct("S-128"));
	EXPECT_FALSE(IsReportedProduct("S-129"));
	EXPECT_FALSE(IsReportedProduct(""));

	const auto installed = Installed();
	const auto charts = MakeUpdateStatusReport(installed, Request(UpdateReportKind::Enc));
	ASSERT_EQ(charts.rows.size(), 4u);
	EXPECT_EQ(charts.name, "Electronic Navigational Charts (ENC) Update Status Report");
	const auto publications = MakeUpdateStatusReport(installed, Request(UpdateReportKind::Enp));
	ASSERT_EQ(publications.rows.size(), 1u);
	EXPECT_EQ(publications.rows[0].name, "124KR00NW0001");
	EXPECT_EQ(publications.name, "Electronic Nautical Publications (ENP) Update Status Report");
}

TEST(UpdateStatusReport, ListsTheDatasetsByDataServerProductAndName)
{
	const auto installed = Installed();
	const auto report = MakeUpdateStatusReport(installed, Request());
	ASSERT_EQ(report.rows.size(), 4u);
	EXPECT_EQ(report.rows[0].dataServer, "GB00");
	EXPECT_EQ(report.rows[1].name, "101KR001F0000");
	EXPECT_EQ(report.rows[2].name, "101KR004G3A40");
	EXPECT_EQ(report.rows[2].edition, "5");
	EXPECT_EQ(report.rows[2].update, "7");
	EXPECT_EQ(report.rows[2].issueDate, "2026-11-05");
	// A product without update files.
	EXPECT_EQ(report.rows[3].product, "S-102");
	EXPECT_EQ(report.rows[3].update, "-");
	EXPECT_EQ(report.content, "Full System Database contents");

	EXPECT_EQ(DataServerOf("101KR004G3A40"), "KR00");
	EXPECT_EQ(DataServerOf("chart"), "Unknown");
	EXPECT_EQ(DataServerOf("10100AA_X01SE"), "00AA");
	EXPECT_EQ(DataServerOf("abcdefgh"), "Unknown");
}

TEST(UpdateStatusReport, WithoutAReferenceNothingIsKnown)
{
	const auto installed = Installed();
	const auto report = MakeUpdateStatusReport(installed, Request());
	EXPECT_EQ(report.count(UpdateStatus::Unknown), 4u);
	EXPECT_EQ(report.count(UpdateStatus::UpToDate), 0u);
	EXPECT_EQ(report.referenceDate, "");
}

TEST(UpdateStatusReport, ComparesWhatIsInstalledWithWhatTheServiceIssued)
{
	auto installed = Installed();
	installed[2].status = DatasetStatus::Cancelled;
	auto request = Request();
	request.reference = UpdateReference{ "2026-12-20", {
		{ "S-101", "101KR004G3A40", 5, 7, false },     // the same
		{ "S-101", "101KR001F0000", 2, 1, false },     // an update behind
		{ "S-102", "102KR00ABCDEF", 3, 0, true },      // withdrawn
	} };
	const auto report = MakeUpdateStatusReport(installed, request);
	ASSERT_EQ(report.rows.size(), 4u);
	EXPECT_EQ(report.rows[0].status, UpdateStatus::Cancelled);     // 101GB005X01SW
	EXPECT_EQ(report.rows[1].status, UpdateStatus::NotUpToDate);   // 101KR001F0000
	EXPECT_EQ(report.rows[2].status, UpdateStatus::UpToDate);      // 101KR004G3A40
	EXPECT_EQ(report.rows[3].status, UpdateStatus::Withdrawn);
	EXPECT_EQ(report.referenceDate, "2026-12-20");

	// An edition behind, an edition ahead, and a dataset the service does not speak of.
	request.reference->datasets = { { "S-101", "101KR004G3A40", 6, 0, false }, { "S-101", "101KR001F0000", 1, 9, false } };
	EXPECT_EQ(UpdateStatusOf(installed[0], request), UpdateStatus::NotUpToDate);
	EXPECT_EQ(UpdateStatusOf(installed[1], request), UpdateStatus::UpToDate);
	EXPECT_EQ(UpdateStatusOf(installed[3], request), UpdateStatus::Unknown);
}

TEST(UpdateStatusReport, AReferenceOlderThanFourWeeksMakesEverythingNotUpToDate)
{
	const auto installed = Installed();
	auto request = Request();
	request.reference = UpdateReference{ "2026-11-29", { { "S-101", "101KR004G3A40", 5, 7, false } } };
	EXPECT_EQ(UpdateStatusOf(installed[0], request), UpdateStatus::UpToDate);       // 28 days
	request.reference->issueDate = "20261128T000000";
	EXPECT_EQ(UpdateStatusOf(installed[0], request), UpdateStatus::NotUpToDate);    // 29 days
	request.reference->issueDate = "";
	EXPECT_EQ(UpdateStatusOf(installed[0], request), UpdateStatus::NotUpToDate);

	EXPECT_EQ(DaysBetween("2026-11-29", "2026-12-27"), 28);
	EXPECT_EQ(DaysBetween("20240228", "2024-03-01"), 2);
	EXPECT_EQ(DaysBetween("2025-12-31", "2026-01-01"), 1);
	EXPECT_FALSE(DaysBetween("soon", "2026-01-01"));
}

TEST(UpdateStatusReport, IsFilteredForTheDatasetsAlongARoute)
{
	const auto installed = Installed();
	auto request = Request();
	request.route = UpdateReportRoute{ "Busan - Geoje", "WP 1 35.05N 129.10E", "WP 3 34.80N 128.70E", { 1, 4, 5 } };
	const auto report = MakeUpdateStatusReport(installed, request);
	ASSERT_EQ(report.rows.size(), 2u);
	EXPECT_EQ(report.rows[0].name, "101KR004G3A40");
	EXPECT_EQ(report.rows[1].name, "102KR00ABCDEF");
	EXPECT_EQ(report.content, "Filtered for Route Plan \"Busan - Geoje\"");
	EXPECT_EQ(report.startWaypoint, "WP 1 35.05N 129.10E");
}

TEST(UpdateStatusReport, IsWrittenWithItsHeaderItsSummaryAndATableForEachDataServer)
{
	const auto installed = Installed();
	auto request = Request();
	request.vesselName = "Hannara";
	request.identifier = "IMO 4653321";
	request.reference = UpdateReference{ "2026-12-20", { { "S-101", "101KR004G3A40", 5, 7, false } } };
	const std::string text = FormatUpdateStatusReport(MakeUpdateStatusReport(installed, request));
	const auto has = [&](const char* part) { return text.find(part) != std::string::npos; };
	EXPECT_TRUE(has("Report Name: Electronic Navigational Charts (ENC) Update Status Report\r\n"));
	EXPECT_TRUE(has("Vessel Name: Hannara\r\n"));
	EXPECT_TRUE(has("Identifier: IMO 4653321\r\n"));
	EXPECT_TRUE(has("Update Reference Date: 2026-12-20\r\n"));
	EXPECT_TRUE(has("Date of Report: 2026-12-27\r\n"));
	EXPECT_TRUE(has("Content: Full System Database contents\r\n"));
	EXPECT_FALSE(has("Start WP"));
	EXPECT_TRUE(has("Chart Status Summary\r\n  Total           4\r\n  Up to date      1/4\r\n"));
	EXPECT_TRUE(has("  Unknown         3/4\r\n"));
	EXPECT_TRUE(has("Data Server: GB00\r\n"));
	EXPECT_TRUE(has("Data Server: KR00\r\n"));
	EXPECT_TRUE(has("  S-101    101KR004G3A40  5        7       2026-11-05  Up to date\r\n"));
	EXPECT_LT(text.find("Data Server: GB00"), text.find("Data Server: KR00"));

	const std::string none = FormatUpdateStatusReport(MakeUpdateStatusReport({}, Request(UpdateReportKind::Enp)));
	EXPECT_NE(none.find("No datasets of this report are installed."), std::string::npos);
	EXPECT_NE(none.find("Vessel Name: not set"), std::string::npos);
	EXPECT_NE(none.find("Update Reference Date: none"), std::string::npos);
}
