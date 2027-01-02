// What the C API draws over the charts, and the ships and the route it is asked about.
#include "opens100.h"

#include "Detail/View.h"

#include "../GISLibrary/AlertDisplayList.h"
#include "../GISLibrary/ChartFurniture.h"
#include "../GISLibrary/ColorPalette.h"
#include "../GISLibrary/PCOutputSchemaManager.h"
#include "../GISLibrary/RouteCheckLayer.h"
#include "../GISLibrary/RouteCheckSources.h"
#include "../GISLibrary/RouteLayer.h"
#include "../GISLibrary/ShipLayer.h"
#include "../GISLibrary/SymbolPicture.h"
#include "../GISLibrary/ViewingDate.h"
#include "../Route/RouteFile.h"
#include "../Route/RouteSimulation.h"

#include <list>
#include <span>

using namespace opens100_detail;

namespace
{
	using GISLibrary::ColorF;

	// The ENC portrayal catalogue, whose symbols and colours these are drawn with; or null.
	PortrayalCatalogue* Chart(const opens100_view* view)
	{
		return App(view).GetCatalogManager()->getPC(std::string("S-101"));
	}

	ColorF ColourOf(unsigned int rgba)
	{
		const auto part = [rgba](int shift) { return static_cast<float>((rgba >> shift) & 0xffu) / 255.0f; };
		return { part(24), part(16), part(8), part(0) };
	}

	void DrawShape(s100::render::IRenderer& renderer, const s100::route::RouteProjection& project, const opens100_view::Shape& shape, bool symbols)
	{
		std::vector<s100::render::PointF> points;
		for (const auto& position : shape.positions)
		{
			if (const auto pixel = project(position))
			{
				points.push_back({ static_cast<float>(pixel->x), static_cast<float>(pixel->y) });
			}
		}
		if (points.empty())
		{
			return;
		}
		renderer.SetTransform({});
		if (shape.kind == OPENS100_SHAPE_TEXT)
		{
			s100::render::TextFont font;
			font.size = shape.size;
			renderer.FillText(shape.text, points.front(), font, shape.colour);
			return;
		}
		if (shape.kind == OPENS100_SHAPE_SYMBOL)
		{
			if (symbols)
			{
				renderer.DrawSymbol(shape.text, points.front(), 0.0f, shape.size > 0.0f ? shape.size : static_cast<float>(GetDotsPerCM() / 10.0));
			}
			return;
		}
		const bool area = shape.kind == OPENS100_SHAPE_AREA;
		if (points.size() < (area ? 3u : 2u))
		{
			return;
		}
		s100::render::Path path;
		path.figures.push_back({ .start = points.front(), .lines = { points.begin() + 1, points.end() }, .closed = area });
		ColorF line = shape.colour;
		if (area)
		{
			s100::render::Fill fill;
			fill.color = shape.colour;
			renderer.FillPath(path, fill);
			line.a = 1.0f;
		}
		if (shape.size > 0.0f)
		{
			s100::render::Stroke stroke;
			stroke.width = shape.size;
			renderer.StrokePath(path, line, stroke);
		}
	}

	std::optional<double> Known(double value)
	{
		return std::isfinite(value) ? std::optional(value) : std::nullopt;
	}

	bool OnEarth(double longitude, double latitude)
	{
		return std::isfinite(longitude) && std::fabs(longitude) <= 360.0 && std::fabs(latitude) <= 90.0;
	}

	// The waypoint at an index, or null.
	s100::route::Waypoint* WaypointAt(opens100_view* view, int index)
	{
		return view->route && index >= 0 && static_cast<std::size_t>(index) < view->route->route.size()
			? &view->route->route[static_cast<std::size_t>(index)] : nullptr;
	}

	// The route is another one: what was found on the old one is forgotten.
	int Changed(opens100_view* view, s100::route::Route route)
	{
		view->route->route = s100::route::NormalizeRouteWaypointSequence(std::move(route));
		view->routeCheck = {};
		return 1;
	}

	// What the portrayal of the S-101 datasets shown flags with an alert. The catalogues of the
	// alerts outlive the sources that name them.
	// The charts a check of these legs searches: those shown, and those the database or an exchange
	// set has along them, whatever the view shows.
	GISLibrary::RouteCheckSources SourcesOf(const opens100_view* view, std::span<const s100::route::Waypoint> legs, double corridor)
	{
		if (!view->stale)
		{
			SyncDepths(view);   // charts opened for the check are portrayed as the others are
		}
		auto found = GISLibrary::CollectRouteCheckSources(*App(view).GetLayerManager(), GISLibrary::RouteGround(legs, corridor));
		for (std::size_t i = 0; i < found.sources.size(); i++)
		{
			found.sources[i].id = found.sources[i].name = FileOf(*found.datasets[i]);
		}
		return found;
	}

	void AppendAlerts(std::string& list, const std::vector<s100::alert::DetectedAlert>& alerts, std::optional<std::size_t> leg)
	{
		for (const auto& alert : alerts)
		{
			Append(list, std::string("{") + (leg ? "\"leg\":" + std::to_string(*leg) + "," : "")
				+ "\"priority\":" + Quoted(s100::alert::AlertPriorityName(alert.priority)) + ",\"message\":" + Quoted(alert.message)
				+ ",\"alert\":" + Quoted(alert.reference) + ",\"code\":" + Quoted(alert.featureCode) + ",\"id\":" + Quoted(alert.featureId)
				+ ",\"dataset\":" + Quoted(alert.sourceId) + "}");
		}
	}

	std::string AlertsJson(std::optional<s100::alert::AlertPriority> priority, const std::string& list, const GISLibrary::RouteCheckSources& of)
	{
		return "{\"priority\":" + (priority ? Quoted(s100::alert::AlertPriorityName(*priority)) : std::string("null")) + ",\"alerts\":" + list
			+ "],\"charts\":" + std::to_string(of.sources.size()) + ",\"leftOut\":" + std::to_string(of.leftOut) + "}";
	}
}

void opens100_detail::DrawOver(opens100_view* view, GISLibrary::SkiaViewFrame& frame)
{
	GF::FeatureType* marked = Marked(view);
	const bool route = view->route && !view->route->route.empty();
	if (!marked && !route && !view->ship && view->targets.empty() && view->overlay.empty() && !view->furniture)
	{
		return;
	}
	Scaler& scaler = *view->app.GetScaler();
	PortrayalCatalogue* chart = Chart(view);
	s100::render::ColorPalette palette;
	const bool coloured = (route || view->ship || !view->targets.empty() || view->furniture) && chart != nullptr
		&& palette.Read(*chart, chart->GetCurrentPaletteName());
	if (!frame.Begin(scaler))
	{
		return;
	}
	if (auto* renderer = frame.Renderer(chart))
	{
		if (route)
		{
			auto check = coloured ? GISLibrary::RouteCheckStyleOf(palette) : GISLibrary::RouteCheckStyle{};
			if (chart != nullptr)
			{
				check.indicationSymbol = "INDHLT01";
				check.indicationLineStyle = "INDHLT02";
			}
			GISLibrary::DrawRouteCheck(*renderer, scaler, view->routeCheck, check);
			GISLibrary::RouteDrawOptions options;
			if (coloured)
			{
				options.colours = GISLibrary::RouteColoursOf(palette);
			}
			const auto scene = s100::route::BuildRouteScene(view->route->route, view->route->actionPoints);
			GISLibrary::DrawRoute(*renderer, scaler, scene, options);
		}
		if (view->ship || !view->targets.empty())
		{
			GISLibrary::ShipDrawOptions options;
			if (coloured)
			{
				options.colours = GISLibrary::ShipColoursOf(palette);
			}
			const auto scene = s100::ship::BuildShipScene(view->ship ? &*view->ship : nullptr, view->targets);
			GISLibrary::DrawShips(*renderer, scaler, scene, options);
		}
		if (marked && !marked->IsNoGeometry() && marked->GetGeometry() != nullptr)
		{
			GISLibrary::DrawFeatureHighlight(*renderer, scaler, marked->GetGeometry(), 0.0f, 0.0f);
		}
		const auto project = GISLibrary::RouteProjectionOf(scaler);
		for (const auto& shape : view->overlay)
		{
			DrawShape(*renderer, project, shape, chart != nullptr);
		}
		if (view->furniture)
		{
			auto style = coloured ? GISLibrary::ChartFurnitureStyleOf(palette) : GISLibrary::ChartFurnitureStyle{};
			if (chart != nullptr)
			{
				style.northArrowSymbol = "NORTHAR1";
			}
			GISLibrary::DrawScaleBar(*renderer, scaler, style);
			GISLibrary::DrawNorthArrow(*renderer, scaler, style);
			GISLibrary::DrawViewingDateIndication(*renderer, scaler,
				GISLibrary::ViewingDateIndication(GISLibrary::CurrentViewingDates(), GISLibrary::TodayDate()));
		}
	}
	frame.End();
}

int opens100_view_add_shape(opens100_view* view, int kind, const double* positions, int count, unsigned int rgba, float size, const char* text)
{
	return Guarded(view, [&] {
		const bool named = kind == OPENS100_SHAPE_SYMBOL || kind == OPENS100_SHAPE_TEXT;
		if (kind < OPENS100_SHAPE_LINE || kind > OPENS100_SHAPE_TEXT)
		{
			return Fail(view, "a kind is one of OPENS100_SHAPE_*");
		}
		if (positions == nullptr || count < (kind == OPENS100_SHAPE_AREA ? 3 : kind == OPENS100_SHAPE_LINE ? 2 : 1))
		{
			return Fail(view, "too few positions");
		}
		if (!(size >= 0.0f) || (named && (text == nullptr || (kind == OPENS100_SHAPE_TEXT && size == 0.0f))))
		{
			return Fail(view, "a text or symbol without a name, or without a size");
		}
		opens100_view::Shape shape;
		shape.kind = kind;
		shape.colour = ColourOf(rgba);
		shape.size = size;
		shape.text = text != nullptr ? text : "";
		for (int i = 0; i < count; i++)
		{
			s100::route::Position position;
			position.lon = positions[2 * i];
			position.lat = positions[2 * i + 1];
			if (!OnEarth(position.lon, position.lat))
			{
				return Fail(view, "a position that is not on the Earth");
			}
			shape.positions.push_back(position);
		}
		view->overlay.push_back(std::move(shape));
		return 1;
	});
}

int opens100_view_clear_shapes(opens100_view* view)
{
	return Guarded(view, [&] {
		view->overlay.clear();
		return 1;
	});
}

int opens100_view_set_furniture_visible(opens100_view* view, int visible)
{
	return Guarded(view, [&] {
		view->furniture = visible != 0;
		return 1;
	});
}

int opens100_view_color(const opens100_view* view, const char* token, unsigned int* rgba)
{
	return Guarded(view, [&] {
		PortrayalCatalogue* chart = Chart(view);
		if (chart == nullptr)
		{
			return Fail(view, "no portrayal catalogue of S-101", OPENS100_ERROR_NO_CATALOGUE);
		}
		s100::render::ColorPalette palette;
		const std::wstring name = token != nullptr ? pugi::as_wide(token) : std::wstring();
		if (!palette.Read(*chart, chart->GetCurrentPaletteName()) || !palette.Has(name))
		{
			return Fail(view, "no such colour token in the palette");
		}
		const ColorF colour = palette.Color(name);
		const auto byte = [](float part) { return static_cast<unsigned int>(std::lround(std::clamp(part, 0.0f, 1.0f) * 255.0f)); };
		if (rgba != nullptr)
		{
			*rgba = byte(colour.r) << 24 | byte(colour.g) << 16 | byte(colour.b) << 8 | byte(colour.a);
		}
		return 1;
	});
}

const void* opens100_view_symbol(opens100_view* view, const char* product, const char* symbol, int width, int height)
{
	const void* pixels = nullptr;
	Guarded(view, [&] {
		if (product == nullptr || symbol == nullptr || width < 2 || height < 2 || width > 4096 || height > 4096)
		{
			return Fail(view, "a symbol has a product, a name and a size of 2 to 4096 pixels");
		}
		PortrayalCatalogue* catalogue = view->app.GetCatalogManager()->getPC(std::string(product));
		if (catalogue == nullptr)
		{
			return Fail(view, std::string("no portrayal catalogue of ") + product, OPENS100_ERROR_NO_CATALOGUE);
		}
		s100::render::SymbolLibrary library(*catalogue);
		const s100::render::SymbolPicture* picture = library.Find(symbol);
		if (picture == nullptr || !(picture->width > 0.0f) || !(picture->height > 0.0f))
		{
			return Fail(view, std::string("no symbol ") + symbol + " in the catalogue");
		}
		Scaler scaler;
		scaler.SetScreen(0, 0, width - 1, height - 1);
		GISLibrary::SkiaViewFrame& frame = view->symbolFrame;
		if (!frame.Begin(scaler))
		{
			return Fail(view, "nothing to draw on");
		}
		if (auto* renderer = frame.Renderer(catalogue))
		{
			// The box of the symbol in the middle, its pivot where the box has it; a pixel free on
			// every side for the width of its lines.
			const float scale = std::min((static_cast<float>(width) - 2.0f) / picture->width, (static_cast<float>(height) - 2.0f) / picture->height);
			const s100::render::PointF pivot{ static_cast<float>(width) / 2.0f - (picture->x + picture->width / 2.0f) * scale,
				static_cast<float>(height) / 2.0f - (picture->y + picture->height / 2.0f) * scale };
			renderer->DrawSymbol(symbol, pivot, 0.0f, scale);
		}
		frame.End();
		pixels = frame.Pixels().data;
		return pixels != nullptr ? 1 : Fail(view, "the symbol draws nothing");
	});
	return pixels;
}

int opens100_view_set_own_ship(opens100_view* view, double longitude, double latitude, double heading, double course,
	double speed, double length, double beam)
{
	return Guarded(view, [&] {
		if (!OnEarth(longitude, latitude))
		{
			return Fail(view, "a position that is not on the Earth");
		}
		s100::ship::OwnShip ship;
		ship.position = { longitude, latitude };
		ship.hasPosition = true;
		ship.motion.heading = Known(heading);
		ship.motion.course = Known(course);
		ship.motion.speed = Known(speed);
		ship.length = length > 0.0 ? length : 0.0;
		ship.beam = beam > 0.0 ? beam : 0.0;
		view->ship = ship;
		return 1;
	});
}

int opens100_view_clear_own_ship(opens100_view* view)
{
	return Guarded(view, [&] {
		view->ship.reset();
		return 1;
	});
}

int opens100_view_set_target(opens100_view* view, unsigned int mmsi, const char* name, double longitude, double latitude,
	double heading, double course, double speed, int dangerous)
{
	return Guarded(view, [&] {
		if (mmsi == 0 || !OnEarth(longitude, latitude))
		{
			return Fail(view, "a target has an MMSI and a position on the Earth");
		}
		auto found = std::find_if(view->targets.begin(), view->targets.end(), [&](const auto& target) { return target.mmsi == mmsi; });
		if (found == view->targets.end())
		{
			found = view->targets.emplace(view->targets.end());
			found->mmsi = mmsi;
		}
		if (name != nullptr)
		{
			found->name = name;
		}
		found->position = { longitude, latitude };
		found->hasPosition = true;
		found->motion.heading = Known(heading);
		found->motion.course = Known(course);
		found->motion.speed = Known(speed);
		found->dangerous = dangerous != 0;
		return 1;
	});
}

int opens100_view_remove_target(opens100_view* view, unsigned int mmsi)
{
	return Guarded(view, [&] {
		const auto removed = std::erase_if(view->targets, [&](const auto& target) { return mmsi == 0 || target.mmsi == mmsi; });
		return removed > 0 || mmsi == 0 ? 1 : Fail(view, "no target with the MMSI " + std::to_string(mmsi));
	});
}

int opens100_view_load_route(opens100_view* view, const char* file)
{
	return Guarded(view, [&] {
		std::error_code ignored;
		if (file == nullptr || !std::filesystem::exists(Path(file), ignored))
		{
			return Fail(view, "no such route file", OPENS100_ERROR_NOT_FOUND);
		}
		auto read = s100::route::ReadRoutePlanFile(Path(file));
		if (!read.plan)
		{
			return Fail(view, read.error, OPENS100_ERROR_FORMAT);
		}
		view->route = std::move(read.plan);
		view->routeCheck = {};
		return 1;
	});
}

int opens100_view_save_route(opens100_view* view, const char* file)
{
	return Guarded(view, [&] {
		if (!view->route || file == nullptr)
		{
			return Fail(view, "no route, or no file");
		}
		const std::filesystem::path path = Path(file);
		const auto format = s100::route::RouteFileFormatFromExtension(path);
		if (!format)
		{
			return Fail(view, "a route file is .rtz or .gml");
		}
		const std::string error = s100::route::WriteRoutePlanFile(*view->route, path, format);
		return error.empty() ? 1 : Fail(view, error);
	});
}

int opens100_view_clear_route(opens100_view* view)
{
	return Guarded(view, [&] {
		view->route.reset();
		view->routeCheck = {};
		return 1;
	});
}

const char* opens100_view_route(const opens100_view* view)
{
	return Text(view, [&]() -> const char* {
		if (!view->route)
		{
			return NoText(view, "no route");
		}
		const auto& route = view->route->route;
		const auto legs = s100::route::RouteLegs(route);
		std::string waypoints = "[", issues = "[";
		for (std::size_t i = 0; i < route.size(); i++)
		{
			const auto& waypoint = route[i];
			const auto leg = std::find_if(legs.begin(), legs.end(), [i](const auto& each) { return each.index == i; });
			const double none = std::nan("");
			Append(waypoints, "{\"name\":" + Quoted(waypoint.name.value_or("")) + ",\"longitude\":" + Number(waypoint.position.lon)
				+ ",\"latitude\":" + Number(waypoint.position.lat) + ",\"radius\":" + Number(waypoint.radius) + ",\"port\":" + Number(waypoint.xtlPort)
				+ ",\"starboard\":" + Number(waypoint.xtlStarboard) + ",\"speed\":" + Number(waypoint.speed)
				+ ",\"bearing\":" + Number(leg != legs.end() ? leg->bearing : none) + ",\"distance\":" + Number(leg != legs.end() ? leg->distance : none) + "}");
		}
		for (const auto& issue : s100::route::ValidateRoute(route))
		{
			Append(issues, Quoted(issue.message));
		}
		return Keep(view, "{\"name\":" + Quoted(view->route->name) + ",\"distance\":" + Number(s100::route::RouteDistance(route))
			+ ",\"waypoints\":" + waypoints + "],\"issues\":" + issues + "]}");
	});
}

int opens100_view_insert_waypoint(opens100_view* view, int index, double longitude, double latitude)
{
	return Guarded(view, [&] {
		const std::size_t size = view->route ? view->route->route.size() : 0;
		if (index < 0 || static_cast<std::size_t>(index) > size || !OnEarth(longitude, latitude))
		{
			return Fail(view, "no such place in the route, or a position that is not on the Earth");
		}
		s100::route::Position position;
		position.lon = longitude;
		position.lat = latitude;
		if (size == 0)
		{
			view->route = s100::route::NewRoutePlan("Route", { s100::route::NewStartWaypoint(position) });
			view->routeCheck = {};
			return 1;
		}
		const auto& route = view->route->route;
		auto longer = static_cast<std::size_t>(index) == size ? s100::route::AppendWaypoint(route, position)
			: s100::route::InsertWaypoint(route, static_cast<std::size_t>(index), position);
		return longer ? Changed(view, std::move(*longer)) : Fail(view, "the waypoint cannot be added there");
	});
}

int opens100_view_move_waypoint(opens100_view* view, int index, double longitude, double latitude)
{
	return Guarded(view, [&] {
		auto* waypoint = WaypointAt(view, index);
		if (waypoint == nullptr || !OnEarth(longitude, latitude))
		{
			return Fail(view, "no such waypoint, or a position that is not on the Earth");
		}
		waypoint->position.lon = longitude;
		waypoint->position.lat = latitude;
		view->routeCheck = {};
		return 1;
	});
}

int opens100_view_remove_waypoint(opens100_view* view, int index)
{
	return Guarded(view, [&] {
		if (WaypointAt(view, index) == nullptr)
		{
			return Fail(view, "no such waypoint");
		}
		if (view->route->route.size() == 1)
		{
			return opens100_view_clear_route(view);
		}
		auto shorter = s100::route::DeleteWaypoint(view->route->route, static_cast<std::size_t>(index));
		if (!shorter)
		{
			// The core keeps a route of two: what is left of it is a beginning again.
			auto left = view->route->route;
			left.erase(left.begin() + index);
			shorter = std::move(left);
		}
		return Changed(view, std::move(*shorter));
	});
}

int opens100_view_set_waypoint(opens100_view* view, int index, double radius, double port, double starboard, double speed)
{
	return Guarded(view, [&] {
		auto* waypoint = WaypointAt(view, index);
		if (waypoint == nullptr)
		{
			return Fail(view, "no such waypoint");
		}
		for (const double value : { radius, port, starboard, speed })
		{
			if (!std::isfinite(value) || value < 0.0)
			{
				return Fail(view, "a radius, a limit and a speed are not negative");
			}
		}
		waypoint->radius = radius;
		waypoint->xtlPort = port;
		waypoint->xtlStarboard = starboard;
		waypoint->speed = speed;
		view->routeCheck = {};
		return 1;
	});
}

const char* opens100_view_sail_route(const opens100_view* view, double distance, double seconds, double speed)
{
	return Text(view, [&]() -> const char* {
		if (!view->route || view->route->route.size() < 2)
		{
			return NoText(view, "no route to sail");
		}
		if (!(distance >= 0.0) || !(seconds >= 0.0) || !(speed >= 0.0) || !std::isfinite(distance) || !std::isfinite(seconds) || !std::isfinite(speed))
		{
			return NoText(view, "a distance, a time and a speed are 0 or more");
		}
		const std::span<const s100::route::Waypoint> route = view->route->route;
		// Without a time the place is that of the distance; past the end it is the end.
		const double sailed = s100::route::AdvanceAlongRoute(route, distance, seconds, speed);
		const auto place = s100::route::RouteProgressAt(route, sailed);
		if (!place)
		{
			return NoText(view, "no route to sail");
		}
		return Keep(view, "{\"distance\":" + Number(sailed) + ",\"longitude\":" + Number(place->position.lon) + ",\"latitude\":" + Number(place->position.lat)
			+ ",\"course\":" + Number(place->course) + ",\"speed\":" + Number(place->speed > 0.0 ? place->speed : speed)
			+ ",\"waypoint\":" + std::to_string(place->toIndex) + ",\"finished\":" + (place->finished ? "true" : "false") + "}");
	});
}

const char* opens100_view_check_route(opens100_view* view)
{
	return Text(view, [&]() -> const char* {
		if (!view->route || view->route->route.size() < 2)
		{
			return NoText(view, "no route to check");
		}
		const auto all = SourcesOf(view, view->route->route, 0.0);
		s100::route::RouteCheckOptions options;
		options.hiddenViewingGroups = ENCCommon::HIDDEN_VIEWING_GROUPS;
		view->routeCheck = s100::route::CheckRoute(view->route->route, all.sources, options);
		std::string list = "[";
		for (const auto& leg : view->routeCheck.legs)
		{
			AppendAlerts(list, leg.alerts, leg.legIndex);
		}
		return Keep(view, AlertsJson(view->routeCheck.highestPriority, list, all));
	});
}

const char* opens100_view_check_ahead(opens100_view* view, double minutes, double width)
{
	return Text(view, [&]() -> const char* {
		if (!view->ship || !view->ship->motion.course || !view->ship->motion.speed)
		{
			return NoText(view, "own ship has no position, course and speed");
		}
		if (!(minutes > 0.0) || !(width > 0.0))
		{
			return NoText(view, "the minutes and the width are more than 0");
		}
		s100::alert::LookAheadSettings ahead;
		ahead.minutes = minutes;
		ahead.width = width;
		s100::alert::Position position;
		position.lon = view->ship->position.lon;
		position.lat = view->ship->position.lat;
		const auto area = s100::alert::LookAheadArea(position, *view->ship->motion.course, *view->ship->motion.speed, ahead);
		std::vector<s100::route::Waypoint> sailed(2);
		sailed[0].position = { position.lat, position.lon };
		sailed[1].position = s100::route::RhumbDestination(sailed[0].position, *view->ship->motion.course, *view->ship->motion.speed * minutes / 60.0);
		const auto all = SourcesOf(view, sailed, width / 2.0 / 1852.0);
		s100::alert::AlertDetectionOptions options;
		options.hiddenViewingGroups = ENCCommon::HIDDEN_VIEWING_GROUPS;
		options.from = position;
		const auto alerts = s100::alert::DetectAlerts(area, all.sources, options);
		std::string list = "[";
		AppendAlerts(list, alerts, std::nullopt);
		return Keep(view, AlertsJson(s100::alert::HighestAlertPriority(alerts), list, all));
	});
}
