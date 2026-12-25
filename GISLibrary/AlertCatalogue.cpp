#include "stdafx.h"
#include "AlertCatalogue.h"

#include <pugixml.hpp>

#include <array>
#include <cstdlib>
#include <cstring>
#include <string_view>

namespace s100::alert
{
	namespace
	{
		constexpr std::array<const char*, 4> kPriorityNames{ "Alarm", "Warning", "Caution", "Indication" };

		std::string_view LocalName(const pugi::xml_node& node)
		{
			const std::string_view name = node.name();
			const auto colon = name.find(':');
			return colon == std::string_view::npos ? name : name.substr(colon + 1);
		}

		std::vector<pugi::xml_node> Children(const pugi::xml_node& parent, std::string_view localName)
		{
			std::vector<pugi::xml_node> out;
			for (const pugi::xml_node& node : parent.children())
			{
				if (node.type() == pugi::node_element && LocalName(node) == localName)
				{
					out.push_back(node);
				}
			}
			return out;
		}

		pugi::xml_node Child(const pugi::xml_node& parent, std::string_view localName)
		{
			if (parent)
			{
				for (const pugi::xml_node& node : parent.children())
				{
					if (node.type() == pugi::node_element && LocalName(node) == localName)
					{
						return node;
					}
				}
			}
			return {};
		}

		std::string Trimmed(std::string_view text)
		{
			constexpr std::string_view space = " \t\r\n";
			const auto first = text.find_first_not_of(space);
			if (first == std::string_view::npos)
			{
				return {};
			}
			const auto last = text.find_last_not_of(space);
			return std::string(text.substr(first, last - first + 1));
		}

		std::optional<std::string> Text(const pugi::xml_node& parent, std::string_view localName)
		{
			const pugi::xml_node node = Child(parent, localName);
			if (!node)
			{
				return std::nullopt;
			}
			std::string text = Trimmed(node.child_value());
			if (text.empty())
			{
				return std::nullopt;
			}
			return text;
		}

		std::optional<std::string> Attribute(const pugi::xml_node& node, const char* name)
		{
			const pugi::xml_attribute attribute = node.attribute(name);
			if (!attribute)
			{
				return std::nullopt;
			}
			return std::string(attribute.value());
		}

		std::optional<AlertInfo> ParseInfo(const pugi::xml_node& element)
		{
			if (!element)
			{
				return std::nullopt;
			}
			// Either one fixed <priority>, or <priorities label=".."> offering several with one marked default.
			const pugi::xml_node offered = Child(element, "priorities");
			AlertInfo info;
			std::optional<AlertPriority> marked;
			for (const pugi::xml_node& entry : Children(offered ? offered : element, "priority"))
			{
				const auto priority = AlertPriorityOf(Trimmed(entry.child_value()));
				if (!priority)
				{
					continue;
				}
				info.priorities.push_back(*priority);
				if (!marked && std::strcmp(entry.attribute("default").value(), "true") == 0)
				{
					marked = priority;
				}
			}
			if (info.priorities.empty())
			{
				return std::nullopt;
			}
			info.message = Attribute(element, "msg");
			info.highlight = Attribute(element, "highlight");
			info.defaultPriority = marked.value_or(info.priorities.front());
			if (offered)
			{
				info.label = Attribute(offered, "label");
			}
			return info;
		}
	}

	const char* AlertPriorityName(AlertPriority priority)
	{
		return kPriorityNames[static_cast<std::size_t>(priority)];
	}

	std::optional<AlertPriority> AlertPriorityOf(const std::string& name)
	{
		for (std::size_t i = 0; i < kPriorityNames.size(); i++)
		{
			if (name == kPriorityNames[i])
			{
				return static_cast<AlertPriority>(i);
			}
		}
		return std::nullopt;
	}

	AlertCatalogue ParseAlertCatalogue(const pugi::xml_document& document)
	{
		AlertCatalogue catalogue;
		const pugi::xml_node root = document.document_element();
		catalogue.version = root.attribute("version").value();

		const auto group = [&](const char* name) {
			const pugi::xml_node node = Child(root, name);
			return node ? node : root;
		};

		for (const pugi::xml_node& element : Children(group("messages"), "message"))
		{
			const auto id = Attribute(element, "id");
			if (!id || id->empty())
			{
				continue;
			}
			const pugi::xml_node about = Child(element, "description");
			AlertMessage message;
			message.id = *id;
			message.text = Text(element, "text").value_or(*id);
			message.name = Text(about, "name");
			message.description = Text(about, "description");
			catalogue.messages[*id] = std::move(message);
		}

		for (const pugi::xml_node& element : Children(group("highlights"), "highlight"))
		{
			const auto id = Attribute(element, "id");
			if (!id || id->empty())
			{
				continue;
			}
			AlertHighlight highlight;
			highlight.id = *id;
			highlight.style = Attribute(element, "style").value_or(kCautionHighlight);
			highlight.optional = std::strcmp(element.attribute("optional").value(), "true") == 0;
			highlight.offMessage = Attribute(element, "msg");
			highlight.name = Text(Child(element, "description"), "name");
			for (const pugi::xml_node& viewingGroup : Children(element, "viewingGroup"))
			{
				const char* ref = viewingGroup.attribute("ref").value();
				char* end = nullptr;
				const long value = std::strtol(ref, &end, 10);
				if (end != ref && *end == '\0')
				{
					highlight.viewingGroups.push_back(static_cast<int>(value));
				}
			}
			catalogue.highlights[*id] = std::move(highlight);
		}

		for (const pugi::xml_node& element : Children(group("alerts"), "alert"))
		{
			const auto id = Attribute(element, "id");
			if (!id || id->empty())
			{
				continue;
			}
			const pugi::xml_node about = Child(element, "description");
			AlertItem item;
			item.id = *id;
			item.name = Text(about, "name");
			item.description = Text(about, "description");
			item.routeMonitor = ParseInfo(Child(element, "routeMonitor"));
			item.routePlan = ParseInfo(Child(element, "routePlan"));
			catalogue.alerts[*id] = std::move(item);
		}
		return catalogue;
	}

	std::optional<AlertCatalogue> ReadAlertCatalogue(const std::filesystem::path& file)
	{
		pugi::xml_document document;
		if (!document.load_file(file.c_str()))
		{
			return std::nullopt;
		}
		return ParseAlertCatalogue(document);
	}

	std::optional<AlertCatalogue> ReadAlertCatalogueOfPortrayal(const std::filesystem::path& portrayalFolder)
	{
		pugi::xml_document document;
		if (!document.load_file((portrayalFolder / "portrayal_catalogue.xml").c_str()))
		{
			return std::nullopt;
		}
		const auto fileName = Text(Child(document.document_element(), "alertCatalog"), "fileName");
		if (!fileName)
		{
			return std::nullopt;
		}
		return ReadAlertCatalogue(portrayalFolder / std::filesystem::path(std::u8string(fileName->begin(), fileName->end())));
	}
}
