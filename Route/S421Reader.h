#pragma once
// Reads an S-421 route plan (IEC 63173-1, a GML dataset) into a RoutePlan.
//
// Edition 2.0 (namespace http://www.iec.ch/S421/2.0) is read as the standard has it: features under
// a collection element, associations as xlink:href, attributes as elements. Edition 1.0 (namespace
// http://www.iho.int/S421/gml/cs0/1.0) is first brought to the same shape: its files wrap each
// feature in <member> or <imember>, carry enumerations as codes, name a few attributes differently,
// write coordinates as latitude-longitude or longitude-latitude from one producer to the next, and
// leave out or turn round the references between waypoints, legs and schedules.
//
// The waypoints come in the order the file has them (edition 1.0: by routeWaypointID). The first
// is the start, the last the end. A leg's routeWaypointLegSOGMax is the speed of the waypoint it
// reaches and its cross-track limits, metres in the file, are that waypoint's in nautical miles.
//
// Ported from web-ecdis frontend/src/domain/route/S421Converter.ts (convertS421GmlToRoutePlan),
// S421V1Parser.ts, and the part of domain/standard/S100Parser.ts that resolves a GML dataset.
// That parser checks a dataset against the S-421 feature catalogue; this reader knows the
// attributes of S-421 by name instead and does not need the catalogue.
#include "RouteFile.h"

namespace s100::route
{
	// An S-421 dataset of either edition, told apart by its root element.
	[[nodiscard]] RouteReadResult ReadS421(std::string_view xml);
	[[nodiscard]] RouteReadResult ReadS421File(const std::filesystem::path& path);

	// An S-421 edition 2.0 dataset.
	[[nodiscard]] RouteReadResult ReadS421V2(std::string_view xml);
	// An S-421 edition 1.0 dataset.
	[[nodiscard]] RouteReadResult ReadS421V1(std::string_view xml);
}
