#pragma once

#include "dataProduct.h"
#include "../FeatureCatalog/SpatialPrimitiveType.h"
#include "XML_Collection.h"

namespace S100 {

    class IC_Feature : public xmlParseable
    {
    public:
        std::string Identifier;
        std::string FeatureCode;
        dataProduct Product;
        std::vector<SpatialPrimitiveType> GeometryType;
        std::vector<std::string> AttributeCombination;
        int DrawingPriority = 0;
        int ViewingGroup = 0;
        std::string Value;

        void GetContents(pugi::xml_node& node) override;
        void SaveXmlNode(pugi::xml_node& node) override;
    };
}
