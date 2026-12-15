// Ported from web-ecdis frontend/src/domain/route/RtzConverter.ts (convertRoutePlanToRtzV1_2).
#include "RtzWriter.h"

#include "RouteFile.h"

#include <pugixml.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <map>
#include <utility>

namespace s100::route
{
	namespace
	{
		using exchange::FormatNumber;

		constexpr const char* kStartWaypointRemarkExtensionProvider = "bluemap";
		constexpr const char* kStartWaypointRemarkExtensionName = "startWaypointRemark";
		constexpr const char* kStartWaypointRemarkExtensionVersion = "1.0";

		// The attributes of a schedule element that are a time of day in edition 1.0 and a duration in edition 1.2.
		constexpr std::string_view kDurationFields[] = { "stay", "etdWindowBefore", "etdWindowAfter", "etaWindowBefore", "etaWindowAfter" };

		struct StringWriter : pugi::xml_writer
		{
			std::string text;

			void write(const void* data, std::size_t size) override
			{
				text.append(static_cast<const char*>(data), size);
			}
		};

		bool isDigit(char c)
		{
			return c >= '0' && c <= '9';
		}

		std::optional<std::string> attributeValue(const RtzAttributeMap& attributes, std::string_view name)
		{
			for (const auto& [key, value] : attributes)
			{
				if (key == name)
				{
					return value;
				}
			}
			return std::nullopt;
		}

		// Gives an attribute a value: in its place when the map has it, at the end when it does not.
		void setAttribute(RtzAttributeMap& attributes, std::string_view name, std::string value)
		{
			const auto existing = std::find_if(attributes.begin(), attributes.end(), [&](const auto& entry) { return entry.first == name; });
			if (existing != attributes.end())
			{
				existing->second = std::move(value);
			}
			else
			{
				attributes.emplace_back(std::string(name), std::move(value));
			}
		}

		void mergeAttributes(RtzAttributeMap& attributes, const RtzAttributeMap& over)
		{
			for (const auto& [key, value] : over)
			{
				setAttribute(attributes, key, value);
			}
		}

		void writeAttributes(pugi::xml_node node, const RtzAttributeMap& attributes)
		{
			for (const auto& [key, value] : attributes)
			{
				node.append_attribute(key.c_str()) = value.c_str();
			}
		}

		// An xsd:time (12:30:00, as edition 1.0 has it) as an xsd:duration (PT12H30M, as edition
		// 1.2 has it). A duration, or a text that is neither, is given back as it is.
		std::string timeToDuration(const std::string& time)
		{
			if (time.starts_with("P") || time.starts_with("-P"))
			{
				return time;
			}
			// hh:mm, optionally :ss, a fraction and a zone.
			const std::string_view text = time;
			const auto twoDigits = [&](std::size_t at) { return at + 1 < text.size() && isDigit(text[at]) && isDigit(text[at + 1]); };
			const auto numberAt = [&](std::size_t at) { return (text[at] - '0') * 10 + (text[at + 1] - '0'); };
			if (!twoDigits(0) || text.size() < 5 || text[2] != ':' || !twoDigits(3))
			{
				return time;
			}
			const int hours = numberAt(0);
			const int minutes = numberAt(3);
			int seconds = 0;
			std::size_t at = 5;
			if (at < text.size() && text[at] == ':')
			{
				if (!twoDigits(at + 1))
				{
					return time;
				}
				seconds = numberAt(at + 1);
				at += 3;
			}
			if (at < text.size() && text[at] == '.')
			{
				std::size_t digits = 0;
				at++;
				while (at < text.size() && isDigit(text[at]))
				{
					at++;
					digits++;
				}
				if (digits == 0)
				{
					return time;
				}
			}
			const std::string_view zone = text.substr(at);
			const bool offset = zone.size() == 6 && (zone[0] == '+' || zone[0] == '-') && isDigit(zone[1]) && isDigit(zone[2]) && zone[3] == ':' && isDigit(zone[4]) && isDigit(zone[5]);
			if (!zone.empty() && zone != "Z" && !offset)
			{
				return time;
			}

			std::string duration = "PT";
			if (hours > 0) duration += std::to_string(hours) + "H";
			if (minutes > 0) duration += std::to_string(minutes) + "M";
			if (seconds > 0) duration += std::to_string(seconds) + "S";
			if (duration == "PT") duration = "PT0S";
			return duration;
		}

		// The other way: PT12H30M as 12:30:00. A duration a time of day cannot say (a day or more,
		// a fraction, a sign), or a text that is not a duration, is given back as it is.
		std::string durationToTime(const std::string& duration)
		{
			const std::string_view text = duration;
			if (!text.starts_with("PT") || text.size() == 2)
			{
				return duration;
			}
			int parts[3] = { 0, 0, 0 };   // hours, minutes, seconds
			static constexpr char kUnits[3] = { 'H', 'M', 'S' };
			std::size_t at = 2;
			std::size_t unit = 0;
			while (at < text.size())
			{
				int number = 0;
				std::size_t digits = 0;
				while (at < text.size() && isDigit(text[at]) && digits < 6)
				{
					number = number * 10 + (text[at] - '0');
					at++;
					digits++;
				}
				if (digits == 0 || at >= text.size())
				{
					return duration;
				}
				while (unit < 3 && kUnits[unit] != text[at])
				{
					unit++;
				}
				if (unit == 3)
				{
					return duration;
				}
				parts[unit] = number;
				unit++;
				at++;
			}
			if (parts[0] > 23 || parts[1] > 59 || parts[2] > 59)
			{
				return duration;
			}
			char buffer[16];
			const int length = std::snprintf(buffer, sizeof(buffer), "%02d:%02d:%02d", parts[0], parts[1], parts[2]);
			return std::string(buffer, length > 0 ? static_cast<std::size_t>(length) : 0);
		}

		void migrateScheduleAttributes(RtzAttributeMap& attributes, RtzVersion version)
		{
			for (auto& [key, value] : attributes)
			{
				if (value.empty() || std::find(std::begin(kDurationFields), std::end(kDurationFields), key) == std::end(kDurationFields))
				{
					continue;
				}
				value = version == RtzVersion::V1_0 ? durationToTime(value) : timeToDuration(value);
			}
		}

		// What an extension holds, put back into the document: the XML it was read as, or, when it
		// does not read as XML, the text.
		void appendContent(pugi::xml_node node, const std::string& content)
		{
			if (content.empty())
			{
				return;
			}
			pugi::xml_document fragment;
			if (fragment.load_buffer(content.data(), content.size(), pugi::parse_default | pugi::parse_fragment, pugi::encoding_utf8))
			{
				for (const pugi::xml_node child : fragment.children())
				{
					node.append_copy(child);
				}
			}
			else
			{
				node.text().set(content.c_str());
			}
		}

		void buildExtensionsNode(pugi::xml_node parent, const std::vector<RtzExtension>& extensions)
		{
			if (extensions.empty())
			{
				return;
			}
			pugi::xml_node extensionsNode = parent.append_child("extensions");
			for (const RtzExtension& extension : extensions)
			{
				pugi::xml_node node = extensionsNode.append_child("extension");
				writeAttributes(node, extension.attributes);
				appendContent(node, extension.content);
			}
		}

		void buildLegNode(pugi::xml_node parent, const RtzAttributeMap& attributes, const std::vector<RtzExtension>& extensions)
		{
			if (attributes.empty() && extensions.empty())
			{
				return;
			}
			pugi::xml_node leg = parent.append_child("leg");
			writeAttributes(leg, attributes);
			buildExtensionsNode(leg, extensions);
		}

		bool isStartWaypointRemarkExtension(const RtzExtension& extension)
		{
			return attributeValue(extension.attributes, "provider") == std::string(kStartWaypointRemarkExtensionProvider)
				&& attributeValue(extension.attributes, "name") == std::string(kStartWaypointRemarkExtensionName);
		}

		// A waypoint's extensions, and with them the remark of a start waypoint, which has no leg
		// whose legInfo could carry it.
		std::vector<RtzExtension> buildWaypointExtensions(const Waypoint& waypoint, const std::vector<RtzExtension>& extensions)
		{
			std::vector<RtzExtension> canonicalExtensions = extensions;
			std::erase_if(canonicalExtensions, isStartWaypointRemarkExtension);
			const std::string startWaypointRemark = waypoint.type == WaypointType::Start && waypoint.remark
				? std::string(exchange::Trim(*waypoint.remark))
				: std::string();
			if (!startWaypointRemark.empty())
			{
				// As XML text, the way the reader keeps what an extension holds.
				pugi::xml_document content;
				content.append_child(kStartWaypointRemarkExtensionName).text().set(startWaypointRemark.c_str());
				StringWriter writer;
				content.print(writer, "", pugi::format_raw | pugi::format_no_declaration, pugi::encoding_utf8);

				RtzExtension remark;
				remark.attributes = {
					{ "provider", kStartWaypointRemarkExtensionProvider },
					{ "name", kStartWaypointRemarkExtensionName },
					{ "version", kStartWaypointRemarkExtensionVersion },
				};
				remark.content = std::move(writer.text);
				canonicalExtensions.push_back(std::move(remark));
			}
			return canonicalExtensions;
		}

		std::string waypointIdOf(const Waypoint& waypoint, std::size_t index)
		{
			return !waypoint.id.empty() ? waypoint.id : std::to_string(waypoint.routeWaypointID.value_or(static_cast<int>(index) + 1));
		}

		// The schedule elements of the waypoints for one part (manual or calculated) of the first
		// schedule: the attributes kept for the waypoint, with the speed, the times and the note of
		// the route over them.
		std::vector<RtzAttributeMap> buildScheduleElements(const RoutePlan& routePlan, std::optional<S421ScheduleElement> Waypoint::* scheduleName,
			const std::vector<RtzScheduleElementMetadata>& preservedElements, RtzVersion version)
		{
			std::map<std::string, const RtzAttributeMap*> preservedByWaypointId;
			for (const RtzScheduleElementMetadata& element : preservedElements)
			{
				preservedByWaypointId[element.waypointId] = &element.attributes;
			}

			std::vector<RtzAttributeMap> elements;
			for (std::size_t index = 0; index < routePlan.route.size(); index++)
			{
				const Waypoint& waypoint = routePlan.route[index];
				const auto& scheduleElement = waypoint.*scheduleName;
				if (!scheduleElement)
				{
					continue;
				}
				const std::string waypointId = waypointIdOf(waypoint, index);
				RtzAttributeMap attributes;
				if (const auto preserved = preservedByWaypointId.find(waypointId); preserved != preservedByWaypointId.end())
				{
					attributes = *preserved->second;
				}
				setAttribute(attributes, "waypointId", waypointId);
				migrateScheduleAttributes(attributes, version);

				if (scheduleElement->routeScheduleElementPlanSOG)
				{
					setAttribute(attributes, "speed", FormatNumber(*scheduleElement->routeScheduleElementPlanSOG));
				}
				else if (waypoint.type != WaypointType::Start)
				{
					setAttribute(attributes, "speed", FormatNumber(waypoint.speed));
				}
				if (scheduleElement->routeScheduleElementETA)
				{
					setAttribute(attributes, "eta", exchange::FormatDateTime(*scheduleElement->routeScheduleElementETA, true));
				}
				if (scheduleElement->routeScheduleElementETD)
				{
					setAttribute(attributes, "etd", exchange::FormatDateTime(*scheduleElement->routeScheduleElementETD, true));
				}
				if (scheduleElement->routeScheduleElementNote && !scheduleElement->routeScheduleElementNote->empty())
				{
					setAttribute(attributes, "Note", *scheduleElement->routeScheduleElementNote);
				}
				elements.push_back(std::move(attributes));
			}
			return elements;
		}

		std::vector<RtzAttributeMap> preservedScheduleElements(const std::vector<RtzScheduleElementMetadata>& elements, RtzVersion version)
		{
			std::vector<RtzAttributeMap> migrated;
			for (const RtzScheduleElementMetadata& element : elements)
			{
				RtzAttributeMap attributes = element.attributes;
				migrateScheduleAttributes(attributes, version);
				migrated.push_back(std::move(attributes));
			}
			return migrated;
		}

		void buildSchedulesNode(pugi::xml_node routeNode, const RoutePlan& routePlan, RtzVersion version)
		{
			static const std::vector<RtzScheduleMetadata> kOneEmptySchedule(1);
			const bool hasCanonicalSchedules = std::any_of(routePlan.route.begin(), routePlan.route.end(), [](const Waypoint& waypoint)
			{
				return waypoint.manualSchedule || waypoint.calculatedSchedule;
			});
			const bool hasPreservedSchedules = routePlan.rtz && !routePlan.rtz->schedules.empty();
			if (!hasCanonicalSchedules && !hasPreservedSchedules)
			{
				return;
			}

			const std::vector<RtzScheduleMetadata>& schedules = hasPreservedSchedules ? routePlan.rtz->schedules : kOneEmptySchedule;
			pugi::xml_node schedulesNode = routeNode.append_child("schedules");
			for (std::size_t index = 0; index < schedules.size(); index++)
			{
				// The first schedule is the route's; the others go back as they came.
				const RtzScheduleMetadata& schedule = schedules[index];
				const auto manualElements = index == 0
					? buildScheduleElements(routePlan, &Waypoint::manualSchedule, schedule.manual, version)
					: preservedScheduleElements(schedule.manual, version);
				const auto calculatedElements = index == 0
					? buildScheduleElements(routePlan, &Waypoint::calculatedSchedule, schedule.calculated, version)
					: preservedScheduleElements(schedule.calculated, version);

				pugi::xml_node scheduleNode = schedulesNode.append_child("schedule");
				if (schedule.id && !schedule.id->empty())
				{
					scheduleNode.append_attribute("id") = schedule.id->c_str();
				}
				if (schedule.name && !schedule.name->empty())
				{
					scheduleNode.append_attribute("name") = schedule.name->c_str();
				}
				const auto section = [&](const char* name, const std::vector<RtzAttributeMap>& elements)
				{
					if (elements.empty())
					{
						return;
					}
					pugi::xml_node sectionNode = scheduleNode.append_child(name);
					for (const RtzAttributeMap& attributes : elements)
					{
						writeAttributes(sectionNode.append_child("scheduleElement"), attributes);
					}
				};
				section("manual", manualElements);
				section("calculated", calculatedElements);
				buildExtensionsNode(scheduleNode, schedule.extensions);
			}
		}

		std::string convertRoutePlanToRtz(const RoutePlan& routePlan, RtzVersion version)
		{
			static const RtzRouteMetadata kNoMetadata;
			static const RtzAttributeMap kNoAttributes;
			static const std::vector<RtzExtension> kNoExtensions;
			const RtzRouteMetadata& rtz = routePlan.rtz ? *routePlan.rtz : kNoMetadata;

			RtzAttributeMap routeInfoAttributes = rtz.routeInfo ? rtz.routeInfo->attributes : kNoAttributes;
			setAttribute(routeInfoAttributes, "routeName", routePlan.name);

			std::map<std::string, const RtzWaypointMetadata*> waypointMetadataById;
			for (const RtzWaypointMetadata& metadata : rtz.waypointMetadata)
			{
				waypointMetadataById[metadata.waypointId] = &metadata;
			}
			const RtzDefaultWaypointMetadata* defaultWaypoint = rtz.defaultWaypoint ? &*rtz.defaultWaypoint : nullptr;
			const RtzAttributeMap& defaultLegAttributes = defaultWaypoint && defaultWaypoint->leg ? defaultWaypoint->leg->attributes : kNoAttributes;

			pugi::xml_document document;
			pugi::xml_node routeNode = document.append_child("route");
			routeNode.append_attribute("xmlns") = version == RtzVersion::V1_0 ? "http://www.cirm.org/RTZ/1/0" : "http://www.cirm.org/RTZ/1/2";
			routeNode.append_attribute("xmlns:xsi") = "http://www.w3.org/2001/XMLSchema-instance";
			routeNode.append_attribute("version") = version == RtzVersion::V1_0 ? "1.0" : "1.2";

			pugi::xml_node routeInfoNode = routeNode.append_child("routeInfo");
			writeAttributes(routeInfoNode, routeInfoAttributes);
			buildExtensionsNode(routeInfoNode, rtz.routeInfo ? rtz.routeInfo->extensions : kNoExtensions);

			pugi::xml_node waypointsNode = routeNode.append_child("waypoints");
			if (defaultWaypoint && (defaultWaypoint->radius || defaultWaypoint->leg || !defaultWaypoint->extensions.empty()))
			{
				pugi::xml_node defaultWaypointNode = waypointsNode.append_child("defaultWaypoint");
				if (defaultWaypoint->radius)
				{
					defaultWaypointNode.append_attribute("radius") = FormatNumber(*defaultWaypoint->radius).c_str();
				}
				if (defaultWaypoint->leg)
				{
					buildLegNode(defaultWaypointNode, defaultWaypoint->leg->attributes, defaultWaypoint->leg->extensions);
				}
				buildExtensionsNode(defaultWaypointNode, defaultWaypoint->extensions);
			}

			for (std::size_t index = 0; index < routePlan.route.size(); index++)
			{
				const Waypoint& waypoint = routePlan.route[index];
				const auto found = waypointMetadataById.find(waypoint.id);
				const RtzWaypointMetadata* metadata = found == waypointMetadataById.end() ? nullptr : found->second;

				pugi::xml_node waypointNode = waypointsNode.append_child("waypoint");
				waypointNode.append_attribute("id") = waypointIdOf(waypoint, index).c_str();
				waypointNode.append_attribute("revision") = (metadata && metadata->revision ? *metadata->revision : std::string("0")).c_str();
				if (waypoint.name && !waypoint.name->empty())
				{
					waypointNode.append_attribute("name") = waypoint.name->c_str();
				}
				if (waypoint.type == WaypointType::Intermediate)
				{
					waypointNode.append_attribute("radius") = FormatNumber(waypoint.radius).c_str();
				}
				else if (metadata && metadata->radius)
				{
					waypointNode.append_attribute("radius") = FormatNumber(*metadata->radius).c_str();
				}

				pugi::xml_node positionNode = waypointNode.append_child("position");
				positionNode.append_attribute("lat") = FormatNumber(waypoint.position.lat).c_str();
				positionNode.append_attribute("lon") = FormatNumber(waypoint.position.lon).c_str();

				if (waypoint.type != WaypointType::Start)
				{
					// The leg that reaches the waypoint: the default leg, the waypoint's own kept
					// attributes over it, and over those what the route says.
					RtzAttributeMap legAttributes = defaultLegAttributes;
					if (metadata && metadata->leg)
					{
						mergeAttributes(legAttributes, metadata->leg->attributes);
					}
					if (waypoint.leg)
					{
						const S421WaypointLeg& leg = *waypoint.leg;
						if (leg.routeWaypointLegGeometryType && !leg.routeWaypointLegGeometryType->empty())
						{
							setAttribute(legAttributes, "geometryType", *leg.routeWaypointLegGeometryType);
						}
						const auto number = [&](const char* name, const std::optional<double>& value)
						{
							if (value)
							{
								setAttribute(legAttributes, name, FormatNumber(*value));
							}
						};
						number("safetyContour", leg.routeWaypointLegSafetyContour);
						number("safetyDepth", leg.routeWaypointLegSafetyDepth);
						number("draughtForward", leg.routeWaypointLegDraftForward);
						number("draughtAft", leg.routeWaypointLegDraftAft);
						number("staticUKC", leg.routeWaypointLegStaticUKC);
						number("dynamicUKC", leg.routeWaypointLegDynamicUKC);
					}
					if (waypoint.remark && !waypoint.remark->empty())
					{
						setAttribute(legAttributes, "legInfo", *waypoint.remark);
					}
					setAttribute(legAttributes, "starboardXTD", FormatNumber(waypoint.xtlStarboard));
					setAttribute(legAttributes, "portsideXTD", FormatNumber(waypoint.xtlPort));
					setAttribute(legAttributes, "speedMax", FormatNumber(waypoint.speed));
					buildLegNode(waypointNode, legAttributes, metadata && metadata->leg ? metadata->leg->extensions : kNoExtensions);
				}
				else
				{
					buildLegNode(waypointNode, kNoAttributes, metadata && metadata->leg ? metadata->leg->extensions : kNoExtensions);
				}
				buildExtensionsNode(waypointNode, buildWaypointExtensions(waypoint, metadata ? metadata->extensions : kNoExtensions));
			}
			buildExtensionsNode(waypointsNode, rtz.waypointCollectionExtensions);

			buildSchedulesNode(routeNode, routePlan, version);
			buildExtensionsNode(routeNode, rtz.extensions);

			pugi::xml_node declaration = document.prepend_child(pugi::node_declaration);
			declaration.append_attribute("version") = "1.0";
			declaration.append_attribute("encoding") = "UTF-8";
			StringWriter writer;
			document.save(writer, "    ", pugi::format_indent, pugi::encoding_utf8);
			return std::move(writer.text);
		}
	}

	std::string WriteRtzV1_2(const RoutePlan& plan)
	{
		return convertRoutePlanToRtz(plan, RtzVersion::V1_2);
	}

	std::string WriteRtzV1_0(const RoutePlan& plan)
	{
		return convertRoutePlanToRtz(plan, RtzVersion::V1_0);
	}

	std::string WriteRtz(const RoutePlan& plan, RtzVersion version)
	{
		return convertRoutePlanToRtz(plan, version);
	}
}
