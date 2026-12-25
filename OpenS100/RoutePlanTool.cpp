#include "pch.h"
#include "RoutePlanTool.h"

#include "DeviceContextTarget.h"

#include "../GISLibrary/AlertDisplayList.h"
#include "../GISLibrary/ColorPalette.h"
#include "../GISLibrary/GISLibrary.h"
#include "../GISLibrary/Layer.h"
#include "../GISLibrary/LayerContainer.h"
#include "../GISLibrary/LayerManager.h"
#include "../GISLibrary/PCOutputSchemaManager.h"
#include "../GISLibrary/RouteCheckLayer.h"
#include "../GISLibrary/RouteLayer.h"
#include "../GISLibrary/S100Layer.h"
#include "../GISLibrary/S100SpatialObject.h"
#include "../GISLibrary/SkiaViewFrame.h"
#include "../GeoMetryLibrary/ENCCommon.h"
#include "../GeoMetryLibrary/Scaler.h"
#include "../PortrayalCatalogue/PortrayalCatalogue.h"

#include <filesystem>
#include <functional>

namespace
{
	using s100::route::RouteEditMode;

	s100::route::RoutePointer PointerAt(CGISLibraryApp& gis, CPoint point)
	{
		s100::route::RoutePointer pointer;
		pointer.position = GISLibrary::RoutePositionAt(*gis.GetScaler(), point.x, point.y);
		pointer.pixel = { static_cast<double>(point.x), static_cast<double>(point.y) };
		return pointer;
	}

	std::wstring Wide(const std::string& utf8)
	{
		if (utf8.empty())
		{
			return {};
		}
		const int length = ::MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
		std::wstring wide(static_cast<std::size_t>(length), L'\0');
		::MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), length);
		return wide;
	}

	std::string Narrow(const std::wstring& wide)
	{
		if (wide.empty())
		{
			return {};
		}
		const int length = ::WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
		std::string utf8(static_cast<std::size_t>(length), '\0');
		::WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), utf8.data(), length, nullptr, nullptr);
		return utf8;
	}

	s100::render::ColorF ColourOf(s100::alert::AlertPriority priority)
	{
		switch (priority)
		{
		case s100::alert::AlertPriority::Alarm: return { 0.78f, 0.08f, 0.08f, 1.0f };
		case s100::alert::AlertPriority::Warning: return { 0.78f, 0.39f, 0.0f, 1.0f };
		case s100::alert::AlertPriority::Caution: return { 0.59f, 0.47f, 0.0f, 1.0f };
		default: return { 0.12f, 0.12f, 0.12f, 1.0f };
		}
	}
}

RoutePlanTool::RoutePlanTool() = default;
RoutePlanTool::~RoutePlanTool() = default;

void RoutePlanTool::Ensure(CGISLibraryApp& gis)
{
	if (session)
	{
		return;
	}
	s100::route::RouteEditSession::Options options;
	distance = ENCCommon::ROUTE_CHECK_DISTANCE;
	options.defaults.xtl = distance;
	CGISLibraryApp* view = &gis;
	options.project = [view](s100::route::Position position)
	{
		return GISLibrary::RouteProjectionOf(*view->GetScaler())(position);
	};
	options.onChange = [this](const s100::route::Route&)
	{
		Recheck();
	};
	session = std::make_unique<s100::route::RouteEditSession>(std::move(options));
}

bool RoutePlanTool::HasRoute() const
{
	return session && !session->CurrentRoute().empty();
}

bool RoutePlanTool::Laying() const
{
	return session && session->Mode() == RouteEditMode::Append;
}

void RoutePlanTool::ToggleLaying(CGISLibraryApp& gis)
{
	Ensure(gis);
	ChartsMayHaveChanged(gis);
	if (session->Mode() == RouteEditMode::Append)
	{
		session->SetMode(session->CurrentRoute().empty() ? RouteEditMode::None : RouteEditMode::Edit);
	}
	else
	{
		session->SetMode(RouteEditMode::Append);
	}
}

void RoutePlanTool::Clear(CGISLibraryApp& gis)
{
	Ensure(gis);
	session->SetMode(RouteEditMode::None);
	session->SetRoute({});
	Recheck();
}

bool RoutePlanTool::ButtonDown(CGISLibraryApp& gis, CPoint point)
{
	return session && session->Mode() == RouteEditMode::Edit && session->DragStart(PointerAt(gis, point));
}

void RoutePlanTool::DragMove(CGISLibraryApp& gis, CPoint point)
{
	if (session)
	{
		session->DragMove(PointerAt(gis, point));
	}
}

void RoutePlanTool::DragEnd(CGISLibraryApp& gis, CPoint point)
{
	if (session)
	{
		session->DragEnd(PointerAt(gis, point));
	}
}

void RoutePlanTool::PointerMove(CGISLibraryApp& gis, CPoint point)
{
	if (session && session->Mode() != RouteEditMode::None)
	{
		session->PointerMove(PointerAt(gis, point));
	}
}

bool RoutePlanTool::Click(CGISLibraryApp& gis, CPoint point)
{
	if (!session || session->Mode() == RouteEditMode::None)
	{
		return false;
	}
	session->Click(PointerAt(gis, point));
	return session->Mode() == RouteEditMode::Append || session->SelectedIndex().has_value();
}

bool RoutePlanTool::RightClick(CGISLibraryApp& gis, CWnd& view, CPoint point)
{
	if (!session || session->Mode() == RouteEditMode::None)
	{
		return false;
	}
	const bool laying = session->Mode() == RouteEditMode::Append;
	const auto items = session->ContextMenu(PointerAt(gis, point));
	if (items.empty())
	{
		// A right click ends the laying and offers nothing.
		return laying;
	}
	CMenu menu;
	menu.CreatePopupMenu();
	for (std::size_t i = 0; i < items.size(); ++i)
	{
		menu.AppendMenuW(MF_STRING, static_cast<UINT_PTR>(i + 1), Wide(items[i].label).c_str());
	}
	CPoint screen = point;
	view.ClientToScreen(&screen);
	const int chosen = menu.TrackPopupMenu(TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN, screen.x, screen.y, &view);
	if (chosen >= 1 && static_cast<std::size_t>(chosen) <= items.size() && items[chosen - 1].run)
	{
		items[chosen - 1].run();
	}
	return true;
}

bool RoutePlanTool::Key(CGISLibraryApp& /*gis*/, s100::route::RouteEditKey key)
{
	return session && session->Key(key);
}

void RoutePlanTool::ChartsMayHaveChanged(CGISLibraryApp& gis)
{
	// What the flagged geometry would be taken from now.
	struct Cell
	{
		S100Layer* layer;
		S100SpatialObject* dataset;
		SENC_DisplayList* displayList;
	};
	std::vector<Cell> cells;
	std::vector<std::pair<const void*, std::size_t>> now;
	// The cells opened one by one, and those a chart (of the System Database, of an exchange set)
	// shows now.
	const std::function<void(LayerManager*)> collect = [&](LayerManager* manager)
	{
		if (!manager)
		{
			return;
		}
		for (Layer* layer : manager->layers)
		{
			if (!layer || !layer->IsOn())
			{
				continue;
			}
			if (auto* container = !layer->IsS100Layer() ? dynamic_cast<GISLibrary::LayerContainer*>(layer->m_spatialObject) : nullptr)
			{
				collect(container->GetInnerLayers());
				continue;
			}
			auto* chart = dynamic_cast<S100Layer*>(layer);
			auto* dataset = chart ? dynamic_cast<S100SpatialObject*>(chart->m_spatialObject) : nullptr;
			if (!dataset || !dataset->pcManager || !dataset->pcManager->displayListSENC)
			{
				continue;
			}
			cells.push_back({ chart, dataset, dataset->pcManager->displayListSENC });
			now.emplace_back(dataset->pcManager->displayListSENC, cells.size());
		}
	};
	collect(gis.GetLayerManager());
	if (now == sourcesOf)
	{
		return;
	}
	sourcesOf = std::move(now);

	sources.clear();
	portrayal = nullptr;
	styleOf.clear();
	for (const Cell& cell : cells)
	{
		if (!portrayal)
		{
			portrayal = cell.layer->GetPC();
		}
		const s100::alert::AlertCatalogue* catalogue = nullptr;
		if (auto* portrayal = cell.layer->GetPC())
		{
			const std::string folder = portrayal->GetRootPath();
			auto found = catalogues.find(folder);
			if (found == catalogues.end())
			{
				found = catalogues.emplace(folder, s100::alert::ReadAlertCatalogueOfPortrayal(std::filesystem::path(Wide(folder)))).first;
			}
			if (found->second)
			{
				catalogue = &*found->second;
			}
		}
		const std::string name = Narrow(cell.layer->GetLayerName());
		sources.push_back(s100::alert::AlertSourceOf(*cell.displayList, name, name, catalogue));
		// Where a cell of a larger scale has data, what this one flags is left out.
		sources.back().coverage = s100::alert::AlertCoverageOf(*cell.dataset);
	}
	Recheck();
}

void RoutePlanTool::TakeCheckDistance()
{
	if (!session || distance == ENCCommon::ROUTE_CHECK_DISTANCE)
	{
		return;
	}
	distance = ENCCommon::ROUTE_CHECK_DISTANCE;
	s100::route::RouteDefaults defaults;
	defaults.xtl = distance;
	session->SetDefaults(defaults);
	// The legs laid already take it too: the corridor drawn is the area checked.
	s100::route::Route route = session->CurrentRoute();
	for (auto& waypoint : route)
	{
		if (waypoint.type != s100::route::WaypointType::Start)
		{
			waypoint.xtlPort = distance;
			waypoint.xtlStarboard = distance;
		}
	}
	session->SetRoute(std::move(route));
	Recheck();
}

void RoutePlanTool::Recheck()
{
	check = {};
	if (session && session->CurrentRoute().size() >= 2)
	{
		check = s100::route::CheckRoute(session->CurrentRoute(), sources);
	}
}

void RoutePlanTool::Draw(CGISLibraryApp& gis, HDC deviceContext, const CRect& view)
{
	if (!session || (session->Mode() == RouteEditMode::None && session->CurrentRoute().empty()))
	{
		return;
	}
	TakeCheckDistance();
	Scaler* scaler = gis.GetScaler();
	auto& frame = GISLibrary::SkiaViewFrame::Shared();
	if (frame.Begin(*scaler))
	{
		if (auto* renderer = frame.Renderer(portrayal))
		{
			// The highlights in the colours of the palette in use, with the catalogue's own
			// indication highlight.
			if (portrayal)
			{
				const std::string palette = portrayal->GetCurrentPaletteName();
				if (styleOf != palette || styleOf.empty())
				{
					s100::render::ColorPalette colours;
					style = colours.Read(*portrayal, palette) ? GISLibrary::RouteCheckStyleOf(colours) : GISLibrary::RouteCheckStyle{};
					style.indicationSymbol = "INDHLT01";
					style.indicationLineStyle = "INDHLT02";
					styleOf = palette;
				}
			}
			else
			{
				style = {};
			}
			// While something is dragged the route drawn is the preview, which was not checked.
			if (!session->Drag())
			{
				GISLibrary::DrawRouteCheck(*renderer, *scaler, check, style);
			}
			GISLibrary::RouteDrawOptions options;
			options.selected = session->SelectedIndex();
			const auto scene = session->Scene();
			GISLibrary::DrawRoute(*renderer, *scaler, scene, options);
			if (const auto& guide = session->Guide())
			{
				GISLibrary::DrawRouteGuide(*renderer, *scaler, *guide, options);
			}
			DrawBox(*renderer, view);
		}
		frame.End(&SharedDeviceContextTarget(deviceContext));
	}
}

void RoutePlanTool::DrawBox(s100::render::IRenderer& renderer, const CRect& view)
{
	using s100::render::ColorF;
	struct Row
	{
		std::string text;
		ColorF colour;
	};
	std::vector<Row> rows;
	const ColorF ink{ 0.12f, 0.12f, 0.12f, 1.0f };
	const ColorF clear{ 0.0f, 0.47f, 0.16f, 1.0f };
	const auto& route = session->CurrentRoute();
	if (session->Mode() == RouteEditMode::Append)
	{
		rows.push_back({ "Route: click to put waypoints down; R, Esc or right click to stop", { 0.0f, 0.35f, 0.78f, 1.0f } });
	}
	if (route.size() >= 2)
	{
		if (sources.empty())
		{
			rows.push_back({ "Route check: no S-101 cell on the chart", ink });
		}
		else if (check.alerts.empty())
		{
			rows.push_back({ "Route check (" + s100::route::FormatRouteDistance(distance) + " either side): clear", clear });
		}
		else
		{
			const auto highest = check.highestPriority.value_or(s100::alert::AlertPriority::Indication);
			rows.push_back({ "Route check (" + s100::route::FormatRouteDistance(distance) + " either side): " + std::to_string(check.alerts.size()) + " found, highest "
				+ s100::alert::AlertPriorityName(highest), ColourOf(highest) });
		}
		for (const auto& leg : check.legs)
		{
			const auto summary = s100::route::LegIssueSummary(leg);
			const auto priority = s100::alert::HighestAlertPriority(leg.alerts);
			rows.push_back({ "Leg " + std::to_string(leg.legIndex) + " (WP " + std::to_string(leg.legIndex) + " - WP "
				+ std::to_string(leg.legIndex + 1) + "): " + summary.value_or("clear"), priority ? ColourOf(*priority) : clear });
		}
	}
	if (rows.empty())
	{
		return;
	}

	const float rowHeight = 22.0f;
	const float width = static_cast<float>((std::min)(view.Width() - 24, 900));
	if (width < 120.0f)
	{
		return;
	}
	const float left = static_cast<float>(view.left) + 12.0f;
	const float top = static_cast<float>(view.top) + 12.0f;
	const float height = 12.0f + rowHeight * static_cast<float>(rows.size());

	renderer.SetTransform({});
	s100::render::Path box;
	s100::render::PathFigure outline;
	outline.start = { left, top };
	outline.lines = { { left + width, top }, { left + width, top + height }, { left, top + height } };
	outline.closed = true;
	box.figures.push_back(std::move(outline));
	s100::render::Fill paper;
	paper.color = { 1.0f, 1.0f, 1.0f, 0.94f };
	renderer.FillPath(box, paper);
	renderer.StrokePath(box, { 0.5f, 0.5f, 0.5f, 1.0f }, s100::render::Stroke{});

	s100::render::TextFont font;
	font.size = 15.0f;
	float y = top + 8.0f;
	for (Row& row : rows)
	{
		// A row that is too long ends in dots. Bytes are taken off whole characters at a time.
		const float room = width - 20.0f;
		if (renderer.MeasureText(row.text, font).width > room)
		{
			while (!row.text.empty() && renderer.MeasureText(row.text + "...", font).width > room)
			{
				do
				{
					row.text.pop_back();
				} while (!row.text.empty() && (static_cast<unsigned char>(row.text.back()) & 0xC0) == 0x80);
			}
			row.text += "...";
		}
		renderer.FillText(row.text, { left + 10.0f, y }, font, row.colour);
		y += rowHeight;
	}
}
