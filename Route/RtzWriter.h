#pragma once
// Writes a RoutePlan as an RTZ route (IEC 61174 Annex S), edition 1.2 or 1.0.
//
// The route decides what the route model has a field for: the name, the positions, the turn
// radii, each leg's speedMax and cross-track limits (nautical miles, as the model has them), the
// remark as legInfo, and the schedules of the waypoints as the first <schedule>. Around that, what
// a plan read from RTZ kept in RoutePlan::rtz is put back: the other attributes of routeInfo, legs
// and schedule elements, the revisions, the default waypoint, further schedules and the extensions.
// A start waypoint has no leg to carry its remark, so that travels in an extension of the waypoint.
//
// Times of day in schedule elements (stay, the ETA and ETD windows) are xsd:time in edition 1.0
// and xsd:duration in edition 1.2; kept attributes are rewritten for the edition written.
//
// Ported from web-ecdis frontend/src/domain/route/RtzConverter.ts (convertRoutePlanToRtzV1_2),
// which writes edition 1.2 only; edition 1.0 is the same document under the 1.0 namespace.
#include "Route.h"

#include <string>

namespace s100::route
{
	enum class RtzVersion { V1_0, V1_2 };

	// The plan as an RTZ route of the edition asked for.
	[[nodiscard]] std::string WriteRtz(const RoutePlan& plan, RtzVersion version = RtzVersion::V1_2);

	[[nodiscard]] std::string WriteRtzV1_2(const RoutePlan& plan);
	[[nodiscard]] std::string WriteRtzV1_0(const RoutePlan& plan);
}
