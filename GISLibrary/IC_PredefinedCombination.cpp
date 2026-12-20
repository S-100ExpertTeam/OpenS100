#include "stdafx.h"
#include "IC_PredefinedCombination.h"
#include "IC_Xml.h"

namespace S100 {
    void IC_PredefinedCombination::GetContents(pugi::xml_node& node)
    {
        Identifier = IC_Identifier(node);
        for (pugi::xml_node instruction = node.first_child(); instruction; instruction = instruction.next_sibling())
        {
            const pugi::char_t* instructionName = IC_ElementName(instruction.name());

            if (!strcmp(instructionName, "identifier"))
            {
                Identifier = instruction.child_value();
            }
            else if (!strcmp(instructionName, "name"))
            {
                Name = instruction.child_value();
            }
            else if (!strcmp(instructionName, "description"))
            {
                Description = instruction.child_value();
            }
            else if (!strcmp(instructionName, "useConditions"))
            {
                UseConditions = instruction.child_value();
            }
            else if (!strcmp(instructionName, "interoperabilityLevel"))
            {
                InteroperabilityLevel = std::make_shared<int>(atoi(instruction.child_value()));
            }
            else if (!strcmp(instructionName, "includedProduct"))
            {
                IncludedProduct.push_back(instruction.child_value());
            }
            else if (!strcmp(instructionName, "displayPlaneRef"))
            {
                IC_ReadItems(instruction, "IC_DisplayPlane", DisplayPlaneRef);
            }
            else if (!strcmp(instructionName, "derivedFeatures"))
            {
                IC_ReadItems(instruction, "IC_FeatureDerivation", DerivedFeatures);
            }
            else if (!strcmp(instructionName, "suppressedFeatureLayers"))
            {
                IC_ReadItems(instruction, "IC_SuppressedFeatureLayer", SuppressedFeatureLayers);
            }
            else
            {
                std::wstring content = pugi::as_wide(instructionName);
                content.append(L"is another data");
            }
        }
    }

    void IC_PredefinedCombination::SaveXmlNode(pugi::xml_node& /*node*/)
    {

    }
}
