// What the Lua portrayal host is told about a GML dataset and about a feature catalogue with
// inheritance.
//
// Lua rules (S-100 Part 9a) ran on S-101 cells only, whose catalogue has no super-types and whose
// geometry is ISO 8211 records. A Lua catalogue for a GML product (S-121, S-122, S-123 Edition
// 2.0.0) needs two more things from the host:
//
//  - the primitive of a feature whose geometry the dataset owns (feature.PrimitiveType in Lua);
//  - the bindings a type inherits from its super-types (feature.<attribute> in Lua looks the
//    attribute up in the type information and raises an error when it is not bound). The
//    catalogue model resolves them when it is read; the super-type of a feature type was not
//    read at all, and attributes were inherited over one level only.
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "TestPaths.h"
#include "FeatureCatalogue.h"
#include "GF_FeatureType.h"
#include "S10XGML.h"
#include "host_data.h"

namespace
{
	// Base (abstract): label, category.  Mid (abstract, of Base): note.
	// PointThing (of Base) binds category again, mandatory and with one permitted value.
	// LineThing (of Mid).  AreaThing (of Base).
	const char* const kCatalogue = R"xml(<?xml version="1.0" encoding="utf-8"?>
<S100FC:S100_FC_FeatureCatalogue xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance" xmlns:S100FC="http://www.iho.int/S100FC/5.2" xmlns:S100Base="http://www.iho.int/S100Base/5.0" xmlns:S100CD="http://www.iho.int/S100CD/5.0" xmlns:S100CI="http://www.iho.int/S100CI/5.0">
	<S100FC:name>Inheritance test</S100FC:name>
	<S100FC:scope>Test</S100FC:scope>
	<S100FC:versionNumber>1.0.0</S100FC:versionNumber>
	<S100FC:versionDate>2026-11-20</S100FC:versionDate>
	<S100FC:productId>S-999</S100FC:productId>
	<S100FC:producer>
		<S100CI:role>custodian</S100CI:role>
	</S100FC:producer>
	<S100FC:S100_FC_SimpleAttributes>
		<S100FC:S100_FC_SimpleAttribute>
			<S100FC:name>Label</S100FC:name>
			<S100FC:definition>A label.</S100FC:definition>
			<S100FC:code>label</S100FC:code>
			<S100FC:valueType>text</S100FC:valueType>
		</S100FC:S100_FC_SimpleAttribute>
		<S100FC:S100_FC_SimpleAttribute>
			<S100FC:name>Note</S100FC:name>
			<S100FC:definition>A note.</S100FC:definition>
			<S100FC:code>note</S100FC:code>
			<S100FC:valueType>text</S100FC:valueType>
		</S100FC:S100_FC_SimpleAttribute>
		<S100FC:S100_FC_SimpleAttribute>
			<S100FC:name>Category</S100FC:name>
			<S100FC:definition>A category.</S100FC:definition>
			<S100FC:code>category</S100FC:code>
			<S100FC:valueType>enumeration</S100FC:valueType>
			<S100FC:listedValues>
				<S100FC:listedValue>
					<S100FC:label>One</S100FC:label>
					<S100FC:definition>One.</S100FC:definition>
					<S100FC:code>1</S100FC:code>
				</S100FC:listedValue>
				<S100FC:listedValue>
					<S100FC:label>Two</S100FC:label>
					<S100FC:definition>Two.</S100FC:definition>
					<S100FC:code>2</S100FC:code>
				</S100FC:listedValue>
			</S100FC:listedValues>
		</S100FC:S100_FC_SimpleAttribute>
	</S100FC:S100_FC_SimpleAttributes>
	<S100FC:S100_FC_FeatureTypes>
		<S100FC:S100_FC_FeatureType isAbstract="true">
			<S100FC:name>Base</S100FC:name>
			<S100FC:definition>Root.</S100FC:definition>
			<S100FC:code>Base</S100FC:code>
			<S100FC:attributeBinding sequential="false">
				<S100FC:multiplicity>
					<S100Base:lower>0</S100Base:lower>
					<S100Base:upper xsi:nil="false" infinite="false">1</S100Base:upper>
				</S100FC:multiplicity>
				<S100FC:attribute ref="label"/>
			</S100FC:attributeBinding>
			<S100FC:attributeBinding sequential="false">
				<S100FC:multiplicity>
					<S100Base:lower>0</S100Base:lower>
					<S100Base:upper xsi:nil="false" infinite="false">1</S100Base:upper>
				</S100FC:multiplicity>
				<S100FC:attribute ref="category"/>
			</S100FC:attributeBinding>
			<S100FC:featureUseType>geographic</S100FC:featureUseType>
			<S100FC:permittedPrimitives>point</S100FC:permittedPrimitives>
			<S100FC:permittedPrimitives>curve</S100FC:permittedPrimitives>
			<S100FC:permittedPrimitives>surface</S100FC:permittedPrimitives>
		</S100FC:S100_FC_FeatureType>
		<S100FC:S100_FC_FeatureType isAbstract="true">
			<S100FC:name>Mid</S100FC:name>
			<S100FC:definition>Between.</S100FC:definition>
			<S100FC:code>Mid</S100FC:code>
			<S100FC:attributeBinding sequential="false">
				<S100FC:multiplicity>
					<S100Base:lower>0</S100Base:lower>
					<S100Base:upper xsi:nil="false" infinite="false">1</S100Base:upper>
				</S100FC:multiplicity>
				<S100FC:attribute ref="note"/>
			</S100FC:attributeBinding>
			<S100FC:superType>Base</S100FC:superType>
			<S100FC:featureUseType>geographic</S100FC:featureUseType>
			<S100FC:permittedPrimitives>curve</S100FC:permittedPrimitives>
		</S100FC:S100_FC_FeatureType>
		<S100FC:S100_FC_FeatureType isAbstract="false">
			<S100FC:name>Point Thing</S100FC:name>
			<S100FC:definition>A point.</S100FC:definition>
			<S100FC:code>PointThing</S100FC:code>
			<S100FC:attributeBinding sequential="false">
				<S100FC:multiplicity>
					<S100Base:lower>1</S100Base:lower>
					<S100Base:upper xsi:nil="false" infinite="false">1</S100Base:upper>
				</S100FC:multiplicity>
				<S100FC:permittedValues>
					<S100FC:value>1</S100FC:value>
				</S100FC:permittedValues>
				<S100FC:attribute ref="category"/>
			</S100FC:attributeBinding>
			<S100FC:superType>Base</S100FC:superType>
			<S100FC:featureUseType>geographic</S100FC:featureUseType>
			<S100FC:permittedPrimitives>point</S100FC:permittedPrimitives>
		</S100FC:S100_FC_FeatureType>
		<S100FC:S100_FC_FeatureType isAbstract="false">
			<S100FC:name>Line Thing</S100FC:name>
			<S100FC:definition>A line.</S100FC:definition>
			<S100FC:code>LineThing</S100FC:code>
			<S100FC:superType>Mid</S100FC:superType>
			<S100FC:featureUseType>geographic</S100FC:featureUseType>
			<S100FC:permittedPrimitives>curve</S100FC:permittedPrimitives>
		</S100FC:S100_FC_FeatureType>
		<S100FC:S100_FC_FeatureType isAbstract="false">
			<S100FC:name>Area Thing</S100FC:name>
			<S100FC:definition>An area.</S100FC:definition>
			<S100FC:code>AreaThing</S100FC:code>
			<S100FC:superType>Base</S100FC:superType>
			<S100FC:featureUseType>geographic</S100FC:featureUseType>
			<S100FC:permittedPrimitives>surface</S100FC:permittedPrimitives>
		</S100FC:S100_FC_FeatureType>
	</S100FC:S100_FC_FeatureTypes>
</S100FC:S100_FC_FeatureCatalogue>
)xml";

	// One feature of each kind, each with its geometry inline.
	const char* const kDataset = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Dataset xmlns="http://www.iho.int/S999/1.0" xmlns:S100="http://www.iho.int/s100gml/5.0" xmlns:gml="http://www.opengis.net/gml/3.2" xmlns:xlink="http://www.w3.org/1999/xlink" gml:id="DS1">
	<gml:boundedBy>
		<gml:Envelope srsName="http://www.opengis.net/def/crs/EPSG/0/4326" srsDimension="2">
			<gml:lowerCorner>-10.50 160.00</gml:lowerCorner>
			<gml:upperCorner>-10.00 160.50</gml:upperCorner>
		</gml:Envelope>
	</gml:boundedBy>
	<members>
		<PointThing gml:id="P1">
			<label>a point</label>
			<category code="1">One</category>
			<geometry>
				<S100:pointProperty>
					<S100:Point gml:id="G1" srsName="http://www.opengis.net/def/crs/EPSG/0/4326">
						<gml:pos>-10.5000 160.0000</gml:pos>
					</S100:Point>
				</S100:pointProperty>
			</geometry>
		</PointThing>
		<LineThing gml:id="L1">
			<label>a line</label>
			<geometry>
				<S100:curveProperty>
					<S100:Curve gml:id="G2" srsName="http://www.opengis.net/def/crs/EPSG/0/4326">
						<gml:segments>
							<gml:LineStringSegment>
								<gml:posList>-10.5000 160.0000 -10.5000 160.5000</gml:posList>
							</gml:LineStringSegment>
						</gml:segments>
					</S100:Curve>
				</S100:curveProperty>
			</geometry>
		</LineThing>
		<AreaThing gml:id="A1">
			<label>an area</label>
			<geometry>
				<S100:surfaceProperty>
					<S100:Surface gml:id="G3" srsName="http://www.opengis.net/def/crs/EPSG/0/4326">
						<gml:patches>
							<gml:PolygonPatch>
								<gml:exterior>
									<gml:LinearRing>
										<gml:posList>-10.5000 160.0000 -10.5000 160.5000 -10.3000 160.5000 -10.3000 160.0000 -10.5000 160.0000</gml:posList>
									</gml:LinearRing>
								</gml:exterior>
							</gml:PolygonPatch>
						</gml:patches>
					</S100:Surface>
				</S100:surfaceProperty>
			</geometry>
		</AreaThing>
	</members>
</Dataset>
)xml";

	// The catalogue reader takes a file.
	bool ReadCatalogue(FeatureCatalogue& fc)
	{
		const auto path = testpaths::tempDir() / "lua_host_gml_fc.xml";
		std::ofstream(path, std::ios::binary | std::ios::trunc) << kCatalogue;
		return fc.Read(path.string());
	}

	// The attributes bound to a feature type, in the order of the catalogue model. This is the
	// type information HostGetFeatureTypeInfo hands to the Lua rules.
	std::vector<std::string> BoundAttributes(FeatureCatalogue& fc, const char* code)
	{
		auto* type = fc.GetFeatureType(std::string(code));
		if (!type)
		{
			ADD_FAILURE() << "no feature type " << code;
			return {};
		}
		std::vector<std::string> codes;
		for (auto* binding : type->GetAttributeBindingPointer())
		{
			codes.push_back(binding->GetAttributeCode());
		}
		return codes;
	}
}

TEST(LuaHostGml, TheSuperTypeOfAFeatureTypeIsRead)
{
	FeatureCatalogue fc;
	ASSERT_TRUE(ReadCatalogue(fc));

	ASSERT_NE(fc.GetFeatureType(std::string("LineThing")), nullptr);
	EXPECT_EQ(fc.GetFeatureType(std::string("LineThing"))->GetSuperType(), "Mid");
	EXPECT_EQ(fc.GetFeatureType(std::string("Mid"))->GetSuperType(), "Base");
	EXPECT_EQ(fc.GetFeatureType(std::string("Base"))->GetSuperType(), "");
}

TEST(LuaHostGml, ASubTypeHasTheBindingsOfItsSuperTypes)
{
	FeatureCatalogue fc;
	ASSERT_TRUE(ReadCatalogue(fc));

	// Its own bindings, then those of its super-type, then those of the super-type above.
	EXPECT_EQ(BoundAttributes(fc, "AreaThing"), (std::vector<std::string>{ "label", "category" }));
	EXPECT_EQ(BoundAttributes(fc, "Mid"), (std::vector<std::string>{ "note", "label", "category" }));
	// Two levels up, whichever of LineThing and Mid the catalogue resolves first.
	EXPECT_EQ(BoundAttributes(fc, "LineThing"), (std::vector<std::string>{ "note", "label", "category" }));
	EXPECT_EQ(BoundAttributes(fc, "Base"), (std::vector<std::string>{ "label", "category" }));
}

TEST(LuaHostGml, ABindingDeclaredAgainReplacesTheInheritedOne)
{
	FeatureCatalogue fc;
	ASSERT_TRUE(ReadCatalogue(fc));

	auto* type = fc.GetFeatureType(std::string("PointThing"));
	ASSERT_NE(type, nullptr);

	// category once, and as PointThing binds it: mandatory.
	EXPECT_EQ(BoundAttributes(fc, "PointThing"), (std::vector<std::string>{ "category", "label" }));
	EXPECT_EQ(type->GetAttributeBindingPointer().front()->GetLower(), 1);
	// The super-type keeps its own binding.
	EXPECT_EQ(fc.GetFeatureType(std::string("Base"))->GetAttributeBindingPointer().back()->GetLower(), 0);
}

TEST(LuaHostGml, AFeatureWithInlineGeometryReportsItsPrimitive)
{
	FeatureCatalogue fc;
	ASSERT_TRUE(ReadCatalogue(fc));

	S10XGML gml;
	gml.SetFC(&fc);
	ASSERT_TRUE(gml.Open(std::string(kDataset)));
	ASSERT_EQ(gml.GetFeatureCount(), 3);

	// What HostFeatureGetSpatialAssociations hands to the Lua rules: the type, and an identifier
	// that begins with it.
	const char* const expected[] = { "Point", "Curve", "Surface" };
	for (int i = 0; i < 3; i++)
	{
		auto* feature = gml.GetFeatureTypeByIndex(i);
		ASSERT_NE(feature, nullptr);
		const auto association = feature->getLuaSpatialAssociation();
		EXPECT_EQ(association.spatial_type, expected[i]) << feature->GetID();
		EXPECT_EQ(association.spatial_id.rfind(std::string(expected[i]) + "|", 0), 0u) << association.spatial_id;
	}
}

namespace
{
	// An area with a hole, a point inside it, a point in the hole, a point on its boundary and
	// a line that goes through it.
	const char* const kRelated = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Dataset xmlns="http://www.iho.int/S999/1.0" xmlns:S100="http://www.iho.int/s100gml/5.0" xmlns:gml="http://www.opengis.net/gml/3.2" xmlns:xlink="http://www.w3.org/1999/xlink" gml:id="DS2">
	<gml:boundedBy>
		<gml:Envelope srsName="http://www.opengis.net/def/crs/EPSG/0/4326" srsDimension="2">
			<gml:lowerCorner>-10.60 159.90</gml:lowerCorner>
			<gml:upperCorner>-10.00 160.50</gml:upperCorner>
		</gml:Envelope>
	</gml:boundedBy>
	<members>
		<AreaThing gml:id="A1">
			<geometry>
				<S100:surfaceProperty>
					<S100:Surface gml:id="GA" srsName="http://www.opengis.net/def/crs/EPSG/0/4326">
						<gml:patches>
							<gml:PolygonPatch>
								<gml:exterior>
									<gml:LinearRing>
										<gml:posList>-10.5000 160.0000 -10.5000 160.4000 -10.1000 160.4000 -10.1000 160.0000 -10.5000 160.0000</gml:posList>
									</gml:LinearRing>
								</gml:exterior>
								<gml:interior>
									<gml:LinearRing>
										<gml:posList>-10.3500 160.1500 -10.2500 160.1500 -10.2500 160.2500 -10.3500 160.2500 -10.3500 160.1500</gml:posList>
									</gml:LinearRing>
								</gml:interior>
							</gml:PolygonPatch>
						</gml:patches>
					</S100:Surface>
				</S100:surfaceProperty>
			</geometry>
		</AreaThing>
		<PointThing gml:id="PIN">
			<category code="1">One</category>
			<geometry>
				<S100:pointProperty>
					<S100:Point gml:id="GIN" srsName="http://www.opengis.net/def/crs/EPSG/0/4326">
						<gml:pos>-10.4500 160.0500</gml:pos>
					</S100:Point>
				</S100:pointProperty>
			</geometry>
		</PointThing>
		<PointThing gml:id="PHOLE">
			<category code="1">One</category>
			<geometry>
				<S100:pointProperty>
					<S100:Point gml:id="GHOLE" srsName="http://www.opengis.net/def/crs/EPSG/0/4326">
						<gml:pos>-10.3000 160.2000</gml:pos>
					</S100:Point>
				</S100:pointProperty>
			</geometry>
		</PointThing>
		<PointThing gml:id="PEDGE">
			<category code="1">One</category>
			<geometry>
				<S100:pointProperty>
					<S100:Point gml:id="GEDGE" srsName="http://www.opengis.net/def/crs/EPSG/0/4326">
						<gml:pos>-10.5000 160.2000</gml:pos>
					</S100:Point>
				</S100:pointProperty>
			</geometry>
		</PointThing>
		<LineThing gml:id="LTHROUGH">
			<geometry>
				<S100:curveProperty>
					<S100:Curve gml:id="GTHROUGH" srsName="http://www.opengis.net/def/crs/EPSG/0/4326">
						<gml:segments>
							<gml:LineStringSegment>
								<gml:posList>-10.4500 159.9500 -10.4500 160.4500</gml:posList>
							</gml:LineStringSegment>
						</gml:segments>
					</S100:Curve>
				</S100:curveProperty>
			</geometry>
		</LineThing>
	</members>
</Dataset>
)xml";

	// The spatial of a feature of the dataset the host data was read from.
	std::string SpatialOf(const char* featureID)
	{
		const auto associations = hd_get_feature_spatial_associations(featureID);
		return associations.empty() ? "" : associations.front().spatial_id;
	}
}

// S-100 Part 13, HostGetSpatialIDs and HostSpatialRelate, for a dataset whose geometry is GML.
TEST(LuaHostGml, TheSpatialsOfAGmlDatasetAreRelated)
{
	FeatureCatalogue fc;
	ASSERT_TRUE(ReadCatalogue(fc));

	S10XGML gml;
	gml.SetFC(&fc);
	ASSERT_TRUE(gml.Open(std::string(kRelated)));
	ASSERT_EQ(gml.GetFeatureCount(), 5);

	hd_init(static_cast<S100SpatialObject*>(&gml));

	const auto area = SpatialOf("A1");
	const auto inside = SpatialOf("PIN");
	const auto inHole = SpatialOf("PHOLE");
	const auto onEdge = SpatialOf("PEDGE");
	const auto through = SpatialOf("LTHROUGH");
	const auto ids = hd_get_spatial_ids();

	const char* const within = "T*F**F***";
	const char* const disjoint = "FF*FF****";

	EXPECT_EQ(ids, (std::vector<std::string>{ area, inside, inHole, onEdge, through }));

	EXPECT_TRUE(hd_spatial_relate(inside, area, within));
	EXPECT_TRUE(hd_spatial_relate(area, inside, "T*****FF*"));
	EXPECT_FALSE(hd_spatial_relate(inside, area, disjoint));

	EXPECT_FALSE(hd_spatial_relate(inHole, area, within));
	EXPECT_TRUE(hd_spatial_relate(inHole, area, disjoint));

	// On the boundary: not within, and not apart either.
	EXPECT_FALSE(hd_spatial_relate(onEdge, area, within));
	EXPECT_FALSE(hd_spatial_relate(onEdge, area, disjoint));
	EXPECT_TRUE(hd_spatial_relate(onEdge, area, "F0F******"));

	EXPECT_TRUE(hd_spatial_relate(through, area, "T*T******"));
	EXPECT_FALSE(hd_spatial_relate(through, area, within));
	// The line goes through the point inside the area.
	EXPECT_TRUE(hd_spatial_relate(inside, through, within));
	EXPECT_TRUE(hd_spatial_relate(inHole, through, disjoint));

	hd_delete();
}
