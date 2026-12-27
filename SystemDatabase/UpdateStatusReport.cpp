#include "UpdateStatusReport.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <tuple>

namespace s100::sdb
{
    namespace
    {
        // "S-101" and "S101" alike: the digits.
        std::string NumberOf(std::string_view product)
        {
            std::string digits;
            for (const char character : product)
            {
                if (character >= '0' && character <= '9')
                {
                    digits.push_back(character);
                }
            }
            return digits;
        }

        // Days since a fixed day, of a date of the civil calendar.
        long DayNumber(int year, int month, int day)
        {
            year -= month <= 2 ? 1 : 0;
            const long era = (year >= 0 ? year : year - 399) / 400;
            const long yearOfEra = year - era * 400;
            const long dayOfYear = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
            const long dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
            return era * 146097 + dayOfEra;
        }

        std::optional<long> DayOf(std::string_view date)
        {
            std::string digits;
            for (const char character : date)
            {
                if (character >= '0' && character <= '9')
                {
                    digits.push_back(character);
                }
                else if (character == 'T' || character == ' ')
                {
                    break;
                }
                if (digits.size() == 8)
                {
                    break;
                }
            }
            if (digits.size() != 8)
            {
                return std::nullopt;
            }
            const int year = std::stoi(digits.substr(0, 4));
            const int month = std::stoi(digits.substr(4, 2));
            const int day = std::stoi(digits.substr(6, 2));
            if (month < 1 || month > 12 || day < 1 || day > 31)
            {
                return std::nullopt;
            }
            return DayNumber(year, month, day);
        }

        // Products whose datasets are brought up to date by update files.
        bool HasUpdates(const DatasetRecord& dataset)
        {
            return dataset.format == DatasetFormat::Iso8211;
        }

        std::string Padded(std::string text, std::size_t width)
        {
            if (text.size() < width)
            {
                text.append(width - text.size(), ' ');
            }
            return text;
        }
    }

    std::string_view toString(UpdateStatus status) noexcept
    {
        switch (status)
        {
        case UpdateStatus::UpToDate: return "Up to date";
        case UpdateStatus::NotUpToDate: return "Not up to date";
        case UpdateStatus::Withdrawn: return "Withdrawn";
        case UpdateStatus::Cancelled: return "Cancelled";
        default: return "Unknown";
        }
    }

    std::size_t UpdateStatusReport::count(UpdateStatus status) const
    {
        return static_cast<std::size_t>(std::count_if(rows.begin(), rows.end(),
            [status](const UpdateReportRow& row) { return row.status == status; }));
    }

    bool IsChartProduct(std::string_view product)
    {
        const std::string number = NumberOf(product);
        return number == "101" || number == "57" || number == "102" || number == "104";
    }

    bool IsReportedProduct(std::string_view product)
    {
        const std::string number = NumberOf(product);
        return !number.empty() && number != "128" && number != "129";
    }

    std::string DataServerOf(std::string_view datasetName)
    {
        // Product number (3), producer code (4), then what the producer names the dataset.
        if (datasetName.size() < 7)
        {
            return "Unknown";
        }
        for (std::size_t i = 0; i < 3; i++)
        {
            if (!std::isdigit(static_cast<unsigned char>(datasetName[i])))
            {
                return "Unknown";
            }
        }
        for (std::size_t i = 3; i < 7; i++)
        {
            if (!std::isalnum(static_cast<unsigned char>(datasetName[i])))
            {
                return "Unknown";
            }
        }
        return std::string(datasetName.substr(3, 4));
    }

    std::optional<int> DaysBetween(std::string_view from, std::string_view to)
    {
        const auto first = DayOf(from);
        const auto last = DayOf(to);
        if (!first || !last)
        {
            return std::nullopt;
        }
        return static_cast<int>(*last - *first);
    }

    UpdateStatus UpdateStatusOf(const DatasetRecord& dataset, const UpdateReportRequest& request)
    {
        if (dataset.status == DatasetStatus::Cancelled)
        {
            return UpdateStatus::Cancelled;
        }
        if (!request.reference)
        {
            return UpdateStatus::Unknown;
        }
        const auto& reference = *request.reference;
        const auto said = std::find_if(reference.datasets.begin(), reference.datasets.end(), [&](const ServiceDataset& entry) {
            return entry.name == dataset.name && NumberOf(entry.product) == NumberOf(dataset.product);
        });
        if (said == reference.datasets.end())
        {
            return UpdateStatus::Unknown;
        }
        if (said->withdrawn)
        {
            return UpdateStatus::Withdrawn;
        }
        // A reference of more than four weeks ago says nothing of today.
        const auto age = DaysBetween(said->referenceDate.empty() ? reference.issueDate : said->referenceDate, request.reportDate);
        if (!age || *age > 28)
        {
            return UpdateStatus::NotUpToDate;
        }
        const int edition = dataset.edition.value_or(0);
        if (edition != said->edition)
        {
            return edition > said->edition ? UpdateStatus::UpToDate : UpdateStatus::NotUpToDate;
        }
        return dataset.updateNumber >= said->updateNumber ? UpdateStatus::UpToDate : UpdateStatus::NotUpToDate;
    }

    UpdateReference CombineUpdateReferences(std::span<const UpdateReference> references)
    {
        const auto later = [](std::string_view date, std::string_view than) {
            const auto days = DaysBetween(than, date);
            return days ? *days > 0 : than.empty() && !date.empty();
        };
        UpdateReference combined;
        for (const UpdateReference& reference : references)
        {
            if (later(reference.issueDate, combined.issueDate))
            {
                combined.issueDate = reference.issueDate;
            }
            for (ServiceDataset dataset : reference.datasets)
            {
                if (dataset.referenceDate.empty())
                {
                    dataset.referenceDate = reference.issueDate;
                }
                const auto known = std::find_if(combined.datasets.begin(), combined.datasets.end(), [&](const ServiceDataset& entry) {
                    return entry.name == dataset.name && NumberOf(entry.product) == NumberOf(dataset.product);
                });
                if (known == combined.datasets.end())
                {
                    combined.datasets.push_back(std::move(dataset));
                }
                else if (later(dataset.referenceDate, known->referenceDate))
                {
                    *known = std::move(dataset);
                }
            }
        }
        return combined;
    }

    UpdateStatusReport MakeUpdateStatusReport(std::span<const DatasetRecord> datasets, const UpdateReportRequest& request)
    {
        UpdateStatusReport report;
        report.name = request.kind == UpdateReportKind::Enc
            ? "Electronic Navigational Charts (ENC) Update Status Report"
            : "Electronic Nautical Publications (ENP) Update Status Report";
        report.vesselName = request.vesselName;
        report.identifier = request.identifier;
        report.referenceDate = request.reference ? request.reference->issueDate : std::string();
        report.reportDate = request.reportDate;
        if (request.route)
        {
            report.content = "Filtered for Route Plan \"" + request.route->name + "\"";
            report.startWaypoint = request.route->startWaypoint;
            report.endWaypoint = request.route->endWaypoint;
        }
        else
        {
            report.content = "Full System Database contents";
        }

        for (const DatasetRecord& dataset : datasets)
        {
            if (!IsReportedProduct(dataset.product) || IsChartProduct(dataset.product) != (request.kind == UpdateReportKind::Enc))
            {
                continue;
            }
            if (request.route && request.route->datasets.count(dataset.id) == 0)
            {
                continue;
            }
            UpdateReportRow row;
            row.dataServer = DataServerOf(dataset.name);
            row.product = dataset.product;
            row.name = dataset.name;
            row.edition = dataset.edition ? std::to_string(*dataset.edition) : std::string("-");
            row.update = HasUpdates(dataset) ? std::to_string(dataset.updateNumber) : std::string("-");
            row.issueDate = dataset.issueDate.empty() ? std::string("-") : dataset.issueDate;
            row.status = UpdateStatusOf(dataset, request);
            report.rows.push_back(std::move(row));
        }
        std::sort(report.rows.begin(), report.rows.end(), [](const UpdateReportRow& a, const UpdateReportRow& b) {
            return std::tie(a.dataServer, a.product, a.name) < std::tie(b.dataServer, b.product, b.name);
        });
        return report;
    }

    std::string FormatUpdateStatusReport(const UpdateStatusReport& report)
    {
        const auto given = [](const std::string& text, const char* otherwise) {
            return text.empty() ? std::string(otherwise) : text;
        };
        std::ostringstream out;
        out << "Report Name: " << report.name << "\r\n";
        out << "Vessel Name: " << given(report.vesselName, "not set") << "\r\n";
        out << "Identifier: " << given(report.identifier, "not set") << "\r\n";
        out << "Update Reference Date: " << given(report.referenceDate, "none (no S-128 dataset installed)") << "\r\n";
        out << "Date of Report: " << report.reportDate << "\r\n";
        out << "Content: " << report.content << "\r\n";
        if (!report.startWaypoint.empty() || !report.endWaypoint.empty())
        {
            out << "Start WP: " << report.startWaypoint << "\r\n";
            out << "End WP: " << report.endWaypoint << "\r\n";
        }
        const std::size_t total = report.rows.size();
        out << "\r\nChart Status Summary\r\n";
        out << "  " << Padded("Total", 16) << total << "\r\n";
        for (const UpdateStatus status : { UpdateStatus::UpToDate, UpdateStatus::NotUpToDate, UpdateStatus::Withdrawn,
            UpdateStatus::Cancelled, UpdateStatus::Unknown })
        {
            out << "  " << Padded(std::string(toString(status)), 16) << report.count(status) << "/" << total << "\r\n";
        }

        std::size_t nameWidth = 12;
        for (const UpdateReportRow& row : report.rows)
        {
            nameWidth = (std::max)(nameWidth, row.name.size());
        }
        std::string server;
        bool first = true;
        for (const UpdateReportRow& row : report.rows)
        {
            if (first || row.dataServer != server)
            {
                server = row.dataServer;
                first = false;
                out << "\r\nData Server: " << server << "\r\n";
                out << "  " << Padded("Product", 9) << Padded("Dataset Name", nameWidth + 2) << Padded("Edition", 9)
                    << Padded("Update", 8) << Padded("Issue Date", 12) << "Status\r\n";
            }
            out << "  " << Padded(row.product, 9) << Padded(row.name, nameWidth + 2) << Padded(row.edition, 9)
                << Padded(row.update, 8) << Padded(row.issueDate, 12) << toString(row.status) << "\r\n";
        }
        if (report.rows.empty())
        {
            out << "\r\nNo datasets of this report are installed.\r\n";
        }
        return out.str();
    }
}
