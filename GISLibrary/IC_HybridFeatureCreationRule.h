#pragma once

#include <string>
#include <memory>
#include <pugixml.hpp>

namespace S100
{
    class IC_HybridFeatureCreationRule
    {
    public:
        // Which of the rule classes the catalogue wrote it as.
        enum class Kind { simple, thematic, complete };
        Kind RuleKind = Kind::simple;

        std::shared_ptr<int> InteroperabilityLevel;
        std::string RuleIdentifier;

        void GetContents(pugi::xml_node& node);
    };
}
