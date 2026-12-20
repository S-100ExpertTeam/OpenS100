#include "stdafx.h"
#include "IC_HybridFC.h"
#include "IC_Xml.h"

namespace S100
{
    void IC_HybridFC::GetContents(pugi::xml_node& node)
    {
        // With no class element inside, the name is the text of the node.
        *this = std::string(node.child_value());
        for (pugi::xml_node instruction = node.first_child(); instruction; instruction = instruction.next_sibling())
        {
            const pugi::char_t* instructionName = IC_ElementName(instruction.name());

            if (!strcmp(instructionName, "IC_HybridFC"))
            {
                *this = std::string(instruction.child_value());
            }
        }
    }
}
