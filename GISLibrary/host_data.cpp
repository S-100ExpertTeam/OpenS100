#include "stdafx.h"
#include "host_data.h"
#include "S101Cell.h"
#include "F_CUCO.h"
#include "F_PTAS.h"
#include "F_CCOC.h"
#include "F_SPAS.h"
#include "F_C3IL.h"
#include "F_C2IL.h"
#include "F_C2IT.h"
#include "F_RIAS.h"
#include "F_ATTR.h"
#include "F_INAS.h"
#include "R_SurfaceRecord.h"
#include "R_PointRecord.h"
#include "R_CompositeRecord.h"
#include "R_CurveRecord.h"
#include "R_InformationRecord.h"
#include "R_FeatureRecord.h"
#include "R_MultiPointRecord.h"
#include "ATTR.h"
#include "C3IL.h"
#include "C2IL.h"
#include "CodeWithNumericCode.h"
#include "CUCO.h"
#include "SPAS.h"
#include "PTAS.h"
#include "RIAS.h"
#include "ProcessS101.h"

#include "../FeatureCatalog/FeatureCatalogue.h"

#include "../LatLonUtility/LatLonUtility.h"

#include "../LuaScriptingReference/spatial_association.h"
#include "../LuaScriptingReference/composite_curve.h"


#include "F_C3IT.h"
#include "GF_SpatialAttributeType.h"
#include "GM_Point.h"
#include "GM_MultiPoint.h"
#include "GM_Curve.h"
#include "GM_CompositeCurve.h"
#include "GM_Surface.h"

#include <boost/geometry.hpp>
#include <boost/geometry/geometries/point_xy.hpp>
#include <boost/geometry/geometries/polygon.hpp>

#include <algorithm>
#include <cctype>
#include <string_view>
#include <variant>
#include <unordered_map>
#include <iostream>
#include <sstream>
#include <fstream>
#include <map>
#include <set>
#include <stdlib.h>
#include <iomanip>
#include <cassert>

#ifdef _MSC_VER
#define _CRTDBG_MAP_ALLOC
#include <stdlib.h>
#include <crtdbg.h>
#endif

static S101Cell *cell;
static FeatureCatalogue *feature_catalog;

// Input schema data
static std::vector<std::string> s_feature_ids; // Process in input schema order.  Not strictly necessary but can aid in debugging.
static std::vector<std::string> s_information_ids;

static std::unordered_map<std::string, GF::FeatureType*> s_feature_nodes;
static std::unordered_map<std::string, GF::InformationType*> s_information_nodes;
static std::unordered_map<std::string, R_PointRecord*> s_spatial_point_nodes;
static std::unordered_map<std::string, R_MultiPointRecord*> s_spatial_mpoint_nodes;
static std::unordered_map<std::string, R_CurveRecord*> s_spatial_curve_nodes;
static std::unordered_map<std::string, R_CompositeRecord*> s_spatial_ccurve_nodes;
static std::unordered_map<std::string, R_SurfaceRecord*> s_spatial_surface_nodes;
// The geometries of a dataset that is not a cell of records (a GML dataset), by the identifier
// its features name them with. The dataset owns them.
static std::unordered_map<std::string, GM::Object*> s_spatial_gm_nodes;
// The features that use a spatial, in the order of their identifiers.
static std::unordered_map<std::string, std::set<std::string>> s_spatial_features;
// Every spatial of the dataset, in the order of its records: points, multi points, curves,
// composite curves, surfaces.
static std::vector<std::string> s_spatial_ids;

namespace bg = boost::geometry;

// What a spatial is for a spatial relation, in the coordinates of the dataset. A point is a
// multi point of one position, and a curve a line of each curve it is made of: an end that
// two of them share is then inside the composite curve, not on its boundary.
typedef bg::model::d2::point_xy<double> relate_position;
typedef bg::model::multi_point<relate_position> relate_points;
typedef bg::model::linestring<relate_position> relate_line;
typedef bg::model::multi_linestring<relate_line> relate_lines;
typedef bg::model::polygon<relate_position> relate_surface;
// The first alternative is a spatial with no geometry: one not of the dataset, or not complete.
typedef std::variant<std::monostate, relate_points, relate_lines, relate_surface> relate_geometry;

// The geometries already made for a relation: a rule asks about the same spatial many times.
static std::unordered_map<std::string, relate_geometry> s_relate_geometries;

static spatial_association get_spatial_association(PTAS* ptas);
static spatial_association get_spatial_association(CUCO* cuco);
static spatial_association get_spatial_association(RIAS* rias);

// The kind of spatial an identifier names: what is before its first bar ("Curve|12" is a Curve).
static std::string_view spatial_kind(const std::string& spatial_id)
{
	return std::string_view(spatial_id).substr(0, spatial_id.find('|'));
}

// A record by its identifier, or nothing: looking one up does not add it to the map.
template <typename Record>
static Record* find_record(const std::unordered_map<std::string, Record*>& records, const std::string& id)
{
	const auto found = records.find(id);
	return found == records.end() ? nullptr : found->second;
}

static void get_referenced_spatials(const std::string& spatial_id, std::vector<std::string> *spatials)
{
	const std::string_view kind = spatial_kind(spatial_id);

	if (kind == "Point")
	{
		auto spatial = find_record(s_spatial_point_nodes, spatial_id);

		if (spatial) {

			spatials->push_back(spatial_id);

		}
	}
	else if (kind == "MultiPoint")
	{
		auto spatial = find_record(s_spatial_mpoint_nodes, spatial_id);

		if (spatial) {

			spatials->push_back(spatial_id);

		}
	}
	else if (kind == "Curve")
	{
		auto spatial = find_record(s_spatial_curve_nodes, spatial_id);
		
		if ((spatial) &&
			(spatial->m_ptas)) {

			spatials->push_back(spatial_id);

			for (auto i = spatial->m_ptas->m_arr.begin(); i != spatial->m_ptas->m_arr.end(); i++)
			{
				auto ptas = *i;
				std::string boundaryType;
				switch (ptas->m_topi)
				{
				case 1:
					boundaryType = "Begin";
					break;
				case 2:
					boundaryType = "End";
					break;
				}
				if (boundaryType == "Begin")
					spatials->push_back(get_spatial_association(ptas).spatial_type); // (1, ptas) => 1="Point"
				else
					spatials->push_back(get_spatial_association(ptas).spatial_type);
			}
		}
	}
	else if (kind == "CompositeCurve")
	{
		auto spatial = find_record(s_spatial_ccurve_nodes, spatial_id);

		if (spatial) {
			spatials->push_back(spatial_id);

			composite_curve composite_curve;

			for (auto itorParent = spatial->m_cuco.begin(); itorParent != spatial->m_cuco.end(); itorParent++)
			{
				F_CUCO* cucoParent = *itorParent;

				for (auto itor = cucoParent->m_arr.begin(); itor != cucoParent->m_arr.end(); itor++)
				{
					CUCO* cuco = *itor;

					get_referenced_spatials(get_spatial_association(cuco).spatial_id, spatials);
				}
			}
		}
	}
	else if (kind == "Surface")
	{
		auto spatial = find_record(s_spatial_surface_nodes, spatial_id);

		if (spatial) {

			spatials->push_back(spatial_id);

			surface surface;

			for (auto itorParent = spatial->m_rias.begin(); itorParent != spatial->m_rias.end(); itorParent++)
			{
				F_RIAS* riasParent = *itorParent;
				for (auto itor = riasParent->m_arr.begin(); itor != riasParent->m_arr.end(); itor++)
				{
					RIAS* rias = *itor;
					std::string usage;

					switch (rias->m_usag)
					{
					case 1:
						usage = "Outer";
						break;
					case 2:
						usage = "Inner";
						break;
					}

					if (usage == "Outer")
					{
						get_referenced_spatials(get_spatial_association(rias).spatial_id, spatials);
					}
					else
					{
						if (!surface.interior_rings.has_value())
						{
							surface.interior_rings = std::vector<spatial_association>();
						}

						get_referenced_spatials(get_spatial_association(rias).spatial_id, spatials);
					}
				}
			}
		}
	}
}

void hd_delete()
{
	s_spatial_features.clear();
	s_spatial_ids.clear();
	s_relate_geometries.clear();
	s_spatial_gm_nodes.clear();

	s_feature_nodes.clear();
	s_information_nodes.clear();
	s_spatial_point_nodes.clear();
	s_spatial_mpoint_nodes.clear();
	s_spatial_curve_nodes.clear();
	s_spatial_ccurve_nodes.clear();
	s_spatial_surface_nodes.clear();

	s_feature_ids.clear();
}

void hd_init(S101Cell *c)
{
	// Everything of the dataset portrayed before goes: its records are not this one's.
	s_feature_ids.clear();
	s_information_ids.clear();
	s_feature_nodes.clear();
	s_information_nodes.clear();
	s_spatial_point_nodes.clear();
	s_spatial_mpoint_nodes.clear();
	s_spatial_curve_nodes.clear();
	s_spatial_ccurve_nodes.clear();
	s_spatial_surface_nodes.clear();
	s_spatial_features.clear();
	s_spatial_ids.clear();
	s_relate_geometries.clear();
	s_spatial_gm_nodes.clear();

	cell = c;

	const auto& features = cell->GetVecFeature();
	s_feature_ids.reserve(features.size());
	s_feature_nodes.reserve(features.size());
	for (auto i = features.begin(); i != features.end(); i++)
	{
		int id = (*i)->GetRCID();
		std::string sid = std::to_string(id);
		s_feature_ids.push_back(sid);
		s_feature_nodes[sid] = (*i);
	}

	const auto& informations = cell->GetVecInformation();
	for (auto i = informations.begin(); i != informations.end(); i++)
	{
		int id = (*i)->GetRCID();
		std::string sid = std::to_string(id);
		s_information_ids.push_back(sid);
		s_information_nodes[sid] = (*i);
	}

	const auto& points = cell->GetVecPoint();
	s_spatial_point_nodes.reserve(points.size());
	for (auto i = points.begin(); i != points.end(); i++)
	{
		int id = (*i)->GetRCID();
		std::string sid = "Point|" + std::to_string(id);
		s_spatial_point_nodes[sid] = (*i);
		s_spatial_ids.push_back(sid);
	}

	const auto& multiPoints = cell->GetVecMultiPoint();
	for (auto i = multiPoints.begin(); i != multiPoints.end(); i++)
	{
		int id = (*i)->GetRCID();
		std::string sid = "MultiPoint|" + std::to_string(id);
		s_spatial_mpoint_nodes[sid] = (*i);
		s_spatial_ids.push_back(sid);
	}

	const auto& curves = cell->GetVecCurve();
	s_spatial_curve_nodes.reserve(curves.size());
	for (auto i = curves.begin(); i != curves.end(); i++)
	{
		int id = (*i)->GetRCID();
		std::string sid = "Curve|" + std::to_string(id);
		s_spatial_curve_nodes[sid] = (*i);
		s_spatial_ids.push_back(sid);
	}

	const auto& compositeCurves = cell->GetVecComposite();
	for (auto i = compositeCurves.begin(); i != compositeCurves.end(); i++)
	{
		int id = (*i)->GetRCID();
		std::string sid = "CompositeCurve|" + std::to_string(id);
		s_spatial_ccurve_nodes[sid] = (*i);
		s_spatial_ids.push_back(sid);
	}

	const auto& surfaces = cell->GetVecSurface();
	for (auto i = surfaces.begin(); i != surfaces.end(); i++)
	{
		int id = (*i)->GetRCID();
		std::string sid = "Surface|" + std::to_string(id);
		s_spatial_surface_nodes[sid] = (*i);
		s_spatial_ids.push_back(sid);
	}

	// Determine which features are referenced by each spatial
	std::vector<std::string> ref_spatials;
	for (const auto& feature_id : s_feature_ids)
	{
		ref_spatials.clear();

		for (const auto& spatial : hd_get_feature_spatial_associations(feature_id))
		{
			get_referenced_spatials(spatial.spatial_id, &ref_spatials);
		}

		for (const auto& spatial : ref_spatials)
		{
			s_spatial_features[spatial].insert(feature_id);
		}
	}
}

void hd_init(S100SpatialObject* c)
{
	if (!c)
	{
		return;
	}

	if (c->getS100SpatialObjectType() == S100SpatialObjectType::S101Cell)
	{
		hd_init((S101Cell*)c);
		return;
	}

	s_feature_ids.clear();
	s_information_ids.clear();
	s_feature_nodes.clear();
	s_information_nodes.clear();
	s_spatial_point_nodes.clear();
	s_spatial_mpoint_nodes.clear();
	s_spatial_curve_nodes.clear();
	s_spatial_ccurve_nodes.clear();
	s_spatial_surface_nodes.clear();
	s_spatial_features.clear();
	s_spatial_ids.clear();
	s_relate_geometries.clear();
	s_spatial_gm_nodes.clear();

	cell = nullptr;

	for (int i = 0; i < c->GetFeatureCount(); i++)
	{
		auto feature = c->GetFeatureTypeByIndex(i);
		if (!feature)
		{
			continue;
		}

		auto id = feature->GetID();
		s_feature_ids.push_back(id);
		s_feature_nodes[id] = feature;
	}

	for (int i = 0; i < c->GetInformationCount(); i++)
	{
		auto information = c->GetInformationTypeByIndex(i);
		if (!information)
		{
			continue;
		}

		auto id = information->GetID();
		s_information_ids.push_back(id);
		s_information_nodes[id] = information;
	}

	for (const auto& feature_id : s_feature_ids)
	{
		for (const auto& spatial : hd_get_feature_spatial_associations(feature_id))
		{
			if (spatial.spatial_id.empty() || spatial.spatial_id == "None")
			{
				continue;
			}

			// The spatials of such a dataset are those its features name, each once.
			auto& users = s_spatial_features[spatial.spatial_id];
			if (users.empty())
			{
				s_spatial_ids.push_back(spatial.spatial_id);
			}
			users.insert(feature_id);

			// The geometry the feature has, or the one of the dataset it names: the identifier
			// of the geometry is what follows the bar.
			const auto feature = s_feature_nodes[feature_id];
			GM::Object* geometry = feature->spatial ? feature->spatial->GetGMGeometry() : nullptr;
			if (!geometry || geometry->GetType() == GM::GeometryType::Object)
			{
				const auto bar = spatial.spatial_id.find('|');
				geometry = bar == std::string::npos ? nullptr : c->GetGeometry(spatial.spatial_id.substr(bar + 1));
			}
			if (geometry)
			{
				s_spatial_gm_nodes[spatial.spatial_id] = geometry;
			}
		}
	}

}

std::vector<std::string>& hd_get_feature_ids()
{
	return s_feature_ids;
}

std::string hd_get_feature_code(std::string id)
{
	auto fr = s_feature_nodes.find(id);
	if (fr != s_feature_nodes.end() && fr->second)
	{
		return fr->second->GetCode();
	}
	return "";
}

static spatial_association get_spatial_association(PTAS* ptas)
{
	spatial_association sa;
	std::string primitive1 = "Point";
	sa = { primitive1, primitive1 + "|" + std::to_string(ptas->m_name.RCID) };
	return sa;
}

static spatial_association get_spatial_association(CUCO* cuco)
{
	spatial_association sa;
	std::string primitive1;

	switch (cuco->m_name.RCNM)
	{
	case 120: primitive1 = "Curve"; break;
	case 125: primitive1 = "CompositeCurve";
		break;
	default: break;//Err
	}

	std::string orientation;
	switch (cuco->m_ornt)
	{
	case 1:
		orientation = "Forward";
		break;
	case 2:
		orientation = "Reverse";
		break;
	}

	sa = { primitive1, primitive1 + "|" + std::to_string(cuco->m_name.RCID), orientation };
	return sa;
}

static spatial_association get_spatial_association(RIAS* rias)
{
	spatial_association sa;

	std::string primitive1;
	switch (rias->m_name.RCNM)
	{
		case 120: primitive1 = "Curve"; break;
		case 125: primitive1 = "CompositeCurve"; break;
		default: break;//Err
	}

	std::string orientation;

	switch (rias->m_ornt)
	{
	case 1:
		orientation = "Forward";
		break;
	case 2:
		orientation = "Reverse";
		break;
	}
	sa = { primitive1, primitive1 + "|" + std::to_string(rias->m_name.RCID), orientation };
	return sa;
}

std::vector<spatial_association> hd_get_feature_spatial_associations(std::string id)
{
	auto feature = s_feature_nodes[id];

	std::vector<spatial_association> sas;

	// A feature with no geometry has no association: one with no spatial type is not an
	// association the rules can read (they take the feature for one of primitive type None
	// when the list is empty).
	if (feature)
	{
		auto association = feature->getLuaSpatialAssociation();
		if (!association.spatial_type.empty())
		{
			sas.push_back(std::move(association));
		}
	}

	return sas;
}

static std::vector<std::string> get_simple_attribute_values(GF::ObjectType* objectType, std::string path, std::string attribute_code)
{
	return objectType->getSimpleAttributeValues(path, attribute_code);

}


//static int get_complex_attribute_count(R_FeatureRecord* fr, std::string path, std::string attribute_code)
// attribute_code : complex attribute

// example 
/*
sectorCharacteristics:1;, lightSector
sectorCharacteristics:1;lightSector:1;, sectorInformation
sectorCharacteristics:1;lightSector:1;, sectorLimit
sectorCharacteristics:1;lightSector:1;sectorLimit:1;, sectorLimitOne
sectorCharacteristics:1;lightSector:1;sectorLimit:1;, sectorLimitTwo
sectorCharacteristics:1;lightSector:2;, sectorInformation
sectorCharacteristics:1;lightSector:2;, sectorLimit
sectorCharacteristics:1;lightSector:2;sectorLimit:1;, sectorLimitOne
sectorCharacteristics:1;lightSector:2;sectorLimit:1;, sectorLimitTwo
*/

static int get_complex_attribute_count(GF::ObjectType* fr, std::string path, std::string attribute_code)
{
	return fr->getComplexAttributeCount(path, attribute_code);

}

std::vector<std::string> hd_get_feature_simple_attribute_values(std::string id, std::string path, std::string attribute_code)
{
	return get_simple_attribute_values(s_feature_nodes[id], path, attribute_code);
}

int hd_get_feature_complex_attribute_count(std::string id, std::string path, std::string attribute_code)
{
	return get_complex_attribute_count(s_feature_nodes[id], path, attribute_code);
}

std::vector<std::string>& hd_get_information_type_ids()
{
	return s_information_ids;
}

std::string hd_get_information_type_code(std::string id)
{
	auto info = s_information_nodes.find(id);
	if (info != s_information_nodes.end() && info->second)
	{
		return info->second->GetCode();
	}
	return "";
}

std::vector<std::string> hd_get_information_type_simple_attribute_values(std::string id, std::string path, std::string attribute_code)
{
	return get_simple_attribute_values(s_information_nodes[id], path, attribute_code);
}

int hd_get_information_type_complex_attribute_count(std::string id, std::string path, std::string attribute_code)
{
	return get_complex_attribute_count(s_information_nodes[id], path, attribute_code);
}

std::vector<std::string> hd_get_feature_associated_information_ids(std::string feature_id, std::string association_code, std::optional<std::string> role_code)
{
	std::vector<std::string> information_ids;

	auto feature = s_feature_nodes[feature_id];
	if (!feature) 
	{
		return information_ids;
	}

	auto iaCnt = feature->GetInformationRelationCount(); // information association count
	if (iaCnt > 0)
	{
		for (int i = 0; i < iaCnt; i++)
		{
			auto ia = feature->getInformationAssociation(i);

			if (0 == ia.GetCode().compare(association_code))
			{
				if (role_code.has_value() == true && 
					0 == role_code.value().compare(ia.GetRole()))
				{
					information_ids.push_back(ia.GetInformationID());
				}
				else if (role_code.has_value() == false)
				{
					information_ids.push_back(ia.GetInformationID());
				}
			}
		}
	}
	return information_ids;
}

std::vector<std::string> hd_get_feature_associated_feature_ids(std::string feature_id, std::string association_code, std::optional<std::string> role_code)
{
	std::vector<std::string> feature_ids;

	auto feature = s_feature_nodes[feature_id];
	if (!feature) 
	{
		return feature_ids;
	}

	auto faCnt = feature->GetFeatureRelationCount(); // feature association count
	if (faCnt > 0)
	{
		for (int i = 0; i < faCnt; i++)
		{
			auto fa = feature->getFeatureAssociation(i);

			if (0 == fa.GetCode().compare(association_code))
			{
				if (role_code.has_value() == true &&
					0 == role_code.value().compare(fa.GetRole()))
				{
					feature_ids.push_back(fa.GetFeatureID());
				}
				else if (role_code.has_value() == false)
				{
					feature_ids.push_back(fa.GetFeatureID());
				}
			}
		}
	}
	return feature_ids;
}

std::vector<std::string> hd_get_spatial_associated_information_ids(std::string spatial_id, std::string /*association_code*/, std::optional<std::string> role_code)
{
	std::vector<std::string> ret;

	int findOffset = 0;
	int splitOffset = 0;
	std::string token = "|";
	while ((splitOffset = (int)spatial_id.find(token, findOffset)) != std::string::npos)
	{
		ret.push_back(spatial_id.substr(findOffset, splitOffset - findOffset));
		findOffset = splitOffset + (int)token.length();
	}
	ret.push_back(spatial_id.substr(findOffset, spatial_id.length() - findOffset));
	std::vector<std::string> information_ids1;
	if (ret[0] == "Point")
	{
		auto spatial = s_spatial_point_nodes[spatial_id];
		if (spatial && spatial->m_inas.size() > 0)
		{
			for (auto itorParent = spatial->m_inas.begin(); itorParent != spatial->m_inas.end(); itorParent++)
			{
				F_INAS* f_inas = *itorParent;

				auto asitor = cell->m_dsgir.m_iacs->m_arr.find(f_inas->m_niac);
				auto ritor = cell->m_dsgir.m_arcs->m_arr.find(f_inas->m_narc);

				auto r_asName = asitor->second->getCodeAsString();
				auto r_roleName = ritor->second->getCodeAsString();

				if (!role_code.has_value() || r_roleName == role_code.value())
					information_ids1.push_back(std::to_string(f_inas->m_name.RCID));
			}
		}
	}
	else if (ret[0] == "MultiPoint")
	{
		auto spatial = s_spatial_mpoint_nodes[spatial_id];
		if (spatial && spatial->m_inas.size() > 0)
		{
			for (auto itorParent = spatial->m_inas.begin(); itorParent != spatial->m_inas.end(); itorParent++)
			{
				F_INAS* f_inas = *itorParent;

				auto asitor = cell->m_dsgir.m_iacs->m_arr.find(f_inas->m_niac);
				auto ritor = cell->m_dsgir.m_arcs->m_arr.find(f_inas->m_narc);

				auto r_asName = asitor->second->getCodeAsString();
				auto r_roleName = ritor->second->getCodeAsString();

				if (!role_code.has_value() || r_roleName == role_code.value())
					information_ids1.push_back(std::to_string(f_inas->m_name.RCID));
			}
		}
	}
	else if (ret[0] == "Curve")
	{
		auto spatial = s_spatial_curve_nodes[spatial_id];
		if (spatial && spatial->m_inas.size() > 0)
		{
			for (auto itorParent = spatial->m_inas.begin(); itorParent != spatial->m_inas.end(); itorParent++)
			{
				F_INAS* f_inas = *itorParent;

				auto asitor = cell->m_dsgir.m_iacs->m_arr.find(f_inas->m_niac);
				auto ritor = cell->m_dsgir.m_arcs->m_arr.find(f_inas->m_narc);

				auto r_asName = asitor->second->getCodeAsString();
				auto r_roleName = ritor->second->getCodeAsString();

				if (!role_code.has_value() || r_roleName == role_code.value())
					information_ids1.push_back(std::to_string(f_inas->m_name.RCID));
			}
		}
	}

	else if (ret[0] == "CompositeCurve")
	{
		auto spatial = s_spatial_ccurve_nodes[spatial_id];

		if (spatial && spatial->m_inas.size() > 0)
		{
			for (auto itorParent = spatial->m_inas.begin(); itorParent != spatial->m_inas.end(); itorParent++)
			{
				F_INAS* f_inas = *itorParent;

				auto asitor = cell->m_dsgir.m_iacs->m_arr.find(f_inas->m_niac);
				auto ritor = cell->m_dsgir.m_arcs->m_arr.find(f_inas->m_narc);

				auto r_asName = asitor->second->getCodeAsString();
				auto r_roleName = ritor->second->getCodeAsString();

				if (!role_code.has_value() || r_roleName == role_code.value()) {
					information_ids1.push_back(std::to_string(f_inas->m_name.RCID));
				}
			}
		}
	}

	else if (ret[0] == "Surface")
	{
		auto spatial = s_spatial_surface_nodes[spatial_id];

		if (spatial && spatial->m_inas.size() > 0)
		{
			for (auto itorParent = spatial->m_inas.begin(); itorParent != spatial->m_inas.end(); itorParent++)
			{
				F_INAS* f_inas = *itorParent;

				auto asitor = cell->m_dsgir.m_iacs->m_arr.find(f_inas->m_niac);
				auto ritor = cell->m_dsgir.m_arcs->m_arr.find(f_inas->m_narc);

				auto r_asName = asitor->second->getCodeAsString();
				auto r_roleName = ritor->second->getCodeAsString();

				if (!role_code.has_value() || r_roleName == role_code.value()) {
					information_ids1.push_back(std::to_string(f_inas->m_name.RCID));
				}
			}
		}
	}
	return information_ids1;
}

std::vector<std::string> hd_get_spatial_associated_feature_ids(std::string spatial_id)
{
	const auto found = s_spatial_features.find(spatial_id);
	if (found == s_spatial_features.end())
	{
		return {};
	}
	return std::vector<std::string>(found->second.begin(), found->second.end());
}

std::vector<std::string> hd_get_spatial_ids()
{
	return s_spatial_ids;
}

// Adds a position to a line, unless the line ends there already: the ends of a curve are
// given by its points, and may be the first and the last of its own positions as well.
static void add_position(std::vector<relate_position>* line, double x, double y)
{
	if (line->empty() || line->back().x() != x || line->back().y() != y)
	{
		line->emplace_back(x, y);
	}
}

// The position of the point at an end of a curve record, added to a line.
static void add_end_position(R_CurveRecord* curve, bool beginning, std::vector<relate_position>* line)
{
	if (!curve->m_ptas)
	{
		return;
	}

	for (const auto ptas : curve->m_ptas->m_arr)
	{
		// The topology indicator: 1 is the beginning of the curve, 2 its end, 3 both.
		if (ptas->m_topi != 3 && ptas->m_topi != (beginning ? 1 : 2))
		{
			continue;
		}

		const auto point = find_record(s_spatial_point_nodes, "Point|" + std::to_string(ptas->m_name.RCID));
		if (point && point->m_c2it)
		{
			add_position(line, point->m_c2it->m_xcoo, point->m_c2it->m_ycoo);
		}
		else if (point && point->m_c3it)
		{
			add_position(line, point->m_c3it->m_xcoo, point->m_c3it->m_ycoo);
		}
		return;
	}
}

// The curves a curve or a composite curve is made of, each a line of positions in the
// direction it is gone along, in the order they follow each other. False when a curve it
// names is not of the dataset.
static bool get_oriented_lines(const std::string& spatial_id, bool reverse, std::vector<std::vector<relate_position>>* lines, int depth = 0)
{
	// A composite curve of composite curves, not one that is part of itself.
	if (depth > 16)
	{
		return false;
	}

	const std::string_view kind = spatial_kind(spatial_id);

	if (kind == "Curve")
	{
		const auto curve = find_record(s_spatial_curve_nodes, spatial_id);
		if (!curve)
		{
			return false;
		}

		std::vector<relate_position> line;
		add_end_position(curve, true, &line);
		for (const auto c2il : curve->m_c2il)
		{
			for (const auto position : c2il->m_arr)
			{
				add_position(&line, position->m_xcoo, position->m_ycoo);
			}
		}
		add_end_position(curve, false, &line);

		if (reverse)
		{
			std::reverse(line.begin(), line.end());
		}
		lines->push_back(std::move(line));
		return true;
	}

	if (kind == "CompositeCurve")
	{
		const auto composite = find_record(s_spatial_ccurve_nodes, spatial_id);
		if (!composite)
		{
			return false;
		}

		std::vector<spatial_association> parts;
		for (const auto cucoParent : composite->m_cuco)
		{
			for (const auto cuco : cucoParent->m_arr)
			{
				parts.push_back(get_spatial_association(cuco));
			}
		}

		// Gone along backwards, its curves come in the opposite order, each the other way.
		if (reverse)
		{
			std::reverse(parts.begin(), parts.end());
		}

		for (const auto& part : parts)
		{
			const bool partReverse = part.orientation == "Reverse";
			if (!get_oriented_lines(part.spatial_id, partReverse != reverse, lines, depth + 1))
			{
				return false;
			}
		}
		return true;
	}

	return false;
}

// The ring a curve or a composite curve closes, added to a ring of a surface.
static bool get_ring(const spatial_association& boundary, relate_surface::ring_type* ring)
{
	std::vector<std::vector<relate_position>> lines;
	const bool reverse = boundary.orientation == "Reverse";
	if (!get_oriented_lines(boundary.spatial_id, reverse, &lines))
	{
		return false;
	}

	std::vector<relate_position> positions;
	for (const auto& line : lines)
	{
		for (const auto& position : line)
		{
			add_position(&positions, position.x(), position.y());
		}
	}

	ring->assign(positions.begin(), positions.end());
	return ring->size() >= 3;
}

// The curves a curve of a GML dataset is made of, each a line of positions as it is written.
static void get_gm_lines(GM::OrientableCurve* curve, std::vector<std::vector<relate_position>>* lines, int depth = 0)
{
	if (!curve || depth > 16)
	{
		return;
	}

	const auto type = curve->GetType();

	if (type == GM::GeometryType::Curve)
	{
		std::vector<relate_position> line;
		for (auto& segment : static_cast<GM::Curve*>(curve)->segment)
		{
			for (auto& position : segment.controlPoints)
			{
				add_position(&line, position.GetX(), position.GetY());
			}
		}
		lines->push_back(std::move(line));
	}
	else if (type == GM::GeometryType::CompositeCurve)
	{
		for (const auto component : static_cast<GM::CompositeCurve*>(curve)->component)
		{
			get_gm_lines(component, lines, depth + 1);
		}
	}
}

static bool same_position(const relate_position& a, const relate_position& b)
{
	return a.x() == b.x() && a.y() == b.y();
}

// The ring a curve of a GML dataset closes. Its curves follow each other, and each is taken
// in the direction that goes on from the end of the one before.
static bool get_gm_ring(GM::Ring* boundary, relate_surface::ring_type* ring)
{
	std::vector<std::vector<relate_position>> lines;
	get_gm_lines(boundary, &lines);
	lines.erase(std::remove_if(lines.begin(), lines.end(), [](const auto& line) { return line.empty(); }), lines.end());

	std::vector<relate_position> positions;
	for (size_t i = 0; i < lines.size(); i++)
	{
		auto& line = lines[i];

		if (!positions.empty())
		{
			if (!same_position(positions.back(), line.front()) && same_position(positions.back(), line.back()))
			{
				std::reverse(line.begin(), line.end());
			}
		}
		else if (i + 1 < lines.size())
		{
			// The first one ends where the second begins or ends.
			const auto& next = lines[i + 1];
			const bool endMeets = same_position(line.back(), next.front()) || same_position(line.back(), next.back());
			const bool beginningMeets = same_position(line.front(), next.front()) || same_position(line.front(), next.back());
			if (!endMeets && beginningMeets)
			{
				std::reverse(line.begin(), line.end());
			}
		}

		for (const auto& position : line)
		{
			add_position(&positions, position.x(), position.y());
		}
	}

	ring->assign(positions.begin(), positions.end());
	return ring->size() >= 3;
}

// What a geometry of a GML dataset is for a spatial relation.
static relate_geometry make_relate_geometry(GM::Object* geometry)
{
	switch (geometry->GetType())
	{
	case GM::GeometryType::Point:
	{
		auto point = static_cast<GM::Point*>(geometry);
		relate_points points;
		points.emplace_back(point->getX(), point->getY());
		return points;
	}
	case GM::GeometryType::MultiPoint:
	{
		relate_points points;
		for (auto& position : static_cast<GM::MultiPoint*>(geometry)->position)
		{
			points.emplace_back(position.GetX(), position.GetY());
		}
		if (!points.empty())
		{
			return points;
		}
		break;
	}
	case GM::GeometryType::Curve:
	case GM::GeometryType::CompositeCurve:
	{
		std::vector<std::vector<relate_position>> parts;
		get_gm_lines(static_cast<GM::OrientableCurve*>(geometry), &parts);

		relate_lines lines;
		for (const auto& part : parts)
		{
			if (part.size() >= 2)
			{
				lines.emplace_back(part.begin(), part.end());
			}
		}
		if (!lines.empty())
		{
			return lines;
		}
		break;
	}
	case GM::GeometryType::Surface:
	{
		auto gmSurface = static_cast<GM::Surface*>(geometry);
		relate_surface surface;
		if (!get_gm_ring(gmSurface->getExteriorRing(), &surface.outer()))
		{
			break;
		}
		for (int i = 0; i < gmSurface->getInteriorRingCount(); i++)
		{
			relate_surface::ring_type ring;
			if (!get_gm_ring(gmSurface->getInteriorRing(i), &ring))
			{
				return std::monostate();
			}
			surface.inners().push_back(std::move(ring));
		}
		bg::correct(surface);
		return surface;
	}
	default:
		break;
	}

	return std::monostate();
}

static relate_geometry make_relate_geometry(const std::string& spatial_id)
{
	if (const auto geometry = find_record(s_spatial_gm_nodes, spatial_id))
	{
		return make_relate_geometry(geometry);
	}

	const std::string_view kind = spatial_kind(spatial_id);

	if (kind == "Point")
	{
		const auto point = find_record(s_spatial_point_nodes, spatial_id);
		relate_points points;
		if (point && point->m_c2it)
		{
			points.emplace_back(point->m_c2it->m_xcoo, point->m_c2it->m_ycoo);
		}
		else if (point && point->m_c3it)
		{
			points.emplace_back(point->m_c3it->m_xcoo, point->m_c3it->m_ycoo);
		}

		if (!points.empty())
		{
			return points;
		}
	}
	else if (kind == "MultiPoint")
	{
		const auto multiPoint = find_record(s_spatial_mpoint_nodes, spatial_id);
		relate_points points;
		if (multiPoint)
		{
			for (const auto c2il : multiPoint->m_c2il)
			{
				for (const auto position : c2il->m_arr)
				{
					points.emplace_back(position->m_xcoo, position->m_ycoo);
				}
			}
			for (const auto c3il : multiPoint->m_c3il)
			{
				for (const auto position : c3il->m_arr)
				{
					points.emplace_back(position->m_xcoo, position->m_ycoo);
				}
			}
		}

		if (!points.empty())
		{
			return points;
		}
	}
	else if (kind == "Curve" || kind == "CompositeCurve")
	{
		std::vector<std::vector<relate_position>> parts;
		relate_lines lines;
		if (get_oriented_lines(spatial_id, false, &parts))
		{
			for (const auto& part : parts)
			{
				// A curve of one position is no line.
				if (part.size() >= 2)
				{
					lines.emplace_back(part.begin(), part.end());
				}
			}
		}

		if (!lines.empty())
		{
			return lines;
		}
	}
	else if (kind == "Surface")
	{
		const auto record = find_record(s_spatial_surface_nodes, spatial_id);
		if (record)
		{
			relate_surface surface;
			bool exterior = false;

			for (const auto riasParent : record->m_rias)
			{
				for (const auto rias : riasParent->m_arr)
				{
					// The usage indicator: 1 is the exterior ring, 2 an interior one.
					if (rias->m_usag == 1 && !exterior)
					{
						if (!get_ring(get_spatial_association(rias), &surface.outer()))
						{
							return std::monostate();
						}
						exterior = true;
					}
					else if (rias->m_usag == 2)
					{
						relate_surface::ring_type ring;
						if (!get_ring(get_spatial_association(rias), &ring))
						{
							return std::monostate();
						}
						surface.inners().push_back(std::move(ring));
					}
				}
			}

			if (exterior)
			{
				// Closes the rings and turns them the way the relation expects.
				bg::correct(surface);
				return surface;
			}
		}
	}

	return std::monostate();
}

static const relate_geometry& get_relate_geometry(const std::string& spatial_id)
{
	auto found = s_relate_geometries.find(spatial_id);
	if (found == s_relate_geometries.end())
	{
		found = s_relate_geometries.emplace(spatial_id, make_relate_geometry(spatial_id)).first;
	}
	return found->second;
}

bool hd_spatial_relate(std::string spatial_id1, std::string spatial_id2, std::string intersection_pattern_matrix)
{
	// The pattern is the nine cells of the DE-9IM matrix, each one of T, F, *, 0, 1, 2.
	if (intersection_pattern_matrix.size() != 9)
	{
		return false;
	}
	for (auto& cell_pattern : intersection_pattern_matrix)
	{
		cell_pattern = static_cast<char>(std::toupper(static_cast<unsigned char>(cell_pattern)));
		if (std::string_view("TF*012").find(cell_pattern) == std::string_view::npos)
		{
			return false;
		}
	}

	// The geometry of the first is copied: the second may move the map it is kept in.
	const relate_geometry geometry1 = get_relate_geometry(spatial_id1);
	const relate_geometry& geometry2 = get_relate_geometry(spatial_id2);

	try
	{
		const bg::de9im::mask mask(intersection_pattern_matrix.c_str());

		return std::visit([&mask](const auto& first, const auto& second) -> bool
			{
				typedef std::decay_t<decltype(first)> first_type;
				typedef std::decay_t<decltype(second)> second_type;

				if constexpr (std::is_same_v<first_type, std::monostate> || std::is_same_v<second_type, std::monostate>)
				{
					return false;
				}
				else
				{
					return bg::relate(first, second, mask);
				}
			}, geometry1, geometry2);
	}
	catch (const std::exception&)
	{
		// A geometry the relation cannot be worked out for (a ring that crosses itself).
		return false;
	}
}

spatial_type hd_get_spatial_type(std::string spatial_id)
{
	const std::string_view spatial_type = spatial_kind(spatial_id);

	if (spatial_type == "Point")
		return spatial_type::point;
	else if (spatial_type == "MultiPoint")
		return spatial_type::multi_point;
	else if (spatial_type == "Curve")
		return spatial_type::curve;
	else if (spatial_type == "CompositeCurve")
		return spatial_type::composite_curve;
	else if (spatial_type == "Surface")
		return spatial_type::surface;

	assert(false);
	return spatial_type::unknown;
}

static point get_point(F_C2IT *coordinate)
{
	point point;

	if (coordinate)
	{
		point =
		{
			std::to_string(coordinate->m_xcoo),
			std::to_string(coordinate->m_ycoo)
		};
	}
	else
	{
		assert(false);
	}
	return point;
}

static point get_point(C3IL *coordinate)
{
	point point;
	if (!coordinate)
	{
		return point;
	}

	double x = coordinate->m_xcoo / (double)cell->m_dsgir.m_dssi.m_cmfx;
	double y = coordinate->m_ycoo / (double)cell->m_dsgir.m_dssi.m_cmfy;
	double z = coordinate->m_zcoo / (double)cell->m_dsgir.m_dssi.m_cmfz;

	std::wstringstream sstreamVal;
	sstreamVal.setf(std::ios::fixed);
	sstreamVal.setf(std::ios::showpoint);

	sstreamVal.precision(7);
	sstreamVal << x;
	std::wstring wsx = sstreamVal.str();
	std::string sx;
	sx.assign(wsx.begin(), wsx.end());
	sstreamVal.str(L"");

	sstreamVal << y;
	std::wstring wsy = sstreamVal.str();
	std::string sy;
	sy.assign(wsy.begin(), wsy.end());
	sstreamVal.str(L"");

	sstreamVal.precision(2);
	sstreamVal << z;
	std::wstring wsz = sstreamVal.str();
	std::string sz;
	sz.assign(wsz.begin(), wsz.end());
	sstreamVal.str(L"");

	point =
	{
		sx,
		sy,
		sz
	};
	return point;
}

point hd_get_point(std::string spatial_id)
{
	auto spatial = s_spatial_point_nodes[spatial_id];
	if (spatial) {
		auto coordinate = spatial->m_c2it;
		return get_point(coordinate);
	}
	
	return point();
}

multipoint hd_get_multipoint(std::string spatial_id)
{
	multipoint multipoint;
	auto spatial = s_spatial_mpoint_nodes[spatial_id];

	if (spatial) {
		for (auto itor = spatial->m_c3il.begin(); itor != spatial->m_c3il.end(); itor++)
		{
			F_C3IL* c3il = *itor;
			for (auto _itor = c3il->m_arr.begin(); _itor != c3il->m_arr.end(); _itor++)
			{
				C3IL* _c3il = *_itor;
				multipoint.points.push_back(get_point(_c3il));
			}
		}
	}
	return multipoint;
}
 
curve hd_get_curve(std::string spatial_id)
{
	curve curve;

	auto spatial = s_spatial_curve_nodes[spatial_id];

	if (spatial) {
		for (auto i = spatial->m_ptas->m_arr.begin(); i != spatial->m_ptas->m_arr.end(); i++)
		{
			auto ptas = *i;
			// The topology indicator: 1 is the beginning of the curve, 2 its end, 3 both (a
			// closed curve has one point for its two ends).
			if (ptas->m_topi == 1 || ptas->m_topi == 3)
				curve.start_point = get_spatial_association(ptas);
			if (ptas->m_topi != 1)
				curve.end_point = get_spatial_association(ptas);
		}

		for (auto itorParent = spatial->m_c2il.begin(); itorParent != spatial->m_c2il.end(); itorParent++)
		{
			F_C2IL* c2il = *itorParent;

			curve_segment curve_segment;

			curve_segment.interpolation = "Loxodromic";
			for (auto itor = c2il->m_arr.begin(); itor != c2il->m_arr.end(); itor++)
			{
				C2IL* ic2d = *itor;
				curve_segment.control_points.push_back({ std::to_string(ic2d->m_xcoo), std::to_string(ic2d->m_ycoo) });
			}

			curve.segments.push_back(curve_segment);
		}
	}
	return curve;
}

composite_curve hd_get_composite_curve(std::string spatial_id)
{
	composite_curve composite_curve;

	auto spatial = s_spatial_ccurve_nodes[spatial_id];

	if (spatial) {
		for (auto itorParent = spatial->m_cuco.begin(); itorParent != spatial->m_cuco.end(); itorParent++)
		{
			F_CUCO* cucoParent = *itorParent;

			std::string spatialType;

			for (auto itor = cucoParent->m_arr.begin(); itor != cucoParent->m_arr.end(); itor++)
			{
				CUCO* cuco = *itor;

				composite_curve.curve_associations.push_back(get_spatial_association(cuco));
			}
		}
	}
	return composite_curve;
}

surface hd_get_surface(std::string spatial_id)
{
	surface surface;

	auto spatial = s_spatial_surface_nodes[spatial_id];

	if (spatial) {
		for (auto itorParent = spatial->m_rias.begin(); itorParent != spatial->m_rias.end(); itorParent++)
		{
			F_RIAS* riasParent = *itorParent;
			for (auto itor = riasParent->m_arr.begin(); itor != riasParent->m_arr.end(); itor++)
			{
				RIAS* rias = *itor;
				std::string usage;

				switch (rias->m_usag)
				{
				case 1:
					usage = "Outer";
					break;
				case 2:
					usage = "Inner";
					break;
				}

				if (usage == "Outer")
				{
					surface.exterior_ring = get_spatial_association(rias);
				}
				else
				{
					if (!surface.interior_rings.has_value())
						surface.interior_rings = std::vector<spatial_association>();

					surface.interior_rings.value().push_back(get_spatial_association(rias));
				}
			}
		}
	}
	return surface;
}
