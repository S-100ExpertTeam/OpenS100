// Ported from web-ecdis frontend/src/domain/route/S421Converter.ts (convertS421GmlToRoutePlan),
// S421V1Parser.ts and domain/standard/S100Parser.ts.
#include "S421Reader.h"

#include <pugixml.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <set>
#include <utility>

namespace s100::route
{
	namespace
	{
		using exchange::LocalName;
		using exchange::Trim;

		// The extension a start waypoint's remark travels in: a start waypoint has no leg to carry a note.
		constexpr std::string_view kStartWaypointRemarkExtensionManufacturerId = "bluemap";
		constexpr std::string_view kStartWaypointRemarkExtensionName = "startWaypointRemark";

		// Attributes the feature catalogue types as integer; the others that are numbers are real.
		constexpr std::string_view kIntegerAttributes[] = {
			"routeEditionNo", "routeWaypointID",
			"routeWaypointLegStarboardXTDL", "routeWaypointLegPortXTDL", "routeWaypointLegStarboardCL", "routeWaypointLegPortCL",
			"routeScheduleID",
			"routeScheduleElementETDWindowBefore", "routeScheduleElementETDWindowAfter",
			"routeScheduleElementETAWindowBefore", "routeScheduleElementETAWindowAfter",
			"routeActionPointID",
		};

		// Edition 1.0 names for what edition 2.0 calls otherwise.
		constexpr std::pair<std::string_view, std::string_view> kV1AttributeRenames[] = {
			{ "routeWaypointId", "routeWaypointID" },
			{ "routeActionPointRadius", "routeActionPointDistance" },
			{ "routeInfoDeparturePortcall", "routeInfoDeparturePortCall" },
			{ "routeInfoArrivalPortcall", "routeInfoArrivalPortCall" },
		};

		constexpr std::string_view kTopicCategories[] = {
			"farming", "biota", "boundaries", "climatologyMeteorologyAtmosphere", "economy", "elevation", "environment",
			"geoscientificInformation", "health", "imageryBaseMapsEarthCover", "intelligenceMilitary", "inlandWaters", "location",
			"oceans", "planningCadastre", "society", "structure", "transportation", "utilitiesCommunication",
		};

		// A feature or information type of the dataset, with its attributes as the file has them
		// and its associations by role.
		struct ResolvedNode
		{
			std::string id;
			std::string typeCode;
			std::map<std::string, std::string, std::less<>> attributes;
			std::map<std::string, std::vector<S421RouteExtension>, std::less<>> extensions;
			// Role code to the ids referred to, in the order of the file.
			std::map<std::string, std::vector<std::string>, std::less<>> links;
			// The "latitude longitude" of a point geometry.
			std::optional<std::string> pos;
		};

		struct ResolvedDataset
		{
			std::vector<ResolvedNode> nodes;
			std::map<std::string, std::size_t, std::less<>> byId;
			std::map<std::string, std::vector<std::size_t>, std::less<>> byCode;
			// Edition 1.0, where a value is what it looks like; in edition 2.0 it is what the catalogue says.
			bool legacy = false;
			std::optional<S421DatasetIdentification> dataSetIdentificationInformation;
			std::optional<S421BoundingShape> boundedBy;
			// What makes the dataset invalid, and what does not.
			std::vector<std::string> errors;
			std::vector<std::string> warnings;

			[[nodiscard]] const ResolvedNode* ById(std::string_view id) const
			{
				const auto found = byId.find(id);
				return found == byId.end() ? nullptr : &nodes[found->second];
			}

			[[nodiscard]] std::vector<const ResolvedNode*> ByCode(std::string_view code) const
			{
				std::vector<const ResolvedNode*> found;
				if (const auto entry = byCode.find(code); entry != byCode.end())
				{
					for (const std::size_t index : entry->second)
					{
						found.push_back(&nodes[index]);
					}
				}
				return found;
			}

			[[nodiscard]] const ResolvedNode* First(std::string_view code) const
			{
				const auto entry = byCode.find(code);
				return entry == byCode.end() || entry->second.empty() ? nullptr : &nodes[entry->second.front()];
			}
		};

		RouteReadResult failure(std::string error, std::vector<std::string> warnings = {})
		{
			RouteReadResult result;
			result.error = std::move(error);
			result.warnings = std::move(warnings);
			return result;
		}

		std::string joined(const std::vector<std::string>& messages)
		{
			static constexpr std::size_t kMost = 5;
			std::string text;
			for (std::size_t i = 0; i < messages.size() && i < kMost; i++)
			{
				if (i > 0)
				{
					text += "; ";
				}
				text += messages[i];
			}
			if (messages.size() > kMost)
			{
				text += "; and " + std::to_string(messages.size() - kMost) + " more";
			}
			return text;
		}

		bool endsWith(std::string_view text, std::string_view suffix)
		{
			return text.size() >= suffix.size() && text.substr(text.size() - suffix.size()) == suffix;
		}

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

		pugi::xml_attribute attributeNamed(pugi::xml_node node, std::string_view localName)
		{
			for (const pugi::xml_attribute attribute : node.attributes())
			{
				if (!isNamespaceDeclaration(attribute.name()) && LocalName(attribute.name()) == localName)
				{
					return attribute;
				}
			}
			return {};
		}

		bool hasElementChildren(pugi::xml_node node)
		{
			for (const pugi::xml_node child : node.children())
			{
				if (child.type() == pugi::node_element)
				{
					return true;
				}
			}
			return false;
		}

		std::string textOf(pugi::xml_node node)
		{
			return std::string(Trim(node.text().get()));
		}

		std::vector<std::string_view> splitWhitespace(std::string_view text)
		{
			std::vector<std::string_view> parts;
			std::size_t at = 0;
			while (at < text.size())
			{
				while (at < text.size() && Trim(text.substr(at, 1)).empty())
				{
					at++;
				}
				const std::size_t start = at;
				while (at < text.size() && !Trim(text.substr(at, 1)).empty())
				{
					at++;
				}
				if (at > start)
				{
					parts.push_back(text.substr(start, at - start));
				}
			}
			return parts;
		}

		std::string collapseWhitespace(std::string_view value)
		{
			std::string collapsed;
			for (const std::string_view part : splitWhitespace(value))
			{
				if (!collapsed.empty())
				{
					collapsed += ' ';
				}
				collapsed += part;
			}
			return collapsed;
		}

		// Whether a text is digits with an optional sign and fraction: what edition 1.0 takes for a number.
		bool isPlainDecimal(std::string_view text)
		{
			std::size_t at = 0;
			if (at < text.size() && text[at] == '-')
			{
				at++;
			}
			const std::size_t wholeStart = at;
			while (at < text.size() && text[at] >= '0' && text[at] <= '9')
			{
				at++;
			}
			if (at == wholeStart)
			{
				return false;
			}
			if (at < text.size() && text[at] == '.')
			{
				at++;
				const std::size_t fractionStart = at;
				while (at < text.size() && text[at] >= '0' && text[at] <= '9')
				{
					at++;
				}
				if (at == fractionStart)
				{
					return false;
				}
			}
			return at == text.size();
		}

		// The number an id ends in; the largest there is when it ends in none.
		double trailingNumber(std::string_view id)
		{
			id = Trim(id);
			std::size_t start = id.size();
			while (start > 0 && id[start - 1] >= '0' && id[start - 1] <= '9')
			{
				start--;
			}
			const auto number = exchange::AsNumericValue(id.substr(start));
			return number ? *number : std::numeric_limits<double>::infinity();
		}

		// Loads the XML; on failure says where it stops being XML.
		bool loadXml(pugi::xml_document& document, std::string_view xml, std::string_view label, std::string& error)
		{
			const pugi::xml_parse_result parsed = document.load_buffer(xml.data(), xml.size(), pugi::parse_default, pugi::encoding_auto);
			if (parsed)
			{
				return true;
			}
			const std::size_t offset = std::min(xml.size(), static_cast<std::size_t>(std::max<std::ptrdiff_t>(parsed.offset, 0)));
			std::size_t line = 1;
			std::size_t column = 1;
			for (std::size_t i = 0; i < offset; i++)
			{
				if (xml[i] == '\n')
				{
					line++;
					column = 1;
				}
				else
				{
					column++;
				}
			}
			error = "Invalid " + std::string(label) + " XML at " + std::to_string(line) + ":" + std::to_string(column) + ": " + parsed.description();
			return false;
		}

		// A "latitude longitude" pair, as EPSG:4326 orders its axes in GML.
		std::optional<Position> parseGmlCoordinatePair(std::string_view coordinates, std::string_view label, std::string& error)
		{
			const auto parts = splitWhitespace(coordinates);
			const auto first = parts.size() > 0 ? exchange::AsNumericValue(parts[0]) : std::nullopt;
			const auto second = parts.size() > 1 ? exchange::AsNumericValue(parts[1]) : std::nullopt;
			if (!first || !second)
			{
				error = std::string(label) + " does not contain a valid coordinate pair.";
				return std::nullopt;
			}
			if (*first >= -90.0 && *first <= 90.0 && *second >= -180.0 && *second <= 180.0)
			{
				Position position;
				position.lat = *first;
				position.lon = *second;
				return position;
			}
			error = std::string(label) + " does not contain valid latitude/longitude coordinates.";
			return std::nullopt;
		}

		// An edition 2.0 extension block: the manufacturer, a name, a version and lines of content, each an element.
		std::optional<S421RouteExtension> readExtension(pugi::xml_node element)
		{
			const pugi::xml_node manufacturer = childNamed(element, "routeExtensionsManufacturerId");
			if (!manufacturer || textOf(manufacturer).empty())
			{
				return std::nullopt;
			}
			S421RouteExtension extension;
			extension.routeExtensionsManufacturerId = textOf(manufacturer);
			if (const pugi::xml_node name = childNamed(element, "routeExtensionsName"))
			{
				extension.routeExtensionsName = textOf(name);
			}
			if (const pugi::xml_node version = childNamed(element, "routeExtensionsVersion"))
			{
				extension.routeExtensionsVersion = textOf(version);
			}
			for (const pugi::xml_node child : element.children())
			{
				if (child.type() == pugi::node_element && LocalName(child.name()) == "routeExtensionsContent")
				{
					extension.routeExtensionsContent.push_back(textOf(child));
				}
			}
			return extension;
		}

		// An edition 1.0 extension block: the manufacturer, name and version as XML attributes of
		// the element (or as elements in it), the content in <routeExtensionsNote> elements.
		std::optional<S421RouteExtension> normalizeExtension(pugi::xml_node element)
		{
			const auto value = [&](std::string_view name) -> std::optional<std::string>
			{
				if (const pugi::xml_attribute attribute = attributeNamed(element, name))
				{
					return std::string(attribute.value());
				}
				if (const pugi::xml_node child = childNamed(element, name); child && !hasElementChildren(child))
				{
					return textOf(child);
				}
				return std::nullopt;
			};

			const auto manufacturerId = value("routeExtensionsManufacturerId");
			if (!manufacturerId || Trim(*manufacturerId).empty())
			{
				return std::nullopt;
			}
			S421RouteExtension extension;
			extension.routeExtensionsManufacturerId = *manufacturerId;
			extension.routeExtensionsName = value("routeExtensionsName");
			extension.routeExtensionsVersion = value("routeExtensionsVersion");
			for (const pugi::xml_node child : element.children())
			{
				if (child.type() == pugi::node_element && LocalName(child.name()) == "routeExtensionsNote" && !hasElementChildren(child))
				{
					extension.routeExtensionsContent.push_back(textOf(child));
				}
			}
			return extension;
		}

		// The first gml:pos or gml:posList anywhere in a geometry, nearest the top first.
		std::optional<std::string> findFirstPosText(pugi::xml_node node)
		{
			for (const std::string_view key : { std::string_view("pos"), std::string_view("posList") })
			{
				if (const pugi::xml_node found = childNamed(node, key); found && !hasElementChildren(found))
				{
					return textOf(found);
				}
			}
			for (const pugi::xml_node child : node.children())
			{
				if (child.type() == pugi::node_element)
				{
					if (auto found = findFirstPosText(child))
					{
						return found;
					}
				}
			}
			return std::nullopt;
		}

		// An edition 1.0 coordinate pair as "latitude longitude". Some producers write longitude
		// first: when the first value cannot be a latitude and the second can, they are swapped.
		std::string normalizeLatLonText(std::string_view first, std::string_view second)
		{
			const auto a = exchange::AsNumericValue(first);
			const auto b = exchange::AsNumericValue(second);
			const auto withinLatitude = [](double value) { return value >= -90.0 && value <= 90.0; };
			if (a && b && !withinLatitude(*a) && withinLatitude(*b))
			{
				return std::string(second) + " " + std::string(first);
			}
			return std::string(first) + " " + std::string(second);
		}

		// An edition 1.0 geometry as the point the route model keeps: of a curve or a surface (an
		// action point may be either), the first position.
		std::optional<std::string> normalizeGeometry(pugi::xml_node geometry)
		{
			const auto posText = findFirstPosText(geometry);
			if (!posText)
			{
				return std::nullopt;
			}
			const auto parts = splitWhitespace(*posText);
			if (parts.size() < 2 || !exchange::AsNumericValue(parts[0]) || !exchange::AsNumericValue(parts[1]))
			{
				return std::nullopt;
			}
			return normalizeLatLonText(parts[0], parts[1]);
		}

		std::string remapLinkKey(std::string_view parentType, std::string_view childKey)
		{
			if (childKey == "routeScheduleElement")
			{
				if (parentType == "RouteScheduleManual") return "routeScheduleElementManual";
				if (parentType == "RouteScheduleCalculated") return "routeScheduleElementCalculated";
				if (parentType == "RouteScheduleRecommended") return "routeScheduleElementRecommended";
			}
			return std::string(childKey);
		}

		// One feature or information type element as a node: an element with an xlink:href is an
		// association, <geometry> is the geometry, an *Extensions block is an extension, and any
		// other element is an attribute.
		ResolvedNode buildNode(std::string_view typeCode, pugi::xml_node feature, bool legacy)
		{
			ResolvedNode node;
			node.id = attributeNamed(feature, "id").value();
			node.typeCode = std::string(typeCode);

			for (const pugi::xml_node child : feature.children())
			{
				if (child.type() != pugi::node_element)
				{
					continue;
				}
				const std::string_view key = LocalName(child.name());

				if (const pugi::xml_attribute href = attributeNamed(child, "href"); href && href.value()[0] != '\0')
				{
					std::string_view target = href.value();
					if (target.front() == '#')
					{
						target.remove_prefix(1);
					}
					node.links[legacy ? remapLinkKey(typeCode, key) : std::string(key)].emplace_back(target);
					continue;
				}

				if (key == "geometry")
				{
					if (legacy)
					{
						if (auto pos = normalizeGeometry(child))
						{
							node.pos = std::move(pos);
						}
					}
					else if (const pugi::xml_node pos = childNamed(childNamed(childNamed(child, "pointProperty"), "Point"), "pos"); pos && !textOf(pos).empty())
					{
						node.pos = textOf(pos);
					}
					continue;
				}

				const bool isBlock = hasElementChildren(child) || (legacy && child.first_attribute());
				if (endsWith(key, "Extensions") && isBlock)
				{
					if (auto extension = legacy ? normalizeExtension(child) : readExtension(child))
					{
						node.extensions[std::string(key)].push_back(std::move(*extension));
					}
					continue;
				}
				if (hasElementChildren(child))
				{
					continue;
				}

				std::string name(key);
				std::string value = textOf(child);
				if (legacy)
				{
					for (const auto& [from, to] : kV1AttributeRenames)
					{
						if (name == from)
						{
							name = std::string(to);
							break;
						}
					}
					// Edition 1.0 has the leg geometry type as a code: 1 a rhumb line, 2 a great circle.
					if (name == "routeWaypointLegGeometryType")
					{
						if (value == "1")
						{
							value = "loxodrome";
						}
						else if (value == "2")
						{
							value = "orthodrome";
						}
					}
				}
				node.attributes[std::move(name)] = std::move(value);
			}

			// An edition 1.0 format version does not stay with the plan: written again, it is
			// written as what the writer writes.
			if (legacy && typeCode == "Route")
			{
				node.attributes.erase("routeFormatVersion");
			}
			return node;
		}

		void indexNodes(ResolvedDataset& dataset, bool reportDuplicates)
		{
			for (std::size_t i = 0; i < dataset.nodes.size(); i++)
			{
				const ResolvedNode& node = dataset.nodes[i];
				if (reportDuplicates && dataset.byId.contains(node.id))
				{
					dataset.errors.push_back("Duplicate node ID: " + node.id);
				}
				dataset.byId[node.id] = i;
				dataset.byCode[node.typeCode].push_back(i);
			}
		}

		void readBoundedBy(pugi::xml_node element, ResolvedDataset& dataset)
		{
			S421BoundingShape shape;
			if (const pugi::xml_attribute nilReason = attributeNamed(element, "nilReason"))
			{
				shape.nilReason = std::string(nilReason.value());
			}
			if (const pugi::xml_node envelope = childNamed(element, "Envelope"))
			{
				const pugi::xml_node lowerCorner = childNamed(envelope, "lowerCorner");
				const pugi::xml_node upperCorner = childNamed(envelope, "upperCorner");
				if (!lowerCorner || !upperCorner)
				{
					dataset.errors.push_back("Invalid boundedBy value: gml:lowerCorner and gml:upperCorner are required");
					return;
				}
				std::string problem;
				const auto lower = parseGmlCoordinatePair(textOf(lowerCorner), "gml:lowerCorner", problem);
				const auto upper = parseGmlCoordinatePair(textOf(upperCorner), "gml:upperCorner", problem);
				if (lower && upper)
				{
					S421Envelope read;
					read.lowerCorner = *lower;
					read.upperCorner = *upper;
					shape.envelope = read;
				}
				else
				{
					// Left out: the writer works the envelope out from the route.
					dataset.warnings.push_back("boundedBy is not kept: " + problem);
				}
			}
			dataset.boundedBy = std::move(shape);
		}

		void readDatasetIdentificationInformation(pugi::xml_node element, ResolvedDataset& dataset)
		{
			S421DatasetIdentification info;
			bool complete = true;
			const auto field = [&](std::string_view name, std::string& target, bool required)
			{
				const pugi::xml_node node = childNamed(element, name);
				if (!node)
				{
					if (required)
					{
						dataset.errors.push_back("Invalid DatasetIdentificationInformation value: " + std::string(name) + " is required");
						complete = false;
					}
					return;
				}
				target = textOf(node);
			};

			field("encodingSpecification", info.encodingSpecification, true);
			field("encodingSpecificationEdition", info.encodingSpecificationEdition, true);
			field("productIdentifier", info.productIdentifier, true);
			field("productEdition", info.productEdition, true);
			field("applicationProfile", info.applicationProfile, true);
			field("datasetFileIdentifier", info.datasetFileIdentifier, true);
			field("datasetTitle", info.datasetTitle, true);
			field("datasetReferenceDate", info.datasetReferenceDate, true);
			field("datasetLanguage", info.datasetLanguage, false);
			field("datasetTopicCategory", info.datasetTopicCategory, true);
			field("datasetPurpose", info.datasetPurpose, true);
			if (const pugi::xml_node abstractNode = childNamed(element, "datasetAbstract"))
			{
				info.datasetAbstract = textOf(abstractNode);
			}

			std::string updateNumber;
			field("updateNumber", updateNumber, true);
			const auto number = exchange::AsLeadingNumber(updateNumber);
			if (!number || *number < 0.0 || *number > static_cast<double>(std::numeric_limits<int>::max()))
			{
				if (childNamed(element, "updateNumber"))
				{
					dataset.errors.push_back("Invalid DatasetIdentificationInformation value: updateNumber must be a non-negative integer");
				}
				complete = false;
			}
			else
			{
				info.updateNumber = static_cast<int>(*number);
			}
			if (!complete)
			{
				return;
			}

			// Values the schema fixes; a file that has others is still read.
			if (info.encodingSpecification != "S-100 Part 10b")
			{
				dataset.warnings.push_back("DatasetIdentificationInformation: encodingSpecification is \"" + info.encodingSpecification + "\", not \"S-100 Part 10b\"");
			}
			if (info.encodingSpecificationEdition != "1.0")
			{
				dataset.warnings.push_back("DatasetIdentificationInformation: encodingSpecificationEdition is \"" + info.encodingSpecificationEdition + "\", not \"1.0\"");
			}
			if (std::find(std::begin(kTopicCategories), std::end(kTopicCategories), info.datasetTopicCategory) == std::end(kTopicCategories))
			{
				dataset.warnings.push_back("DatasetIdentificationInformation: datasetTopicCategory \"" + info.datasetTopicCategory + "\" is not an MD_TopicCategoryCode");
			}
			if (info.datasetPurpose != "base" && info.datasetPurpose != "update")
			{
				dataset.warnings.push_back("DatasetIdentificationInformation: datasetPurpose is \"" + info.datasetPurpose + "\", neither \"base\" nor \"update\"");
			}
			if (info.datasetLanguage.size() != 3)
			{
				dataset.warnings.push_back("DatasetIdentificationInformation: datasetLanguage \"" + info.datasetLanguage + "\" is not an ISO 639-2 code");
			}
			dataset.dataSetIdentificationInformation = std::move(info);
		}

		// An edition 2.0 GML dataset as nodes. Under <Dataset>, gml:boundedBy and
		// S100:DatasetIdentificationInformation are the header; every other element (S-100 does not
		// name it: <members>, <imembers>) holds features and information types.
		bool parseGmlToDataset(std::string_view gmlDatasetFile, ResolvedDataset& dataset, std::string& error)
		{
			pugi::xml_document document;
			if (!loadXml(document, gmlDatasetFile, "GML dataset", error))
			{
				return false;
			}
			const pugi::xml_node root = document.document_element();
			if (LocalName(root.name()) != "Dataset")
			{
				error = "Missing Dataset element in GML file";
				return false;
			}

			for (const pugi::xml_node section : root.children())
			{
				if (section.type() != pugi::node_element)
				{
					continue;
				}
				const std::string_view code = LocalName(section.name());
				if (code == "boundedBy")
				{
					readBoundedBy(section, dataset);
					continue;
				}
				if (code == "DatasetIdentificationInformation")
				{
					readDatasetIdentificationInformation(section, dataset);
					continue;
				}
				if (code == "Point" || code == "MultiPoint" || code == "curves" || code == "Surface" || code == "Polygon")
				{
					// Geometry kept apart from the features: a route has none.
					continue;
				}
				for (const pugi::xml_node feature : section.children())
				{
					if (feature.type() != pugi::node_element)
					{
						continue;
					}
					const std::string_view typeCode = LocalName(feature.name());
					if (attributeNamed(feature, "id").value()[0] == '\0')
					{
						error = "Missing @id for node with code " + std::string(typeCode);
						return false;
					}
					dataset.nodes.push_back(buildNode(typeCode, feature, false));
				}
			}

			indexNodes(dataset, true);
			if (!dataset.dataSetIdentificationInformation && dataset.errors.empty())
			{
				dataset.errors.push_back("Missing DatasetIdentificationInformation element");
			}
			return true;
		}

		// Some edition 1.0 files have a RouteScheduleElement refer back to the schedule it is in and
		// nothing the other way. The forward reference is added, so that the schedules find their waypoints.
		void backfillScheduleLinks(ResolvedDataset& dataset)
		{
			static constexpr std::pair<std::string_view, std::string_view> kBackToForward[] = {
				{ "routeScheduleElementManualCollection", "routeScheduleElementManual" },
				{ "routeScheduleElementCalculatedCollection", "routeScheduleElementCalculated" },
				{ "routeScheduleElementRecommendedCollection", "routeScheduleElementRecommended" },
				{ "routeScheduleManualCollection", "routeScheduleElementManual" },
			};

			const auto elements = dataset.byCode.find(std::string_view("RouteScheduleElement"));
			if (elements == dataset.byCode.end())
			{
				return;
			}
			for (const std::size_t elementIndex : elements->second)
			{
				// Copied: adding a link to the element itself would move what is being read.
				const std::string elementId = dataset.nodes[elementIndex].id;
				const auto links = dataset.nodes[elementIndex].links;
				for (const auto& [backKey, forwardKey] : kBackToForward)
				{
					const auto back = links.find(backKey);
					if (back == links.end())
					{
						continue;
					}
					for (const std::string& targetId : back->second)
					{
						const auto target = dataset.byId.find(targetId);
						if (target == dataset.byId.end())
						{
							continue;
						}
						auto& forwardLinks = dataset.nodes[target->second].links[std::string(forwardKey)];
						if (std::find(forwardLinks.begin(), forwardLinks.end(), elementId) == forwardLinks.end())
						{
							forwardLinks.push_back(elementId);
						}
					}
				}
			}
		}

		// Edition 1.0 waypoints often do not refer to the leg that reaches them, or refer to the
		// wrong one. The legs are taken in the order of the number their gml:id ends in and given
		// to the waypoints from the second on: leg N runs from waypoint N to waypoint N+1.
		void synthesizeWaypointLegLinks(ResolvedDataset& dataset)
		{
			const auto waypoints = dataset.byCode.find(std::string_view("RouteWaypoint"));
			const auto legs = dataset.byCode.find(std::string_view("RouteWaypointLeg"));
			if (waypoints == dataset.byCode.end() || legs == dataset.byCode.end())
			{
				return;
			}
			std::vector<std::size_t> orderedLegs = legs->second;
			std::stable_sort(orderedLegs.begin(), orderedLegs.end(), [&](std::size_t a, std::size_t b)
			{
				return trailingNumber(dataset.nodes[a].id) < trailingNumber(dataset.nodes[b].id);
			});
			for (std::size_t index = 1; index < waypoints->second.size() && index - 1 < orderedLegs.size(); index++)
			{
				ResolvedNode& waypoint = dataset.nodes[waypoints->second[index]];
				if (!waypoint.links.contains("routeWaypointLeg"))
				{
					waypoint.links["routeWaypointLeg"] = { dataset.nodes[orderedLegs[index - 1]].id };
				}
			}
		}

		// The nodes of one type in the order of a numeric attribute; when a node lacks it, in the
		// order of the number their ids end in.
		void sortByNumericAttribute(ResolvedDataset& dataset, std::string_view typeCode, std::string_view attribute)
		{
			const auto entry = dataset.byCode.find(typeCode);
			if (entry == dataset.byCode.end())
			{
				return;
			}
			const auto numberOf = [&](std::size_t index) -> std::optional<double>
			{
				const auto& attributes = dataset.nodes[index].attributes;
				const auto found = attributes.find(attribute);
				if (found == attributes.end() || !isPlainDecimal(found->second))
				{
					return std::nullopt;
				}
				return exchange::AsNumericValue(found->second);
			};
			const bool allNumbered = std::all_of(entry->second.begin(), entry->second.end(), [&](std::size_t index) { return numberOf(index).has_value(); });
			std::stable_sort(entry->second.begin(), entry->second.end(), [&](std::size_t a, std::size_t b)
			{
				if (allNumbered)
				{
					return *numberOf(a) < *numberOf(b);
				}
				return trailingNumber(dataset.nodes[a].id) < trailingNumber(dataset.nodes[b].id);
			});
		}

		// An edition 1.0 dataset as the nodes an edition 2.0 dataset gives, so that one conversion
		// serves both.
		bool parseS421V1GmlToDataset(std::string_view gmlDatasetFile, ResolvedDataset& dataset, std::string& error)
		{
			pugi::xml_document document;
			if (!loadXml(document, gmlDatasetFile, "GML dataset", error))
			{
				return false;
			}
			const pugi::xml_node root = document.document_element();
			if (LocalName(root.name()) != "Dataset")
			{
				error = "Missing Dataset element in S-421 v1 GML file.";
				return false;
			}

			dataset.legacy = true;
			for (const pugi::xml_node wrapper : root.children())
			{
				if (wrapper.type() != pugi::node_element || LocalName(wrapper.name()) == "boundedBy")
				{
					continue;
				}
				// <member>, <imember> or <members>: each holds one feature, or several.
				for (const pugi::xml_node feature : wrapper.children())
				{
					if (feature.type() == pugi::node_element && attributeNamed(feature, "id").value()[0] != '\0')
					{
						dataset.nodes.push_back(buildNode(LocalName(feature.name()), feature, true));
					}
				}
			}

			indexNodes(dataset, false);
			sortByNumericAttribute(dataset, "RouteWaypoint", "routeWaypointID");
			sortByNumericAttribute(dataset, "RouteActionPoint", "routeActionPointID");
			synthesizeWaypointLegLinks(dataset);
			backfillScheduleLinks(dataset);

			if (!dataset.First("Route"))
			{
				error = "Missing Route feature in S-421 v1 GML file.";
				return false;
			}
			return true;
		}

		// The attributes of one node as values of the type S-421 gives them. Of a node there is
		// not, every attribute is missing.
		class AttributeReader
		{
		public:
			AttributeReader(ResolvedDataset& dataset, const ResolvedNode* node) : dataset_(dataset), node_(node) {}

			[[nodiscard]] std::optional<std::string> String(std::string_view name) const
			{
				if (!node_)
				{
					return std::nullopt;
				}
				const auto found = node_->attributes.find(name);
				return found == node_->attributes.end() ? std::nullopt : std::optional<std::string>(found->second);
			}

			// A name or a code of an enumeration, with the white space in it made single spaces.
			[[nodiscard]] std::optional<std::string> Enum(std::string_view name) const
			{
				const auto text = String(name);
				if (!text)
				{
					return std::nullopt;
				}
				std::string normalized = collapseWhitespace(*text);
				return normalized.empty() ? std::nullopt : std::optional<std::string>(std::move(normalized));
			}

			[[nodiscard]] std::optional<double> Number(std::string_view name) const
			{
				const auto text = String(name);
				if (!text || text->empty())
				{
					return std::nullopt;
				}
				if (dataset_.legacy)
				{
					return isPlainDecimal(*text) ? exchange::AsNumericValue(*text) : std::nullopt;
				}
				const bool integer = std::find(std::begin(kIntegerAttributes), std::end(kIntegerAttributes), name) != std::end(kIntegerAttributes);
				const auto value = exchange::AsLeadingNumber(*text);
				if (!value)
				{
					dataset_.errors.push_back(std::string("Invalid ") + (integer ? "Integer" : "Real") + " value for attribute " + std::string(name) + ": " + *text + " (" + Path() + ")");
					return std::nullopt;
				}
				return integer ? std::trunc(*value) : *value;
			}

			[[nodiscard]] std::optional<int> Integer(std::string_view name) const
			{
				const auto value = Number(name);
				if (!value || std::abs(*value) > static_cast<double>(std::numeric_limits<int>::max()))
				{
					return std::nullopt;
				}
				return static_cast<int>(*value);
			}

			[[nodiscard]] std::optional<bool> Boolean(std::string_view name) const
			{
				const auto text = String(name);
				if (!text)
				{
					return std::nullopt;
				}
				if (dataset_.legacy)
				{
					return *text == "1" || exchange::ToLower(*text) == "true";
				}
				if (text->empty())
				{
					return std::nullopt;
				}
				if (*text != "true" && *text != "false")
				{
					dataset_.errors.push_back("Invalid Boolean value for attribute " + std::string(name) + ": " + *text + " (" + Path() + ")");
					return std::nullopt;
				}
				return *text == "true";
			}

			// A time without a zone is UTC.
			[[nodiscard]] std::optional<TimePoint> Date(std::string_view name) const
			{
				const auto text = String(name);
				return text ? exchange::AsDateValue(*text) : std::nullopt;
			}

			[[nodiscard]] std::vector<S421RouteExtension> Extensions(std::string_view name) const
			{
				if (!node_)
				{
					return {};
				}
				const auto found = node_->extensions.find(name);
				return found == node_->extensions.end() ? std::vector<S421RouteExtension>{} : found->second;
			}

		private:
			[[nodiscard]] std::string Path() const
			{
				return "Dataset/" + node_->typeCode + "[@id=\"" + node_->id + "\"]";
			}

			ResolvedDataset& dataset_;
			const ResolvedNode* node_;
		};

		const ResolvedNode* getLinkedNode(const ResolvedNode* node, std::string_view roleCode, const ResolvedDataset& dataset)
		{
			if (!node)
			{
				return nullptr;
			}
			const auto links = node->links.find(roleCode);
			return links == node->links.end() || links->second.empty() ? nullptr : dataset.ById(links->second.front());
		}

		std::set<std::string> getLinkedNodeIds(const ResolvedNode* node, std::string_view roleCode, const ResolvedDataset& dataset)
		{
			std::set<std::string> ids;
			if (node)
			{
				if (const auto links = node->links.find(roleCode); links != node->links.end())
				{
					for (const std::string& id : links->second)
					{
						if (dataset.ById(id))
						{
							ids.insert(id);
						}
					}
				}
			}
			return ids;
		}

		std::optional<Position> geometryToPosition(const ResolvedNode& node, std::string_view featureLabel, std::string& error)
		{
			if (!node.pos)
			{
				error = std::string(featureLabel) + " " + node.id + " does not have valid point geometry.";
				return std::nullopt;
			}
			return parseGmlCoordinatePair(*node.pos, std::string(featureLabel) + " " + node.id, error);
		}

		bool isStartWaypointRemarkExtension(const S421RouteExtension& extension)
		{
			return extension.routeExtensionsManufacturerId == kStartWaypointRemarkExtensionManufacturerId
				&& extension.routeExtensionsName == kStartWaypointRemarkExtensionName;
		}

		// The extensions of a waypoint without the one that carries a start waypoint's remark, and that remark.
		std::optional<std::string> splitCanonicalWaypointExtensions(std::vector<S421RouteExtension>& extensions)
		{
			std::optional<std::string> startWaypointRemark;
			const auto remarkExtension = std::find_if(extensions.begin(), extensions.end(), isStartWaypointRemarkExtension);
			if (remarkExtension != extensions.end())
			{
				for (const std::string& content : remarkExtension->routeExtensionsContent)
				{
					if (!Trim(content).empty())
					{
						startWaypointRemark = content;
						break;
					}
				}
			}
			std::erase_if(extensions, isStartWaypointRemarkExtension);
			return startWaypointRemark;
		}

		S421ScheduleElement readScheduleElement(ResolvedDataset& dataset, const ResolvedNode& node)
		{
			const AttributeReader attributes(dataset, &node);
			S421ScheduleElement element;
			element.id = node.id;
			element.routeWaypointID = attributes.Integer("routeWaypointID");
			element.routeScheduleElementPlanSOG = attributes.Number("routeScheduleElementPlanSOG");
			element.routeScheduleElementETD = attributes.Date("routeScheduleElementETD");
			element.routeScheduleElementETA = attributes.Date("routeScheduleElementETA");
			element.routeScheduleElementETDWindowBefore = attributes.Number("routeScheduleElementETDWindowBefore");
			element.routeScheduleElementETDWindowAfter = attributes.Number("routeScheduleElementETDWindowAfter");
			element.routeScheduleElementETAWindowBefore = attributes.Number("routeScheduleElementETAWindowBefore");
			element.routeScheduleElementETAWindowAfter = attributes.Number("routeScheduleElementETAWindowAfter");
			element.routeScheduleElementNote = attributes.String("routeScheduleElementNote");
			element.routeScheduleElementExtensions = attributes.Extensions("routeScheduleElementExtensions");
			return element;
		}

		S421WaypointLeg readWaypointLeg(ResolvedDataset& dataset, const ResolvedNode& node)
		{
			const AttributeReader attributes(dataset, &node);
			S421WaypointLeg leg;
			leg.id = node.id;
			leg.routeWaypointLegAirDraftMax = attributes.Number("routeWaypointLegAirDraftMax");
			leg.routeWaypointLegBeamMax = attributes.Number("routeWaypointLegBeamMax");
			leg.routeWaypointLegDraft = attributes.Number("routeWaypointLegDraft");
			leg.routeWaypointLegDraftAft = attributes.Number("routeWaypointLegDraftAft");
			leg.routeWaypointLegDraftForward = attributes.Number("routeWaypointLegDraftForward");
			leg.routeWaypointLegDraftMax = attributes.Number("routeWaypointLegDraftMax");
			leg.routeWaypointLegDynamicUKC = attributes.Number("routeWaypointLegDynamicUKC");
			leg.routeWaypointLegGeometryType = attributes.Enum("routeWaypointLegGeometryType");
			leg.routeWaypointLegIssue = attributes.String("routeWaypointLegIssue");
			leg.routeWaypointLegLengthMax = attributes.Number("routeWaypointLegLengthMax");
			leg.routeWaypointLegNote = attributes.String("routeWaypointLegNote");
			leg.routeWaypointLegPortCL = attributes.Number("routeWaypointLegPortCL");
			leg.routeWaypointLegPortXTDL = attributes.Number("routeWaypointLegPortXTDL");
			leg.routeWaypointLegSafetyContour = attributes.Number("routeWaypointLegSafetyContour");
			leg.routeWaypointLegSafetyDepth = attributes.Number("routeWaypointLegSafetyDepth");
			leg.routeWaypointLegSafetyMargin = attributes.Number("routeWaypointLegSafetyMargin");
			leg.routeWaypointLegSOGMax = attributes.Number("routeWaypointLegSOGMax");
			leg.routeWaypointLegSOGMin = attributes.Number("routeWaypointLegSOGMin");
			leg.routeWaypointLegStarboardCL = attributes.Number("routeWaypointLegStarboardCL");
			leg.routeWaypointLegStarboardXTDL = attributes.Number("routeWaypointLegStarboardXTDL");
			leg.routeWaypointLegStaticUKC = attributes.Number("routeWaypointLegStaticUKC");
			leg.routeWaypointLegSTWMax = attributes.Number("routeWaypointLegSTWMax");
			leg.routeWaypointLegSTWMin = attributes.Number("routeWaypointLegSTWMin");
			leg.routeWaypointLegExtensions = attributes.Extensions("routeWaypointLegExtensions");
			return leg;
		}

		std::optional<S421RouteInfo> readRouteInfo(ResolvedDataset& dataset, const ResolvedNode* node)
		{
			if (!node)
			{
				return std::nullopt;
			}
			const AttributeReader attributes(dataset, node);
			S421RouteInfo info;
			info.id = node->id;
			info.routeInfoName = attributes.String("routeInfoName");
			info.routeInfoAuthor = attributes.String("routeInfoAuthor");
			info.routeInfoEditionTime = attributes.Date("routeInfoEditionTime");
			info.routeInfoDescription = attributes.String("routeInfoDescription");
			info.routeInfoStatus = attributes.Enum("routeInfoStatus");
			info.routeInfoMasterApproval = attributes.Boolean("routeInfoMasterApproval");
			info.routeInfoValidityStart = attributes.Date("routeInfoValidityStart");
			info.routeInfoValidityEnd = attributes.Date("routeInfoValidityEnd");
			info.routeInfoDeparturePortID1 = attributes.String("routeInfoDeparturePortID1");
			info.routeInfoDeparturePortID2 = attributes.String("routeInfoDeparturePortID2");
			info.routeInfoDeparturePortCall = attributes.String("routeInfoDeparturePortCall");
			info.routeInfoArrivalPortID1 = attributes.String("routeInfoArrivalPortID1");
			info.routeInfoArrivalPortID2 = attributes.String("routeInfoArrivalPortID2");
			info.routeInfoArrivalPortCall = attributes.String("routeInfoArrivalPortCall");
			info.routeInfoReferencePrevRoute = attributes.String("routeInfoReferencePrevRoute");
			info.routeInfoReferenceNextRoute = attributes.String("routeInfoReferenceNextRoute");
			info.routeInfoVesselType = attributes.Enum("routeInfoVesselType");
			info.routeInfoVesselName = attributes.String("routeInfoVesselName");
			info.routeInfoVesselMMSI = attributes.String("routeInfoVesselMMSI");
			info.routeInfoVesselCallsign = attributes.String("routeInfoVesselCallsign");
			info.routeInfoVesselIMO = attributes.String("routeInfoVesselIMO");
			info.routeInfoVesselVoyage = attributes.String("routeInfoVesselVoyage");
			info.routeInfoVesselHeight = attributes.Number("routeInfoVesselHeight");
			info.routeInfoVesselLength = attributes.Number("routeInfoVesselLength");
			info.routeInfoVesselBeam = attributes.Number("routeInfoVesselBeam");
			info.routeInfoDraftMax = attributes.Number("routeInfoDraftMax");
			info.routeInfoAirDraftMax = attributes.Number("routeInfoAirDraftMax");
			info.routeInfoBeamMax = attributes.Number("routeInfoBeamMax");
			info.routeInfoLengthMax = attributes.Number("routeInfoLengthMax");
			info.routeInfoExtensions = attributes.Extensions("routeInfoExtensions");
			return info;
		}

		std::optional<ActionPoint> readActionPoint(ResolvedDataset& dataset, const ResolvedNode& node, std::string& error)
		{
			const AttributeReader attributes(dataset, &node);
			const auto position = geometryToPosition(node, "Action point", error);
			if (!position)
			{
				return std::nullopt;
			}
			ActionPoint point;
			point.id = node.id;
			// A number in the catalogue; kept as the text of that number, or as the text the file has.
			if (const auto number = attributes.Number("routeActionPointID"))
			{
				point.actionPointID = exchange::FormatNumber(*number);
			}
			else if (dataset.legacy)
			{
				point.actionPointID = attributes.String("routeActionPointID");
			}
			point.name = attributes.String("routeActionPointName");
			point.externalReference = attributes.String("routeActionPointExternalReference");
			point.position = *position;
			point.requiredAction = attributes.Enum("routeActionPointRequiredAction");
			point.requiredActionDescription = attributes.String("routeActionPointRequiredActionDescription");
			point.radius = attributes.Number("routeActionPointDistance");
			point.timeToAct = attributes.Number("routeActionPointTimeToAct");
			point.extensions = attributes.Extensions("routeActionPointExtensions");
			return point;
		}

		// The route plan of a resolved dataset of either edition.
		RouteReadResult convertS421GmlToRoutePlan(ResolvedDataset& dataset)
		{
			const ResolvedNode* routeNode = dataset.First("Route");
			if (!routeNode)
			{
				return failure("Missing Route node in S-421 dataset.", dataset.warnings);
			}

			const auto linkedOrFirst = [&](const ResolvedNode* from, std::string_view roleCode, std::string_view typeCode)
			{
				const ResolvedNode* linked = getLinkedNode(from, roleCode, dataset);
				return linked ? linked : dataset.First(typeCode);
			};
			const ResolvedNode* routeInfoNode = linkedOrFirst(routeNode, "routeInfo", "RouteInfo");
			const ResolvedNode* routeWaypointsNode = linkedOrFirst(routeNode, "routeWaypoints", "RouteWaypoints");
			const ResolvedNode* routeSchedulesNode = linkedOrFirst(routeNode, "routeSchedules", "RouteSchedules");
			const ResolvedNode* routeScheduleNode = linkedOrFirst(routeSchedulesNode, "routeSchedule", "RouteSchedule");
			const ResolvedNode* routeScheduleManualNode = linkedOrFirst(routeScheduleNode, "routeScheduleManual", "RouteScheduleManual");
			const ResolvedNode* routeScheduleCalculatedNode = linkedOrFirst(routeScheduleNode, "routeScheduleCalculated", "RouteScheduleCalculated");
			const ResolvedNode* routeScheduleRecommendedNode = linkedOrFirst(routeScheduleNode, "routeScheduleRecommended", "RouteScheduleRecommended");
			const ResolvedNode* routeActionPointsNode = linkedOrFirst(routeNode, "routeActionPoints", "RouteActionPoints");

			const auto manualElementIds = getLinkedNodeIds(routeScheduleManualNode, "routeScheduleElementManual", dataset);
			const auto calculatedElementIds = getLinkedNodeIds(routeScheduleCalculatedNode, "routeScheduleElementCalculated", dataset);
			const auto recommendedElementIds = getLinkedNodeIds(routeScheduleRecommendedNode, "routeScheduleElementRecommended", dataset);

			std::map<int, S421ScheduleElement> manualScheduleByWaypointId;
			std::map<int, S421ScheduleElement> calculatedScheduleByWaypointId;
			std::map<int, S421ScheduleElement> recommendedScheduleByWaypointId;

			for (const ResolvedNode* scheduleElementNode : dataset.ByCode("RouteScheduleElement"))
			{
				const S421ScheduleElement scheduleElement = readScheduleElement(dataset, *scheduleElementNode);
				if (!scheduleElement.routeWaypointID)
				{
					continue;
				}
				if (manualElementIds.contains(scheduleElementNode->id))
				{
					manualScheduleByWaypointId[*scheduleElement.routeWaypointID] = scheduleElement;
				}
				if (calculatedElementIds.contains(scheduleElementNode->id))
				{
					calculatedScheduleByWaypointId[*scheduleElement.routeWaypointID] = scheduleElement;
				}
				if (recommendedElementIds.contains(scheduleElementNode->id))
				{
					recommendedScheduleByWaypointId[*scheduleElement.routeWaypointID] = scheduleElement;
				}
			}
			const auto scheduleOf = [](const std::map<int, S421ScheduleElement>& schedules, int waypointId) -> std::optional<S421ScheduleElement>
			{
				const auto found = schedules.find(waypointId);
				return found == schedules.end() ? std::nullopt : std::optional<S421ScheduleElement>(found->second);
			};

			const RouteDefaults defaults;
			const auto waypointNodes = dataset.ByCode("RouteWaypoint");
			Route waypoints;
			for (std::size_t index = 0; index < waypointNodes.size(); index++)
			{
				// Nothing in the attributes says where in the route a waypoint comes, so they are
				// taken in the order the file has them.
				const ResolvedNode& waypointNode = *waypointNodes[index];
				const AttributeReader attributes(dataset, &waypointNode);
				std::string error;
				const auto position = geometryToPosition(waypointNode, "Waypoint", error);
				if (!position)
				{
					return failure(std::move(error), dataset.warnings);
				}
				const int waypointId = attributes.Integer("routeWaypointID").value_or(static_cast<int>(index) + 1);
				const ResolvedNode* legNode = getLinkedNode(&waypointNode, "routeWaypointLeg", dataset);
				std::optional<S421WaypointLeg> leg;
				if (legNode)
				{
					leg = readWaypointLeg(dataset, *legNode);
				}
				std::vector<S421RouteExtension> canonicalExtensions = attributes.Extensions("routeWaypointExtensions");
				const auto startWaypointRemark = splitCanonicalWaypointExtensions(canonicalExtensions);

				if (index == 0 && legNode)
				{
					return failure("Invalid S-421 route: first RouteWaypoint " + waypointNode.id + " must not reference RouteWaypointLeg " + legNode->id + ".", dataset.warnings);
				}

				const double speed = leg && leg->routeWaypointLegSOGMax ? *leg->routeWaypointLegSOGMax : defaults.speed;
				const double xtlPort = exchange::MetersToNm(leg ? leg->routeWaypointLegPortXTDL.value_or(0.0) : 0.0);
				const double xtlStarboard = exchange::MetersToNm(leg ? leg->routeWaypointLegStarboardXTDL.value_or(0.0) : 0.0);
				const auto turnRadius = attributes.Number("routeWaypointTurnRadius");

				Waypoint waypoint;
				if (index == 0)
				{
					waypoint = NewStartWaypoint(*position, waypointNode.id);
				}
				else if (index != waypointNodes.size() - 1)
				{
					waypoint = NewIntermediateWaypoint(*position, speed, xtlPort, xtlStarboard, turnRadius.value_or(0.0), waypointNode.id);
				}
				else
				{
					waypoint = NewEndWaypoint(*position, speed, xtlPort, xtlStarboard, waypointNode.id);
				}
				waypoint.name = attributes.String("routeWaypointName");
				waypoint.remark = leg && leg->routeWaypointLegNote ? leg->routeWaypointLegNote : startWaypointRemark;
				waypoint.routeWaypointID = waypointId;
				waypoint.routeWaypointExternalReferenceID = attributes.String("routeWaypointExternalReferenceID");
				waypoint.routeWaypointFixed = attributes.Boolean("routeWaypointFixed");
				waypoint.routeWaypointTurnRadius = turnRadius;
				waypoint.routeWaypointExtensions = std::move(canonicalExtensions);
				waypoint.leg = std::move(leg);
				waypoint.manualSchedule = scheduleOf(manualScheduleByWaypointId, waypointId);
				waypoint.calculatedSchedule = scheduleOf(calculatedScheduleByWaypointId, waypointId);
				waypoint.recommendedSchedule = scheduleOf(recommendedScheduleByWaypointId, waypointId);

				if (const auto issues = ValidateWaypoint(waypoint, { std::string("route"), index }); !issues.empty())
				{
					return failure("Invalid S-421 route: " + RouteIssueText(issues), dataset.warnings);
				}
				waypoints.push_back(std::move(waypoint));
			}

			const auto routeInfo = readRouteInfo(dataset, routeInfoNode);
			std::vector<ActionPoint> actionPoints;
			for (const ResolvedNode* actionPointNode : dataset.ByCode("RouteActionPoint"))
			{
				std::string error;
				auto actionPoint = readActionPoint(dataset, *actionPointNode, error);
				if (!actionPoint)
				{
					return failure(std::move(error), dataset.warnings);
				}
				actionPoints.push_back(std::move(*actionPoint));
			}

			const AttributeReader routeAttributes(dataset, routeNode);
			S421RouteMetadata routeMetadata;
			if (dataset.dataSetIdentificationInformation)
			{
				routeMetadata.datasetId = dataset.dataSetIdentificationInformation->datasetFileIdentifier;
			}
			routeMetadata.dataSetIdentificationInformation = dataset.dataSetIdentificationInformation;
			routeMetadata.boundedBy = dataset.boundedBy;
			routeMetadata.routeFormatVersion = routeAttributes.String("routeFormatVersion");
			routeMetadata.routeEditionNo = routeAttributes.Integer("routeEditionNo");
			routeMetadata.routeExtensions = routeAttributes.Extensions("routeExtensions");
			routeMetadata.routeWaypointsExtensions = AttributeReader(dataset, routeWaypointsNode).Extensions("routeWaypointsExtensions");
			routeMetadata.routeInfo = routeInfo;
			if (routeScheduleNode || routeSchedulesNode || routeScheduleManualNode || routeScheduleCalculatedNode || routeScheduleRecommendedNode)
			{
				const AttributeReader scheduleAttributes(dataset, routeScheduleNode);
				S421RouteSchedule routeSchedule;
				routeSchedule.routeSchedulesExtensions = AttributeReader(dataset, routeSchedulesNode).Extensions("routeSchedulesExtensions");
				routeSchedule.routeScheduleID = scheduleAttributes.Integer("routeScheduleID");
				routeSchedule.routeScheduleName = scheduleAttributes.String("routeScheduleName");
				routeSchedule.routeScheduleExtensions = scheduleAttributes.Extensions("routeScheduleExtensions");
				routeSchedule.routeScheduleManualExtensions = AttributeReader(dataset, routeScheduleManualNode).Extensions("routeScheduleManualExtensions");
				routeSchedule.routeScheduleCalculatedExtensions = AttributeReader(dataset, routeScheduleCalculatedNode).Extensions("routeScheduleCalculatedExtensions");
				routeSchedule.routeScheduleRecommendedExtensions = AttributeReader(dataset, routeScheduleRecommendedNode).Extensions("routeScheduleRecommendedExtensions");
				routeMetadata.routeSchedule = std::move(routeSchedule);
			}
			routeMetadata.routeActionPointsExtensions = AttributeReader(dataset, routeActionPointsNode).Extensions("routeActionPointsExtensions");

			// An attribute that is not a value of its type makes an edition 2.0 dataset invalid.
			if (!dataset.errors.empty())
			{
				return failure("Invalid S-421 GML file: " + joined(dataset.errors), dataset.warnings);
			}

			const TimePoint routeEditionTime = routeInfo && routeInfo->routeInfoEditionTime ? *routeInfo->routeInfoEditionTime : exchange::Now();
			const std::string routeId = routeAttributes.String("routeID").value_or(routeNode->id);

			RoutePlan plan;
			plan.id = routeId;
			plan.name = routeInfo && routeInfo->routeInfoName ? *routeInfo->routeInfoName : routeId;
			plan.createdAt = routeEditionTime;
			plan.updatedAt = routeEditionTime;
			plan.route = std::move(waypoints);
			plan.actionPoints = std::move(actionPoints);
			plan.s421 = std::move(routeMetadata);

			RouteReadResult result;
			result.plan = std::move(plan);
			result.warnings = dataset.warnings;
			return result;
		}
	}

	RouteReadResult ReadS421V2(std::string_view xml)
	{
		ResolvedDataset dataset;
		std::string error;
		if (!parseGmlToDataset(xml, dataset, error))
		{
			return failure(std::move(error), dataset.warnings);
		}
		if (!dataset.errors.empty())
		{
			return failure("Invalid S-421 GML file: " + joined(dataset.errors), dataset.warnings);
		}
		return convertS421GmlToRoutePlan(dataset);
	}

	RouteReadResult ReadS421V1(std::string_view xml)
	{
		ResolvedDataset dataset;
		std::string error;
		if (!parseS421V1GmlToDataset(xml, dataset, error))
		{
			return failure(std::move(error), dataset.warnings);
		}
		return convertS421GmlToRoutePlan(dataset);
	}

	RouteReadResult ReadS421(std::string_view xml)
	{
		const auto detected = DetectRouteExchangeFormat(xml);
		if (!detected)
		{
			return failure(detected.error);
		}
		if (detected.format->format != RouteFileFormat::S421)
		{
			return failure("Expected S-421 route file.");
		}
		return detected.format->version == "1" ? ReadS421V1(xml) : ReadS421V2(xml);
	}

	RouteReadResult ReadS421File(const std::filesystem::path& path)
	{
		std::string error;
		const auto text = exchange::ReadTextFile(path, error);
		if (!text)
		{
			return failure(std::move(error));
		}
		return ReadS421(*text);
	}
}
