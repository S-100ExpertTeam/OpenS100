#include "stdafx.h"
#include "DebugOutput.h"
#include "S10XGML.h"
#include "GM_Point.h"
#include "GM_MultiPoint.h"
#include "GM_Curve.h"
#include "GM_OrientableCurve.h"
#include "GM_CompositeCurve.h"
#include "GM_Surface.h"
#include "GF_FeatureType.h"
#include "GF_InformationType.h"

#include "../LatLonUtility/LatLonUtility.h"
#include "../LatLonUtility/cpp_util.h"

#include <cmath>
#include <sstream>

namespace
{
	std::string_view LocalName(const char* name)
	{
		std::string_view text(name);
		const auto colon = text.find(':');
		return colon == std::string_view::npos ? text : text.substr(colon + 1);
	}

	// Which axis order the positions of a dataset allow: one only when every position is valid read
	// one way (latitude within +-90, longitude within +-180) and some position is not the other way.
	S10XGML::AxisOrder DetectAxisOrder(pugi::xml_node root)
	{
		struct Walker final : pugi::xml_tree_walker
		{
			bool latitudeFirst = true;
			bool longitudeFirst = true;
			bool any = false;

			bool for_each(pugi::xml_node& node) override
			{
				if (node.type() != pugi::node_element)
				{
					return true;
				}
				const std::string_view name = LocalName(node.name());
				const bool list = name == "posList";
				if (!list && name != "pos" && name != "lowerCorner" && name != "upperCorner")
				{
					return true;
				}
				std::vector<double> numbers;
				std::istringstream in(node.child_value());
				for (double value = 0; in >> value;)
				{
					numbers.push_back(value);
				}
				std::size_t dimension = 2;
				int declared = 0;
				for (pugi::xml_node at = node; at && declared == 0; at = at.parent())
				{
					declared = at.attribute("srsDimension").as_int();
				}
				if (declared >= 2)
				{
					dimension = static_cast<std::size_t>(declared);
				}
				else if (!list && numbers.size() == 3)
				{
					dimension = 3;
				}
				for (std::size_t i = 0; i + 1 < numbers.size(); i += dimension)
				{
					any = true;
					const double a = std::abs(numbers[i]);
					const double b = std::abs(numbers[i + 1]);
					latitudeFirst = latitudeFirst && a <= 90 && b <= 180;
					longitudeFirst = longitudeFirst && b <= 90 && a <= 180;
				}
				return latitudeFirst || longitudeFirst;
			}
		} walker;
		root.traverse(walker);
		if (!walker.any || walker.latitudeFirst == walker.longitudeFirst)
		{
			return S10XGML::AxisOrder::Unknown;
		}
		return walker.latitudeFirst ? S10XGML::AxisOrder::LatitudeFirst : S10XGML::AxisOrder::LongitudeFirst;
	}
}

S10XGML::S10XGML() : S100SpatialObject()
{
	Init();
}

S10XGML::~S10XGML()
{
	for (auto i = features.begin(); i != features.end(); i++)
	{
		delete (*i);
	}

	for (auto i = informations.begin(); i != informations.end(); i++)
	{
		delete (*i);
	}

	for (auto i = geometries.begin(); i != geometries.end(); i++)
	{
		auto geometry = (*i);
		delete geometry;
		geometry = nullptr;
	}
}

bool S10XGML::GetNameSpaceName(pugi::xml_attribute attr, std::string &name)
{
	std::string attribute_name = attr.name();
	
	// namespace tag
	if (attribute_name.find("xmlns") == std::string::npos) {
		return false;
	}

	// find ':' 
	size_t colon_pos = attribute_name.find(':');

	// get string after ':' 
	if (colon_pos != std::string::npos) {
		name = attribute_name.substr(colon_pos + 1);
		return true;
	}

	return false;
}

bool S10XGML::Open(const std::wstring& _filepath)
{
	SetFilePath(_filepath);

	std::wstring path = _filepath;

	pugi::xml_document doc; 
	pugi::xml_parse_result result = doc.load_file(path.c_str());
	return Open(doc, result);
}

bool S10XGML::OpenMetadata(const std::wstring& _filepath)
{
	std::wstring path = _filepath;

	pugi::xml_document doc;
	pugi::xml_parse_result result = doc.load_file(path.c_str());
	return OpenMetadata(doc, result);
}

bool S10XGML::Open(std::string fileContent)
{
	pugi::xml_document doc;
	pugi::xml_parse_result result = doc.load_string(fileContent.c_str());
	return Open(doc, result);
}

bool S10XGML::OpenMetadata(std::string fileContent)
{
	pugi::xml_document doc;
	pugi::xml_parse_result result = doc.load_string(fileContent.c_str());
	return OpenMetadata(doc, result);
}

bool S10XGML::Open(pugi::xml_node doc, pugi::xml_parse_result result)
{
	if (!result)
	{
		return false;
	}

	pugi::xml_node root = doc.first_child();

	for (pugi::xml_attribute attr : root.attributes()) {
		std::string attribute_value = attr.value();
		// check specific string of namespaces 
		if (attribute_value.find("http://www.iho.int/s100gml") != std::string::npos) {
			GetNameSpaceName(attr, s100namespace.namespace_s100);
		}
		else if (attribute_value.find("http://www.iho.int/S124") != std::string::npos) {
			GetNameSpaceName(attr, s100namespace.namespace_product);
		}
		else if (attribute_value.find("http://www.opengis.net/gml/") != std::string::npos) {
			GetNameSpaceName(attr, s100namespace.namespace_gml);
		}
		else if (attribute_value.find("http://www.w3.org/1999/xlink") != std::string::npos) {
			GetNameSpaceName(attr, s100namespace.namespace_xlink);
		}
	}

	envelop.SetNamespace(s100namespace);
	datasetIdentificationInformation.SetNamespace(s100namespace);
	axisOrder = DetectAxisOrder(root);

	auto child = root.first_child();
	while (child)
	{
		std::string childName = child.name();

		// find ':' 
		size_t colon_pos = childName.find(':');

		// get string after ':' 
		if (colon_pos != std::string::npos) {
			childName = childName.substr(colon_pos + 1);
		}

		if (strcmp(childName.c_str(), "boundedBy") == 0)
		{
			envelop.Read(child);
		}
		else if (strcmp(childName.c_str(), "DatasetIdentificationInformation") == 0)
		{
			datasetIdentificationInformation.Read(child);
		}
		else if (childName.find("members") != std::string::npos &&
			childName.find("imembers") == std::string::npos)
		{
			ReadMembers(child);
		}
		else if (strcmp(childName.c_str(), "Point") == 0)
		{
			auto point = ReadPoint(child);
			if (point) {
				AddGeometry(point);
			}
		}
		else if (strcmp(childName.c_str(), "MultiPoint") == 0)
		{
			auto multiPoint = ReadMultiPoint(child);
			if (multiPoint) {
				AddGeometry(multiPoint);
			}
		}
		else if (strcmp(childName.c_str(), "Curve") == 0)
		{
			auto curve = ReadCurve(child);
			if (curve) {
				AddGeometry(curve);
			}
		}
		else if (strcmp(childName.c_str(), "OrientableCurve") == 0)
		{
			auto orientableCurve = ReadOrientableCurve(child);
			if (orientableCurve) {
				AddGeometry(orientableCurve);
			}
		}
		else if (strcmp(childName.c_str(), "CompositeCurve") == 0)
		{
			auto compositeCurve = ReadCompositeCurve(child);
			if (compositeCurve) {
				AddGeometry(compositeCurve);
			}
		}
		else if (strcmp(childName.c_str(), "Surface") == 0)
		{
			auto surface = ReadSurface(child);
			if (surface) {
				AddGeometry(surface);
			}
		}
		else if (strcmp(childName.c_str(), "imember") == 0)
		{
			ReadIMember(child);
		}
		else if (strcmp(childName.c_str(), "member") == 0)
		{
			ReadMember(child);
		}

		child = child.next_sibling();
	}

	//SetGeometry();
	//CalcMBR();

	return true;
}

bool S10XGML::OpenMetadata(pugi::xml_node doc, pugi::xml_parse_result result)
{
	if (!result)
	{
		return false;
	}

	pugi::xml_node root = doc.first_child();

	auto child = root.first_child();
	while (child)
	{
		std::string childName = child.name();

		// find ':' 
		size_t colon_pos = childName.find(':');

		// get string after ':' 
		if (colon_pos != std::string::npos) {
			childName = childName.substr(colon_pos + 1);
		}

		if (strcmp(childName.c_str(), "boundedBy") == 0)
		{
			envelop.Read(child);
		}
		else if (strcmp(childName.c_str(), "DatasetIdentificationInformation") == 0)
		{
			datasetIdentificationInformation.Read(child);
		}

		child = child.next_sibling();
	}

	return true;
}

bool S10XGML::SaveToInputXML(std::string path)
{
	pugi::xml_document doc = toXmlDocument();

	doc.save_file(path.c_str());
	
	return true;
}

std::string S10XGML::toInputXML()
{
	pugi::xml_document doc = toXmlDocument();

	std::stringstream ss;
	doc.save(ss);

	std::string result = ss.str();
	return result;
}

pugi::xml_document S10XGML::toXmlDocument()
{
	auto xsd = "S" + std::to_string(GetProductNumber()) + "DataModel.xsd";

	pugi::xml_document doc;

	auto declarationNode = doc.append_child(pugi::node_declaration);
	declarationNode.append_attribute("version") = "1.0";
	declarationNode.append_attribute("encoding") = "UTF-8";

	auto root = doc.append_child("Dataset");
	root.append_attribute("xmlns:xsi").set_value("http://www.w3.org/2001/XMLSchema-instance");
	root.append_attribute("xmlns:S100").set_value("http://www.iho.int/S100BaseModel");
	root.append_attribute("xmlns:noNamespaceSchemaLocation").set_value(xsd.c_str());

	auto informationTypes = root.append_child("InformationTypes");
	auto featureTypes = root.append_child("Features");

	WriteInputXML_InformationTypes(informationTypes);
	WriteInputXML_FeatureTypes(featureTypes);

	return doc;
}

GM::Object* S10XGML::GetGeometry(std::string id)
{
	for (auto i = geometries.begin(); i != geometries.end(); i++) {
		auto geometry = (*i);
		if (!geometry->GetID().compare(id)) {
			return geometry;
		}
	}

	return nullptr;
}

int S10XGML::GetFeatureCount()
{
	return (int)features.size();
}

int S10XGML::GetInformationCount()
{
	return (int)informations.size();
}

std::wstring S10XGML::GetFeatureTypeCodeByID(std::wstring id)
{
	return GetFeatureTypeCodeByID(pugi::as_utf8(id));
}

std::wstring S10XGML::GetFeatureTypeCodeByID(std::string id)
{
	auto featureType = GetFeatureType(id);
	if (featureType) {
		return pugi::as_wide(featureType->GetCode());
	}

	return std::wstring(L"");
}

std::wstring S10XGML::GetFeatureTypeCodeByID(int id)
{
	return GetFeatureTypeCodeByID(std::to_string(id));
}

std::wstring S10XGML::GetInformationTypeCodeByID(std::wstring id)
{
	return GetInformationTypeCodeByID(pugi::as_utf8(id));
}

std::wstring S10XGML::GetInformationTypeCodeByID(std::string id)
{
	auto informationType = GetInformationType(id);
	if (informationType) {
		return pugi::as_wide(informationType->GetCode());
	}

	return std::wstring(L"");
}

std::wstring S10XGML::GetInformationTypeCodeByID(int id)
{
	return GetInformationTypeCodeByID(std::to_string(id));
}

GM::OrientableCurve* S10XGML::GetOrientableCurve(std::string id)
{
	auto geometry = GetGeometry(id);

	if (geometry) {
		auto _type = geometry->GetType();
		if (_type == GM::GeometryType::OrientableCurve) {
			return (GM::OrientableCurve*)geometry;
		}
		else if (_type == GM::GeometryType::Curve) {
			return (GM::Curve*)geometry;
		}
		else if (_type == GM::GeometryType::CompositeCurve) {
			return (GM::CompositeCurve*)geometry;
		}
	}

	return nullptr;
}

bool S10XGML::ReadMembers(pugi::xml_node& node)
{
	auto fc = GetFC();

	auto child = node.first_child();
	while (child)
	{
		std::string code = child.name();
		code = DeleteXMLNamespace(code);
		auto feature = fc->GetFeatureType(code);
		if (feature)
		{
			ReadFeature(child, fc);
		}
		else
		{
			auto info = fc->GetInformationType(code);
			if (info)
			{
				ReadInformation(child, fc);
			}
		}

		child = child.next_sibling();
	}

	return true;
}

GF::FeatureType* S10XGML::ReadFeature(pugi::xml_node& node, FeatureCatalogue* fc)
{
	auto feature = new GF::FeatureType();

	feature->id = node.attribute((s100namespace.namespace_gml + ":id").c_str()).value();
	feature->code = node.name();
	feature->code = DeleteXMLNamespace(feature->code);

	features.push_back(feature);

	auto child = node.first_child();
	while (child) {
		std::string childName = child.name();
		childName = DeleteXMLNamespace(childName);
		auto attribute = fc->GetAttribute(childName);
		auto role = fc->GetRole(childName);

		if (attribute) {
			ReadObjectAttribute(child, feature, fc);
		}
		if (childName.find("geometry") != std::string::npos) {
			ReadFeatureGeometry(child, feature);
		}
		else if (role) {
			ReadFeatureRole(child, feature, fc);
		}

		child = child.next_sibling();
	}
	return feature;
}

GF::InformationType* S10XGML::ReadInformation(pugi::xml_node& node, FeatureCatalogue* fc)
{
	auto information = new GF::InformationType();

	information->id = node.attribute((s100namespace.namespace_gml + ":id").c_str()).value();
	information->code = node.name();
	information->code = DeleteXMLNamespace(information->code);

	informations.push_back(information);

	auto child = node.first_child();
	while (child)
	{
		std::string childName = child.name();

		// find ':' 
		size_t colon_pos = childName.find(':');

		// get string after ':' 
		if (colon_pos != std::string::npos) {
			childName = childName.substr(colon_pos + 1);
		}

		auto attribute = fc->GetAttribute(childName);
		if (attribute)
		{
			ReadObjectAttribute(child, information, fc);
		}
		else
		{
			ReadInformationRole(child, information, fc);
		}

		child = child.next_sibling();
	}
	return information;
}

GM::Point* S10XGML::ReadPoint(pugi::xml_node& node, std::string id, std::string srsName)
{
	auto object = new GM::Point();
	object->setParentIdSrsName(id, srsName);
	object->readIdSRSName(node);

	std::string strPos = node.child_value("gml:pos");
	if (strPos.empty()) {
		strPos = node.child_value("gml:posList");
	}
		
	auto strPosList = LatLonUtility::Split(strPos, " ");

	if (strPosList.size() != 2)
	{
		delete object;
		return nullptr;
	}

	int latIndex = 1;
	int lonIndex = 0;
	AxisIndices((object->getSRSName().find("4326") != std::string::npos) ||
		(object->getSRSName().empty() && envelop.isYXSequence()), latIndex, lonIndex);

	double lat = cpp_util::stod(strPosList.at(latIndex));
	double lon = cpp_util::stod(strPosList.at(lonIndex));

	object->position.SetX(lon);
	object->position.SetY(lat);

	return object;
}

GM::MultiPoint* S10XGML::ReadMultiPoint(pugi::xml_node& node, std::string id, std::string srsName)
{
	auto object = new GM::MultiPoint();
	object->setParentIdSrsName(id, srsName);
	object->readIdSRSName(node);

	int latIndex = 1;
	int lonIndex = 0;
	AxisIndices(object->getSRSName().find("4326") != std::string::npos, latIndex, lonIndex);

	auto nodePoint = node.child((s100namespace.namespace_gml + ":pointMembers").c_str()).child((s100namespace.namespace_gml + ":Point").c_str());

	while (nodePoint)
	{
		auto strPos = nodePoint.child_value((s100namespace.namespace_gml + ":pos").c_str());

		auto strPosList = LatLonUtility::Split(strPos, " ");

		if (strPosList.size() == 3)
		{
			double lat = cpp_util::stod(strPosList.at(latIndex));
			double lon = cpp_util::stod(strPosList.at(lonIndex));
			double depth = cpp_util::stod(strPosList.at(2));
			
			object->Add(lon, lat, depth);
		}

		nodePoint = nodePoint.next_sibling();
	}

	return object;
}

GM::Curve* S10XGML::ReadCurve(pugi::xml_node& node, std::string id, std::string srsName)
{
	auto object = new GM::Curve();
	object->setParentIdSrsName(id, srsName);
	object->readIdSRSName(node);
	object->sourceID = node.attribute((s100namespace.namespace_gml + ":id").c_str()).value();

	int latIndex = 1;
	int lonIndex = 0;
	AxisIndices(object->getSRSName().find("4326") != std::string::npos, latIndex, lonIndex);

	auto circle = node.child((s100namespace.namespace_gml + ":segments").c_str()).child((s100namespace.namespace_gml + ":CircleByCenterPoint").c_str());
	if (circle)
	{
		if (!AddCircle(circle, *object))
		{
			delete object;
			return nullptr;
		}
		return object;
	}

	auto strPos = node.child((s100namespace.namespace_gml + ":segments").c_str()).child((s100namespace.namespace_gml + ":LineStringSegment").c_str()).child_value((s100namespace.namespace_gml + ":posList").c_str());

	auto strPosList = LatLonUtility::Split(strPos, " ");
	int posCnt = (int)strPosList.size();

	if (posCnt < 4)
	{
		delete object;
		return nullptr;
	}

	for (int i = 0; (i + 1) < posCnt; i += 2)
	{
		double lon = cpp_util::stod(strPosList.at(i + lonIndex));
		double lat = cpp_util::stod(strPosList.at(i + latIndex));
		object->Add(lon, lat);
	}

	return object;
}

GM::Curve* S10XGML::ReadLinearRing(pugi::xml_node node)
{
	auto object = new GM::Curve();

	auto strPos = node.child_value((s100namespace.namespace_gml + ":posList").c_str());

	// Latitude first (EPSG:4326), unless the dataset's numbers say otherwise.
	std::istringstream iss(strPos);
	double first = 0;
	double second = 0;
	while (iss >> first >> second) {
		if (axisOrder == AxisOrder::LongitudeFirst) {
			object->Add(first, second);
		}
		else {
			object->Add(second, first);
		}
	}

	return object;
}

GM::OrientableCurve* S10XGML::ReadOrientableCurve(pugi::xml_node& node, std::string /*id*/, std::string /*srsName*/)
{
	auto gmlid = node.attribute((s100namespace.namespace_gml + ":id").c_str()).value();
	auto orientation = node.attribute("orientation").value();
	bool bOrientation = true;
	if (!strcmp(orientation, "-")) {
		bOrientation = false;
	}

	auto node_baseCurve = node.child((s100namespace.namespace_gml + ":baseCurve").c_str());
	auto attr_baseCurve_href = node_baseCurve.attribute((s100namespace.namespace_xlink + ":href").c_str());

	if (attr_baseCurve_href) {
		std::string baseCurveID = attr_baseCurve_href.value();

		if ((baseCurveID.length() > 1) &&
			(baseCurveID.at(0) == '#'))
		{
			baseCurveID = baseCurveID.substr(1);

			auto baseCurve = GetGeometry(baseCurveID);
			if (baseCurve) {

				auto _type = baseCurve->GetType();
				if (_type == GM::GeometryType::Curve) {
					auto orientableCurve = new GM::Curve(*((GM::Curve*)baseCurve));
					orientableCurve->SetID(gmlid);
					orientableCurve->orientation = bOrientation;
					return orientableCurve;
				}
				else if (_type == GM::GeometryType::CompositeCurve) {
					auto orientableCurve = new GM::CompositeCurve(*((GM::CompositeCurve*)baseCurve));
					orientableCurve->SetID(gmlid);
					orientableCurve->orientation = bOrientation;
					return orientableCurve;
				}
				//else if (type == GM::GeometryType::OrientableCurve) {
				//	
				//}
			}
			return nullptr;
			/*auto object = new GM::OrientableCurve(baseCurveID);
			object->setParentIdSrsName(id, srsName);
			object->readIdSRSName(node);*/

			//return object;
			
		}
	}
	else {
		auto node_curve = node_baseCurve.first_child();
		std::string node_curve_name = node_curve.name();

		if (!node_curve_name.compare((s100namespace.namespace_s100 + ":Curve").c_str())) {
			auto curve = ReadCurve(node_curve);
			if (curve) {
				//return (GM::OrientableCurve*)AddGeometry(curve);
				
			}
		}
		else if (!node_curve_name.compare((s100namespace.namespace_s100 + ":CompositeCurve").c_str())) {
			auto compositeCurve = ReadCompositeCurve(node_curve);
			if (compositeCurve) {
				return (GM::OrientableCurve*)AddGeometry(compositeCurve);
			}
		}
		else if (!node_curve_name.compare((s100namespace.namespace_s100 + ":OrientableCurve").c_str())) {
			auto orientableCurve = ReadOrientableCurve(node_curve);
			if (orientableCurve) {
				return (GM::OrientableCurve*)AddGeometry(orientableCurve);
			}
		}
	}

	return nullptr;
}

GM::CompositeCurve* S10XGML::ReadCompositeCurve(pugi::xml_node& node, std::string id, std::string srsName)
{
	auto object = new GM::CompositeCurve();
	object->setParentIdSrsName(id, srsName);
	object->readIdSRSName(node);

	auto child = node.child((s100namespace.namespace_gml + ":curveMember").c_str());

	while (child)
	{
		auto attr_href = child.attribute((s100namespace.namespace_xlink + ":href").c_str());
		if (attr_href) {
			std::string curveMemberID = attr_href.value();
			if (curveMemberID.length() > 1 &&
				curveMemberID.at(0) == '#')
			{
				curveMemberID = curveMemberID.substr(1);

				auto orientableCurve = GetOrientableCurve(curveMemberID);
				if (orientableCurve) {
					object->Add(orientableCurve);
				}
				else {
					GISLibrary::DebugOutput(L"Failed to find curve (" + pugi::as_wide(curveMemberID) + L")\n");
				}
				//object->Add(curveMemberID);
			}
		}
		else {
			auto node_curve = child.first_child();
			std::string node_curve_name = node_curve.name();
			if (!node_curve_name.compare((s100namespace.namespace_s100 + ":Curve").c_str())) {
				auto curve = ReadCurve(node_curve);
				if (curve) {
					auto addedCurve = AddGeometry(curve);
					if (addedCurve) {
						object->Add(curve);
					}
				}
			}
			else if (!node_curve_name.compare((s100namespace.namespace_s100 + ":CompositeCurve").c_str())) {
				auto compositeCurve = ReadCompositeCurve(node_curve);
				if (compositeCurve) {
					auto addedCurve = AddGeometry(compositeCurve);
					if (addedCurve) {
						object->Add(compositeCurve);
					}
				}
			}
			else if (!node_curve_name.compare((s100namespace.namespace_s100 + ":OrientableCurve").c_str())) {
				auto orientableCurve = ReadOrientableCurve(node_curve);
				if (orientableCurve) {
					auto addedCurve = AddGeometry(orientableCurve);
					if (addedCurve) {
						object->Add(orientableCurve);
					}
				}
			}
		}
		child = child.next_sibling((s100namespace.namespace_gml + ":curveMember").c_str());
	}

	return object;
}

GM::Surface* S10XGML::ReadSurface(pugi::xml_node& node)
{
	auto object = new GM::Surface();

	std::string gmlID = node.attribute((s100namespace.namespace_gml + ":id").c_str()).value();
	std::string srsName = node.attribute("srsName").value();

	object->SetID(gmlID);

	// Exterior
	auto node_exterior = node.child((s100namespace.namespace_gml + ":patches").c_str()).child((s100namespace.namespace_gml + ":PolygonPatch").c_str()).child((s100namespace.namespace_gml + ":exterior").c_str());
	auto node_exterior_child = node_exterior.first_child();
	auto name_node_exterior_child = node_exterior_child.name();

	auto node_exterior_curveMember = node_exterior.child((s100namespace.namespace_gml + ":Ring").c_str()).child((s100namespace.namespace_gml + ":curveMember").c_str());

	auto exterior_href = node_exterior_curveMember.attribute((s100namespace.namespace_xlink + ":href").c_str());
	if (exterior_href) {
		std::string exteriorCurveMemberID = exterior_href.value();
		if (exteriorCurveMemberID.length() > 1)
		{
			exteriorCurveMemberID = exteriorCurveMemberID.substr(1);
			object->SetExteriorRingID(exteriorCurveMemberID);
		}
	} 
	else if (!strcmp(name_node_exterior_child, (s100namespace.namespace_gml + ":LinearRing").c_str())) {
		auto curve = ReadLinearRing(node_exterior_child);
		if (curve) {
			object->SetExteriorRing(curve);
			delete curve;
			curve = nullptr;
		}
	}
	else {
		auto node_curve = node_exterior_curveMember.first_child();
		std::string node_curve_name = node_curve.name();
		if (!node_curve_name.compare((s100namespace.namespace_s100 + ":Curve").c_str()) ||
			!node_curve_name.compare((s100namespace.namespace_gml + ":Curve").c_str())) {
			auto curve = ReadCurve(node_curve);
			if (curve) {
				auto addedCurve = AddGeometry(curve);
				if (addedCurve) {
					object->SetExteriorRing(curve);
				}
			}
		}
		else if (!node_curve_name.compare((s100namespace.namespace_s100 + ":CompositeCurve").c_str()) ||
			!node_curve_name.compare((s100namespace.namespace_gml + ":CompositeCurve").c_str())) {
			auto compositeCurve = ReadCompositeCurve(node_curve);
			if (compositeCurve) {
				auto addedCurve = AddGeometry(compositeCurve);
				if (addedCurve) {
					object->SetExteriorRing(compositeCurve);
				}
			}
		}
		else if (!node_curve_name.compare((s100namespace.namespace_s100 + ":OrientableCurve").c_str()) ||
			!node_curve_name.compare((s100namespace.namespace_gml + ":OrientableCurve").c_str())) {
			auto orientableCurve = ReadOrientableCurve(node_curve);
			if (orientableCurve) {
				auto addedCurve = AddGeometry(orientableCurve);
				if (addedCurve) {
					object->SetExteriorRing(orientableCurve);
				}
			}
		}
	}

	// Interior
	auto node_interior = node.child((s100namespace.namespace_gml + ":patches").c_str()).child((s100namespace.namespace_gml + ":PolygonPatch").c_str()).child((s100namespace.namespace_gml + ":interior").c_str());
	while (node_interior)
	{
		auto node_interior_curveMember = node_interior.child((s100namespace.namespace_gml + ":Ring").c_str()).child((s100namespace.namespace_gml + ":curveMember").c_str());
		auto interior_href = node_interior_curveMember.attribute((s100namespace.namespace_xlink + ":href").c_str());
		auto name_first_child = node_interior.first_child().name();

		if (interior_href) {
			std::string interiorCurveMemberID = interior_href.value();
			if (interiorCurveMemberID.length() > 1)
			{
				interiorCurveMemberID = interiorCurveMemberID.substr(1);
				object->AddInteriorRingID(interiorCurveMemberID);
			}
		}
		else if (!strcmp(name_first_child, (s100namespace.namespace_gml + ":LinearRing").c_str())) {
			auto curve = ReadLinearRing(node_interior.first_child());
			if (curve) {
				object->AddInteriorRing(curve);
				delete curve;
				curve = nullptr;
			}
		}
		else {
			auto node_curve = node_interior_curveMember.first_child();
			std::string node_curve_name = node_curve.name();
			if (!node_curve_name.compare((s100namespace.namespace_s100 + ":Curve").c_str())) {
				auto curve = ReadCurve(node_curve);
				if (curve) {
					auto addedCurve = AddGeometry(curve);
					if (addedCurve) {
						object->AddInteriorRing(curve);
					}
				}
			}
			else if (!node_curve_name.compare((s100namespace.namespace_s100 + ":CompositeCurve").c_str())) {
				auto compositeCurve = ReadCompositeCurve(node_curve);
				if (compositeCurve) {
					auto addedCurve = AddGeometry(compositeCurve);
					if (addedCurve) {
						object->AddInteriorRing(compositeCurve);
					}
				}
			}
			else if (!node_curve_name.compare((s100namespace.namespace_s100 + ":OrientableCurve").c_str())) {
				auto orientableCurve = ReadOrientableCurve(node_curve);
				if (orientableCurve) {
					auto addedCurve = AddGeometry(orientableCurve);
					if (addedCurve) {
						object->AddInteriorRing(orientableCurve);
					}
				}
			}
		}

		node_interior = node_interior.next_sibling((s100namespace.namespace_gml + ":interior").c_str());
	}

	return object; 
}

GM::Surface* S10XGML::ReadPolygon(pugi::xml_node& node)
{
	auto object = new GM::Surface();

	std::string gmlID = node.attribute("gml:id").value();
	std::string srsName = node.attribute("srsName").value();

	object->SetID(gmlID);

	// Exterior
	auto xpath_node_LinearRing = node.select_node(".//gml:LinearRing");
	auto node_LinearRing = xpath_node_LinearRing.node();

	if (node_LinearRing) {
		auto curve = ReadLinearRing(node_LinearRing);
		if (curve) {
			object->SetExteriorRing(curve);
			delete curve;
			curve = nullptr;
		}
	}

	return object;
}

bool S10XGML::ReadMember(pugi::xml_node& node)
{
	auto featureNode = node.first_child();
	std::string nodeName = featureNode.name();
	auto code = getCodeFromMember(nodeName);

	auto fc = GetFC();
	auto feature = fc->GetFeatureType(code);
	if (feature) {
		ReadFeature(featureNode, fc);
		return true;
	}

	return false;
}

bool S10XGML::ReadIMember(pugi::xml_node& node)
{
	auto informationNode = node.first_child();
	std::string nodeName = informationNode.name();
	auto code = getCodeFromMember(nodeName);

	auto fc = GetFC();
	auto information = fc->GetInformationType(code);
	if (information) {
		ReadInformation(informationNode, fc);
		return true;
	}

	return false;
}

namespace
{
	// The value of a simple attribute: the text of its element, or of the one element inside it
	// where S-100 Part 10b wraps the value (<dateStart><S100:date>2026-03-19</S100:date></dateStart>,
	// also S100:dateTime, S100:time and the truncated dates).
	std::string simpleValue(const pugi::xml_node& node)
	{
		const std::string value = node.child_value();
		if (value.find_first_not_of(" \t\r\n") != std::string::npos)
		{
			return value;
		}
		const auto inner = node.first_child();
		if (inner && inner.type() == pugi::node_element && !inner.next_sibling())
		{
			return inner.child_value();
		}
		return value;
	}
}

bool S10XGML::ReadObjectAttribute(
	pugi::xml_node& node, GF::ObjectType* object, FeatureCatalogue* fc)
{
	std::string attributeName = node.name();
	attributeName = DeleteXMLNamespace(attributeName);
	auto sa = fc->GetSimpleAttribute(attributeName);
	if (sa)
	{
		auto value = simpleValue(node);
		object->AddSimpleAttribute(sa->GetValueType(), sa->GetCode(), value);
	}
	else
	{
		auto ca = fc->GetComplexAttribute(attributeName);
		if (ca)
		{
			auto addedCA = object->AddComplexAttribute(attributeName);

			auto child = node.first_child();
			while (child)
			{
				AddSubAttribute(child, addedCA, fc);
				child = child.next_sibling();
			}
		}
	}

	return true;
}

bool S10XGML::AddSubAttribute(pugi::xml_node& node, GF::ComplexAttributeType* complexAttribute, FeatureCatalogue* fc)
{
	std::string nodeName = node.name();
	nodeName = DeleteXMLNamespace(nodeName);
	auto sa = fc->GetSimpleAttribute(nodeName);
	if (sa)
	{
		auto value = simpleValue(node);
		complexAttribute->AddSubSimpleAttribute(sa->GetValueType(), sa->GetCode(), value);
	}
	else
	{
		// By its name without the prefix, as the attributes of the object are: a complex attribute
		// inside another (S-124 warningInformation/information) was dropped where the elements
		// carry the prefix of the product.
		auto ca = fc->GetComplexAttribute(nodeName);
		if (ca)
		{
			auto addedCA = complexAttribute->AddComplexAttribute(nodeName);

			auto child = node.first_child();
			while (child)
			{
				AddSubAttribute(child, addedCA, fc);
				child = child.next_sibling();
			}
		}
	}

	return true;
}

bool S10XGML::ReadFeatureGeometry(pugi::xml_node& node, GF::FeatureType* feature)
{
	std::string geometryID = node.first_child().attribute((s100namespace.namespace_xlink + ":href").c_str()).value();
	if (geometryID.length() > 1)
	{
		feature->SetGeometryID(geometryID.substr(1));
	}
	else
	{
		auto geomNode = node.first_child();
		std::string nodeName = geomNode.name();

		if ((nodeName.find("pointProperty") != std::string::npos) || 
			(nodeName.find((s100namespace.namespace_s100 + ":pointProperty").c_str()) != std::string::npos))
		{
			auto nodePoint = geomNode.first_child();
			auto point = ReadPoint(nodePoint, "", envelop.getSrsName());
			if (point) 
			{
				auto addedPoint = AddGeometry(point);
				if (addedPoint) {
					//feature->SetGeometryID(addedPoint->GetID());
					feature->SetGMGeometry(addedPoint);
				}
			}
		}
		else if ((nodeName.find("curveProperty") != std::string::npos) ||
			(nodeName.find((s100namespace.namespace_s100 + ":curveProperty").c_str()) != std::string::npos))
		{
			auto nodeCurve = geomNode.first_child();
			auto curve = ReadCurve(nodeCurve, "", envelop.getSrsName());
			if (curve) {
				auto addedCurve = AddGeometry(curve);
				if (addedCurve) {
					//feature->SetGeometryID(addedCurve->GetID());
					feature->SetGMGeometry(addedCurve);
				}
			}
		}
		else if ((nodeName.find("surfaceProperty") != std::string::npos) || 
			(nodeName.find((s100namespace.namespace_s100 + ":surfaceProperty").c_str()) != std::string::npos))
		{
			auto nodeSurface = geomNode.first_child();

			std::string nodeSurfaceName = nodeSurface.name();
			nodeSurfaceName = DeleteXMLNamespace(nodeSurfaceName);

			GM::Surface* surface = nullptr;

			if (nodeSurfaceName.find("Surface") != std::string::npos) {
				surface = ReadSurface(nodeSurface);
			}
			else if (nodeSurfaceName.find("Polygon") != std::string::npos) {
				surface = ReadPolygon(nodeSurface);
			}

			if (surface) {
				auto addedSurface = AddGeometry(surface);
				if (addedSurface) {
					//feature->SetGeometryID(addedSurface->GetID());
					feature->SetGMGeometry(surface);
				}
			}
		}
		else
		{
			// The geometry itself, not wrapped in an S100 property (S-128 2.0: geometry/gml:Surface).
			const std::string_view geometryName = LocalName(geomNode.name());
			GM::Object* geometry = nullptr;
			if (geometryName == "Point") geometry = ReadPoint(geomNode, "", envelop.getSrsName());
			else if (geometryName == "MultiPoint") geometry = ReadMultiPoint(geomNode, "", envelop.getSrsName());
			else if (geometryName == "Curve") geometry = ReadCurve(geomNode, "", envelop.getSrsName());
			else if (geometryName == "CompositeCurve") geometry = ReadCompositeCurve(geomNode, "", envelop.getSrsName());
			else if (geometryName == "Surface") geometry = ReadSurface(geomNode);
			else if (geometryName == "Polygon") geometry = ReadPolygon(geomNode);
			if (geometry && AddGeometry(geometry))
			{
				feature->SetGMGeometry(geometry);
			}
		}
	}

	return true;
}

bool S10XGML::ReadFeatureRole(pugi::xml_node& node, GF::FeatureType* feature, FeatureCatalogue* fc)
{
	//auto role = fc->GetRole(node.name());
	//if (role)
	{
		std::string associatedID = node.attribute((s100namespace.namespace_xlink + ":href").c_str()).value();
		if (associatedID.length() > 1)
		{
			associatedID = associatedID.substr(1);
			std::string associationCode = node.attribute((s100namespace.namespace_xlink + ":title").c_str()).value();
			auto fa = fc->GetFeatureAssociation(associationCode);
			if (fa)
			{
				feature->AddFeatureAssociation(associationCode, node.name(), associatedID);
				return true;
			}
			else
			{
				auto ia = fc->GetInformationAssociation(associationCode);
				if (ia)
				{
					feature->AddInformationAssociation(associationCode, node.name(), associatedID);
					return true;
				}
			}
		}
	}

	return false;
}

bool S10XGML::ReadInformationRole(
	pugi::xml_node& node, GF::InformationType* information, FeatureCatalogue* fc)
{
	auto role = fc->GetRole(node.name());
	if (role)
	{
		std::string associatedID = node.attribute((s100namespace.namespace_xlink + ":href").c_str()).value();
		if (associatedID.length() > 1)
		{
			associatedID = associatedID.substr(1);
			std::string associationCode = node.attribute((s100namespace.namespace_xlink + ":title").c_str()).value();
			auto ia = fc->GetInformationAssociation(associationCode);
			if (ia)
			{
				information->AddInformationAssociation(associationCode, node.name(), associatedID);
				return true;
			}
		}
	}

	return false;
}

GM::Point* S10XGML::GetPoint(int x, int y)
{
	for (auto i = geometries.begin(); i != geometries.end(); i++)
	{
		if ((*i)->GetType() == GM::GeometryType::Point)
		{
			auto pt = (GM::Point*)(*i);
			if (pt->position.GetXInteger() == x && pt->position.GetYInteger() == y)
			{
				return pt;
			}
		}
	}

	return nullptr;
}

GM::Object* S10XGML::AddGeometry(GM::Object* geometry)
{
	if (geometry) 
	{
		auto geometryID = geometry->GetID();

		auto find = GetGeometry(geometryID);
		if (find) 
		{
			// Another geometry has the identifier already: which of the two a reference means
			// is not known, so this curve is not taken for one that is shared.
			if (geometry->GetType() == GM::GeometryType::Curve)
			{
				static_cast<GM::Curve*>(geometry)->sourceID.clear();
			}
			geometry->SetID(LatLonUtility::generate_uuid());
			geometries.push_back(geometry);
			return geometry;
		}
		else 
		{
			geometries.push_back(geometry);
			return geometry;
		}
	}

	return nullptr;
}

bool S10XGML::WriteInputXML_FeatureTypes(pugi::xml_node& node)
{
	for (auto i = features.begin(); i != features.end(); i++) {
		auto feature = *i;

		auto node_feature = node.append_child(feature->GetCode().c_str());
		node_feature.append_attribute("id").set_value(feature->GetID().c_str());

		auto geom_id = feature->GetGeometryID();
		auto geometry = GetGeometry(geom_id);
		if (geometry) {
			node_feature.append_attribute("primitive").set_value(geometry->GeometricPrimitiveAsString().c_str());
			node_feature.append_child(geometry->GeometricPrimitiveAsString().c_str()).append_attribute("ref").set_value(geometry->GetID().c_str());
		}

		for (auto j = feature->attributes.begin(); j != feature->attributes.end(); j++) {
			auto attr = (*j);
			if (attr->IsSimple()) {
				WriteInputXML_FeatureType_SimpleAttribute(node_feature, (GF::SimpleAttributeType*)attr);
			}
			else {
				auto complex_node = node_feature.append_child(attr->GetCode().c_str());
				WriteInputXML_FeatureType_ComplexAttribute(complex_node, (GF::ComplexAttributeType*)attr);
			}
		}

		auto cntInformationAssociation = feature->GetInformationRelationCount();
		for (int _i = 0; _i < cntInformationAssociation; _i++) {
			auto informationAssociation = feature->getInformationAssociation(_i);
			auto informationAssociationCode = informationAssociation.GetCode();
			if (!informationAssociationCode.empty()) {
				auto node_association = node_feature.append_child(informationAssociationCode.c_str()); 
				node_association.append_attribute("role").set_value(informationAssociation.GetRole().c_str());
				node_association.append_attribute("informationRef").set_value(informationAssociation.GetInformationID().c_str());
			}
		}
	}

	return true;
}

bool S10XGML::WriteInputXML_InformationTypes(pugi::xml_node& node)
{
	for (auto i = informations.begin(); i != informations.end(); i++) {
		auto information = *i;

		auto node_information = node.append_child(information->GetCode().c_str());
		node_information.append_attribute("id").set_value(information->GetID().c_str());

		for (auto j = information->attributes.begin(); j != information->attributes.end(); j++) {
			auto attr = (*j);
			if (attr->IsSimple()) {
				WriteInputXML_FeatureType_SimpleAttribute(node_information, (GF::SimpleAttributeType*)attr);
			}
			else {
				auto complex_node = node_information.append_child(attr->GetCode().c_str());
				WriteInputXML_FeatureType_ComplexAttribute(complex_node, (GF::ComplexAttributeType*)attr);
			}
		}
	}

	return true;
}

bool S10XGML::WriteInputXML_FeatureType_SimpleAttribute(pugi::xml_node& node, GF::SimpleAttributeType* simpleAttribute)
{
	auto fc = GetFC();
	if (!fc) return false;

	auto code = simpleAttribute->GetCode();

	auto _type = fc->getSimpleAttributeType(code);
	if (_type == FCD::S100_CD_AttributeValueType::none) {
		return false;
	}
	else if (_type == FCD::S100_CD_AttributeValueType::enumeration) {
		auto sa = fc->GetSimpleAttribute(code);
		if (sa) {
			auto lv = sa->GetListedValue(simpleAttribute->GetValue());
			if (lv) {
				auto value = lv->GetCode();
				node.append_child(code.c_str()).append_child(pugi::node_pcdata).set_value(std::to_string(value).c_str());
			}
		}
		else {
			return false;
		}
	}
	else {
		node.append_child(code.c_str()).append_child(pugi::node_pcdata).set_value(simpleAttribute->GetValue().c_str());
	}

	return true;
}

bool S10XGML::WriteInputXML_FeatureType_ComplexAttribute(pugi::xml_node& node, GF::ComplexAttributeType* complexAttribute)
{
	for (int i = 0; i < complexAttribute->GetSubAttributeCount(); i++) {
		auto subAttr = complexAttribute->GetSubAttribute(i);
		if (subAttr->IsSimple()) {
			WriteInputXML_FeatureType_SimpleAttribute(node, (GF::SimpleAttributeType*)subAttr);
		}
		else {
			auto complex_node = node.append_child(subAttr->GetCode().c_str());
			WriteInputXML_FeatureType_ComplexAttribute(complex_node, (GF::ComplexAttributeType*)subAttr);
		}
	}

	return true;
}

GF::FeatureType* S10XGML::GetFeatureType(std::string id)
{
	for (auto i = features.begin(); i != features.end(); i++) {
		auto feature = (*i);
		if (!feature->GetID().compare(id)) {
			return feature;
		}
	}

	return nullptr;
}

GF::FeatureType* S10XGML::GetFeatureTypeByIndex(int index)
{
	if (index < 0 || index >= features.size()) {
		return nullptr;
	}

	return features.at(index);
}

GF::InformationType* S10XGML::GetInformationType(std::string id)
{
	for (auto i = informations.begin(); i != informations.end(); i++) {
		auto information = (*i);
		if (!information->GetID().compare(id)) {
			return information;
		}
	}

	return nullptr;
}

GF::InformationType* S10XGML::GetInformationTypeByIndex(int index)
{
	if (index < 0 || index >= informations.size()) {
		return nullptr;
	}

	return informations.at(index);
}

std::string S10XGML::GetFeatureAssociationCode(GF::FeatureType* featureType, int index)
{
	if (index < 0 || index >= featureType->GetFeatureRelationCount()) {
		return std::string("");
	}
	
	auto fa = featureType->getFeatureAssociation(index);
	if (!fa.GetFeatureID().empty()) {
		return fa.GetCode();
	}

	return std::string("");
}

std::string S10XGML::GetFeatureAssociationRoleCode(GF::FeatureType* featureType, int index)
{
	if (index < 0 || index >= featureType->GetFeatureRelationCount()) {
		return std::string("");
	}
	
	auto fa = featureType->getFeatureAssociation(index);
	if (!fa.GetFeatureID().empty()) {
		return fa.GetRole();
	}

	return std::string("");
}

std::string S10XGML::GetInformationAssociationCode(GF::FeatureType* featureType, int index)
{
	if (index < 0 || index >= featureType->GetInformationRelationCount()) {
		return std::string("");
	}

	auto fa = featureType->getInformationAssociation(index);
	if (!fa.GetInformationID().empty()) {
		return fa.GetCode();
	}

	return std::string("");
}

std::string S10XGML::GetInformationAssociationRoleCode(GF::FeatureType* featureType, int index)
{
	if (index < 0 || index >= featureType->GetInformationRelationCount()) {
		return std::string("");
	}

	auto fa = featureType->getInformationAssociation(index);
	if (!fa.GetInformationID().empty()) {
		return fa.GetRole();
	}

	return std::string("");
}

std::string S10XGML::GetInformationAssociationCode(GF::InformationType* informationType, int index)
{
	if (index < 0 || index >= informationType->GetInformationRelationCount()) {
		return std::string("");
	}

	auto fa = informationType->getInformationAssociation(index);
	if (!fa.GetInformationID().empty()) {
		return fa.GetCode();
	}

	return std::string("");
}

std::string S10XGML::GetInformationAssociationRoleCode(GF::InformationType* informationType, int index)
{
	if (index < 0 || index >= informationType->GetInformationRelationCount()) {
		return std::string("");
	}

	auto fa = informationType->getInformationAssociation(index);
	if (!fa.GetInformationID().empty()) {
		return fa.GetRole();
	}

	return std::string("");
}

void S10XGML::Init()
{
	type = S100SpatialObjectType::S10XGML;
	m_FileType = S100_FileType::FILE_S_100_VECTOR;
	m_ObejctType = SpatialObjectType::S10XGML;
}

std::string S10XGML::DeleteXMLNamespace(std::string value)
{
	size_t pos = value.find(':');
	if (pos != std::string::npos) {
		value.erase(0, pos + 1);
	}

	return value;
}

std::string S10XGML::getCodeFromMember(std::string nodeName)
{
	auto found = nodeName.find(':');

	if (found != std::string::npos) {
		std::string subStr = nodeName.substr(found + 1);  
		return subStr;
	}

	return nodeName;
}

void S10XGML::CalcMBR()
{
	auto layer = GetLayer();
	if (layer) {
		auto mbr = layer->GetMBRPointer();
		if (mbr) {
			mbr->InitMBR();

			for (auto i = features.begin(); i != features.end(); i++) {
				auto feature = (*i);
				auto geometry = feature->GetGeometry();
				if (geometry) {
					auto geomMBR = geometry->GetMBR();
					mbr->ReMBR(geomMBR);
				}
			}
		}
	}
}

void S10XGML::SetGeometry()
{
	for (auto i = features.begin(); i != features.end(); i++) {
		auto feature = (*i);
		auto geometryID = feature->GetGeometryID();
		auto geometry = GetGeometry(geometryID);
		// What the feature had before: it is the feature's own, so it goes when another takes its place.
		auto previous = feature->GetGeometry();
		if (geometry) {
			if (geometry->GetType() == GM::GeometryType::Point) {
				auto sPoint = PointToSPoint((GM::Point*)geometry);
				feature->SetGeometry(sPoint);
			}
			else if (geometry->GetType() == GM::GeometryType::MultiPoint) {
				auto sMultiPoint = MultiPointToSMultiPoint((GM::MultiPoint*)geometry);
				feature->SetGeometry(sMultiPoint);
			}
			else if (geometry->GetType() == GM::GeometryType::OrientableCurve) {
				auto sCurve = OrientableCurveToSCurve((GM::OrientableCurve*)geometry);
				feature->SetGeometry(sCurve);
			}
			else if (geometry->GetType() == GM::GeometryType::Curve) {
				auto sCurve = CurveToSCurve((GM::Curve*)geometry);
				feature->SetGeometry(sCurve);
			}
			else if (geometry->GetType() == GM::GeometryType::CompositeCurve) {
				auto sCompositeCurve = CompositeCurveToSCompositeCurve((GM::CompositeCurve*)geometry);
				feature->SetGeometry(sCompositeCurve);
			}
			else if (geometry->GetType() == GM::GeometryType::Surface) {
				auto sSurface = SurfaceToSSurface((GM::Surface*)geometry);
				feature->SetGeometry(sSurface);

				auto surface = (GM::Surface*)geometry;
				auto exteriorRing = surface->getExteriorRing();
				std::vector<GM::Ring*> rings;
				rings.push_back(exteriorRing);

				for (int j = 0; j < surface->getInteriorRingCount(); j++) {
					auto interiorRing = surface->getInteriorRing(j);
					rings.push_back(interiorRing);
				}

				for (int j = 0; j < rings.size(); j++) {
					auto ring = rings[j];
					if (ring->GetType() == GM::GeometryType::Curve) {
						auto sCurve = CurveToSCurve((GM::Curve*)ring);
						sSurface->AddCurve(sCurve);
					}
					else if (ring->GetType() == GM::GeometryType::CompositeCurve) {
						auto sCompositeCurve = CompositeCurveToSCompositeCurve((GM::CompositeCurve*)ring);
						sSurface->AddCurve(sCompositeCurve);
					}
				}
			}
		}

		if (previous && feature->GetGeometry() != previous) {
			previous->Release();
			delete previous;
		}
	}
}

SPoint* S10XGML::PointToSPoint(GM::Point* point)
{
	auto x = point->position.GetX();
	auto y = point->position.GetY();
	projection(x, y);

	SPoint* result = new SPoint(x, y);
	return result;
}

SMultiPoint* S10XGML::MultiPointToSMultiPoint(GM::MultiPoint* multiPoint)
{
	SMultiPoint* result = new SMultiPoint();

	for (auto i = multiPoint->position.begin(); i != multiPoint->position.end(); i++) {
		auto x = i->GetX();
		auto y = i->GetY();
		auto z = i->GetZ();
		projection(x, y);
		result->Add(x, y, z);
	}

	result->SetMBR();

	return result;
}

SAbstractCurve* S10XGML::OrientableCurveToSCurve(GM::OrientableCurve* orientableCurve)
{
	//auto baseCurveID = orientableCurve->GetBaseCurveID();
	auto baseCurveID = orientableCurve->GetID();

	if (baseCurveID.find('#') != std::string::npos) {
		baseCurveID = baseCurveID.substr(1);
	}

	auto baseCurve = GetGeometry(baseCurveID);
	
	if (baseCurve->GetType() == GM::GeometryType::OrientableCurve) {
		return OrientableCurveToSCurve((GM::OrientableCurve*)baseCurve);
	}
	else if (baseCurve->GetType() == GM::GeometryType::Curve) {
		return CurveToSCurve((GM::Curve*)baseCurve);
	}
	else if (baseCurve->GetType() == GM::GeometryType::CompositeCurve) {
		return CompositeCurveToSCompositeCurve((GM::CompositeCurve*)baseCurve);
	}

	return nullptr;
}

SCurve* S10XGML::CurveToSCurve(GM::Curve* curve)
{
	SCurve* result = new SCurve();
	auto pointCount = curve->getPointCount();
	result->Init(pointCount);

	for (auto i = 0; i < pointCount; i++) {
		auto x = curve->getX(i);
		auto y = curve->getY(i);
		projection(x, y);

		result->Set(i, x, y);
	}

	// The features that refer to the same Curve element get curves with the same number.
	if (!curve->sourceID.empty())
	{
		const auto found = sharedCurveIDs.emplace(curve->sourceID, static_cast<int>(sharedCurveIDs.size()) + 1).first;
		result->SetSharedID(found->second);
	}

	result->SetMBR();

	return result;
}

SCompositeCurve* S10XGML::CompositeCurveToSCompositeCurve(GM::CompositeCurve* compositeCurve)
{
	SCompositeCurve* result = new SCompositeCurve();

	for (auto i = compositeCurve->component.begin(); i != compositeCurve->component.end(); i++) {
		auto component = (*i);
		if (component->GetType() == GM::GeometryType::OrientableCurve) {
			auto curveSegment = OrientableCurveToSCurve((GM::OrientableCurve*)component);
			result->AddCurve(curveSegment);
		}
		else if (component->GetType() == GM::GeometryType::Curve) {
			auto curveSegment = CurveToSCurve((GM::Curve*)component);
			result->AddCurve(curveSegment);
		}
		else if (component->GetType() == GM::GeometryType::CompositeCurve) {
			auto curveSegment = CompositeCurveToSCompositeCurve((GM::CompositeCurve*)component);
			result->AddCurve(curveSegment);
		}
	}

	result->SetMBR();

	return result;
}

SSurface* S10XGML::SurfaceToSSurface(GM::Surface* surface)
{
	std::vector<LongPoint> points;
	std::vector<int> parts;

	auto result = new SSurface();

	auto exteriorRing = CompositeCurveToSCompositeCurve(surface->getExteriorRing());

	auto pointCountExteriorRing = exteriorRing->GetPointCount();
	for (auto i = 0; i < pointCountExteriorRing; i++) {
		auto x = exteriorRing->GetX(i);
		auto y = exteriorRing->GetY(i);
		
		inverseProjection(x, y);

		LongPoint pt = { (long)(x * 10000000), (long)(y * 10000000) };

		points.push_back(pt);
	}

	parts.push_back((int)points.size());
	delete exteriorRing;
	exteriorRing = nullptr;

	auto numInteriorRing = surface->getInteriorRingCount();
	for (int i = 0; i < numInteriorRing; i++) {
		auto currentInteriorRing = surface->getInteriorRing(i);

		if (currentInteriorRing) {

			auto interiorRing = CompositeCurveToSCompositeCurve(currentInteriorRing);
			auto pointCountInteriorRing = interiorRing->GetPointCount();
			
			

			for (auto _i = 0; _i < pointCountInteriorRing; _i++) {
				auto x = interiorRing->GetX(_i);
				auto y = interiorRing->GetY(_i);

				inverseProjection(x, y);

				LongPoint pt = { (long)(x * 10000000), (long)(y * 10000000) };

				points.push_back(pt);
			}
			
			parts.push_back((int)points.size());
			delete interiorRing;
			interiorRing = nullptr;
		}
	}

	result->Set(points, parts);

	return result;
}

void S10XGML::AxisIndices(bool /*srsLatitudeFirst*/, int& latIndex, int& lonIndex) const
{
	// One order for every geometry of a dataset, the same as ReadLinearRing: latitude first,
	// unless the dataset's numbers allow only longitude first. A point read by its srsName and
	// a surface read by the numbers used to put one dataset in two places.
	const bool latitudeFirst = axisOrder != AxisOrder::LongitudeFirst;
	latIndex = latitudeFirst ? 0 : 1;
	lonIndex = latitudeFirst ? 1 : 0;
}

bool S10XGML::AddCircle(pugi::xml_node& circle, GM::Curve& curve) const
{
	std::istringstream position(circle.child_value((s100namespace.namespace_gml + ":pos").c_str()));
	double first = 0;
	double second = 0;
	if (!(position >> first >> second))
	{
		return false;
	}
	int latIndex = 0;
	int lonIndex = 1;
	AxisIndices(true, latIndex, lonIndex);
	const double lat = latIndex == 0 ? first : second;
	const double lon = latIndex == 0 ? second : first;

	auto radiusNode = circle.child((s100namespace.namespace_gml + ":radius").c_str());
	double radius = radiusNode.text().as_double();
	const std::string unit = radiusNode.attribute("uom").value();
	if (unit == "km") radius *= 1000;
	else if (unit == "[nmi_i]" || unit == "NM" || unit == "nmi" || unit == "M") radius *= 1852;
	if (!(radius > 0))
	{
		return false;
	}

	// A small circle: degrees of latitude and of longitude at the centre.
	constexpr double pi = 3.14159265358979323846;
	constexpr double metresPerDegree = 111320.0;
	constexpr int steps = 72;
	const double dLat = radius / metresPerDegree;
	const double dLon = dLat / (std::max)(std::cos(lat * pi / 180), 0.01);
	for (int i = 0; i <= steps; ++i)
	{
		const double angle = 2 * pi * (i % steps) / steps;
		curve.Add(lon + dLon * std::cos(angle), lat + dLat * std::sin(angle));
	}
	return true;
}
