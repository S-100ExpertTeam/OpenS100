// Ported from web-ecdis frontend/src/domain/route/RtzConverter.ts (convertRtzToRoutePlan).
#include "RtzReader.h"

#include <pugixml.hpp>

#include <algorithm>
#include <cstddef>
#include <map>
#include <utility>

namespace s100::route
{
	namespace
	{
		using exchange::AsDateValue;
		using exchange::AsNumericValue;
		using exchange::LocalName;
		using exchange::Trim;

		constexpr std::string_view kStartWaypointRemarkExtensionProvider = "bluemap";
		constexpr std::string_view kStartWaypointRemarkExtensionName = "startWaypointRemark";

		RouteReadResult failure(std::string error)
		{
			RouteReadResult result;
			result.error = std::move(error);
			return result;
		}

		struct StringWriter : pugi::xml_writer
		{
			std::string text;

			void write(const void* data, std::size_t size) override
			{
				text.append(static_cast<const char*>(data), size);
			}
		};

		bool isNamespaceDeclaration(std::string_view name)
		{
			return name == "xmlns" || name.substr(0, 6) == "xmlns:";
		}

		pugi::xml_node childNamed(pugi::xml_node parent, std::string_view localName)
		{
			for (const pugi::xml_node child : parent.children())
			{
				if (child.type() == pugi::node_element && LocalName(child.name()) == localName)
				{
					return child;
				}
			}
			return {};
		}

		std::vector<pugi::xml_node> childrenNamed(pugi::xml_node parent, std::string_view localName)
		{
			std::vector<pugi::xml_node> found;
			for (const pugi::xml_node child : parent.children())
			{
				if (child.type() == pugi::node_element && LocalName(child.name()) == localName)
				{
					found.push_back(child);
				}
			}
			return found;
		}

		// The attributes of an element in the order it has them, without namespace prefixes and
		// without the namespace declarations.
		RtzAttributeMap getAttributes(pugi::xml_node node)
		{
			RtzAttributeMap attributes;
			for (const pugi::xml_attribute attribute : node.attributes())
			{
				if (!isNamespaceDeclaration(attribute.name()))
				{
					attributes.emplace_back(std::string(LocalName(attribute.name())), attribute.value());
				}
			}
			return attributes;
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

		std::optional<double> numericAttribute(const RtzAttributeMap& attributes, std::string_view name)
		{
			const auto value = attributeValue(attributes, name);
			return value ? AsNumericValue(*value) : std::nullopt;
		}

		// What an element holds, as XML text without indentation.
		std::string innerXml(pugi::xml_node node)
		{
			StringWriter writer;
			for (const pugi::xml_node child : node.children())
			{
				child.print(writer, "", pugi::format_raw | pugi::format_no_declaration, pugi::encoding_utf8);
			}
			return std::move(writer.text);
		}

		// The <extension> elements of the <extensions> of an element. An extension is the
		// manufacturer's own: its attributes are kept under the names it gives them, namespace
		// declarations with them, and what it holds as the XML it is.
		std::vector<RtzExtension> parseExtensions(pugi::xml_node node)
		{
			std::vector<RtzExtension> extensions;
			for (const pugi::xml_node extensionNode : childrenNamed(childNamed(node, "extensions"), "extension"))
			{
				RtzExtension extension;
				for (const pugi::xml_attribute attribute : extensionNode.attributes())
				{
					extension.attributes.emplace_back(attribute.name(), attribute.value());
				}
				extension.content = innerXml(extensionNode);
				extensions.push_back(std::move(extension));
			}
			return extensions;
		}

		std::optional<RtzLegMetadata> parseLegMetadata(pugi::xml_node node)
		{
			const pugi::xml_node legNode = childNamed(node, "leg");
			if (!legNode)
			{
				return std::nullopt;
			}
			RtzLegMetadata leg;
			leg.attributes = getAttributes(legNode);
			leg.extensions = parseExtensions(legNode);
			if (leg.attributes.empty() && leg.extensions.empty())
			{
				return std::nullopt;
			}
			return leg;
		}

		// The attributes of the first with those of the second over them: one the second also has
		// takes its value and keeps its place, one it adds comes after.
		RtzAttributeMap mergeAttributeMaps(RtzAttributeMap merged, const RtzAttributeMap& attributes)
		{
			for (const auto& [key, value] : attributes)
			{
				const auto existing = std::find_if(merged.begin(), merged.end(), [&](const auto& entry) { return entry.first == key; });
				if (existing != merged.end())
				{
					existing->second = value;
				}
				else
				{
					merged.emplace_back(key, value);
				}
			}
			return merged;
		}

		// The leg of a waypoint with the default leg standing in for what it leaves out.
		std::optional<RtzLegMetadata> mergeLegMetadata(const std::optional<RtzLegMetadata>& defaultLeg, const std::optional<RtzLegMetadata>& waypointLeg)
		{
			if (!defaultLeg && !waypointLeg)
			{
				return std::nullopt;
			}
			RtzLegMetadata merged;
			if (defaultLeg)
			{
				merged.attributes = defaultLeg->attributes;
			}
			if (waypointLeg)
			{
				merged.attributes = mergeAttributeMaps(std::move(merged.attributes), waypointLeg->attributes);
			}
			if (waypointLeg && !waypointLeg->extensions.empty())
			{
				merged.extensions = waypointLeg->extensions;
			}
			else if (defaultLeg)
			{
				merged.extensions = defaultLeg->extensions;
			}
			if (merged.attributes.empty() && merged.extensions.empty())
			{
				return std::nullopt;
			}
			return merged;
		}

		S421ScheduleElement toScheduleElement(const RtzAttributeMap& attributes, int routeWaypointID)
		{
			S421ScheduleElement element;
			element.routeWaypointID = routeWaypointID;
			element.routeScheduleElementPlanSOG = numericAttribute(attributes, "speed");
			if (const auto etd = attributeValue(attributes, "etd"))
			{
				element.routeScheduleElementETD = AsDateValue(*etd);
			}
			if (const auto eta = attributeValue(attributes, "eta"))
			{
				element.routeScheduleElementETA = AsDateValue(*eta);
			}
			element.routeScheduleElementNote = attributeValue(attributes, "Note");
			if (!element.routeScheduleElementNote)
			{
				element.routeScheduleElementNote = attributeValue(attributes, "note");
			}
			return element;
		}

		// The elements of the <manual> or the <calculated> part of a schedule that say which waypoint they are for.
		std::vector<RtzScheduleElementMetadata> getScheduleSectionElements(pugi::xml_node schedule, std::string_view sectionName)
		{
			std::vector<RtzScheduleElementMetadata> elements;
			for (const pugi::xml_node elementNode : childrenNamed(childNamed(schedule, sectionName), "scheduleElement"))
			{
				RtzScheduleElementMetadata element;
				element.attributes = getAttributes(elementNode);
				element.waypointId = attributeValue(element.attributes, "waypointId").value_or(std::string());
				if (!element.waypointId.empty())
				{
					elements.push_back(std::move(element));
				}
			}
			return elements;
		}

		std::map<std::string, RtzScheduleElementMetadata> byWaypointId(const std::vector<RtzScheduleElementMetadata>& elements)
		{
			std::map<std::string, RtzScheduleElementMetadata> map;
			for (const RtzScheduleElementMetadata& element : elements)
			{
				map[element.waypointId] = element;
			}
			return map;
		}

		bool isStartWaypointRemarkExtension(const RtzExtension& extension)
		{
			return attributeValue(extension.attributes, "provider") == kStartWaypointRemarkExtensionProvider
				&& attributeValue(extension.attributes, "name") == kStartWaypointRemarkExtensionName;
		}

		// The remark in the extension that carries a start waypoint's: the text of its <startWaypointRemark>.
		std::optional<std::string> getStartWaypointRemarkExtensionContent(const RtzExtension& extension)
		{
			pugi::xml_document fragment;
			if (!fragment.load_buffer(extension.content.data(), extension.content.size(), pugi::parse_default | pugi::parse_fragment, pugi::encoding_utf8))
			{
				return std::nullopt;
			}
			const pugi::xml_node remark = childNamed(fragment, kStartWaypointRemarkExtensionName);
			if (!remark)
			{
				return std::nullopt;
			}
			const std::string_view normalized = Trim(remark.text().get());
			return normalized.empty() ? std::nullopt : std::optional<std::string>(std::string(normalized));
		}

		// The extensions of a waypoint without the one that carries a start waypoint's remark, and that remark.
		std::optional<std::string> splitCanonicalWaypointExtensions(std::vector<RtzExtension>& extensions)
		{
			std::optional<std::string> startWaypointRemark;
			const auto remarkExtension = std::find_if(extensions.begin(), extensions.end(), isStartWaypointRemarkExtension);
			if (remarkExtension != extensions.end())
			{
				startWaypointRemark = getStartWaypointRemarkExtensionContent(*remarkExtension);
			}
			std::erase_if(extensions, isStartWaypointRemarkExtension);
			return startWaypointRemark;
		}

		RouteReadResult parseRtz(std::string_view xml, std::string_view expectedVersion)
		{
			const auto format = DetectRouteExchangeFormat(xml);
			if (!format || format.format->format != RouteFileFormat::Rtz || format.format->version != expectedVersion)
			{
				return failure("Expected RTZ " + std::string(expectedVersion) + " route file.");
			}

			pugi::xml_document document;
			const pugi::xml_parse_result parsed = document.load_buffer(xml.data(), xml.size(), pugi::parse_default, pugi::encoding_auto);
			if (!parsed)
			{
				return failure(std::string("Invalid RTZ file: ") + parsed.description() + ".");
			}
			const pugi::xml_node routeNode = document.document_element();
			if (LocalName(routeNode.name()) != "route")
			{
				return failure("Invalid RTZ file: route element is missing.");
			}

			const pugi::xml_node routeInfoNode = childNamed(routeNode, "routeInfo");
			const RtzAttributeMap routeInfoAttributes = getAttributes(routeInfoNode);
			const std::string routeName = attributeValue(routeInfoAttributes, "routeName").value_or("Imported RTZ route");
			const auto validityPeriodStart = attributeValue(routeInfoAttributes, "validityPeriodStart");
			const auto validityPeriodStop = attributeValue(routeInfoAttributes, "validityPeriodStop");
			const TimePoint createdAt = (validityPeriodStart ? AsDateValue(*validityPeriodStart) : std::nullopt).value_or(exchange::Now());
			const TimePoint updatedAt = (validityPeriodStop ? AsDateValue(*validityPeriodStop) : std::nullopt).value_or(createdAt);

			const pugi::xml_node waypointsNode = childNamed(routeNode, "waypoints");
			const pugi::xml_node defaultWaypointNode = childNamed(waypointsNode, "defaultWaypoint");
			std::optional<RtzDefaultWaypointMetadata> defaultWaypoint;
			if (defaultWaypointNode)
			{
				RtzDefaultWaypointMetadata metadata;
				metadata.radius = numericAttribute(getAttributes(defaultWaypointNode), "radius");
				metadata.leg = parseLegMetadata(defaultWaypointNode);
				metadata.extensions = parseExtensions(defaultWaypointNode);
				defaultWaypoint = std::move(metadata);
			}

			std::vector<RtzScheduleMetadata> schedules;
			for (const pugi::xml_node scheduleNode : childrenNamed(childNamed(routeNode, "schedules"), "schedule"))
			{
				const RtzAttributeMap scheduleAttributes = getAttributes(scheduleNode);
				RtzScheduleMetadata schedule;
				schedule.id = attributeValue(scheduleAttributes, "id");
				schedule.name = attributeValue(scheduleAttributes, "name");
				schedule.manual = getScheduleSectionElements(scheduleNode, "manual");
				schedule.calculated = getScheduleSectionElements(scheduleNode, "calculated");
				schedule.extensions = parseExtensions(scheduleNode);
				schedules.push_back(std::move(schedule));
			}
			// The schedules of the waypoints are those of the first schedule; the others are kept as they came.
			const auto manualSchedules = byWaypointId(schedules.empty() ? std::vector<RtzScheduleElementMetadata>{} : schedules.front().manual);
			const auto calculatedSchedules = byWaypointId(schedules.empty() ? std::vector<RtzScheduleElementMetadata>{} : schedules.front().calculated);

			const std::vector<pugi::xml_node> waypointNodes = childrenNamed(waypointsNode, "waypoint");
			if (waypointNodes.size() < 2)
			{
				return failure("Invalid RTZ file: at least two waypoints are required.");
			}

			const RouteDefaults defaults;
			std::vector<RtzWaypointMetadata> waypointMetadata;
			Route route;
			for (std::size_t index = 0; index < waypointNodes.size(); index++)
			{
				const pugi::xml_node waypointNode = waypointNodes[index];
				const int waypointNumber = static_cast<int>(index) + 1;
				const RtzAttributeMap attributes = getAttributes(waypointNode);
				const std::string waypointXmlId = attributeValue(attributes, "id").value_or(std::to_string(waypointNumber));
				const RtzAttributeMap positionAttributes = getAttributes(childNamed(waypointNode, "position"));
				const auto latitude = numericAttribute(positionAttributes, "lat");
				const auto longitude = numericAttribute(positionAttributes, "lon");
				if (!latitude || !longitude)
				{
					return failure("Invalid RTZ waypoint " + waypointXmlId + ": position lat/lon is required.");
				}
				Position position;
				position.lat = *latitude;
				position.lon = *longitude;

				const auto waypointLeg = parseLegMetadata(waypointNode);
				const auto effectiveLeg = index == 0 ? std::nullopt : mergeLegMetadata(defaultWaypoint ? defaultWaypoint->leg : std::nullopt, waypointLeg);
				static const RtzAttributeMap kNoAttributes;
				const RtzAttributeMap& legAttributes = effectiveLeg ? effectiveLeg->attributes : kNoAttributes;
				const auto manualSchedule = manualSchedules.find(waypointXmlId);
				const auto calculatedSchedule = calculatedSchedules.find(waypointXmlId);
				std::vector<RtzExtension> canonicalExtensions = parseExtensions(waypointNode);
				const auto startWaypointRemark = splitCanonicalWaypointExtensions(canonicalExtensions);

				std::optional<std::string> remark = attributeValue(legAttributes, "legInfo");
				if (!remark)
				{
					remark = attributeValue(legAttributes, "legReport");
				}
				if (!remark)
				{
					remark = attributeValue(legAttributes, "legNote1");
				}
				if (!remark)
				{
					remark = startWaypointRemark;
				}

				const auto ownRadius = numericAttribute(attributes, "radius");
				const auto waypointRadius = ownRadius ? ownRadius : (defaultWaypoint ? defaultWaypoint->radius : std::nullopt);
				auto speed = manualSchedule != manualSchedules.end() ? numericAttribute(manualSchedule->second.attributes, "speed") : std::nullopt;
				if (!speed)
				{
					speed = numericAttribute(legAttributes, "speedMax");
				}
				if (!speed)
				{
					speed = numericAttribute(legAttributes, "speedMin");
				}
				const double xtlStarboard = numericAttribute(legAttributes, "starboardXTD").value_or(defaults.xtl);
				const double xtlPort = numericAttribute(legAttributes, "portsideXTD").value_or(defaults.xtl);

				Waypoint waypoint;
				if (index == 0)
				{
					waypoint = NewStartWaypoint(position, waypointXmlId);
				}
				else if (index == waypointNodes.size() - 1)
				{
					waypoint = NewEndWaypoint(position, speed.value_or(defaults.speed), xtlPort, xtlStarboard, waypointXmlId);
				}
				else
				{
					waypoint = NewIntermediateWaypoint(position, speed.value_or(defaults.speed), xtlPort, xtlStarboard, waypointRadius.value_or(defaults.radius), waypointXmlId);
				}
				waypoint.name = attributeValue(attributes, "name");
				waypoint.remark = remark;
				waypoint.routeWaypointID = waypointNumber;
				waypoint.routeWaypointTurnRadius = waypointRadius;
				if (!legAttributes.empty())
				{
					// The cross-track limits stay with the waypoint: RTZ has them in nautical miles,
					// an S-421 leg in metres.
					S421WaypointLeg leg;
					leg.routeWaypointLegGeometryType = attributeValue(legAttributes, "geometryType");
					leg.routeWaypointLegSafetyContour = numericAttribute(legAttributes, "safetyContour");
					leg.routeWaypointLegSafetyDepth = numericAttribute(legAttributes, "safetyDepth");
					leg.routeWaypointLegDraftForward = numericAttribute(legAttributes, "draughtForward");
					leg.routeWaypointLegDraftAft = numericAttribute(legAttributes, "draughtAft");
					leg.routeWaypointLegStaticUKC = numericAttribute(legAttributes, "staticUKC");
					leg.routeWaypointLegDynamicUKC = numericAttribute(legAttributes, "dynamicUKC");
					leg.routeWaypointLegNote = remark;
					waypoint.leg = std::move(leg);
				}
				if (manualSchedule != manualSchedules.end())
				{
					waypoint.manualSchedule = toScheduleElement(manualSchedule->second.attributes, waypointNumber);
				}
				if (calculatedSchedule != calculatedSchedules.end())
				{
					waypoint.calculatedSchedule = toScheduleElement(calculatedSchedule->second.attributes, waypointNumber);
				}

				if (const auto issues = ValidateWaypoint(waypoint); !issues.empty())
				{
					return failure("Invalid RTZ waypoint " + waypointXmlId + ": " + RouteIssueText(issues));
				}

				RtzWaypointMetadata metadata;
				metadata.waypointId = waypointXmlId;
				metadata.revision = attributeValue(attributes, "revision");
				metadata.radius = ownRadius;
				metadata.leg = waypointLeg;
				metadata.extensions = std::move(canonicalExtensions);
				waypointMetadata.push_back(std::move(metadata));
				route.push_back(std::move(waypoint));
			}

			RtzRouteMetadata routeMetadata;
			routeMetadata.version = std::string(expectedVersion);
			if (routeInfoNode)
			{
				RtzRouteInfoMetadata routeInfo;
				routeInfo.attributes = routeInfoAttributes;
				routeInfo.extensions = parseExtensions(routeInfoNode);
				routeMetadata.routeInfo = std::move(routeInfo);
			}
			routeMetadata.defaultWaypoint = std::move(defaultWaypoint);
			routeMetadata.waypointMetadata = std::move(waypointMetadata);
			routeMetadata.waypointCollectionExtensions = parseExtensions(waypointsNode);
			routeMetadata.schedules = std::move(schedules);
			routeMetadata.extensions = parseExtensions(routeNode);

			RoutePlan plan;
			plan.id = NewRouteId();
			plan.name = routeName;
			plan.createdAt = createdAt;
			plan.updatedAt = updatedAt;
			plan.route = std::move(route);
			plan.rtz = std::move(routeMetadata);

			RouteReadResult result;
			result.plan = std::move(plan);
			return result;
		}
	}

	RouteReadResult ReadRtzV1_0(std::string_view xml)
	{
		return parseRtz(xml, "1.0");
	}

	RouteReadResult ReadRtzV1_2(std::string_view xml)
	{
		return parseRtz(xml, "1.2");
	}

	RouteReadResult ReadRtz(std::string_view xml)
	{
		const auto format = DetectRouteExchangeFormat(xml);
		if (!format)
		{
			return failure(format.error);
		}
		if (format.format->format != RouteFileFormat::Rtz)
		{
			return failure("Expected RTZ route file.");
		}
		return format.format->version == "1.0" ? ReadRtzV1_0(xml) : ReadRtzV1_2(xml);
	}

	RouteReadResult ReadRtzFile(const std::filesystem::path& path)
	{
		std::string error;
		const auto text = exchange::ReadTextFile(path, error);
		if (!text)
		{
			return failure(std::move(error));
		}
		return ReadRtz(*text);
	}
}
