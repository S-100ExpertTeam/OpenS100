#include "stdafx.h"
#include "IC_InteroperabilityCatalogue.h"
#include "IC_Xml.h"

#include <exception>

namespace S100
{
    bool IC_InteroperabilityCatalogue::Open(std::string filePath)
    {
        pugi::xml_document doc;
        if (!doc.load_file(filePath.c_str()))
        {
            return false;
        }
        return Read(doc);
    }

    bool IC_InteroperabilityCatalogue::Open(const std::wstring& filePath)
    {
        pugi::xml_document doc;
        if (!doc.load_file(filePath.c_str()))
        {
            return false;
        }
        return Read(doc);
    }

    bool IC_InteroperabilityCatalogue::Read(pugi::xml_document& doc)
    {
        pugi::xml_node root = doc.document_element();
        if (!root || !IC_Is(root, "IC_InteroperabilityCatalogue"))
        {
            return false;
        }
        GetContents(root);
        return true;
    }

    void IC_InteroperabilityCatalogue::GetContents(pugi::xml_node& node)
    {
        for (pugi::xml_node instruction = node.first_child(); instruction; instruction = instruction.next_sibling())
        {
            if (instruction.type() != pugi::node_element)
            {
                continue;
            }

            if (IC_Is(instruction, "name"))
            {
                Name = IC_Text(instruction);
            }
            else if (IC_Is(instruction, "scope"))
            {
                Scope = std::make_shared<std::string>(IC_Text(instruction));
            }
            else if (IC_Is(instruction, "fieldOfApplication"))
            {
                FieldOfApplication.push_back(IC_Text(instruction));
            }
            else if (IC_Is(instruction, "versionNumber"))
            {
                VersionNumber = IC_Text(instruction);
            }
            else if (IC_Is(instruction, "versionDate"))
            {
                // A date that is not one leaves the catalogue with no date, and readable.
                try
                {
                    VersionDate = S100_Date(IC_Text(instruction));
                }
                catch (const std::exception&)
                {
                }
            }
            else if (IC_Is(instruction, "language"))
            {
                Language = std::make_shared<std::string>(IC_Text(instruction));
            }
            else if (IC_Is(instruction, "locale"))
            {
                auto loc = std::make_shared<PT_Locale>();
                loc->GetContents(instruction);
                Locale.push_back(loc);
            }
            else if (IC_Is(instruction, "characterEncoding"))
            {
                CharacterSet = std::make_shared<MD_CharacterSetCode>(MD_CharacterSetCodeFromString(instruction.child_value()));
            }
            else if (IC_Is(instruction, "description"))
            {
                Description = instruction.child_value();
            }
            else if (IC_Is(instruction, "comment"))
            {
                Comment = std::make_shared<std::string>(instruction.child_value());
            }
            else if (IC_Is(instruction, "interoperabilityLevel"))
            {
                InteroperabilityLevel = std::make_shared<int>(atoi(instruction.child_value()));
            }
            else if (IC_Is(instruction, "requirementType"))
            {
                RequirementType = stringTorequirementType(instruction.child_value());
            }
            else if (IC_Is(instruction, "requirementDescription"))
            {
                RequirementDescription = instruction.child_value();
            }
            else if (IC_Is(instruction, "productCovered"))
            {
                ProductCovered.push_back(instruction.child_value());
            }
            else if (IC_Is(instruction, "displayPlanes"))
            {
                IC_ReadItems(instruction, "IC_DisplayPlane", DisplayPlanes);
            }
            else if (IC_Is(instruction, "predefinedProductCombinations"))
            {
                IC_ReadItems(instruction, "IC_PredefinedCombination", PredefinedProductCombinations);
            }
            else if (IC_Is(instruction, "hybridizationRules"))
            {
                for (pugi::xml_node inst = instruction.first_child(); inst; inst = inst.next_sibling())
                {
                    IC_HybridFeatureCreationRule rule;
                    if (IC_Is(inst, "IC_SimpleRule"))
                    {
                        rule.RuleKind = IC_HybridFeatureCreationRule::Kind::simple;
                    }
                    else if (IC_Is(inst, "IC_ThematicRule"))
                    {
                        rule.RuleKind = IC_HybridFeatureCreationRule::Kind::thematic;
                    }
                    else if (IC_Is(inst, "IC_CompleteRule"))
                    {
                        rule.RuleKind = IC_HybridFeatureCreationRule::Kind::complete;
                    }
                    else
                    {
                        continue;
                    }
                    rule.GetContents(inst);
                    HybridizationRules.push_back(rule);
                }
            }
            else if (IC_Is(instruction, "hybridFC"))
            {
                IC_HybridFC fc;
                fc.GetContents(instruction);
                HybridFC.push_back(fc);
            }
            else if (IC_Is(instruction, "hybridPC"))
            {
                IC_HybridPC pc;
                pc.GetContents(instruction);
                HybridPC.push_back(pc);
            }
        }
    }
}
