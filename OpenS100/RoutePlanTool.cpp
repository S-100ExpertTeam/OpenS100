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
#include "../GISLibrary/ShipLayer.h"
#include "../GISLibrary/SkiaViewFrame.h"
#include "../GISLibrary/ViewingDate.h"
#include "../GeoMetryLibrary/ENCCommon.h"
#include "../GeoMetryLibrary/Scaler.h"
#include "../PortrayalCatalogue/PortrayalCatalogue.h"

#include <algorithm>
#include <cmath>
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

	// How many times faster than the clock the simulated ship sails.
	constexpr double kSimulationRate = 60.0;
	const s100::route::ShipHandling kHandling;

	// The most cells a chart is asked to give along a route: each one not on the screen is read
	// and portrayed for it.
	constexpr std::size_t kCellsAlongRoute = 24;
	// Nautical miles: the most the Uncertainty selector widens a corridor (500 m).
	constexpr double kRoomForUncertainty = 0.3;

	// Minutes and seconds, or hours and minutes for a long time.
	std::string Duration(double seconds)
	{
		const long total = std::lround(seconds);
		char text[32];
		if (total >= 3600)
		{
			std::snprintf(text, sizeof(text), "%ldh %02ldm", total / 3600, (total % 3600) / 60);
		}
		else
		{
			std::snprintf(text, sizeof(text), "%ldm %02lds", total / 60, total % 60);
		}
		return text;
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

const s100::route::Route* RoutePlanTool::CurrentRoute() const
{
	return HasRoute() ? &session->CurrentRoute() : nullptr;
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
	StopMonitoring();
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
		// The route may reach other cells now.
		ChartsMayHaveChanged(gis);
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
	ChartsMayHaveChanged(gis);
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
	// The flagged geometry is that in force on the viewing dates: other dates, other geometry.
	const GISLibrary::ViewingDates dates = GISLibrary::CurrentViewingDates();
	now.emplace_back(nullptr, static_cast<std::size_t>(dates.from) * 100000000u + static_cast<std::size_t>(dates.to));
	const auto take = [&](Layer* layer)
	{
		auto* chart = dynamic_cast<S100Layer*>(layer);
		auto* dataset = chart ? dynamic_cast<S100SpatialObject*>(chart->m_spatialObject) : nullptr;
		if (!dataset || !dataset->pcManager || !dataset->pcManager->displayListSENC)
		{
			return false;
		}
		const void* list = dataset->pcManager->displayListSENC;
		if (std::any_of(now.begin(), now.end(), [list](const auto& entry) { return entry.first == list; }))
		{
			return false;
		}
		cells.push_back({ chart, dataset, dataset->pcManager->displayListSENC });
		now.emplace_back(list, cells.size());
		return true;
	};
	// Where the route goes: the box of each leg with its corridor, and room for the Uncertainty
	// selector to widen it.
	std::vector<s100::sdb::BoundingBox> ground;
	if (session)
	{
		const auto& route = session->CurrentRoute();
		for (std::size_t i = 1; i < route.size(); ++i)
		{
			const auto& from = route[i - 1].position;
			const auto& to = route[i].position;
			const double miles = (std::max)({ route[i].xtlPort, route[i].xtlStarboard, distance }) + kRoomForUncertainty;
			const double north = miles / 60.0;
			const double steepest = (std::min)(89.0, (std::max)(std::abs(from.lat), std::abs(to.lat)));
			const double east = north / std::cos(steepest * 3.14159265358979323846 / 180.0);
			ground.push_back({ (std::min)(from.lon, to.lon) - east, (std::min)(from.lat, to.lat) - north,
				(std::max)(from.lon, to.lon) + east, (std::max)(from.lat, to.lat) + north });
		}
	}
	std::size_t beyond = 0;
	std::size_t unopened = 0;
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
				// And the cells along the route that it does not show now.
				const auto more = container->LayersWithin(ground, kCellsAlongRoute);
				for (Layer* inner : more.layers)
				{
					beyond += take(inner) ? 1 : 0;
				}
				unopened += more.leftOut;
				continue;
			}
			(void)take(layer);
		}
	};
	collect(gis.GetLayerManager());
	beyondView = beyond;
	leftOut = unopened;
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
		// How far out its positions may be, for the Uncertainty selector.
		sources.back().uncertainty = s100::alert::UncertaintyAreasOf(*cell.dataset);
	}
	Recheck();
}

s100::route::RouteMonitorCheckOptions RoutePlanTool::Options() const
{
	s100::route::RouteMonitorCheckOptions options;
	options.uncertainty = uncertainty;
	return options;
}

void RoutePlanTool::TakeCheckDistance()
{
	if (session && uncertainty != ENCCommon::ROUTE_CHECK_UNCERTAINTY)
	{
		uncertainty = ENCCommon::ROUTE_CHECK_UNCERTAINTY;
		if (distance == ENCCommon::ROUTE_CHECK_DISTANCE)
		{
			Recheck();
		}
	}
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
		check = s100::route::CheckRoute(session->CurrentRoute(), sources, Options());
	}
	if (tracker)
	{
		// The route changed under the ship: she makes for the same waypoint of the new one.
		const auto target = tracker->TargetIndex();
		if (!session || !target || *target >= session->CurrentRoute().size())
		{
			StopMonitoring();
		}
		else
		{
			tracker = std::make_unique<s100::route::RouteTracker>(session->CurrentRoute(), kHandling, s100::route::RouteTrackerSettings{}, *target);
			Watch();
		}
	}
}

bool RoutePlanTool::ToggleMonitoring(CGISLibraryApp& gis)
{
	if (tracker)
	{
		StopMonitoring();
		return true;
	}
	if (!session || session->CurrentRoute().size() < 2)
	{
		return false;
	}
	ChartsMayHaveChanged(gis);
	session->SetMode(RouteEditMode::Edit);
	const auto& route = session->CurrentRoute();
	tracker = std::make_unique<s100::route::RouteTracker>(route, kHandling);
	fix = {};
	fix.position = route[0].position;
	fix.cog = s100::route::RhumbLegBetween(route[0].position, route[1].position).bearing;
	fix.heading = fix.cog;
	fix.sog = route[1].speed;
	fix.rot = 0.0;
	rateOfTurnLimit.reset();
	arrived = false;
	Watch();
	return true;
}

void RoutePlanTool::StopMonitoring()
{
	tracker.reset();
	watch.reset();
	ahead = {};
	arrived = false;
}

bool RoutePlanTool::Tick(double seconds)
{
	if (!tracker || arrived)
	{
		return false;
	}
	// A second of the ship's time at a step: she steers what the tracker orders, no faster
	// than the turn allows.
	double left = seconds * kSimulationRate;
	while (left > 0.0 && !arrived)
	{
		const double step = (std::min)(left, 1.0);
		left -= step;
		const auto order = tracker->Update(fix);
		if (order.arrived)
		{
			arrived = true;
			fix.sog = 0.0;
			fix.rot = 0.0;
			break;
		}
		if (order.commandedRateOfTurnLimit)
		{
			rateOfTurnLimit = order.commandedRateOfTurnLimit;
		}
		if (order.commandedSpeed && *order.commandedSpeed > 0.0)
		{
			fix.sog = *order.commandedSpeed;
		}
		double turned = 0.0;
		if (order.commandedHeading)
		{
			const double off = std::remainder(*order.commandedHeading - fix.cog, 360.0);
			const double most = rateOfTurnLimit.value_or(kHandling.maxRateOfTurn) * step / 60.0;
			turned = std::clamp(off, -most, most);
		}
		fix.cog = std::fmod(fix.cog + turned + 360.0, 360.0);
		fix.heading = fix.cog;
		fix.rot = turned * 60.0 / step;
		fix.position = s100::route::RhumbDestination(fix.position, fix.cog, fix.sog * step / 3600.0);
		fix.time += step;
	}
	Watch();
	return true;
}

void RoutePlanTool::Watch()
{
	watch.reset();
	ahead = {};
	if (!tracker || !session)
	{
		return;
	}
	const auto& route = tracker->TrackedRoute();
	const auto target = tracker->TargetIndex();
	s100::route::RouteMonitorInput input;
	input.fix = fix;
	input.targetIndex = target;
	input.alteringCourse = tracker->AlteringCourse();
	if (target && *target + 1 < route.size())
	{
		const auto& waypoint = route[*target];
		const double wheelOver = s100::route::WheelOverDistance(waypoint.speed, waypoint.radius, kHandling,
			route[*target - 1].position, waypoint.position, route[*target + 1].position);
		input.distanceToWheelOver = (std::max)(0.0, s100::route::RhumbLegBetween(fix.position, waypoint.position).distance - wheelOver);
	}
	watch = s100::route::MonitorRoute(route, input);
	ahead = s100::route::CheckRouteMonitoring(route, target, fix, sources, Options());
}

void RoutePlanTool::DrawExtended(s100::render::IRenderer& renderer, Scaler& scaler, const s100::route::RouteCheckResult& result)
{
	const auto project = GISLibrary::RouteProjectionOf(scaler);
	s100::render::Path path;
	for (const auto& leg : result.legs)
	{
		for (const auto& ring : leg.extended)
		{
			s100::render::PathFigure figure;
			bool started = false;
			for (const auto& position : ring)
			{
				const auto pixel = project(position);
				if (!pixel)
				{
					continue;
				}
				const s100::render::PointF point{ static_cast<float>(pixel->x), static_cast<float>(pixel->y) };
				if (!started)
				{
					figure.start = point;
					started = true;
				}
				else
				{
					figure.lines.push_back(point);
				}
			}
			if (started && figure.lines.size() >= 2)
			{
				figure.closed = true;
				path.figures.push_back(std::move(figure));
			}
		}
	}
	if (path.figures.empty())
	{
		return;
	}
	renderer.SetTransform({});
	s100::render::Stroke stroke;
	stroke.width = 1.5f;
	stroke.dashes = { 6.0f, 4.0f };
	renderer.StrokePath(path, { 0.55f, 0.0f, 0.55f, 1.0f }, stroke);
}

void RoutePlanTool::DrawMonitoring(s100::render::IRenderer& renderer, Scaler& scaler)
{
	// The area searched in front of the ship.
	const auto project = GISLibrary::RouteProjectionOf(scaler);
	s100::render::PathFigure ring;
	bool started = false;
	for (const auto& position : ahead.lookAhead)
	{
		const auto pixel = project(position);
		if (!pixel)
		{
			continue;
		}
		const s100::render::PointF point{ static_cast<float>(pixel->x), static_cast<float>(pixel->y) };
		if (!started)
		{
			ring.start = point;
			started = true;
		}
		else
		{
			ring.lines.push_back(point);
		}
	}
	if (started && ring.lines.size() >= 2)
	{
		ring.closed = true;
		s100::render::Path path;
		path.figures.push_back(std::move(ring));
		const auto worst = s100::alert::HighestAlertPriority(ahead.ahead);
		s100::render::ColorF colour = worst ? ColourOf(*worst) : s100::render::ColorF{ 0.0f, 0.47f, 0.16f, 1.0f };
		renderer.SetTransform({});
		s100::render::Fill fill;
		fill.color = { colour.r, colour.g, colour.b, 0.12f };
		renderer.FillPath(path, fill);
		s100::render::Stroke stroke;
		stroke.width = 2.0f;
		stroke.dashes = { 4.0f, 3.0f };
		renderer.StrokePath(path, colour, stroke);
	}

	// Own ship over it.
	s100::ship::OwnShip own;
	own.position = { fix.position.lon, fix.position.lat };
	own.hasPosition = true;
	own.motion.heading = fix.heading;
	own.motion.course = fix.cog;
	own.motion.speed = fix.sog;
	own.motion.rateOfTurn = fix.rot;
	own.length = 120.0;
	own.beam = 20.0;
	own.time = fix.time;
	if (const auto figure = s100::ship::OwnShipFigure(own))
	{
		GISLibrary::ShipDrawOptions options;
		GISLibrary::DrawShips(renderer, scaler, std::span<const s100::ship::ShipFigure>(&*figure, 1), options);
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
				// Under way what is highlighted is what the ship is bound for: the leg she is
				// on, the next, and what lies in front of her.
				GISLibrary::DrawRouteCheck(*renderer, *scaler, tracker ? ahead.check : check, style);
				DrawExtended(*renderer, *scaler, tracker ? ahead.check : check);
			}
			GISLibrary::RouteDrawOptions options;
			options.selected = session->SelectedIndex();
			if (tracker)
			{
				options.activeLeg = tracker->TargetIndex();
			}
			const auto scene = session->Scene();
			GISLibrary::DrawRoute(*renderer, *scaler, scene, options);
			if (const auto& guide = session->Guide())
			{
				GISLibrary::DrawRouteGuide(*renderer, *scaler, *guide, options);
			}
			if (tracker)
			{
				DrawMonitoring(*renderer, *scaler);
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
	if (tracker)
	{
		const ColorF alarm = ColourOf(s100::alert::AlertPriority::Alarm);
		char text[200];
		if (arrived)
		{
			rows.push_back({ "Route monitoring: arrived at the last waypoint (M to stop)", clear });
		}
		else if (watch)
		{
			std::snprintf(text, sizeof(text), "Route monitoring (simulated own ship, x%.0f): leg %zu to WP %zu, course %s, %.1f kn",
				kSimulationRate, watch->activeLeg, watch->activeLeg + 1, s100::route::FormatRouteBearing(watch->course).c_str(), fix.sog);
			rows.push_back({ text, ink });
			const bool off = std::find(watch->alarms.begin(), watch->alarms.end(), s100::route::RouteAlarm::OffTrack) != watch->alarms.end();
			std::snprintf(text, sizeof(text), "XTE %.0f m to %s (limit %.0f m)   DTW %s   BTW %s   TTG %s",
				std::abs(watch->xte), watch->xte < 0.0 ? "port" : "starboard", watch->xteLimit,
				s100::route::FormatRouteDistance(watch->dtw).c_str(), s100::route::FormatRouteBearing(watch->btw).c_str(),
				watch->ttg ? Duration(*watch->ttg).c_str() : "-");
			rows.push_back({ text, off ? alarm : ink });
			for (const auto raised : watch->alarms)
			{
				rows.push_back({ std::string("Route: ") + s100::route::RouteAlarmName(raised),
					raised == s100::route::RouteAlarm::OffTrack ? alarm : ColourOf(s100::alert::AlertPriority::Warning) });
			}
		}
		if (sources.empty())
		{
			rows.push_back({ "Charts: no S-101 cell on the chart", ink });
		}
		else
		{
			s100::route::LegCheck front;
			front.alerts = ahead.ahead;
			const auto worst = s100::alert::HighestAlertPriority(ahead.ahead);
			rows.push_back({ "Ahead of own ship: " + s100::route::LegIssueSummary(front).value_or("clear"), worst ? ColourOf(*worst) : clear });
			for (const auto& leg : ahead.check.legs)
			{
				const auto summary = s100::route::LegIssueSummary(leg);
				const auto priority = s100::alert::HighestAlertPriority(leg.alerts);
				rows.push_back({ std::string(watch && leg.legIndex == watch->activeLeg ? "This leg" : "Next leg") + " (WP " + std::to_string(leg.legIndex)
					+ " - WP " + std::to_string(leg.legIndex + 1) + "): " + summary.value_or("clear"), priority ? ColourOf(*priority) : clear });
			}
		}
	}
	else if (route.size() >= 2)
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
	if (route.size() >= 2 && (beyondView > 0 || leftOut > 0))
	{
		std::string text = "Charts beyond the view: " + std::to_string(beyondView) + " checked";
		if (leftOut > 0)
		{
			text += ", " + std::to_string(leftOut) + " not opened (too many along the route)";
		}
		rows.push_back({ text, leftOut > 0 ? ColourOf(s100::alert::AlertPriority::Caution) : ink });
	}
	if (route.size() >= 2 && !sources.empty())
	{
		// The Uncertainty selector, and what it did to the areas searched.
		if (!uncertainty)
		{
			rows.push_back({ "Uncertainty: off (U turns it on)", ink });
		}
		else
		{
			const bool known = std::any_of(sources.begin(), sources.end(),
				[](const s100::alert::AlertSource& source) { return !source.uncertainty.empty(); });
			std::string text = known ? "Uncertainty: on" : "Uncertainty: on - the charts give no zone of confidence";
			if (tracker && ahead.lookAheadUncertainty > 0.0)
			{
				char more[60];
				std::snprintf(more, sizeof(more), ", ahead +%.0f m", ahead.lookAheadUncertainty);
				text += more;
			}
			for (const auto& leg : (tracker ? ahead.check : check).legs)
			{
				double worst = 0.0;
				for (const auto& stretch : leg.uncertainty)
				{
					worst = (std::max)(worst, stretch.metres);
				}
				if (worst > 0.0)
				{
					char more[60];
					std::snprintf(more, sizeof(more), ", leg %zu +%.0f m", leg.legIndex, worst);
					text += more;
				}
			}
			rows.push_back({ text, { 0.55f, 0.0f, 0.55f, 1.0f } });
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
