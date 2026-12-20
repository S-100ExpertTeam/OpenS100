#pragma once
// Reading the elements of an interoperability catalogue file (S-100 Part 16, S-98).
//
// The editions of the schema do not write the same names: the classes are IC_DisplayPlane in
// one and S100_IC_DisplayPlane in another, the catalogue header is name in one and cat:name
// with a gco:CharacterString inside in another, an identifier is an element in one and an id
// attribute in another. What is here reads them all as one.
#include <cstring>
#include <string>
#include <type_traits>

#include <pugixml.hpp>

namespace S100
{
    // The name of an element with no namespace prefix and no "S100_" in front.
    inline const char* IC_ElementName(const char* name)
    {
        if (const char* colon = std::strrchr(name, ':'))
        {
            name = colon + 1;
        }
        if (!std::strncmp(name, "S100_", 5))
        {
            name += 5;
        }
        return name;
    }

    inline bool IC_Is(const pugi::xml_node& node, const char* name)
    {
        return !std::strcmp(IC_ElementName(node.name()), name);
    }

    // The text of an element: its own, or that of the gco element inside it.
    inline std::string IC_Text(const pugi::xml_node& node)
    {
        for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling())
        {
            if (child.type() == pugi::node_element && !std::strncmp(child.name(), "gco:", 4))
            {
                return child.child_value();
            }
        }
        return node.child_value();
    }

    // The identifier of an item: its identifier element, or its id attribute.
    inline std::string IC_Identifier(const pugi::xml_node& node)
    {
        if (pugi::xml_node identifier = node.child("identifier"))
        {
            return identifier.child_value();
        }
        return node.attribute("id").as_string();
    }

    // Reads the children of the node that are of the named class into the collection.
    template <typename Collection>
    void IC_ReadItems(pugi::xml_node& node, const char* name, Collection& items)
    {
        using Item = std::remove_cvref_t<decltype(items[0])>;
        for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling())
        {
            if (IC_Is(child, name))
            {
                Item item;
                item.GetContents(child);
                items.push_back(item);
            }
        }
    }
}
