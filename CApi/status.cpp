// The depths of S-102 as the mariner wants them, update files made, and the update status report.
#include "opens100.h"

#include "Detail/View.h"

#include "../GISLibrary/S101Cell.h"
#include "../GISLibrary/UpdateReport.h"

#include <charconv>

using namespace opens100_detail;

using GISLibrary::CoverageDataset;
using s100::coverage::WlaMethod;

namespace
{
	std::string DatumJson(const std::optional<s100::coverage::VerticalDatum>& datum)
	{
		return datum ? Quoted(s100::coverage::verticalDatumName(datum)) : std::string("null");
	}
}

int opens100_view_set_enhanced_safety_contour(opens100_view* view, int enhanced)
{
	return Guarded(view, [&] {
		auto settings = CoverageDataset::GetDepthSettings();
		settings.enhancedSafetyContour = enhanced != 0;
		CoverageDataset::SetDepthSettings(settings);
		return 1;
	});
}

int opens100_view_set_depth_uncertainty(opens100_view* view, int applied)
{
	return Guarded(view, [&] {
		auto settings = CoverageDataset::GetDepthSettings();
		settings.adjustment.uncertainty = applied != 0;
		CoverageDataset::SetDepthSettings(settings);
		return 1;
	});
}

int opens100_view_set_sun(opens100_view* view, int lit, double azimuth, double elevation)
{
	return Guarded(view, [&] {
		auto settings = CoverageDataset::GetDepthSettings();
		if (lit != 0)
		{
			if (!(azimuth >= 0.0 && azimuth <= 360.0) || !(elevation >= 5.0 && elevation <= 90.0))
			{
				return Fail(view, "the azimuth of the sun is 0 to 360 degrees, its elevation 5 to 90");
			}
			settings.sun = { azimuth, elevation };
		}
		settings.sunIllumination = lit != 0;
		CoverageDataset::SetDepthSettings(settings);
		return 1;
	});
}

int opens100_view_set_depth_colors(opens100_view* view, const unsigned int* colors, int count, int classes, double lowest, double highest)
{
	return Guarded(view, [&] {
		auto settings = CoverageDataset::GetDepthSettings();
		settings.colorRamp.reset();
		if (count != 0)
		{
			if (colors == nullptr || count < 0 || count > 256 || classes < 0 || classes > 256)
			{
				return Fail(view, "the colours are 1 to 256, in 0 to 256 bands");
			}
			s100::coverage::ColorRamp ramp;
			for (int i = 0; i < count; i++)
			{
				ramp.stops.push_back({ static_cast<std::uint8_t>(colors[i] >> 24), static_cast<std::uint8_t>(colors[i] >> 16), static_cast<std::uint8_t>(colors[i] >> 8) });
			}
			ramp.classes = classes;
			if (std::isnan(lowest) != std::isnan(highest) || (!std::isnan(lowest) && !(std::isfinite(lowest) && std::isfinite(highest) && lowest < highest)))
			{
				return Fail(view, "the lowest depth is less than the highest, or both are NAN");
			}
			if (!std::isnan(lowest))
			{
				ramp.range = s100::coverage::ValueRange{ lowest, highest };
			}
			settings.colorRamp = std::move(ramp);
		}
		CoverageDataset::SetDepthSettings(settings);
		return 1;
	});
}

int opens100_view_set_water_level_adjustment(opens100_view* view, const char* from, const char* to)
{
	return Guarded(view, [&] {
		if (from == nullptr && to != nullptr)
		{
			return Fail(view, "a period has a beginning");
		}
		WlaMethod method;
		if (from != nullptr)
		{
			const auto first = s100::coverage::parseS100DateTime(from);
			const auto last = to != nullptr ? s100::coverage::parseS100DateTime(to) : first;
			if (!first || !last)
			{
				return Fail(view, std::string("not a time: ") + (first ? to : from));
			}
			method = to != nullptr ? WlaMethod::period(*first, *last) : WlaMethod::instant(*first);
		}
		auto settings = CoverageDataset::GetDepthSettings();
		settings.adjustment.wla = method;
		CoverageDataset::SetDepthSettings(settings);
		return 1;
	});
}

const char* opens100_view_depth_state(const opens100_view* view)
{
	return Text(view, [&] {
		const auto& settings = CoverageDataset::GetDepthSettings();
		const auto& method = settings.adjustment.wla;
		const bool adjusted = method.kind != WlaMethod::Kind::Off;
		const auto status = adjusted ? CoverageDataset::CurrentWlaStatus() : CoverageDataset::WlaStatus{};
		const auto indication = adjusted && status.applied > 0 ? s100::coverage::wlaIndication(method) : std::nullopt;
		std::string issues = "[";
		if (status.issues.contains(s100::coverage::WlaIssue::IncompatibleDatums))
		{
			Append(issues, Quoted("datums"));
		}
		if (status.issues.contains(s100::coverage::WlaIssue::TimeNotCovered))
		{
			Append(issues, Quoted("time"));
		}
		std::string ramp = "null";
		if (settings.colorRamp)
		{
			std::string colors = "[";
			for (const auto& stop : settings.colorRamp->stops)
			{
				Append(colors, std::to_string(static_cast<unsigned int>(stop.r) << 24 | static_cast<unsigned int>(stop.g) << 16 | static_cast<unsigned int>(stop.b) << 8 | 0xffu));
			}
			const auto& range = settings.colorRamp->range;
			ramp = "{\"colors\":" + colors + "],\"classes\":" + std::to_string(settings.colorRamp->classes) + ",\"lowest\":"
				+ (range ? Number(range->min) : std::string("null")) + ",\"highest\":" + (range ? Number(range->max) : std::string("null")) + "}";
		}
		const auto span = CoverageDataset::WaterLevelTimeSpan();
		std::string from = "null", to = "null";
		if (adjusted)
		{
			from = Quoted(TimeText(method.kind == WlaMethod::Kind::Instant ? method.time : method.start));
			to = method.kind == WlaMethod::Kind::Period ? Quoted(TimeText(method.end)) : "null";
		}
		return Keep(view, "{\"safetyContour\":" + Number(ENCCommon::SAFETY_CONTOUR) + ",\"shallowContour\":" + Number(ENCCommon::SHALLOW_CONTOUR)
			+ ",\"deepContour\":" + Number(ENCCommon::DEEP_CONTOUR) + ",\"enhancedSafetyContour\":" + (settings.enhancedSafetyContour ? "true" : "false")
			+ ",\"uncertainty\":" + (settings.adjustment.uncertainty ? "true" : "false")
			+ ",\"sun\":{\"on\":" + (settings.sunIllumination ? "true" : "false") + ",\"shown\":" + (CoverageDataset::SunIlluminationActive() ? "true" : "false")
			+ ",\"azimuth\":" + Number(settings.sun.azimuth) + ",\"elevation\":" + Number(settings.sun.elevation)
			+ "},\"colors\":" + ramp + ",\"waterLevel\":{\"from\":" + from + ",\"to\":" + to + ",\"applied\":" + (status.applied > 0 ? "true" : "false")
			+ ",\"indication\":" + (indication ? Quoted(*indication) : std::string("null")) + ",\"issues\":" + issues + "],\"chartDatum\":"
			+ DatumJson(status.s102Datum) + ",\"waterLevelDatum\":" + DatumJson(status.s104Datum) + ",\"firstRecord\":"
			+ (span ? Quoted(TimeText(span->first)) : std::string("null")) + ",\"lastRecord\":" + (span ? Quoted(TimeText(span->second)) : std::string("null")) + "}}");
	});
}

const char* opens100_view_make_update(opens100_view* view, int layer, const char* before, const char* update, const char* date)
{
	return Text(view, [&]() -> const char* {
		Layer* shown = LayerAt(view, layer);
		auto* cell = shown != nullptr && shown->IsS100Layer() ? dynamic_cast<S101Cell*>(static_cast<S100Layer*>(shown)->m_spatialObject) : nullptr;
		if (cell == nullptr)
		{
			return NoText(view, "the layer is not an S-101 cell");
		}
		if (update == nullptr || *update == '\0')
		{
			return NoText(view, "no update file");
		}
		const std::string day = date != nullptr ? date : "";
		if (!day.empty() && (day.size() != 8 || day.find_first_not_of("0123456789") != std::string::npos))
		{
			return NoText(view, "a date is YYYYMMDD");
		}
		const std::filesystem::path base = before != nullptr ? Path(before) : Path(FileOf(*cell).c_str());
		std::error_code ignored;
		if (!std::filesystem::exists(base, ignored))
		{
			Fail(view, "no file of the cell as it was", OPENS100_ERROR_NOT_FOUND);
			return nullptr;
		}

		// The cell as it was: the base file with the updates the cell has.
		S101Cell old(cell->GetFC());
		if (!old.Open(base.wstring()))
		{
			Fail(view, "the cell as it was cannot be read", OPENS100_ERROR_FORMAT);
			return nullptr;
		}
		const auto numberOf = [](const std::string& text) {
			int number = 0;
			(void)std::from_chars(text.data(), text.data() + text.size(), number);
			return number;
		};
		const int wanted = numberOf(cell->GetUpdateNumber());
		for (const std::wstring& file : S101Cell::FindUpdateFiles(base.wstring()))
		{
			const int next = numberOf(old.GetUpdateNumber()) + 1;
			if (next > wanted)
			{
				break;
			}
			// A base file issued again holds the updates before it.
			if (std::filesystem::path(file) != std::filesystem::path(S101Cell::UpdateFilePath(base.wstring(), next)))
			{
				continue;
			}
			if (const auto report = old.ApplyUpdateFile(file); !report.applied)
			{
				return NoText(view, report.message);
			}
		}

		const std::filesystem::path out = Path(update);
		if (out.extension() != std::filesystem::path(S101Cell::UpdateFilePath(L"x.000", wanted + 1)).extension())
		{
			return NoText(view, "the file of the next update is named " + Utf8(std::filesystem::path(S101Cell::UpdateFilePath(base.filename().wstring(), wanted + 1))));
		}
		S101Cell difference(cell->GetFC());
		const auto made = cell->MakeUpdate(old, difference, std::wstring(day.begin(), day.end()));
		if (!made.made)
		{
			return NoText(view, made.message);
		}
		difference.m_dsgir.m_dsid.m_dsnm = out.filename().wstring();
		if (!difference.Save(out.wstring()))
		{
			return NoText(view, "the update file cannot be written");
		}
		return Keep(view, "{\"edition\":" + std::to_string(made.edition) + ",\"update\":" + std::to_string(made.updateNumber)
			+ ",\"inserted\":" + std::to_string(made.inserted) + ",\"deleted\":" + std::to_string(made.deleted)
			+ ",\"modified\":" + std::to_string(made.modified) + "}");
	});
}

const char* opens100_view_update_report(const opens100_view* view, int kind, double corridor, const char* vessel, const char* identifier)
{
	return Text(view, [&]() -> const char* {
		using namespace s100::sdb;
		if (!view->database)
		{
			Fail(view, "no database is open", OPENS100_ERROR_NO_DATABASE);
			return nullptr;
		}
		if (kind != OPENS100_REPORT_CHARTS && kind != OPENS100_REPORT_PUBLICATIONS)
		{
			return NoText(view, "a report is one of OPENS100_REPORT_*");
		}
		const bool along = corridor > 0.0;
		if (along && (!std::isfinite(corridor) || !view->route || view->route->route.size() < 2))
		{
			return NoText(view, "the view has no route");
		}
		auto& database = view->database->database();
		auto request = GISLibrary::RequestUpdateReport(database, view->database->store(),
			kind == OPENS100_REPORT_CHARTS ? UpdateReportKind::Enc : UpdateReportKind::Enp, along ? &view->route->route : nullptr, corridor);
		request.vesselName = vessel != nullptr ? vessel : "";
		request.identifier = identifier != nullptr ? identifier : "";
		const auto datasets = database.datasets().all();
		const UpdateStatusReport report = MakeUpdateStatusReport(datasets, request);
		std::string rows = "[";
		for (const auto& row : report.rows)
		{
			Append(rows, "{\"server\":" + Quoted(row.dataServer) + ",\"product\":" + Quoted(row.product) + ",\"name\":" + Quoted(row.name)
				+ ",\"edition\":" + Quoted(row.edition) + ",\"update\":" + Quoted(row.update) + ",\"issued\":" + Quoted(row.issueDate)
				+ ",\"status\":" + Quoted(std::string(toString(row.status))) + "}");
		}
		return Keep(view, "{\"name\":" + Quoted(report.name) + ",\"content\":" + Quoted(report.content) + ",\"date\":" + Quoted(report.reportDate)
			+ ",\"referenceDate\":" + (report.referenceDate.empty() ? std::string("null") : Quoted(report.referenceDate)) + ",\"rows\":" + rows
			+ "],\"text\":" + Quoted(FormatUpdateStatusReport(report)) + "}");
	});
}
