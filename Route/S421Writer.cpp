// Ported from web-ecdis frontend/src/domain/route/S421Converter.ts (convertRoutePlanToS421Gml)
// and S421V1Writer.ts.
#include "S421Writer.h"

#include "RouteFile.h"

#include <pugixml.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <set>
#include <utility>

namespace s100::route
{
	namespace
	{
		using exchange::FormatDateTime;
		using exchange::FormatNumber;

		constexpr const char* kGmlCrs4326Uri = "http://www.opengis.net/def/crs/EPSG/0/4326";
		constexpr const char* kS421NamespaceUri = "http://www.iec.ch/S421/2.0";
		constexpr const char* kS421SchemaLocation = "http://www.iec.ch/S421/2.0 ./S-421_schema_2.0.0-20260624.xsd";
		constexpr const char* kDefaultRouteFormatVersion = "2.0";
		constexpr const char* kDefaultProductEdition = "2.0.0";
		constexpr const char* kDefaultWaypointLegGeometryType = "loxodrome";
		constexpr const char* kStartWaypointRemarkExtensionManufacturerId = "bluemap";
		constexpr const char* kStartWaypointRemarkExtensionName = "startWaypointRemark";
		constexpr const char* kStartWaypointRemarkExtensionVersion = "1.0";

		constexpr const char* kV1NamespaceUri = "http://www.iho.int/S421/gml/cs0/1.0";
		constexpr const char* kV1SchemaLocation = "http://www.iho.int/S421/gml/cs0/1.0 ../schemas/S421/FMT/1.0.0/20210319/S421.xsd";
		constexpr const char* kV1RoleBase = "http://www.iho.int/S-421/gml/1.0/roles";
		constexpr const char* kV1RouteFormatVersion = "1.0";

		// Role code to association code. Since the 2026-06-24 schema a reference names its
		// association in xlink:title, not in xlink:arcrole.
		constexpr std::pair<std::string_view, const char*> kAssociationByRole[] = {
			{ "routeInfo", "routeInfoComposition" },
			{ "routeInfoCollection", "routeInfoComposition" },
			{ "routeSchedules", "routeSchedulesComposition" },
			{ "routeSchedulesCollection", "routeSchedulesComposition" },
			{ "routeSchedule", "routeScheduleComposition" },
			{ "routeScheduleCollection", "routeScheduleComposition" },
			{ "routeScheduleManual", "routeScheduleManualComposition" },
			{ "routeScheduleManualCollection", "routeScheduleManualComposition" },
			{ "routeScheduleCalculated", "routeScheduleCalculatedComposition" },
			{ "routeScheduleCalculatedCollection", "routeScheduleCalculatedComposition" },
			{ "routeScheduleRecommended", "routeScheduleRecommendedComposition" },
			{ "routeScheduleRecommendedCollection", "routeScheduleRecommendedComposition" },
			{ "routeScheduleElementManual", "routeScheduleElementManualComposition" },
			{ "routeScheduleElementManualCollection", "routeScheduleElementManualComposition" },
			{ "routeScheduleElementCalculated", "routeScheduleElementCalculatedComposition" },
			{ "routeScheduleElementCalculatedCollection", "routeScheduleElementCalculatedComposition" },
			{ "routeScheduleElementRecommended", "routeScheduleElementRecommendedComposition" },
			{ "routeScheduleElementRecommendedCollection", "routeScheduleElementRecommendedComposition" },
			{ "scheduleOf", "routeWaypointSchedule" },
			{ "targetWaypoint", "routeWaypointSchedule" },
			{ "routeWaypoints", "routeWaypointsComposition" },
			{ "routeWaypointsCollection", "routeWaypointsComposition" },
			{ "routeWaypoint", "routeWaypointComposition" },
			{ "routeWaypointCollection", "routeWaypointComposition" },
			{ "routeWaypointLeg", "routeWaypointLegComposition" },
			{ "routeWaypointLegCollection", "routeWaypointLegComposition" },
			{ "routeActionPoints", "routeActionPointsComposition" },
			{ "routeActionPointsCollection", "routeActionPointsComposition" },
			{ "routeActionPoint", "routeActionPointComposition" },
			{ "routeActionPointCollection", "routeActionPointComposition" },
		};

		struct StringWriter : pugi::xml_writer
		{
			std::string text;

			void write(const void* data, std::size_t size) override
			{
				text.append(static_cast<const char*>(data), size);
			}
		};

		// The document as text, UTF-8, with an XML declaration and `indent` a level.
		std::string saveDocument(pugi::xml_document& document, const char* indent)
		{
			pugi::xml_node declaration = document.prepend_child(pugi::node_declaration);
			declaration.append_attribute("version") = "1.0";
			declaration.append_attribute("encoding") = "UTF-8";
			StringWriter writer;
			document.save(writer, indent, pugi::format_indent, pugi::encoding_utf8);
			return std::move(writer.text);
		}

		pugi::xml_node addText(pugi::xml_node parent, const char* name, const std::string& text)
		{
			pugi::xml_node node = parent.append_child(name);
			if (!text.empty())
			{
				node.text().set(text.c_str());
			}
			return node;
		}

		pugi::xml_node addNumber(pugi::xml_node parent, const char* name, double value)
		{
			return addText(parent, name, FormatNumber(value));
		}

		void addOptionalText(pugi::xml_node parent, const char* name, const std::optional<std::string>& text)
		{
			if (text)
			{
				addText(parent, name, *text);
			}
		}

		void addOptionalNumber(pugi::xml_node parent, const char* name, const std::optional<double>& value)
		{
			if (value)
			{
				addNumber(parent, name, *value);
			}
		}

		void addOptionalDate(pugi::xml_node parent, const char* name, const std::optional<TimePoint>& time)
		{
			if (time)
			{
				addText(parent, name, FormatDateTime(*time));
			}
		}

		// A gml:ReferenceType element: the role as its name, the target in xlink:href and the
		// association in xlink:title.
		void buildReference(pugi::xml_node parent, const char* roleCode, const std::string& targetId)
		{
			pugi::xml_node node = parent.append_child(roleCode);
			node.append_attribute("xlink:href") = ("#" + targetId).c_str();
			for (const auto& [role, association] : kAssociationByRole)
			{
				if (role == roleCode)
				{
					node.append_attribute("xlink:title") = association;
					break;
				}
			}
		}

		std::string collapseWhitespace(std::string_view value)
		{
			std::string collapsed;
			bool pendingSpace = false;
			for (const char c : exchange::Trim(value))
			{
				if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v')
				{
					pendingSpace = true;
					continue;
				}
				if (pendingSpace)
				{
					collapsed += ' ';
					pendingSpace = false;
				}
				collapsed += c;
			}
			return collapsed;
		}

		std::optional<std::string> normalizeEnumStringValue(const std::optional<std::string>& value)
		{
			if (!value)
			{
				return std::nullopt;
			}
			std::string normalized = collapseWhitespace(*value);
			return normalized.empty() ? std::nullopt : std::optional<std::string>(std::move(normalized));
		}

		// The leg geometry type as S-421 spells it: RTZ has the same two with a capital.
		std::optional<std::string> normalizeLegGeometryType(const std::optional<std::string>& value)
		{
			auto normalized = normalizeEnumStringValue(value);
			if (normalized)
			{
				const std::string lowered = exchange::ToLower(*normalized);
				if (lowered == "loxodrome" || lowered == "orthodrome")
				{
					return lowered;
				}
			}
			return normalized;
		}

		bool isAlphaNumeric(char c)
		{
			return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
		}

		// Hands out gml:ids, each once: the preferred one when it is free, else the fallback, else
		// the fallback with .2, .3 ... after it.
		class GmlIdAllocator
		{
		public:
			explicit GmlIdAllocator(std::initializer_list<std::string> initialIds) : usedIds_(initialIds) {}

			std::string operator()(const std::optional<std::string>& preferredId, const std::string& fallbackId)
			{
				if (preferredId && !preferredId->empty() && !usedIds_.contains(*preferredId))
				{
					usedIds_.insert(*preferredId);
					return *preferredId;
				}
				if (!usedIds_.contains(fallbackId))
				{
					usedIds_.insert(fallbackId);
					return fallbackId;
				}
				int suffix = 2;
				std::string candidate = fallbackId + "." + std::to_string(suffix);
				while (usedIds_.contains(candidate))
				{
					suffix += 1;
					candidate = fallbackId + "." + std::to_string(suffix);
				}
				usedIds_.insert(candidate);
				return candidate;
			}

		private:
			std::set<std::string> usedIds_;
		};

		// A value as one segment of a gml:id: letters and digits, anything else a dot.
		std::string toGmlIdSegment(std::string_view value, std::string_view fallback)
		{
			std::string normalized;
			bool pendingDot = false;
			for (const char c : value)
			{
				if (!isAlphaNumeric(c))
				{
					pendingDot = true;
					continue;
				}
				if (pendingDot && !normalized.empty())
				{
					normalized += '.';
				}
				pendingDot = false;
				normalized += c;
			}
			return normalized.empty() ? std::string(fallback) : normalized;
		}

		std::string toGmlIdSegment(int value)
		{
			return toGmlIdSegment(std::to_string(value), std::to_string(value));
		}

		std::string toAlphaNumericCode(std::string_view value)
		{
			std::string code;
			for (const char c : value)
			{
				if (isAlphaNumeric(c))
				{
					code += (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
				}
			}
			return code;
		}

		std::string toFixedLengthCode(std::string_view value, std::size_t length, std::string_view fallback)
		{
			std::string normalized = toAlphaNumericCode(value);
			if (normalized.empty())
			{
				normalized = std::string(fallback);
			}
			normalized.resize(length, 'X');
			return normalized;
		}

		std::string toStableFiveDigitCode(std::string_view seed)
		{
			unsigned long hash = 0;
			for (const char character : seed)
			{
				hash = (hash * 31 + static_cast<unsigned char>(character)) % 100000;
			}
			std::string digits = std::to_string(hash == 0 ? 1 : hash);
			return std::string(digits.size() < 5 ? 5 - digits.size() : 0, '0') + digits;
		}

		std::string formatGmlCoordinatePair(const Position& position)
		{
			return FormatNumber(position.lat) + " " + FormatNumber(position.lon);
		}

		// gml:boundedBy: the envelope the plan was read with when it still holds every point,
		// else the envelope of the points.
		void buildBoundedByNode(pugi::xml_node dataset, const std::vector<Position>& points, const std::optional<S421BoundingShape>& preferredBoundedBy)
		{
			pugi::xml_node envelope = dataset.append_child("gml:boundedBy").append_child("gml:Envelope");
			envelope.append_attribute("srsName") = kGmlCrs4326Uri;

			if (preferredBoundedBy && preferredBoundedBy->envelope)
			{
				const S421Envelope& preferred = *preferredBoundedBy->envelope;
				const double minLatitude = std::min(preferred.lowerCorner.lat, preferred.upperCorner.lat);
				const double maxLatitude = std::max(preferred.lowerCorner.lat, preferred.upperCorner.lat);
				const double minLongitude = std::min(preferred.lowerCorner.lon, preferred.upperCorner.lon);
				const double maxLongitude = std::max(preferred.lowerCorner.lon, preferred.upperCorner.lon);
				const bool enclosesAllPoints = std::all_of(points.begin(), points.end(), [&](const Position& point)
				{
					return point.lat >= minLatitude && point.lat <= maxLatitude && point.lon >= minLongitude && point.lon <= maxLongitude;
				});
				if (enclosesAllPoints)
				{
					envelope.append_attribute("srsDimension") = 2;
					addText(envelope, "gml:lowerCorner", formatGmlCoordinatePair(preferred.lowerCorner));
					addText(envelope, "gml:upperCorner", formatGmlCoordinatePair(preferred.upperCorner));
					return;
				}
			}

			Position lower;
			Position upper;
			if (!points.empty())
			{
				lower = points.front();
				upper = points.front();
				for (const Position& point : points)
				{
					lower.lat = std::min(lower.lat, point.lat);
					lower.lon = std::min(lower.lon, point.lon);
					upper.lat = std::max(upper.lat, point.lat);
					upper.lon = std::max(upper.lon, point.lon);
				}
			}
			addText(envelope, "gml:lowerCorner", formatGmlCoordinatePair(lower));
			addText(envelope, "gml:upperCorner", formatGmlCoordinatePair(upper));
		}

		void buildDatasetIdentificationInformationNode(pugi::xml_node dataset, const RoutePlan& routePlan, const std::string& datasetId)
		{
			const S421DatasetIdentification* datasetInfo = routePlan.s421 && routePlan.s421->dataSetIdentificationInformation
				? &*routePlan.s421->dataSetIdentificationInformation
				: nullptr;
			const auto valueOr = [&](std::string S421DatasetIdentification::* field, const std::string& fallback)
			{
				return datasetInfo && !(datasetInfo->*field).empty() ? datasetInfo->*field : fallback;
			};
			const std::string routeName = routePlan.s421 && routePlan.s421->routeInfo && routePlan.s421->routeInfo->routeInfoName
				? *routePlan.s421->routeInfo->routeInfoName
				: routePlan.name;

			pugi::xml_node node = dataset.append_child("S100:DatasetIdentificationInformation");
			addText(node, "S100:encodingSpecification", valueOr(&S421DatasetIdentification::encodingSpecification, "S-100 Part 10b"));
			addText(node, "S100:encodingSpecificationEdition", valueOr(&S421DatasetIdentification::encodingSpecificationEdition, "1.0"));
			addText(node, "S100:productIdentifier", valueOr(&S421DatasetIdentification::productIdentifier, "S-421"));
			addText(node, "S100:productEdition", valueOr(&S421DatasetIdentification::productEdition, kDefaultProductEdition));
			addText(node, "S100:applicationProfile", valueOr(&S421DatasetIdentification::applicationProfile, "routeExchange"));
			addText(node, "S100:datasetFileIdentifier", valueOr(&S421DatasetIdentification::datasetFileIdentifier, datasetId));
			addText(node, "S100:datasetTitle", valueOr(&S421DatasetIdentification::datasetTitle, routeName));
			addText(node, "S100:datasetReferenceDate", valueOr(&S421DatasetIdentification::datasetReferenceDate, exchange::FormatDate(routePlan.createdAt)));
			addText(node, "S100:datasetLanguage", valueOr(&S421DatasetIdentification::datasetLanguage, "eng"));
			if (datasetInfo)
			{
				addOptionalText(node, "S100:datasetAbstract", datasetInfo->datasetAbstract);
			}
			addText(node, "S100:datasetTopicCategory", valueOr(&S421DatasetIdentification::datasetTopicCategory, "transportation"));
			addText(node, "S100:datasetPurpose", valueOr(&S421DatasetIdentification::datasetPurpose, "base"));
			addText(node, "S100:updateNumber", std::to_string(datasetInfo ? datasetInfo->updateNumber : 0));
		}

		// The extension blocks of one attribute: the element repeats, once for each block.
		void buildExtensions(pugi::xml_node parent, const char* name, const std::vector<S421RouteExtension>& extensions)
		{
			for (const S421RouteExtension& extension : extensions)
			{
				pugi::xml_node node = parent.append_child(name);
				addText(node, "routeExtensionsManufacturerId", extension.routeExtensionsManufacturerId);
				if (extension.routeExtensionsName && !extension.routeExtensionsName->empty())
				{
					addText(node, "routeExtensionsName", *extension.routeExtensionsName);
				}
				if (extension.routeExtensionsVersion && !extension.routeExtensionsVersion->empty())
				{
					addText(node, "routeExtensionsVersion", *extension.routeExtensionsVersion);
				}
				for (const std::string& content : extension.routeExtensionsContent)
				{
					addText(node, "routeExtensionsContent", content);
				}
			}
		}

		bool isStartWaypointRemarkExtension(const S421RouteExtension& extension)
		{
			return extension.routeExtensionsManufacturerId == kStartWaypointRemarkExtensionManufacturerId
				&& extension.routeExtensionsName == std::string(kStartWaypointRemarkExtensionName);
		}

		// A waypoint's extensions, and with them the remark of a start waypoint, which has no leg
		// whose note could carry it.
		void buildWaypointExtensions(pugi::xml_node parent, const Waypoint& waypoint)
		{
			std::vector<S421RouteExtension> extensions = waypoint.routeWaypointExtensions;
			std::erase_if(extensions, isStartWaypointRemarkExtension);
			const std::string startWaypointRemark = waypoint.type == WaypointType::Start && waypoint.remark
				? std::string(exchange::Trim(*waypoint.remark))
				: std::string();
			if (!startWaypointRemark.empty())
			{
				S421RouteExtension remark;
				remark.routeExtensionsManufacturerId = kStartWaypointRemarkExtensionManufacturerId;
				remark.routeExtensionsName = kStartWaypointRemarkExtensionName;
				remark.routeExtensionsVersion = kStartWaypointRemarkExtensionVersion;
				remark.routeExtensionsContent = { startWaypointRemark };
				extensions.push_back(std::move(remark));
			}
			buildExtensions(parent, "routeWaypointExtensions", extensions);
		}

		void buildPointGeometry(pugi::xml_node parent, const std::string& id, const Position& position)
		{
			pugi::xml_node point = parent.append_child("geometry").append_child("S100:pointProperty").append_child("S100:Point");
			point.append_attribute("gml:id") = (id + ".PT").c_str();
			pugi::xml_node pos = addText(point, "gml:pos", formatGmlCoordinatePair(position));
			pos.append_attribute("srsName") = kGmlCrs4326Uri;
		}

		void buildScheduleElementNode(pugi::xml_node members, const std::string& elementId, const S421ScheduleElement& scheduleElement,
			const char* collectionRole, const std::string& scheduleNodeId, const std::string& targetWaypointNodeId)
		{
			pugi::xml_node node = members.append_child("RouteScheduleElement");
			node.append_attribute("gml:id") = elementId.c_str();
			buildExtensions(node, "routeScheduleElementExtensions", scheduleElement.routeScheduleElementExtensions);
			if (scheduleElement.routeWaypointID)
			{
				addText(node, "routeWaypointID", std::to_string(*scheduleElement.routeWaypointID));
			}
			addOptionalNumber(node, "routeScheduleElementPlanSOG", scheduleElement.routeScheduleElementPlanSOG);
			addOptionalDate(node, "routeScheduleElementETD", scheduleElement.routeScheduleElementETD);
			addOptionalDate(node, "routeScheduleElementETA", scheduleElement.routeScheduleElementETA);
			addOptionalNumber(node, "routeScheduleElementETDWindowBefore", scheduleElement.routeScheduleElementETDWindowBefore);
			addOptionalNumber(node, "routeScheduleElementETDWindowAfter", scheduleElement.routeScheduleElementETDWindowAfter);
			addOptionalNumber(node, "routeScheduleElementETAWindowBefore", scheduleElement.routeScheduleElementETAWindowBefore);
			addOptionalNumber(node, "routeScheduleElementETAWindowAfter", scheduleElement.routeScheduleElementETAWindowAfter);
			if (scheduleElement.routeScheduleElementNote && !scheduleElement.routeScheduleElementNote->empty())
			{
				addText(node, "routeScheduleElementNote", *scheduleElement.routeScheduleElementNote);
			}
			buildReference(node, collectionRole, scheduleNodeId);
			buildReference(node, "targetWaypoint", targetWaypointNodeId);
		}

		// One of the three schedules of a route: the manual, the calculated and the recommended.
		struct ScheduleVariant
		{
			const char* idSegment;
			std::string nodeId;
			std::optional<S421ScheduleElement> Waypoint::* select;
			const char* memberName;
			const char* roleName;
			const char* extensionsField;
			const char* collectionRole;
			const char* elementRole;
			const char* elementCollectionRole;
			const std::vector<S421RouteExtension>* extensions = nullptr;
			// The gml:id of the element of each waypoint; nothing for a waypoint without one.
			std::vector<std::optional<std::string>> nodeIdByWaypointIndex;

			[[nodiscard]] bool HasElements() const
			{
				return std::any_of(nodeIdByWaypointIndex.begin(), nodeIdByWaypointIndex.end(), [](const auto& id) { return id.has_value(); });
			}
		};

		double roundedMeters(double nauticalMiles)
		{
			return std::round(exchange::NmToMeters(nauticalMiles));
		}

		bool isUuid(std::string_view text)
		{
			if (text.size() != 36)
			{
				return false;
			}
			for (std::size_t i = 0; i < text.size(); i++)
			{
				const char c = text[i];
				if (i == 8 || i == 13 || i == 18 || i == 23)
				{
					if (c != '-')
					{
						return false;
					}
				}
				else if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')))
				{
					return false;
				}
			}
			return true;
		}

		// An edition 1.0 reference: the role in xlink:arcrole. RouteWaypoints refers to its own
		// collection and members without the '#'; every other reference has it.
		void v1Reference(pugi::xml_node parent, const char* name, const std::string& targetId, const char* role, bool hash = true)
		{
			pugi::xml_node node = parent.append_child(name);
			node.append_attribute("xlink:href") = ((hash ? "#" : "") + targetId).c_str();
			node.append_attribute("xlink:arcrole") = (std::string(kV1RoleBase) + "/" + role).c_str();
		}

		// Edition 1.0 files have positions as longitude latitude.
		std::string v1Pos(const Position& position)
		{
			return FormatNumber(position.lon) + " " + FormatNumber(position.lat);
		}

		void v1PointGeometry(pugi::xml_node parent, const std::string& id, const Position& position)
		{
			pugi::xml_node point = parent.append_child("geometry").append_child("S100:pointProperty").append_child("S100:Point");
			point.append_attribute("gml:id") = (id + ".PT").c_str();
			addText(point, "gml:pos", v1Pos(position));
		}

		void v1CurveGeometry(pugi::xml_node parent, const std::string& id, const Position& from, const Position& to)
		{
			pugi::xml_node curve = parent.append_child("geometry").append_child("S100:curveProperty").append_child("S100:Curve");
			curve.append_attribute("gml:id") = (id + ".CV").c_str();
			pugi::xml_node segment = curve.append_child("gml:segments").append_child("gml:LineStringSegment");
			addText(segment, "gml:pos", v1Pos(from));
			addText(segment, "gml:pos", v1Pos(to));
		}

		// Written only when there is something to write.
		void v1AssignDefined(pugi::xml_node node, const char* name, const std::optional<std::string>& value)
		{
			if (value && !value->empty())
			{
				addText(node, name, *value);
			}
		}

		std::string v1WaypointId(std::size_t index)
		{
			return "RTE.WPT." + std::to_string(index + 1);
		}

		std::string v1ActionPointId(std::size_t index)
		{
			return "RTE.APT." + std::to_string(index + 1);
		}
	}

	std::string WriteS421V2(const RoutePlan& routePlan)
	{
		const Route& route = routePlan.route;
		const std::vector<ActionPoint>& actionPoints = routePlan.actionPoints;
		const S421RouteMetadata* s421 = routePlan.s421 ? &*routePlan.s421 : nullptr;
		const S421RouteInfo* routeInfo = s421 && s421->routeInfo ? &*s421->routeInfo : nullptr;
		const S421RouteSchedule* routeSchedule = s421 && s421->routeSchedule ? &*s421->routeSchedule : nullptr;
		static const std::vector<S421RouteExtension> kNoExtensions;

		std::string routeIdSeed = toAlphaNumericCode(routePlan.id);
		if (routeIdSeed.empty())
		{
			routeIdSeed = toAlphaNumericCode(routePlan.name);
		}
		if (routeIdSeed.empty())
		{
			routeIdSeed = "ROUTE";
		}
		std::string datasetId = "S421.GEN." + toFixedLengthCode(routeIdSeed, 5, "ROUTE") + "." + toStableFiveDigitCode(routeIdSeed);
		if (s421 && s421->datasetId && !s421->datasetId->empty())
		{
			datasetId = *s421->datasetId;
		}
		else if (s421 && s421->dataSetIdentificationInformation && !s421->dataSetIdentificationInformation->datasetFileIdentifier.empty())
		{
			datasetId = s421->dataSetIdentificationInformation->datasetFileIdentifier;
		}

		const std::string rteId = "RTE";
		const std::string rteInfoId = "RTE.INFO";
		const std::string rteWptsId = "RTE.WPTS";
		const std::string rteSchedsId = "RTE.SCHEDS";
		const int routeScheduleNumber = routeSchedule ? routeSchedule->routeScheduleID.value_or(1) : 1;
		const std::string routeScheduleSegment = toGmlIdSegment(routeScheduleNumber);
		const std::string rteSchedId = "RTE.SCHED." + routeScheduleSegment;
		const std::string rteActionPointsId = "RTE.APTS";

		ScheduleVariant scheduleVariants[] = {
			{ "MAN", rteSchedId + ".MAN", &Waypoint::manualSchedule, "RouteScheduleManual", "routeScheduleManual", "routeScheduleManualExtensions",
				"routeScheduleManualCollection", "routeScheduleElementManual", "routeScheduleElementManualCollection",
				routeSchedule ? &routeSchedule->routeScheduleManualExtensions : &kNoExtensions, {} },
			{ "CAL", rteSchedId + ".CAL", &Waypoint::calculatedSchedule, "RouteScheduleCalculated", "routeScheduleCalculated", "routeScheduleCalculatedExtensions",
				"routeScheduleCalculatedCollection", "routeScheduleElementCalculated", "routeScheduleElementCalculatedCollection",
				routeSchedule ? &routeSchedule->routeScheduleCalculatedExtensions : &kNoExtensions, {} },
			{ "REC", rteSchedId + ".REC", &Waypoint::recommendedSchedule, "RouteScheduleRecommended", "routeScheduleRecommended", "routeScheduleRecommendedExtensions",
				"routeScheduleRecommendedCollection", "routeScheduleElementRecommended", "routeScheduleElementRecommendedCollection",
				routeSchedule ? &routeSchedule->routeScheduleRecommendedExtensions : &kNoExtensions, {} },
		};

		std::vector<Position> bounds;
		for (const Waypoint& waypoint : route)
		{
			bounds.push_back(waypoint.position);
		}
		for (const ActionPoint& actionPoint : actionPoints)
		{
			bounds.push_back(actionPoint.position);
		}

		const std::string routeFormatVersion = s421 && s421->routeFormatVersion ? *s421->routeFormatVersion : std::string(kDefaultRouteFormatVersion);
		const int routeEditionNo = s421 ? s421->routeEditionNo.value_or(1) : 1;
		const auto waypointNumberOf = [&](std::size_t index) { return route[index].routeWaypointID.value_or(static_cast<int>(index) + 1); };

		// The ids, in one order whatever the plan: every node gets the Annex D id of its place,
		// and an id of the plan is kept only where it is that id already.
		GmlIdAllocator allocateGmlId({ datasetId, rteWptsId, rteSchedsId, rteSchedId, scheduleVariants[0].nodeId, scheduleVariants[1].nodeId, scheduleVariants[2].nodeId, rteActionPointsId });
		const auto canonical = [](const std::optional<std::string>& id, const std::string& canonicalId)
		{
			return id == canonicalId ? id : std::optional<std::string>();
		};
		const std::string resolvedRteId = allocateGmlId(std::nullopt, rteId);
		const std::string routeInfoNodeId = allocateGmlId(canonical(routeInfo ? routeInfo->id : std::nullopt, rteInfoId), rteInfoId);

		std::vector<std::string> routeWaypointNodeIds;
		for (std::size_t index = 0; index < route.size(); index++)
		{
			const std::string fallbackId = rteId + ".WPT." + toGmlIdSegment(waypointNumberOf(index));
			routeWaypointNodeIds.push_back(allocateGmlId(canonical(route[index].id, fallbackId), fallbackId));
		}
		// Leg N reaches waypoint N+1.
		std::vector<std::string> routeWaypointLegNodeIds;
		for (std::size_t index = 1; index < route.size(); index++)
		{
			const std::string fallbackId = rteId + ".WPT.LEG." + toGmlIdSegment(static_cast<int>(index));
			routeWaypointLegNodeIds.push_back(allocateGmlId(canonical(route[index].leg ? route[index].leg->id : std::nullopt, fallbackId), fallbackId));
		}

		bool hasAnySchedule = routeSchedule != nullptr;
		for (ScheduleVariant& variant : scheduleVariants)
		{
			variant.nodeIdByWaypointIndex.resize(route.size());
			for (std::size_t index = 0; index < route.size(); index++)
			{
				const auto& scheduleElement = route[index].*variant.select;
				if (!scheduleElement)
				{
					continue;
				}
				hasAnySchedule = true;
				const std::string fallbackId = rteId + ".SCHED." + routeScheduleSegment + "." + variant.idSegment + ".ELEMENT." + toGmlIdSegment(waypointNumberOf(index));
				variant.nodeIdByWaypointIndex[index] = allocateGmlId(canonical(scheduleElement->id, fallbackId), fallbackId);
			}
		}

		std::vector<std::string> routeActionPointNodeIds;
		for (std::size_t index = 0; index < actionPoints.size(); index++)
		{
			const std::string ordinal = std::to_string(index + 1);
			const std::string fallbackId = rteId + ".APT." + toGmlIdSegment(actionPoints[index].actionPointID.value_or(ordinal), ordinal);
			routeActionPointNodeIds.push_back(allocateGmlId(canonical(actionPoints[index].id, fallbackId), fallbackId));
		}

		pugi::xml_document document;
		pugi::xml_node dataset = document.append_child("Dataset");
		dataset.append_attribute("gml:id") = datasetId.c_str();
		dataset.append_attribute("xmlns") = kS421NamespaceUri;
		dataset.append_attribute("xmlns:S421") = kS421NamespaceUri;
		dataset.append_attribute("xmlns:xlink") = "http://www.w3.org/1999/xlink";
		dataset.append_attribute("xmlns:S100") = "http://www.iho.int/s100gml/5.0";
		dataset.append_attribute("xmlns:s100_profile") = "http://www.iho.int/S-100/profile/s100_gmlProfile";
		dataset.append_attribute("xmlns:gml") = "http://www.opengis.net/gml/3.2";
		dataset.append_attribute("xmlns:xsi") = "http://www.w3.org/2001/XMLSchema-instance";
		dataset.append_attribute("xsi:schemaLocation") = kS421SchemaLocation;
		buildBoundedByNode(dataset, bounds, s421 ? s421->boundedBy : std::nullopt);
		buildDatasetIdentificationInformationNode(dataset, routePlan, datasetId);
		pugi::xml_node members = dataset.append_child("members");

		// Route
		{
			pugi::xml_node node = members.append_child("Route");
			node.append_attribute("gml:id") = resolvedRteId.c_str();
			addText(node, "routeFormatVersion", routeFormatVersion);
			addText(node, "routeID", routePlan.id);
			addText(node, "routeEditionNo", std::to_string(routeEditionNo));
			if (s421)
			{
				buildExtensions(node, "routeExtensions", s421->routeExtensions);
			}
			buildReference(node, "routeInfo", routeInfoNodeId);
			if (hasAnySchedule)
			{
				buildReference(node, "routeSchedules", rteSchedsId);
			}
			buildReference(node, "routeWaypoints", rteWptsId);
			if (!actionPoints.empty())
			{
				buildReference(node, "routeActionPoints", rteActionPointsId);
			}
		}

		// RouteInfo
		{
			static const S421RouteInfo kNoRouteInfo;
			const S421RouteInfo& info = routeInfo ? *routeInfo : kNoRouteInfo;
			pugi::xml_node node = members.append_child("RouteInfo");
			node.append_attribute("gml:id") = routeInfoNodeId.c_str();
			addText(node, "routeInfoName", routePlan.name);
			// The schema requires an author and a status: an empty author, and Initial, when the plan has none.
			addText(node, "routeInfoAuthor", info.routeInfoAuthor.value_or(std::string()));
			addText(node, "routeInfoEditionTime", FormatDateTime(info.routeInfoEditionTime.value_or(routePlan.updatedAt)));
			addOptionalText(node, "routeInfoDescription", info.routeInfoDescription);
			addText(node, "routeInfoStatus", normalizeEnumStringValue(info.routeInfoStatus).value_or("Initial"));
			if (info.routeInfoMasterApproval)
			{
				addText(node, "routeInfoMasterApproval", *info.routeInfoMasterApproval ? "true" : "false");
			}
			addOptionalDate(node, "routeInfoValidityStart", info.routeInfoValidityStart);
			addOptionalDate(node, "routeInfoValidityEnd", info.routeInfoValidityEnd);
			addOptionalText(node, "routeInfoDeparturePortID1", info.routeInfoDeparturePortID1);
			addOptionalText(node, "routeInfoDeparturePortID2", info.routeInfoDeparturePortID2);
			addOptionalText(node, "routeInfoDeparturePortCall", info.routeInfoDeparturePortCall);
			addOptionalText(node, "routeInfoArrivalPortID1", info.routeInfoArrivalPortID1);
			addOptionalText(node, "routeInfoArrivalPortID2", info.routeInfoArrivalPortID2);
			addOptionalText(node, "routeInfoArrivalPortCall", info.routeInfoArrivalPortCall);
			addOptionalText(node, "routeInfoReferencePrevRoute", info.routeInfoReferencePrevRoute);
			addOptionalText(node, "routeInfoReferenceNextRoute", info.routeInfoReferenceNextRoute);
			addOptionalText(node, "routeInfoVesselType", normalizeEnumStringValue(info.routeInfoVesselType));
			addOptionalText(node, "routeInfoVesselName", info.routeInfoVesselName);
			addOptionalText(node, "routeInfoVesselMMSI", info.routeInfoVesselMMSI);
			addOptionalText(node, "routeInfoVesselCallsign", info.routeInfoVesselCallsign);
			addOptionalText(node, "routeInfoVesselIMO", info.routeInfoVesselIMO);
			addOptionalText(node, "routeInfoVesselVoyage", info.routeInfoVesselVoyage);
			addOptionalNumber(node, "routeInfoVesselHeight", info.routeInfoVesselHeight);
			addOptionalNumber(node, "routeInfoVesselLength", info.routeInfoVesselLength);
			addOptionalNumber(node, "routeInfoVesselBeam", info.routeInfoVesselBeam);
			addOptionalNumber(node, "routeInfoDraftMax", info.routeInfoDraftMax);
			addOptionalNumber(node, "routeInfoAirDraftMax", info.routeInfoAirDraftMax);
			addOptionalNumber(node, "routeInfoBeamMax", info.routeInfoBeamMax);
			addOptionalNumber(node, "routeInfoLengthMax", info.routeInfoLengthMax);
			buildExtensions(node, "routeInfoExtensions", info.routeInfoExtensions);
			buildReference(node, "routeInfoCollection", resolvedRteId);
		}

		if (hasAnySchedule)
		{
			// RouteSchedules
			{
				pugi::xml_node node = members.append_child("RouteSchedules");
				node.append_attribute("gml:id") = rteSchedsId.c_str();
				if (routeSchedule)
				{
					buildExtensions(node, "routeSchedulesExtensions", routeSchedule->routeSchedulesExtensions);
				}
				buildReference(node, "routeSchedule", rteSchedId);
				buildReference(node, "routeSchedulesCollection", resolvedRteId);
			}

			// Only the schedules that have elements are written; the manual one when none has.
			const bool anyElements = std::any_of(std::begin(scheduleVariants), std::end(scheduleVariants), [](const ScheduleVariant& variant) { return variant.HasElements(); });
			const auto emitted = [&](const ScheduleVariant& variant)
			{
				return anyElements ? variant.HasElements() : &variant == &scheduleVariants[0];
			};

			// RouteSchedule
			{
				pugi::xml_node node = members.append_child("RouteSchedule");
				node.append_attribute("gml:id") = rteSchedId.c_str();
				addText(node, "routeScheduleID", std::to_string(routeScheduleNumber));
				if (routeSchedule && routeSchedule->routeScheduleName && !routeSchedule->routeScheduleName->empty())
				{
					addText(node, "routeScheduleName", *routeSchedule->routeScheduleName);
				}
				if (routeSchedule)
				{
					buildExtensions(node, "routeScheduleExtensions", routeSchedule->routeScheduleExtensions);
				}
				buildReference(node, "routeScheduleCollection", rteSchedsId);
				for (const ScheduleVariant& variant : scheduleVariants)
				{
					if (emitted(variant))
					{
						buildReference(node, variant.roleName, variant.nodeId);
					}
				}
			}

			// RouteScheduleManual, RouteScheduleCalculated, RouteScheduleRecommended
			for (const ScheduleVariant& variant : scheduleVariants)
			{
				if (!emitted(variant))
				{
					continue;
				}
				pugi::xml_node node = members.append_child(variant.memberName);
				node.append_attribute("gml:id") = variant.nodeId.c_str();
				buildExtensions(node, variant.extensionsField, *variant.extensions);
				buildReference(node, variant.collectionRole, rteSchedId);
				for (const auto& elementId : variant.nodeIdByWaypointIndex)
				{
					if (elementId)
					{
						buildReference(node, variant.elementRole, *elementId);
					}
				}
			}

			// RouteScheduleElement
			for (const ScheduleVariant& variant : scheduleVariants)
			{
				for (std::size_t index = 0; index < route.size(); index++)
				{
					if (!variant.nodeIdByWaypointIndex[index])
					{
						continue;
					}
					const Waypoint& waypoint = route[index];
					S421ScheduleElement scheduleElement = *(waypoint.*variant.select);
					if (!scheduleElement.routeWaypointID)
					{
						scheduleElement.routeWaypointID = waypointNumberOf(index);
					}
					if (!scheduleElement.routeScheduleElementPlanSOG && waypoint.type != WaypointType::Start)
					{
						scheduleElement.routeScheduleElementPlanSOG = waypoint.speed;
					}
					buildScheduleElementNode(members, *variant.nodeIdByWaypointIndex[index], scheduleElement,
						variant.elementCollectionRole, variant.nodeId, routeWaypointNodeIds[index]);
				}
			}
		}

		// RouteWaypoints
		{
			pugi::xml_node node = members.append_child("RouteWaypoints");
			node.append_attribute("gml:id") = rteWptsId.c_str();
			if (s421)
			{
				buildExtensions(node, "routeWaypointsExtensions", s421->routeWaypointsExtensions);
			}
			buildReference(node, "routeWaypointsCollection", resolvedRteId);
			for (const std::string& waypointNodeId : routeWaypointNodeIds)
			{
				buildReference(node, "routeWaypoint", waypointNodeId);
			}
		}

		// RouteWaypoint
		for (std::size_t index = 0; index < route.size(); index++)
		{
			const Waypoint& waypoint = route[index];
			const std::string& routeWaypointNodeId = routeWaypointNodeIds[index];
			pugi::xml_node node = members.append_child("RouteWaypoint");
			node.append_attribute("gml:id") = routeWaypointNodeId.c_str();
			addText(node, "routeWaypointID", std::to_string(waypointNumberOf(index)));
			if (waypoint.name && !waypoint.name->empty())
			{
				addText(node, "routeWaypointName", *waypoint.name);
			}
			if (waypoint.routeWaypointExternalReferenceID && !waypoint.routeWaypointExternalReferenceID->empty())
			{
				addText(node, "routeWaypointExternalReferenceID", *waypoint.routeWaypointExternalReferenceID);
			}
			if (waypoint.routeWaypointFixed)
			{
				addText(node, "routeWaypointFixed", *waypoint.routeWaypointFixed ? "true" : "false");
			}
			if (waypoint.routeWaypointTurnRadius)
			{
				addNumber(node, "routeWaypointTurnRadius", *waypoint.routeWaypointTurnRadius);
			}
			else if (waypoint.type == WaypointType::Intermediate)
			{
				addNumber(node, "routeWaypointTurnRadius", waypoint.radius);
			}
			buildWaypointExtensions(node, waypoint);

			// A waypoint refers back to one schedule element that is for it: the first there is.
			for (const ScheduleVariant& variant : scheduleVariants)
			{
				if (variant.nodeIdByWaypointIndex[index])
				{
					buildReference(node, "scheduleOf", *variant.nodeIdByWaypointIndex[index]);
					break;
				}
			}
			buildReference(node, "routeWaypointCollection", rteWptsId);
			// Every waypoint but the first refers to the leg that reaches it.
			if (index > 0)
			{
				buildReference(node, "routeWaypointLeg", routeWaypointLegNodeIds[index - 1]);
			}
			buildPointGeometry(node, routeWaypointNodeId, waypoint.position);
		}

		// RouteWaypointLeg, its attributes in the order of the schema.
		for (std::size_t index = 1; index < route.size(); index++)
		{
			static const S421WaypointLeg kNoLeg;
			const Waypoint& waypoint = route[index];
			const S421WaypointLeg& currentLeg = waypoint.leg ? *waypoint.leg : kNoLeg;
			pugi::xml_node node = members.append_child("RouteWaypointLeg");
			node.append_attribute("gml:id") = routeWaypointLegNodeIds[index - 1].c_str();

			// The cross-track limits are whole metres: the waypoint's, in nautical miles, are rounded.
			addNumber(node, "routeWaypointLegStarboardXTDL", currentLeg.routeWaypointLegStarboardXTDL.value_or(roundedMeters(waypoint.xtlStarboard)));
			addNumber(node, "routeWaypointLegPortXTDL", currentLeg.routeWaypointLegPortXTDL.value_or(roundedMeters(waypoint.xtlPort)));
			addOptionalNumber(node, "routeWaypointLegStarboardCL", currentLeg.routeWaypointLegStarboardCL);
			addOptionalNumber(node, "routeWaypointLegPortCL", currentLeg.routeWaypointLegPortCL);
			addOptionalNumber(node, "routeWaypointLegSafetyContour", currentLeg.routeWaypointLegSafetyContour);
			addOptionalNumber(node, "routeWaypointLegSafetyDepth", currentLeg.routeWaypointLegSafetyDepth);
			addText(node, "routeWaypointLegGeometryType", normalizeLegGeometryType(currentLeg.routeWaypointLegGeometryType).value_or(kDefaultWaypointLegGeometryType));
			addOptionalNumber(node, "routeWaypointLegSOGMin", currentLeg.routeWaypointLegSOGMin);
			addNumber(node, "routeWaypointLegSOGMax", currentLeg.routeWaypointLegSOGMax.value_or(waypoint.speed));
			addOptionalNumber(node, "routeWaypointLegSTWMin", currentLeg.routeWaypointLegSTWMin);
			addOptionalNumber(node, "routeWaypointLegSTWMax", currentLeg.routeWaypointLegSTWMax);
			addOptionalNumber(node, "routeWaypointLegDraft", currentLeg.routeWaypointLegDraft);
			addOptionalNumber(node, "routeWaypointLegDraftForward", currentLeg.routeWaypointLegDraftForward);
			addOptionalNumber(node, "routeWaypointLegDraftAft", currentLeg.routeWaypointLegDraftAft);
			addOptionalNumber(node, "routeWaypointLegDraftMax", currentLeg.routeWaypointLegDraftMax);
			addOptionalNumber(node, "routeWaypointLegAirDraftMax", currentLeg.routeWaypointLegAirDraftMax);
			addOptionalNumber(node, "routeWaypointLegBeamMax", currentLeg.routeWaypointLegBeamMax);
			addOptionalNumber(node, "routeWaypointLegLengthMax", currentLeg.routeWaypointLegLengthMax);
			addOptionalNumber(node, "routeWaypointLegStaticUKC", currentLeg.routeWaypointLegStaticUKC);
			addOptionalNumber(node, "routeWaypointLegDynamicUKC", currentLeg.routeWaypointLegDynamicUKC);
			addOptionalNumber(node, "routeWaypointLegSafetyMargin", currentLeg.routeWaypointLegSafetyMargin);
			addOptionalText(node, "routeWaypointLegNote", currentLeg.routeWaypointLegNote ? currentLeg.routeWaypointLegNote : waypoint.remark);
			addOptionalText(node, "routeWaypointLegIssue", currentLeg.routeWaypointLegIssue);
			buildExtensions(node, "routeWaypointLegExtensions", currentLeg.routeWaypointLegExtensions);
			buildReference(node, "routeWaypointLegCollection", routeWaypointNodeIds[index]);
		}

		if (!actionPoints.empty())
		{
			// RouteActionPoints
			{
				pugi::xml_node node = members.append_child("RouteActionPoints");
				node.append_attribute("gml:id") = rteActionPointsId.c_str();
				if (s421)
				{
					buildExtensions(node, "routeActionPointsExtensions", s421->routeActionPointsExtensions);
				}
				buildReference(node, "routeActionPointsCollection", resolvedRteId);
				for (const std::string& actionPointNodeId : routeActionPointNodeIds)
				{
					buildReference(node, "routeActionPoint", actionPointNodeId);
				}
			}

			// RouteActionPoint
			for (std::size_t index = 0; index < actionPoints.size(); index++)
			{
				const ActionPoint& actionPoint = actionPoints[index];
				pugi::xml_node node = members.append_child("RouteActionPoint");
				node.append_attribute("gml:id") = routeActionPointNodeIds[index].c_str();
				addOptionalText(node, "routeActionPointID", actionPoint.actionPointID);
				if (actionPoint.name && !actionPoint.name->empty())
				{
					addText(node, "routeActionPointName", *actionPoint.name);
				}
				if (actionPoint.externalReference && !actionPoint.externalReference->empty())
				{
					addText(node, "routeActionPointExternalReference", *actionPoint.externalReference);
				}
				addOptionalNumber(node, "routeActionPointDistance", actionPoint.radius);
				addOptionalNumber(node, "routeActionPointTimeToAct", actionPoint.timeToAct);
				addOptionalText(node, "routeActionPointRequiredAction", normalizeEnumStringValue(actionPoint.requiredAction));
				// The schema requires a description: an empty one when the point has none.
				addText(node, "routeActionPointRequiredActionDescription", actionPoint.requiredActionDescription.value_or(std::string()));
				buildExtensions(node, "routeActionPointExtensions", actionPoint.extensions);
				buildReference(node, "routeActionPointCollection", rteActionPointsId);
				buildPointGeometry(node, routeActionPointNodeIds[index], actionPoint.position);
			}
		}

		return saveDocument(document, "    ");
	}

	std::string WriteS421V1(const RoutePlan& routePlan)
	{
		static constexpr const char* kRteId = "RTE";
		static constexpr const char* kRteInfoId = "RTE.INFO";
		static constexpr const char* kRteWptsId = "RTE.WPTS";
		static constexpr const char* kRteAptsId = "RTE.APTS";
		static constexpr const char* kRteSchedsId = "RTE.SCHEDS";
		static constexpr const char* kRteSchedId = "RTE.SCHED.1";

		// The manual, the calculated and the recommended schedule.
		struct V1ScheduleVariant
		{
			const char* idSegment;
			const char* nodeId;
			const char* memberName;
			const char* roleName;
			const char* elementCollectionRole;
			std::optional<S421ScheduleElement> Waypoint::* select;
		};
		static const V1ScheduleVariant kVariants[] = {
			{ "MAN", "RTE.SCHED.1.MAN", "S421:RouteScheduleManual", "routeScheduleManual", "routeScheduleElementManualCollection", &Waypoint::manualSchedule },
			{ "CAL", "RTE.SCHED.1.CAL", "S421:RouteScheduleCalculated", "routeScheduleCalculated", "routeScheduleElementCalculatedCollection", &Waypoint::calculatedSchedule },
			{ "REC", "RTE.SCHED.1.REC", "S421:RouteScheduleRecommended", "routeScheduleRecommended", "routeScheduleElementRecommendedCollection", &Waypoint::recommendedSchedule },
		};

		const Route& route = routePlan.route;
		const std::vector<ActionPoint>& actionPoints = routePlan.actionPoints;
		const S421RouteMetadata* s421 = routePlan.s421 ? &*routePlan.s421 : nullptr;
		const std::string datasetId = "uuid-" + (isUuid(routePlan.id) ? routePlan.id : NewRouteId());

		Position lower;
		Position upper;
		bool first = true;
		const auto extend = [&](const Position& point)
		{
			if (first)
			{
				lower = point;
				upper = point;
				first = false;
				return;
			}
			lower.lat = std::min(lower.lat, point.lat);
			lower.lon = std::min(lower.lon, point.lon);
			upper.lat = std::max(upper.lat, point.lat);
			upper.lon = std::max(upper.lon, point.lon);
		};
		for (const Waypoint& waypoint : route)
		{
			extend(waypoint.position);
		}
		for (const ActionPoint& actionPoint : actionPoints)
		{
			extend(actionPoint.position);
		}

		bool usedVariants[3] = { false, false, false };
		bool hasSchedule = false;
		for (const Waypoint& waypoint : route)
		{
			for (std::size_t v = 0; v < 3; v++)
			{
				if (waypoint.*kVariants[v].select)
				{
					usedVariants[v] = true;
					hasSchedule = true;
				}
			}
		}
		const bool hasActionPoints = !actionPoints.empty();

		pugi::xml_document document;
		pugi::xml_node dataset = document.append_child("S421:Dataset");
		// As the files of this edition have it: schemaLocation without the xsi: prefix.
		dataset.append_attribute("schemaLocation") = kV1SchemaLocation;
		dataset.append_attribute("xmlns:S421") = kV1NamespaceUri;
		dataset.append_attribute("xmlns:xlink") = "http://www.w3.org/1999/xlink";
		dataset.append_attribute("xmlns:S100") = "http://www.iho.int/s100gml/1.0";
		dataset.append_attribute("xmlns:gml") = "http://www.opengis.net/gml/3.2";
		dataset.append_attribute("xmlns:xsi") = "http://www.w3.org/2001/XMLSchema-instance";
		dataset.append_attribute("gml:id") = datasetId.c_str();
		{
			pugi::xml_node envelope = dataset.append_child("gml:boundedBy").append_child("gml:Envelope");
			addText(envelope, "gml:lowerCorner", v1Pos(lower));
			addText(envelope, "gml:upperCorner", v1Pos(upper));
		}
		const auto member = [&](const char* name) { return dataset.append_child("member").append_child(name); };

		// Route
		{
			pugi::xml_node node = member("S421:Route");
			node.append_attribute("gml:id") = kRteId;
			addText(node, "routeFormatVersion", kV1RouteFormatVersion);
			addText(node, "routeID", routePlan.id);
			addText(node, "routeEditionNo", std::to_string(s421 ? s421->routeEditionNo.value_or(1) : 1));
			v1Reference(node, "routeInfo", kRteInfoId, "routeInfo");
			v1Reference(node, "routeWaypoints", kRteWptsId, "routeWaypoints");
			if (hasSchedule)
			{
				v1Reference(node, "routeSchedules", kRteSchedsId, "routeSchedules");
			}
			if (hasActionPoints)
			{
				v1Reference(node, "routeActionPoints", kRteAptsId, "routeActionPoints");
			}
		}

		// RouteWaypoints
		{
			pugi::xml_node node = member("S421:RouteWaypoints");
			node.append_attribute("gml:id") = kRteWptsId;
			v1Reference(node, "routeWaypointsCollection", kRteId, "routeWaypointsCollection", false);
			for (std::size_t index = 0; index < route.size(); index++)
			{
				v1Reference(node, "routeWaypoint", v1WaypointId(index), "routeWaypoint", false);
			}
		}

		// RouteWaypoint
		for (std::size_t index = 0; index < route.size(); index++)
		{
			const Waypoint& waypoint = route[index];
			const std::string id = v1WaypointId(index);
			pugi::xml_node node = member("S421:RouteWaypoint");
			node.append_attribute("gml:id") = id.c_str();
			v1PointGeometry(node, id, waypoint.position);
			addText(node, "routeWaypointID", std::to_string(waypoint.routeWaypointID.value_or(static_cast<int>(index) + 1)));
			v1AssignDefined(node, "routeWaypointName", waypoint.name);
			v1AssignDefined(node, "routeWaypointExternalReferenceID", waypoint.routeWaypointExternalReferenceID);
			if (waypoint.routeWaypointFixed)
			{
				addText(node, "routeWaypointFixed", *waypoint.routeWaypointFixed ? "true" : "false");
			}
			if (waypoint.routeWaypointTurnRadius)
			{
				addNumber(node, "routeWaypointTurnRadius", *waypoint.routeWaypointTurnRadius);
			}
			else if (waypoint.type == WaypointType::Intermediate)
			{
				addNumber(node, "routeWaypointTurnRadius", waypoint.radius);
			}
			v1Reference(node, "routeWaypointCollection", kRteWptsId, "routeWaypointCollection");
		}

		// RouteWaypointLeg: leg N runs from waypoint N to waypoint N+1, whose speed and limits it has.
		for (std::size_t index = 1; index < route.size(); index++)
		{
			static const S421WaypointLeg kNoLeg;
			const Waypoint& from = route[index - 1];
			const Waypoint& to = route[index];
			const S421WaypointLeg& leg = to.leg ? *to.leg : kNoLeg;
			const std::string id = "RTE.WPT.LEG." + std::to_string(index);
			pugi::xml_node node = member("S421:RouteWaypointLeg");
			node.append_attribute("gml:id") = id.c_str();
			v1CurveGeometry(node, id, from.position, to.position);
			addNumber(node, "routeWaypointLegSOGMax", leg.routeWaypointLegSOGMax.value_or(to.speed));
			if (const double portXtdl = leg.routeWaypointLegPortXTDL.value_or(roundedMeters(to.xtlPort)); portXtdl != 0.0)
			{
				addNumber(node, "routeWaypointLegPortXTDL", portXtdl);
			}
			if (const double starboardXtdl = leg.routeWaypointLegStarboardXTDL.value_or(roundedMeters(to.xtlStarboard)); starboardXtdl != 0.0)
			{
				addNumber(node, "routeWaypointLegStarboardXTDL", starboardXtdl);
			}
			// The geometry type as a code: 1 a rhumb line, 2 a great circle.
			const std::string geometryType = exchange::ToLower(leg.routeWaypointLegGeometryType.value_or(std::string()));
			addText(node, "routeWaypointLegGeometryType", geometryType == "orthodrome" ? "2" : "1");
			if (leg.routeWaypointLegNote && !leg.routeWaypointLegNote->empty())
			{
				addText(node, "routeWaypointLegNote", *leg.routeWaypointLegNote);
			}
			v1Reference(node, "routeWaypointLegCollection", v1WaypointId(index - 1), "routeWaypointLegCollection");
		}

		if (hasActionPoints)
		{
			// RouteActionPoints
			{
				pugi::xml_node node = member("S421:RouteActionPoints");
				node.append_attribute("gml:id") = kRteAptsId;
				v1Reference(node, "routeActionPointsCollection", kRteId, "routeActionPointsCollection");
				for (std::size_t index = 0; index < actionPoints.size(); index++)
				{
					v1Reference(node, "routeActionPoint", v1ActionPointId(index), "routeActionPoint");
				}
			}

			// RouteActionPoint
			for (std::size_t index = 0; index < actionPoints.size(); index++)
			{
				const ActionPoint& actionPoint = actionPoints[index];
				const std::string id = v1ActionPointId(index);
				pugi::xml_node node = member("S421:RouteActionPoint");
				node.append_attribute("gml:id") = id.c_str();
				v1PointGeometry(node, id, actionPoint.position);
				// The id is a number in this edition: the point's own when it is one, else its place in the list.
				const auto ownNumber = actionPoint.actionPointID ? exchange::AsNumericValue(*actionPoint.actionPointID) : std::nullopt;
				addText(node, "routeActionPointID", ownNumber ? FormatNumber(*ownNumber) : std::to_string(index + 1));
				v1AssignDefined(node, "routeActionPointName", actionPoint.name);
				v1AssignDefined(node, "routeActionPointExternalReference", actionPoint.externalReference);
				// Edition 1.0 calls the distance routeActionPointRadius.
				addOptionalNumber(node, "routeActionPointRadius", actionPoint.radius);
				addOptionalNumber(node, "routeActionPointTimeToAct", actionPoint.timeToAct);
				addOptionalText(node, "routeActionPointRequiredAction", actionPoint.requiredAction);
				addText(node, "routeActionPointRequiredActionDescription", actionPoint.requiredActionDescription.value_or(std::string()));
				v1Reference(node, "routeActionPointCollection", kRteAptsId, "routeActionPointCollection");
			}
		}

		const auto imember = [&](const char* name) { return dataset.append_child("imember").append_child(name); };

		// RouteInfo
		{
			static const S421RouteInfo kNoRouteInfo;
			const S421RouteInfo& info = s421 && s421->routeInfo ? *s421->routeInfo : kNoRouteInfo;
			pugi::xml_node node = imember("S421:RouteInfo");
			node.append_attribute("gml:id") = kRteInfoId;
			v1AssignDefined(node, "routeInfoName", info.routeInfoName ? info.routeInfoName : std::optional<std::string>(routePlan.name));
			v1AssignDefined(node, "routeInfoAuthor", info.routeInfoAuthor);
			addText(node, "routeInfoEditionTime", FormatDateTime(info.routeInfoEditionTime.value_or(routePlan.updatedAt)));
			v1AssignDefined(node, "routeInfoDescription", info.routeInfoDescription);
			v1AssignDefined(node, "routeInfoStatus", info.routeInfoStatus);
			addOptionalDate(node, "routeInfoValidityStart", info.routeInfoValidityStart);
			addOptionalDate(node, "routeInfoValidityEnd", info.routeInfoValidityEnd);
			v1AssignDefined(node, "routeInfoDeparturePortID1", info.routeInfoDeparturePortID1);
			v1AssignDefined(node, "routeInfoDeparturePortID2", info.routeInfoDeparturePortID2);
			v1AssignDefined(node, "routeInfoDeparturePortcall", info.routeInfoDeparturePortCall);
			v1AssignDefined(node, "routeInfoArrivalPortID1", info.routeInfoArrivalPortID1);
			v1AssignDefined(node, "routeInfoArrivalPortID2", info.routeInfoArrivalPortID2);
			v1AssignDefined(node, "routeInfoArrivalPortcall", info.routeInfoArrivalPortCall);
			v1AssignDefined(node, "routeInfoVesselType", info.routeInfoVesselType);
			v1AssignDefined(node, "routeInfoVesselName", info.routeInfoVesselName);
			v1AssignDefined(node, "routeInfoVesselMMSI", info.routeInfoVesselMMSI);
			v1AssignDefined(node, "routeInfoVesselCallsign", info.routeInfoVesselCallsign);
			v1AssignDefined(node, "routeInfoVesselIMO", info.routeInfoVesselIMO);
			v1AssignDefined(node, "routeInfoVesselVoyage", info.routeInfoVesselVoyage);
		}

		if (hasSchedule)
		{
			// RouteSchedules
			{
				pugi::xml_node node = imember("S421:RouteSchedules");
				node.append_attribute("gml:id") = kRteSchedsId;
				v1Reference(node, "routeSchedule", kRteSchedId, "routeSchedule");
			}

			// RouteSchedule
			{
				pugi::xml_node node = imember("S421:RouteSchedule");
				node.append_attribute("gml:id") = kRteSchedId;
				addText(node, "routeScheduleID", std::to_string(s421 && s421->routeSchedule ? s421->routeSchedule->routeScheduleID.value_or(1) : 1));
				v1Reference(node, "routeScheduleCollection", kRteSchedsId, "routeScheduleCollection");
				for (std::size_t v = 0; v < 3; v++)
				{
					if (usedVariants[v])
					{
						v1Reference(node, kVariants[v].roleName, kVariants[v].nodeId, kVariants[v].roleName);
					}
				}
			}

			// RouteScheduleManual, RouteScheduleCalculated, RouteScheduleRecommended
			for (std::size_t v = 0; v < 3; v++)
			{
				if (usedVariants[v])
				{
					pugi::xml_node node = imember(kVariants[v].memberName);
					node.append_attribute("gml:id") = kVariants[v].nodeId;
					v1Reference(node, "routeScheduleCollection", kRteSchedId, "routeScheduleCollection");
				}
			}

			// RouteScheduleElement: each refers back to the schedule it is in, and to its waypoint by number.
			int ordinalByVariant[3] = { 0, 0, 0 };
			for (std::size_t index = 0; index < route.size(); index++)
			{
				const Waypoint& waypoint = route[index];
				for (std::size_t v = 0; v < 3; v++)
				{
					const auto& schedule = waypoint.*kVariants[v].select;
					if (!schedule)
					{
						continue;
					}
					ordinalByVariant[v] += 1;
					pugi::xml_node node = imember("S421:RouteScheduleElement");
					node.append_attribute("gml:id") = (std::string("RTE.SCHED.1.") + kVariants[v].idSegment + ".ELEMENT." + std::to_string(ordinalByVariant[v])).c_str();
					addText(node, "routeWaypointId", std::to_string(waypoint.routeWaypointID.value_or(static_cast<int>(index) + 1)));
					addOptionalNumber(node, "routeScheduleElementPlanSOG", schedule->routeScheduleElementPlanSOG);
					addOptionalDate(node, "routeScheduleElementETD", schedule->routeScheduleElementETD);
					addOptionalDate(node, "routeScheduleElementETA", schedule->routeScheduleElementETA);
					v1AssignDefined(node, "routeScheduleElementNote", schedule->routeScheduleElementNote);
					v1Reference(node, kVariants[v].elementCollectionRole, kVariants[v].nodeId, kVariants[v].elementCollectionRole);
				}
			}
		}

		return saveDocument(document, "  ");
	}

	std::string WriteS421(const RoutePlan& plan, S421Version version)
	{
		return version == S421Version::V1 ? WriteS421V1(plan) : WriteS421V2(plan);
	}
}
