#pragma once
// The ECDIS Update Status Report (S-98 Appendix C): what is installed in the System Database,
// dataset by dataset, and whether it is up to date against what the data servers say they
// have issued.
//
// There are two reports: one of the charts and what goes with them (S-101 or S-57, S-102,
// S-104) and one of the nautical publications (every other product but S-128 and S-129). Each
// is of the whole database or of the datasets along a route.
//
// What a data server has issued is said by its S-128 dataset: the reference. A dataset no
// reference speaks of has the status Unknown, as has every dataset while there is no
// reference at all; a reference more than four weeks old makes everything it speaks of Not up
// to date.
#include "Records.h"

#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace s100::sdb
{
    enum class UpdateReportKind
    {
        Enc,
        Enp,
    };

    enum class UpdateStatus
    {
        UpToDate,
        NotUpToDate,
        Withdrawn,
        Cancelled,
        Unknown,
    };

    [[nodiscard]] std::string_view toString(UpdateStatus status) noexcept;

    // What a data server says of one of its datasets: the edition and the update it has issued
    // last, or that it has withdrawn it.
    struct ServiceDataset
    {
        std::string product;
        std::string name;
        int edition = 0;
        int updateNumber = 0;
        bool withdrawn = false;
        // The issue date of the S-128 dataset that says so; empty: that of the reference.
        std::string referenceDate;
    };

    // The services put together: the latest date of their S-128 datasets, and their datasets.
    struct UpdateReference
    {
        std::string issueDate;
        std::vector<ServiceDataset> datasets;
    };

    // S-128 datasets put together: of a dataset several speak of, what the latest says; the
    // date is the latest of them all. A dataset keeps the date of the one that speaks of it,
    // so that a later S-128 of one product does not make the others look newer than they are.
    [[nodiscard]] UpdateReference CombineUpdateReferences(std::span<const UpdateReference> references);

    struct UpdateReportRoute
    {
        std::string name;      // "Goteborg - Kiel"
        std::string startWaypoint;
        std::string endWaypoint;
        // The datasets with coverage the corridor of the route meets.
        std::set<RecordId> datasets;
    };

    struct UpdateReportRequest
    {
        UpdateReportKind kind = UpdateReportKind::Enc;
        std::string vesselName;
        std::string identifier;
        std::string reportDate;                      // "2026-12-27"
        std::optional<UpdateReportRoute> route;      // none: the whole System Database
        std::optional<UpdateReference> reference;
    };

    struct UpdateReportRow
    {
        std::string dataServer;
        std::string product;
        std::string name;
        std::string edition;
        std::string update;      // "-" for a product without updates
        std::string issueDate;
        UpdateStatus status = UpdateStatus::Unknown;

        friend bool operator==(const UpdateReportRow&, const UpdateReportRow&) = default;
    };

    struct UpdateStatusReport
    {
        std::string name;
        std::string vesselName;
        std::string identifier;
        std::string referenceDate;
        std::string reportDate;
        std::string content;
        std::string startWaypoint;
        std::string endWaypoint;
        // Ordered by data server, product, name.
        std::vector<UpdateReportRow> rows;

        [[nodiscard]] std::size_t count(UpdateStatus status) const;
    };

    // Whether a product is of the report of charts: "S-101", "S-57", "S-102", "S-104".
    [[nodiscard]] bool IsChartProduct(std::string_view product);
    // Whether a product is in either report: not S-128, not S-129.
    [[nodiscard]] bool IsReportedProduct(std::string_view product);
    // The data server of a dataset by its name: the producer code of "101KR004G3A40" is "KR00".
    [[nodiscard]] std::string DataServerOf(std::string_view datasetName);
    // Days from one date to another ("2026-12-01", "20261201"); nothing when either is no date.
    [[nodiscard]] std::optional<int> DaysBetween(std::string_view from, std::string_view to);

    [[nodiscard]] UpdateStatus UpdateStatusOf(const DatasetRecord& dataset, const UpdateReportRequest& request);

    [[nodiscard]] UpdateStatusReport MakeUpdateStatusReport(std::span<const DatasetRecord> datasets, const UpdateReportRequest& request);

    // The report as text in columns, for a screen or a printer with a fixed pitch font.
    [[nodiscard]] std::string FormatUpdateStatusReport(const UpdateStatusReport& report);
}
