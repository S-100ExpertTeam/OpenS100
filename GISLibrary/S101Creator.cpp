#include "stdafx.h"
#include "../GeoMetryLibrary/TextCodec.h"
#include "S101Creator.h"
#include "S101Cell.h"
#include "S100Layer.h"
#include "R_FeatureRecord.h"
#include "R_InformationRecord.h"
#include "R_PointRecord.h"
#include "R_MultiPointRecord.h"
#include "R_CurveRecord.h"
#include "R_CompositeRecord.h"
#include "R_SurfaceRecord.h"
#include "ATTR.h"
#include "F_ATTR.h"
#include "F_PTAS.h"
#include "F_SPAS.h"
#include "F_FASC.h"
#include "F_MASK.h"
#include "F_SEGH.h"
#include "F_C2IL.h"
#include "F_CUCO.h"
#include "F_RIAS.h"
#include "F_FASC.h"
#include "C2IL.h"
#include "PTAS.h"
#include "CUCO.h"
#include "RIAS.h"
#include "SPAS.h"
#include "SPoint.h"
#include "SMultiPoint.h"
#include "SCompositeCurve.h"
#include "SSurface.h"

#include "../FeatureCatalog/FeatureCatalogue.h"

#include <set>

S101Creator::S101Creator(S101Cell* enc)
{
	Set(enc->GetFC(), enc);
}

S101Creator::S101Creator(FeatureCatalogue* fc, S101Cell* enc)
{
	Set(fc, enc);
}

S101Creator::~S101Creator()
{

}

void S101Creator::Set(FeatureCatalogue* _fc, S101Cell* _enc)
{
	SetFC(_fc);
	SetENC(_enc);
}

void S101Creator::SetFC(FeatureCatalogue* _fc)
{
	this->fc = _fc;
}

void S101Creator::SetENC(S101Cell* _enc)
{
	this->enc = _enc;
	if (_enc && _enc->m_pLayer)
	{
		this->layer = (S100Layer*)_enc->m_pLayer;
	}
}

S101Cell* S101Creator::CreateENC(std::wstring name)
{
	auto result = new S101Cell();
	enc = result;

	enc->m_dsgir.m_dsid.m_dsnm = name.c_str();

	result->SetFileName(name);

	return result;
}

S100Layer* S101Creator::CreateLayer(std::string name, FeatureCatalogue* _fc, PortrayalCatalogue* pc)
{
	auto wname = pugi::as_wide(name);
	return CreateLayer(wname, _fc, pc);
}

S100Layer* S101Creator::CreateLayer(std::wstring name, FeatureCatalogue* _fc, PortrayalCatalogue* pc)
{
	auto result = new S100Layer(_fc, pc);

	enc = CreateENC(name);

	Set(_fc, enc);

	result->m_spatialObject = enc;
	enc->m_pLayer = result;

	enc->SetAllNumericCode(_fc);

	return result;
}

R_FeatureRecord* S101Creator::AddFeature(std::string code)
{
	auto wcode = pugi::as_wide(code);
	return AddFeature(wcode);
}

R_FeatureRecord* S101Creator::AddFeature(std::wstring code)
{
	auto featureType = fc->GetFeatureType(code);
	if (featureType)
	{
		R_FeatureRecord* featureRecord = new R_FeatureRecord();

		// FRID
		auto recordName = NewFeatureRecordName();
		int NFTC = enc->m_dsgir.GetFeatureTypeCode(code);
		F_FRID FRID(recordName, NFTC);
		featureRecord->m_frid = FRID;

		// FOID
		F_FOID FOID(280, 1, 1);
		featureRecord->m_foid = FOID;
		
		AddDefaultChildAttributes(featureRecord);

		enc->InsertFeatureRecord(FRID.m_name.GetName(), featureRecord);

		return featureRecord;
	}
	
	return nullptr;
}

R_FeatureRecord* S101Creator::AddFeature(R_FeatureRecord* feature)
{
	if (feature) {
		auto newFeatureRecord = new R_FeatureRecord(*feature);

		auto newRecordName = NewFeatureRecordName();
		newFeatureRecord->SetRCID(newRecordName.RCID);
	}

	return feature;
}

R_InformationRecord* S101Creator::AddInformation(std::string code)
{
	auto wcode = pugi::as_wide(code);
	return AddInformation(wcode);
}

R_InformationRecord* S101Creator::AddInformation(std::wstring code)
{
	auto informationType = fc->GetInformationType(code);
	if (informationType)
	{
		R_InformationRecord* informationRecord = new R_InformationRecord();

		// FRID
		auto recordName = NewInformationRecordName();
		int NFTC = enc->m_dsgir.GetInformationTypeCode(code);
		F_IRID IRID(recordName, NFTC);
		informationRecord->m_irid = IRID;

		enc->InsertInformationRecord(IRID.m_name.GetName(), informationRecord);

		return informationRecord;
	}

	return nullptr;
}

bool S101Creator::DeleteFeature(int rcid)
{
	RecordName featureRecordName(100, rcid);
	auto key = featureRecordName.GetName();
	auto featureRecord = enc->GetFeatureRecord(key);
	if (featureRecord)
	{
		// The spatial records of the feature go with it, where no other feature uses them.
		const auto spatialRecords = enc->SpatialRecordsOf(featureRecord);
		enc->RemoveFeatureRecord(key);
		enc->RemoveUnusedSpatialRecords(spatialRecords);

		auto vecFeature = enc->GetVecFeature();
		for (auto i = vecFeature.begin(); i != vecFeature.end(); i++)
		{
			auto fr = (*i);
			bool pointedAtIt = false;
			for (auto j = fr->m_fasc.begin(); j != fr->m_fasc.end(); )
			{
				if (key == (*j)->m_name.GetName())
				{
					delete (*j);
					j = fr->m_fasc.erase(j);
					pointedAtIt = true;
				}
				else
				{
					j++;
				}
			}
			if (pointedAtIt)
			{
				enc->RebuildAssociations(fr);
			}
		}

		return true;
	}

	return false;
}

ATTR* S101Creator::AddSimpleAttribute(R_FeatureRecord* feature, std::string code, std::string value)
{
	auto wcode = pugi::as_wide(code);
	auto wvalue = s100::text::ToWide(value);

	return AddSimpleAttribute(feature, wcode, wvalue);
}

ATTR* S101Creator::AddSimpleAttribute(R_FeatureRecord* feature, std::wstring code, std::wstring value)
{
	auto attribute = fc->GetSimpleAttribute(code);

	if (attribute)
	{
		if (0 == feature->m_attr.size())
		{
			feature->m_attr.push_back(new F_ATTR());
		}

		auto attributeList = feature->m_attr.front();

		auto attr = new ATTR();
		attributeList->Insert(attr);

		attr->m_natc = enc->m_dsgir.GetAttributeCode(code);
		attr->m_atix = GetATIXofNewRootAttribute(feature, attr->m_natc);
		attr->m_paix = 0;
		attr->m_atin = 1;
		attr->m_atvl = value.c_str();

		return attr;
	}

	return nullptr;
}

ATTR* S101Creator::AddSimpleAttribute(R_InformationRecord* information, std::string code, std::string value)
{
	auto wcode = pugi::as_wide(code);
	auto wvalue = s100::text::ToWide(value);
	return AddSimpleAttribute(information, wcode, wvalue);
}

ATTR* S101Creator::AddSimpleAttribute(R_InformationRecord* information, std::wstring code, std::wstring value)
{
	auto attribute = fc->GetSimpleAttribute(code);
	if (attribute)
	{
		if (0 == information->m_attr.size())
		{
			information->m_attr.push_back(new F_ATTR());
		}

		auto attributeList = information->m_attr.front();

		auto attr = new ATTR();
		attributeList->Insert(attr);

		attr->m_natc = enc->m_dsgir.GetAttributeCode(code);
		attr->m_atix = GetATIXofNewRootAttribute(information, attr->m_natc);
		attr->m_paix = 0;
		attr->m_atin = 1;
		attr->m_atvl = value.c_str();

		return attr;
	}

	return nullptr;
}

ATTR* S101Creator::AddSimpleAttribute(R_FeatureRecord* feature, ATTR* parentATTR, std::string code, std::string value)
{
	auto wcode = pugi::as_wide(code);
	auto wvalue = s100::text::ToWide(value);
	return AddSimpleAttribute(feature, parentATTR, wcode, wvalue);
}

ATTR* S101Creator::AddSimpleAttribute(R_FeatureRecord* feature, ATTR* parentATTR, std::wstring code, std::wstring value)
{
	if (parentATTR == nullptr)
	{
		return AddSimpleAttribute(feature, code, value);
	}

	int parentAttributeIndex = feature->GetAttributeIndex(parentATTR);
	if (parentAttributeIndex == 0)
	{
		return nullptr;
	}

	auto attribute = fc->GetSimpleAttribute(code);
	if (attribute)
	{
		auto attributeList = feature->m_attr.front();

		auto attr = new ATTR();
		attributeList->Insert(attr);

		attr->m_natc = enc->m_dsgir.GetAttributeCode(code);
		attr->m_atix = GetATIXofNewChildAttribute(feature, parentATTR, attr->m_natc);
		attr->m_paix = parentAttributeIndex;
		attr->m_atin = 1;
		attr->m_atvl = value.c_str();

		return attr;
	}

	return nullptr;
}

ATTR* S101Creator::AddSimpleAttribute(R_InformationRecord* information, ATTR* parentATTR, std::string code, std::string value)
{
	auto wcode = pugi::as_wide(code);
	auto wvalue = s100::text::ToWide(value);
	return AddSimpleAttribute(information, parentATTR, wcode, wvalue);
}

ATTR* S101Creator::AddSimpleAttribute(R_InformationRecord* information, ATTR* parentATTR, std::wstring code, std::wstring value)
{
	if (parentATTR == nullptr)
	{
		return AddSimpleAttribute(information, code, value);
	}

	int parentAttributeIndex = information->GetAttributeIndex(parentATTR);
	if (parentAttributeIndex == 0)
	{
		return nullptr;
	}

	auto attribute = fc->GetSimpleAttribute(code);
	if (attribute)
	{
		auto attributeList = information->m_attr.front();

		auto attr = new ATTR();
		attributeList->Insert(attr);

		attr->m_natc = enc->m_dsgir.GetAttributeCode(code);
		attr->m_atix = GetATIXofNewChildAttribute(information, parentATTR, attr->m_natc);
		attr->m_paix = parentAttributeIndex;
		attr->m_atin = 1;
		attr->m_atvl = value.c_str();

		return attr;
	}

	return nullptr;
}

ATTR* S101Creator::AddComplexAttribute(R_FeatureRecord* feature, std::string code)
{
	auto wcode = pugi::as_wide(code);
	return AddComplexAttribute(feature, wcode);
}

ATTR* S101Creator::AddComplexAttribute(R_FeatureRecord* feature, std::wstring code)
{
	auto attribute = fc->GetComplexAttribute(code);

	if (attribute)
	{
		if (0 == feature->m_attr.size())
		{
			feature->m_attr.push_back(new F_ATTR());
		}

		auto attributeList = feature->m_attr.front();

		auto attr = new ATTR();
		attributeList->Insert(attr);

		attr->m_natc = enc->m_dsgir.GetAttributeCode(code);
		attr->m_atix = GetATIXofNewRootAttribute(feature, attr->m_natc);
		attr->m_paix = 0;
		attr->m_atin = 1;
		attr->m_atvl = L"";

		return attr;
	}

	return nullptr;
}

ATTR* S101Creator::AddComplexAttribute(R_InformationRecord* information, std::string code)
{
	auto wcode = pugi::as_wide(code);
	return AddComplexAttribute(information, wcode);
}

ATTR* S101Creator::AddComplexAttribute(R_InformationRecord* information, std::wstring code)
{
	auto attribute = fc->GetComplexAttribute(code);
	if (attribute)
	{
		if (0 == information->m_attr.size())
		{
			information->m_attr.push_back(new F_ATTR());
		}

		auto attributeList = information->m_attr.front();

		auto attr = new ATTR();
		attributeList->Insert(attr);

		attr->m_natc = enc->m_dsgir.GetAttributeCode(code);
		attr->m_atix = GetATIXofNewRootAttribute(information, attr->m_natc);
		attr->m_paix = 0;
		attr->m_atin = 1;
		attr->m_atvl = L"";

		return attr;
	}

	return nullptr;
}

ATTR* S101Creator::AddComplexAttribute(R_FeatureRecord* feature, ATTR* parentATTR, std::string code)
{
	auto wcode = pugi::as_wide(code);
	return AddComplexAttribute(feature, parentATTR, wcode);
}

ATTR* S101Creator::AddComplexAttribute(R_FeatureRecord* feature, ATTR* parentATTR, std::wstring code)
{
	if (parentATTR == nullptr)
	{
		return AddComplexAttribute(feature, code);
	}

	int parentAttributeIndex = feature->GetAttributeIndex(parentATTR);
	if (parentAttributeIndex == 0)
	{
		return nullptr;
	}

	auto attribute = fc->GetComplexAttribute(code);
	if (attribute)
	{
		auto attributeList = feature->m_attr.front();

		auto attr = new ATTR();
		attributeList->Insert(attr);

		attr->m_natc = enc->m_dsgir.GetAttributeCode(code);
		attr->m_atix = GetATIXofNewChildAttribute(feature, parentATTR, attr->m_natc);
		attr->m_paix = parentAttributeIndex;
		attr->m_atin = 1;
		attr->m_atvl = L"";

		return attr;
	}

	return nullptr;
}

ATTR* S101Creator::AddComplexAttribute(R_InformationRecord* information, ATTR* parentATTR, std::string code)
{
	auto wcode = pugi::as_wide(code);
	return AddComplexAttribute(information, parentATTR, wcode);
}

ATTR* S101Creator::AddComplexAttribute(R_InformationRecord* information, ATTR* parentATTR, std::wstring code)
{
	if (parentATTR == nullptr)
	{
		return AddComplexAttribute(information, code);
	}

	int parentAttributeIndex = information->GetAttributeIndex(parentATTR);
	if (parentAttributeIndex == 0)
	{
		return nullptr;
	}

	auto attribute = fc->GetComplexAttribute(code);
	if (attribute)
	{
		auto attributeList = information->m_attr.front();

		auto attr = new ATTR();
		attributeList->Insert(attr);

		attr->m_natc = enc->m_dsgir.GetAttributeCode(code);
		attr->m_atix = GetATIXofNewChildAttribute(information, parentATTR, attr->m_natc);
		attr->m_paix = parentAttributeIndex;
		attr->m_atin = 1;
		attr->m_atvl = L"";

		return attr;
	}

	return nullptr;
}

SGeometry* S101Creator::SetGeometry(R_FeatureRecord* feature, SGeometryType type, unsigned char* value, int size)
{
	if (type == SGeometryType::Point)
	{
		return SetPointGeometry(feature, value, size);
	}
	else if (type == SGeometryType::CompositeCurve)
	{
		return SetCompositeCurveGeometry(feature, value, size);
	}
	else if (type == SGeometryType::Surface)
	{
		return SetSurfaceGeometry(feature, value, size);
	}
	else if (type == SGeometryType::MultiPoint)
	{
		return SetMultiPointGeometry(feature, value, size);
	}
	else if (type == SGeometryType::Curve)
	{
		return SetCurveGeometry(feature, value, size);
	}

	return nullptr;
}

SGeometry* S101Creator::SetPointGeometry(R_FeatureRecord* feature, unsigned char* value, int size)
{
	if (feature->geometry == nullptr)
	{
		feature->geometry = new SPoint();
	}

	feature->geometry->ImportFromWkb(value, size);
	
	auto geometry = (SPoint*)feature->geometry;
	
	auto vectorRecord = ConvertInsertVectorRecord(geometry);

	feature->SetVectorRecord(vectorRecord);

	return feature->geometry;
}

SGeometry* S101Creator::SetMultiPointGeometry(R_FeatureRecord* feature, unsigned char* value, int size)
{
	if (feature->geometry == nullptr)
	{
		feature->geometry = new SMultiPoint();
	}

	feature->geometry->ImportFromWkb(value, size);

	auto geometry = (SMultiPoint*)feature->geometry;

	auto vectorRecord = ConvertInsertVectorRecord(geometry);

	feature->SetVectorRecord(vectorRecord);

	return feature->geometry;
}

SGeometry* S101Creator::SetCurveGeometry(R_FeatureRecord* feature, unsigned char* value, int size)
{
	if (feature->geometry == nullptr)
	{
		feature->geometry = new SCurve();
	}

	feature->geometry->ImportFromWkb(value, size);

	auto geometry = (SCurve*)feature->geometry;

	auto vectorRecord = ConvertInsertVectorRecord(geometry);

	feature->SetVectorRecord(vectorRecord);

	((SCurve*)feature->geometry)->SetRCID(vectorRecord->GetRCID());

	return feature->geometry;
}

SGeometry* S101Creator::SetCompositeCurveGeometry(R_FeatureRecord* feature, unsigned char* value, int size)
{
	if (feature->geometry == nullptr)
	{
		feature->geometry = new SCompositeCurve();
	}

	feature->geometry->ImportFromWkb(value, size);

	auto geometry = (SCompositeCurve*)feature->geometry;

	auto vectorRecord = ConvertInsertVectorRecord(geometry);

	feature->SetVectorRecord(vectorRecord);

	return feature->geometry;
}

SGeometry* S101Creator::SetSurfaceGeometry(R_FeatureRecord* feature, unsigned char* value, int size)
{
	if (feature->geometry == nullptr)
	{
		feature->geometry = new SSurface();
	}

	feature->geometry->ImportFromWkb(value, size);

	auto geometry = (SSurface*)feature->geometry;

	auto vectorRecord = ConvertInsertVectorRecord(geometry);

	feature->SetVectorRecord(vectorRecord);

	return feature->geometry;
}

RecordName S101Creator::NewFeatureRecordName()
{
	std::set<int> RCIDs;
	auto item = enc->GetVecFeature();

	for (auto i = item.begin(); i != item.end(); i++)
	{
		RCIDs.insert((*i)->GetRCID());
	}

	if (RCIDs.size() > 0)
	{
		auto RCID = *std::prev(RCIDs.end()) + 1;
		return RecordName(GISLibrary::RCNM::FeatureType, RCID);
	}

	return RecordName(GISLibrary::RCNM::FeatureType, 1);
}

RecordName S101Creator::NewInformationRecordName()
{
	std::set<int> RCIDs;
	auto item = enc->GetVecInformation();

	for (auto i = item.begin(); i != item.end(); i++)
	{
		RCIDs.insert((*i)->GetRCID());
	}

	if (RCIDs.size() > 0)
	{
		auto RCID = *std::prev(RCIDs.end()) + 1;
		return RecordName(GISLibrary::RCNM::InformationType, RCID);
	}

	return RecordName(GISLibrary::RCNM::InformationType, 1);
}

RecordName S101Creator::NewPointRecordName()
{
	std::set<int> RCIDs;
	auto item = enc->GetVecPoint();

	for (auto i = item.begin(); i != item.end(); i++)
	{
		RCIDs.insert((*i)->GetRCID());
	}

	if (RCIDs.size() > 0)
	{
		auto RCID = *std::prev(RCIDs.end()) + 1;
		return RecordName(GISLibrary::RCNM::Point, RCID);
	}

	return RecordName(GISLibrary::RCNM::Point, 1);
}

RecordName S101Creator::NewMultiPointRecordName()
{
	std::set<int> RCIDs;
	auto item = enc->GetVecMultiPoint();

	for (auto i = item.begin(); i != item.end(); i++)
	{
		RCIDs.insert((*i)->GetRCID());
	}

	if (RCIDs.size() > 0)
	{
		auto RCID = *std::prev(RCIDs.end()) + 1;
		return RecordName(GISLibrary::RCNM::MultiPoint, RCID);
	}

	return RecordName(GISLibrary::RCNM::MultiPoint, 1);
}

RecordName S101Creator::NewCurveRecordName()
{
	std::set<int> RCIDs;
	auto item = enc->GetVecCurve();

	for (auto i = item.begin(); i != item.end(); i++)
	{
		RCIDs.insert((*i)->GetRCID());
	}

	if (RCIDs.size() > 0)
	{
		auto RCID = *std::prev(RCIDs.end()) + 1;
		return RecordName(GISLibrary::RCNM::Curve, RCID);
	}

	return RecordName(GISLibrary::RCNM::Curve, 1);
}

RecordName S101Creator::NewCompositeCurveRecordName()
{
	std::set<int> RCIDs;
	auto item = enc->GetVecComposite();

	for (auto i = item.begin(); i != item.end(); i++)
	{
		RCIDs.insert((*i)->GetRCID());
	}

	if (RCIDs.size() > 0)
	{
		auto RCID = *std::prev(RCIDs.end()) + 1;
		return RecordName(GISLibrary::RCNM::CompositeCurve, RCID);
	}

	return RecordName(GISLibrary::RCNM::CompositeCurve, 1);
}

RecordName S101Creator::NewSurfaceRecordName()
{
	std::set<int> RCIDs;
	auto item = enc->GetVecSurface();

	for (auto i = item.begin(); i != item.end(); i++)
	{
		RCIDs.insert((*i)->GetRCID());
	}

	if (RCIDs.size() > 0)
	{
		auto RCID = *std::prev(RCIDs.end()) + 1;
		return RecordName(GISLibrary::RCNM::Surface, RCID);
	}

	return RecordName(GISLibrary::RCNM::Surface, 1);
}

int S101Creator::GetATIXofNewRootAttribute(R_FeatureRecord* feature, int numericCode)
{
	auto rootAttributes = feature->GetRootAttributes(numericCode);

	if (rootAttributes.size() == 0)
	{
		return 1;
	}
	
	std::set<int> ATIXs;
	for (auto i = rootAttributes.begin(); i != rootAttributes.end(); i++)
	{
		ATIXs.insert((*i)->m_atix);
	}

	return *ATIXs.rbegin() + 1;
}

int S101Creator::GetATIXofNewRootAttribute(R_InformationRecord* information, int numericCode)
{
	auto rootAttributes = information->GetRootAttributes(numericCode);

	if (rootAttributes.size() == 0)
	{
		return 1;
	}

	std::set<int> ATIXs;
	for (auto i = rootAttributes.begin(); i != rootAttributes.end(); i++)
	{
		ATIXs.insert((*i)->m_atix);
	}

	return *ATIXs.rbegin() + 1;
}

int S101Creator::GetATIXofNewChildAttribute(R_FeatureRecord* feature, ATTR* parentATTR, int numericCode)
{
	auto childAttributes = feature->GetChildAttributes(parentATTR, numericCode);

	if (childAttributes.size() == 0)
	{
		return 1;
	}

	std::set<int> ATIXs;
	for (auto i = childAttributes.begin(); i != childAttributes.end(); i++)
	{
		ATIXs.insert((*i)->m_atix);
	}

	return (*ATIXs.rbegin()) + 1;
}

int S101Creator::GetATIXofNewChildAttribute(R_InformationRecord* information, ATTR* parentATTR, int numericCode)
{
	auto childAttributes = information->GetChildAttributes(parentATTR, numericCode);

	if (childAttributes.size() == 0)
	{
		return 1;
	}

	std::set<int> ATIXs;
	for (auto i = childAttributes.begin(); i != childAttributes.end(); i++)
	{
		ATIXs.insert((*i)->m_atix);
	}

	return (*ATIXs.rbegin()) + 1;
}

R_PointRecord* S101Creator::ConvertInsertVectorRecord(SPoint* geom)
{
	auto vectorRecord = new R_PointRecord();

	auto recordName = NewPointRecordName();
	vectorRecord->m_prid = F_PRID(recordName);

	double x = geom->x;
	double y = geom->y;

	inverseProjection(x, y);

	x *= enc->GetCMFX();
	y *= enc->GetCMFY();

	vectorRecord->SetC2IT((int)x, (int)y);

	enc->InsertRecord(vectorRecord);

	return vectorRecord;
}

R_MultiPointRecord* S101Creator::ConvertInsertVectorRecord(SMultiPoint* geom)
{
	auto vectorRecord = new R_MultiPointRecord();

	auto recordName = NewMultiPointRecordName();
	vectorRecord->m_mrid = F_MRID(recordName);
	
	auto numPoint = geom->GetNumPoints();
	for (int i = 0; i < numPoint; i++)
	{
		double x = geom->GetX(i);
		double y = geom->GetY(i);
		inverseProjection(x, y);
		x *= enc->GetCMFX();
		y *= enc->GetCMFY();

		vectorRecord->InsertC3IL(
			(int)x,
			(int)y,
			(int)(geom->GetZ(i) * enc->GetCMFZ()));
	}

	enc->InsertRecord(vectorRecord);

	return vectorRecord;
}

R_CurveRecord* S101Creator::ConvertInsertVectorRecord(SCurve* geom)
{
	auto vectorRecord = new R_CurveRecord();

	auto recordName = NewCurveRecordName();
	vectorRecord->m_crid = F_CRID(recordName);

	vectorRecord->m_ptas = new F_PTAS();

	int numC2IL = geom->GetNumPoints();

	if (geom->IsClosed())
	{
		auto firstPoint = geom->GetFirstPoint();
		
		if (firstPoint)
		{
			auto pointRecord = ConvertInsertVectorRecord(firstPoint);

			if (pointRecord)
			{
				auto ptas = new PTAS();
				ptas->m_name = pointRecord->GetRecordName();
				ptas->m_topi = 3;

				vectorRecord->m_ptas->m_arr.push_back(ptas);
			}
		}
	}
	else
	{
		auto firstPoint = geom->GetFirstPoint();
		auto lastPoint = geom->GetLastPoint();

		if (firstPoint && lastPoint)
		{
			auto firstPointRecord = ConvertInsertVectorRecord(firstPoint);
			auto lastPointRecord = ConvertInsertVectorRecord(lastPoint);

			if (firstPointRecord && lastPointRecord)
			{
				auto firstPointPTAS = new PTAS();
				firstPointPTAS->m_name = firstPointRecord->GetRecordName();
				firstPointPTAS->m_topi = 1;
				vectorRecord->m_ptas->m_arr.push_back(firstPointPTAS);

				auto lastPointPTAS = new PTAS();
				lastPointPTAS->m_name = lastPointRecord->GetRecordName();
				lastPointPTAS->m_topi = 2;
				vectorRecord->m_ptas->m_arr.push_back(lastPointPTAS);
			}
		}
	}

	vectorRecord->m_segh = new F_SEGH();

	auto f_C2IL = new F_C2IL();
	vectorRecord->m_c2il.push_back(f_C2IL);

	for (int i = 0; i < numC2IL; i++)
	{
		{
			auto c2il = new C2IL();

			double x = geom->GetX(i);
			double y = geom->GetY(i);
			inverseProjection(x, y);
			x *= enc->GetCMFX();
			y *= enc->GetCMFY();

			c2il->m_xcoo = (int)x;
			c2il->m_ycoo = (int)y;
			f_C2IL->m_arr.push_back(c2il);
		}
	}

	enc->InsertRecord(vectorRecord);

	return vectorRecord;
}

R_CompositeRecord* S101Creator::ConvertInsertVectorRecord(SCompositeCurve* geom)
{
	auto vectorRecord = new R_CompositeRecord();

	auto recordName = NewCompositeCurveRecordName();
	vectorRecord->m_ccid = F_CCID(recordName);

	auto f_CUCO = new F_CUCO();

	int curveCnt = geom->GetCurveCount();
	for (int i = 0; i < curveCnt; i++)
	{
		auto c = geom->GetCurve(i);

		if (c->GetType() == SGeometryType::Curve) {
			auto curve = (SCurve*)c;
			auto curveRecord = ConvertInsertVectorRecord(curve);
			auto cuco = new CUCO();
			cuco->m_name = curveRecord->GetRecordName();
			cuco->m_ornt = 1;
			f_CUCO->m_arr.push_back(cuco);
			curve->SetID(curveRecord->GetRCID());
		}
		else if (c->GetType() == SGeometryType::CompositeCurve) {
			auto compositeCurve = (SCompositeCurve*)c;
			auto curveRecord = ConvertInsertVectorRecord(compositeCurve);
			auto cuco = new CUCO();
			cuco->m_name = curveRecord->GetRecordName();
			cuco->m_ornt = 1;
			f_CUCO->m_arr.push_back(cuco);
			compositeCurve->SetID(curveRecord->GetRCID());
		}



		//(*i)->SetRCID(curveRecord->GetRCID());
		//c->SetRCID(curveRecord->GetRCID());
	}
	vectorRecord->m_cuco.push_back(f_CUCO);

	enc->InsertRecord(vectorRecord);

	return vectorRecord;
}

R_SurfaceRecord* S101Creator::ConvertInsertVectorRecord(SSurface* geom)
{
	auto vectorRecord = new R_SurfaceRecord();

	auto recordName = NewSurfaceRecordName();
	vectorRecord->m_srid = F_SRID(recordName);

	auto f_RIAS = new F_RIAS();

	for (int i = 0; i < geom->GetRingCount(); i++)
	{
		auto ring = geom->GetRing(i);

		if (ring->GetType() == SGeometryType::Curve) {
			auto curve = (SCurve*)ring;
			auto curveRecord = ConvertInsertVectorRecord(curve);

			auto rias = new RIAS();
			rias->m_name = curveRecord->GetRecordName();
			rias->m_ornt = 1;

			if (i == 0)
			{
				rias->m_usag = 1;
			}
			else
			{
				rias->m_usag = 2;
			}

			rias->m_raui = 1;

			f_RIAS->m_arr.push_back(rias);
		}
		else if (ring->GetType() == SGeometryType::CompositeCurve) {
			auto compositeCurve = (SCompositeCurve*)ring;
			auto curveRecord = ConvertInsertVectorRecord(compositeCurve);

			auto rias = new RIAS();
			rias->m_name = curveRecord->GetRecordName();
			rias->m_ornt = 1;

			if (i == 0)
			{
				rias->m_usag = 1;
			}
			else
			{
				rias->m_usag = 2;
			}

			rias->m_raui = 1;

			f_RIAS->m_arr.push_back(rias);
		}
	}

	vectorRecord->m_rias.push_back(f_RIAS);

	enc->InsertRecord(vectorRecord);

	return vectorRecord;
}

std::list<AttributeBinding*> S101Creator::GetAddableAttributes(R_FeatureRecord* feature)
{
	std::list<AttributeBinding*> result;

	if (feature) 
	{
		auto featureCode = enc->m_dsgir.GetFeatureCode(feature->GetNumericCode());
		if (!featureCode.empty())
		{
			auto featureType = fc->GetFeatureType(std::wstring(featureCode));
			if (featureType)
			{
				result = featureType->GetAttributeBindingPointer();

				for (auto i = result.begin(); i != result.end(); )
				{
					auto currentAttributeBinding = *i;

					auto attributeNumericCode = enc->m_dsgir.GetAttributeCode(currentAttributeBinding->GetAttributeCode());

					auto currentRootAttribute = feature->GetRootAttributes(attributeNumericCode);

					if (
						currentAttributeBinding->GetMultiplicity().IsInfinite() == false &&
						currentAttributeBinding->GetMultiplicity().GetUpperCount() <= (int)currentRootAttribute.size())
					{
						i = result.erase(i);
					}
					else
					{
						i++;
					}
				}
			}
		}
	}

	return result;
}

std::list<AttributeBinding*> S101Creator::GetAddableAttributes(R_FeatureRecord* feature, ATTR* parentATTR)
{
	std::list<AttributeBinding*> result;

	if (parentATTR)
	{
		auto attributeCode = enc->m_dsgir.GetAttributeCode(parentATTR->m_natc);
		if (!attributeCode.empty())
		{
			auto complexAttribute = fc->GetComplexAttribute(std::wstring(attributeCode));
			if (complexAttribute)
			{
				result = complexAttribute->GetSubAttributeBindingPointer();

				for (auto i = result.begin(); i != result.end(); )
				{
					auto currentAttributeBinding = *i;

					auto attributeNumericCode = enc->m_dsgir.GetAttributeCode(currentAttributeBinding->GetAttributeCode());

					auto currentChildAttributes = feature->GetChildAttributes(parentATTR, attributeNumericCode);

					if (
						currentAttributeBinding->GetMultiplicity().IsInfinite() == false &&
						currentAttributeBinding->GetMultiplicity().GetUpperCount() <= (int)currentChildAttributes.size())
					{
						i = result.erase(i);
					}
					else
					{
						i++;
					}
				}
			}
		}
	}

	return result;
}

void S101Creator::AddDefaultChildAttributes(R_FeatureRecord* feature)
{
	auto featureCode = enc->m_dsgir.GetFeatureCode(feature->GetNumericCode());
	auto featureType = fc->GetFeatureType(std::wstring(featureCode));

	if (featureType)
	{
		auto attributeBindings = featureType->GetAttributeBindingPointer();
		for (auto i = attributeBindings.begin(); i != attributeBindings.end(); i++)
		{
			auto attributeBinding = *i;
			if (attributeBinding->GetLower() > 0)
			{
				auto attributeCode = attributeBinding->GetAttributeCodeAsWstring();

				auto simpleAttribute = fc->GetSimpleAttribute(attributeCode);
				if (simpleAttribute)
				{
					AddSimpleAttribute(feature, attributeCode, "");
				}
				else
				{
					auto complexAttribute = fc->GetComplexAttribute(attributeCode);
					if (complexAttribute)
					{
						auto attr = AddComplexAttribute(feature, attributeCode);
						if (attr)
						{
							AddDefaultChildAttributes(feature, attr);
						}
					}
				}
			}
		}
	}
}

void S101Creator::AddDefaultChildAttributes(R_FeatureRecord* feature, ATTR* attr)
{
	auto attributeCode = enc->m_dsgir.GetAttributeCode(attr->m_natc);
	auto complexAttribute = fc->GetComplexAttribute(std::wstring(attributeCode));

	if (complexAttribute)
	{
		auto attributeBindings = complexAttribute->GetSubAttributeBindingPointer();
		for (auto i = attributeBindings.begin(); i != attributeBindings.end(); i++)
		{
			auto attributeBinding = *i;
			if (attributeBinding->GetLower() > 0)
			{
				auto _attributeCode = attributeBinding->GetAttributeCodeAsWstring();

				auto simpleAttribute = fc->GetSimpleAttribute(_attributeCode);
				if (simpleAttribute)
				{
					AddSimpleAttribute(feature, attr, _attributeCode, "");
				}
				else
				{
					auto _complexAttribute = fc->GetComplexAttribute(_attributeCode);
					if (_complexAttribute)
					{
						auto newATTR = AddComplexAttribute(feature, attr, _attributeCode);
						if (newATTR)
						{
							AddDefaultChildAttributes(feature, newATTR);
						}
					}
				}
			}
		}
	}
}

// ---- editing the attributes a record already has ----

namespace
{
	std::wstring Trimmed(const std::wstring& value)
	{
		const wchar_t* blank = L" \t\r\n";
		const auto first = value.find_first_not_of(blank);
		if (first == std::wstring::npos)
		{
			return std::wstring();
		}
		return value.substr(first, value.find_last_not_of(blank) - first + 1);
	}

	bool IsInteger(const std::wstring& value)
	{
		wchar_t* end = nullptr;
		(void)std::wcstol(value.c_str(), &end, 10);
		return end != value.c_str() && *end == L'\0';
	}

	bool IsReal(const std::wstring& value)
	{
		wchar_t* end = nullptr;
		(void)std::wcstod(value.c_str(), &end);
		return end != value.c_str() && *end == L'\0';
	}

	// Takes the attribute and what is under it out of the ATTR field of the record that holds it.
	template <class RecordT>
	bool RemoveAttribute(RecordT* record, ATTR* attr)
	{
		if (record == nullptr || attr == nullptr)
		{
			return false;
		}

		for (auto field : record->m_attr)
		{
			auto& all = field->m_arr;
			const auto found = std::find(all.begin(), all.end(), attr);
			if (found == all.end())
			{
				continue;
			}

			const int count = (int)all.size();
			std::vector<bool> gone(count, false);
			gone[found - all.begin()] = true;

			// A parent is before its children in a well made field; the loop does not rely on it.
			for (bool changed = true; changed; )
			{
				changed = false;
				for (int i = 0; i < count; i++)
				{
					const int parent = all[i]->m_paix;
					if (!gone[i] && parent > 0 && parent <= count && gone[parent - 1])
					{
						gone[i] = true;
						changed = true;
					}
				}
			}

			// The later attributes of the same code under the same parent move up one.
			for (int i = 0; i < count; i++)
			{
				auto other = all[i];
				if (!gone[i] && other->m_natc == attr->m_natc && other->m_paix == attr->m_paix && other->m_atix > attr->m_atix)
				{
					other->m_atix--;
				}
			}

			std::vector<int> indexAfter(count, 0);
			for (int i = 0, next = 1; i < count; i++)
			{
				if (!gone[i])
				{
					indexAfter[i] = next++;
				}
			}

			std::vector<ATTR*> kept;
			for (int i = 0; i < count; i++)
			{
				auto current = all[i];
				if (gone[i])
				{
					delete current;
					continue;
				}
				if (current->m_paix > 0 && current->m_paix <= count)
				{
					current->m_paix = indexAfter[current->m_paix - 1];
				}
				kept.push_back(current);
			}
			all = kept;

			return true;
		}

		return false;
	}
}

bool S101Creator::SetAttributeValue(ATTR* attr, const std::wstring& value)
{
	if (attr == nullptr || fc == nullptr || enc == nullptr)
	{
		return false;
	}

	auto simpleAttribute = fc->GetSimpleAttribute(std::wstring(enc->m_dsgir.GetAttributeCode(attr->m_natc)));
	if (simpleAttribute == nullptr)
	{
		return false;
	}

	auto text = Trimmed(value);
	if (text.empty())
	{
		attr->m_atvl = L"";
		return true;
	}

	switch (simpleAttribute->GetValueType())
	{
	case FCD::S100_CD_AttributeValueType::enumeration:
	{
		ListedValue* listed = IsInteger(text)
			? simpleAttribute->GetListedValue((int)std::wcstol(text.c_str(), nullptr, 10))
			: simpleAttribute->GetListedValue(text);
		if (listed == nullptr)
		{
			return false;
		}
		text = std::to_wstring(listed->GetCode());
		break;
	}
	case FCD::S100_CD_AttributeValueType::boolean:
		if (text == L"1" || text == L"true" || text == L"True" || text == L"TRUE")
		{
			text = L"1";
		}
		else if (text == L"0" || text == L"false" || text == L"False" || text == L"FALSE")
		{
			text = L"0";
		}
		else
		{
			return false;
		}
		break;
	case FCD::S100_CD_AttributeValueType::integer:
		if (!IsInteger(text))
		{
			return false;
		}
		break;
	case FCD::S100_CD_AttributeValueType::real:
		if (!IsReal(text))
		{
			return false;
		}
		break;
	default:
		break;
	}

	attr->m_atvl = text;
	return true;
}

bool S101Creator::DeleteAttribute(R_FeatureRecord* feature, ATTR* attr)
{
	return RemoveAttribute(feature, attr);
}

bool S101Creator::DeleteAttribute(R_InformationRecord* information, ATTR* attr)
{
	return RemoveAttribute(information, attr);
}

void S101Creator::Refresh(R_FeatureRecord* feature)
{
	if (enc)
	{
		enc->RebuildAttributes(feature);
		enc->RebuildAssociations(feature);
	}
}

void S101Creator::Refresh(R_InformationRecord* information)
{
	if (enc)
	{
		enc->RebuildAttributes(information);
		enc->RebuildAssociations(information);
	}
}

// ---- associations ----

namespace
{
	template <class BindingT>
	bool TakesOneMore(BindingT* binding, int already)
	{
		auto& multiplicity = binding->GetMultiplicity();
		return multiplicity.IsInfinite() || already < multiplicity.GetUpperCount();
	}

	bool Names(const std::vector<std::string>& types, const std::string& code)
	{
		return std::find(types.begin(), types.end(), code) != types.end();
	}

	template <class ListT>
	bool EraseAndDelete(ListT& associations, typename ListT::value_type association)
	{
		const auto found = std::find(associations.begin(), associations.end(), association);
		if (association == nullptr || found == associations.end())
		{
			return false;
		}
		delete *found;
		associations.erase(found);
		return true;
	}

	// The information associations of a record to one record, of one kind.
	template <class RecordT>
	F_INAS* FindIn(RecordT* from, long long to, int association, int role)
	{
		for (auto inas : from->m_inas)
		{
			if (inas->m_name.GetName() == to && inas->m_niac == association && inas->m_narc == role)
			{
				return inas;
			}
		}
		return nullptr;
	}

	template <class RecordT>
	int CountOf(RecordT* from, int association, int role)
	{
		int count = 0;
		for (auto inas : from->m_inas)
		{
			count += (inas->m_niac == association && inas->m_narc == role) ? 1 : 0;
		}
		return count;
	}

	template <class RecordT>
	int ErasePointingAt(RecordT* from, long long to)
	{
		int erased = 0;
		for (auto i = from->m_inas.begin(); i != from->m_inas.end(); )
		{
			if ((*i)->m_name.GetName() == to)
			{
				delete *i;
				i = from->m_inas.erase(i);
				erased++;
			}
			else
			{
				i++;
			}
		}
		return erased;
	}
}

std::vector<S101Creator::AssociationChoice> S101Creator::GetAssociationChoices(R_FeatureRecord* from, R_FeatureRecord* to)
{
	std::vector<AssociationChoice> choices;
	if (from == nullptr || to == nullptr || from == to || fc == nullptr || enc == nullptr)
	{
		return choices;
	}

	auto type = fc->GetFeatureType(std::wstring(enc->m_dsgir.GetFeatureCode(from->GetNumericCode())));
	if (type == nullptr)
	{
		return choices;
	}
	const auto other = pugi::as_utf8(std::wstring(enc->m_dsgir.GetFeatureCode(to->GetNumericCode())));

	for (auto binding : type->GetFeatureBindingPointer())
	{
		if (!Names(fc->AdmittedFeatureTypes(binding), other))
		{
			continue;
		}

		const AssociationChoice choice{ binding->GetAssociationW(), binding->GetRoleW() };
		const int association = enc->m_dsgir.GetFeatureAssociationCode(choice.association);
		const int role = enc->m_dsgir.GetAssociationRoleCode(choice.role);

		int already = 0;
		bool same = false;
		for (auto fasc : from->m_fasc)
		{
			if (fasc->m_nfac == association && fasc->m_narc == role)
			{
				already++;
				same = same || fasc->m_name.GetName() == to->GetRecordName().GetName();
			}
		}

		if (!same && TakesOneMore(binding, already) && std::find(choices.begin(), choices.end(), choice) == choices.end())
		{
			choices.push_back(choice);
		}
	}

	return choices;
}

namespace
{
	// The choices the information bindings of a type of the catalogue give to a record of the cell.
	template <class TypeT, class RecordT>
	std::vector<S101Creator::AssociationChoice> InformationChoices(FeatureCatalogue* fc, S101Cell* enc, TypeT* type, RecordT* from, R_InformationRecord* to)
	{
		std::vector<S101Creator::AssociationChoice> choices;
		if (type == nullptr)
		{
			return choices;
		}
		const auto other = pugi::as_utf8(std::wstring(enc->m_dsgir.GetInformationCode(to->GetNumericCode())));

		for (auto binding : type->GetInformationBindingPointer())
		{
			if (!Names(fc->AdmittedInformationTypes(binding), other))
			{
				continue;
			}

			const S101Creator::AssociationChoice choice{ binding->GetAssociationW(), binding->GetRoleW() };
			const int association = enc->m_dsgir.GetInformationAssociationCode(choice.association);
			const int role = enc->m_dsgir.GetAssociationRoleCode(choice.role);

			if (FindIn(from, to->GetRecordName().GetName(), association, role) == nullptr
				&& TakesOneMore(binding, CountOf(from, association, role))
				&& std::find(choices.begin(), choices.end(), choice) == choices.end())
			{
				choices.push_back(choice);
			}
		}

		return choices;
	}
}

std::vector<S101Creator::AssociationChoice> S101Creator::GetAssociationChoices(R_FeatureRecord* from, R_InformationRecord* to)
{
	if (from == nullptr || to == nullptr || fc == nullptr || enc == nullptr)
	{
		return {};
	}
	auto type = fc->GetFeatureType(std::wstring(enc->m_dsgir.GetFeatureCode(from->GetNumericCode())));
	return InformationChoices(fc, enc, type, from, to);
}

std::vector<S101Creator::AssociationChoice> S101Creator::GetAssociationChoices(R_InformationRecord* from, R_InformationRecord* to)
{
	if (from == nullptr || to == nullptr || from == to || fc == nullptr || enc == nullptr)
	{
		return {};
	}
	auto type = fc->GetInformationType(std::wstring(enc->m_dsgir.GetInformationCode(from->GetNumericCode())));
	return InformationChoices(fc, enc, type, from, to);
}

F_FASC* S101Creator::AddFeatureAssociation(R_FeatureRecord* from, R_FeatureRecord* to, const AssociationChoice& choice)
{
	const auto choices = GetAssociationChoices(from, to);
	if (std::find(choices.begin(), choices.end(), choice) == choices.end())
	{
		return nullptr;
	}

	auto fasc = new F_FASC();
	fasc->m_name = to->GetRecordName();
	fasc->m_nfac = enc->m_dsgir.GetFeatureAssociationCode(choice.association);
	fasc->m_narc = enc->m_dsgir.GetAssociationRoleCode(choice.role);
	fasc->m_faui = 1;
	from->m_fasc.push_back(fasc);
	return fasc;
}

bool S101Creator::GetReturnChoice(R_FeatureRecord* from, R_FeatureRecord* to, const AssociationChoice& choice, AssociationChoice& back)
{
	for (const auto& candidate : GetAssociationChoices(to, from))
	{
		if (candidate.association == choice.association)
		{
			back = candidate;
			return true;
		}
	}
	return false;
}

F_INAS* S101Creator::AddInformationAssociation(R_FeatureRecord* from, R_InformationRecord* to, const AssociationChoice& choice)
{
	const auto choices = GetAssociationChoices(from, to);
	if (std::find(choices.begin(), choices.end(), choice) == choices.end())
	{
		return nullptr;
	}

	auto inas = new F_INAS();
	inas->m_name = to->GetRecordName();
	inas->m_niac = enc->m_dsgir.GetInformationAssociationCode(choice.association);
	inas->m_narc = enc->m_dsgir.GetAssociationRoleCode(choice.role);
	inas->m_iuin = 1;
	from->m_inas.push_back(inas);
	return inas;
}

F_INAS* S101Creator::AddInformationAssociation(R_InformationRecord* from, R_InformationRecord* to, const AssociationChoice& choice)
{
	const auto choices = GetAssociationChoices(from, to);
	if (std::find(choices.begin(), choices.end(), choice) == choices.end())
	{
		return nullptr;
	}

	auto inas = new F_INAS();
	inas->m_name = to->GetRecordName();
	inas->m_niac = enc->m_dsgir.GetInformationAssociationCode(choice.association);
	inas->m_narc = enc->m_dsgir.GetAssociationRoleCode(choice.role);
	inas->m_iuin = 1;
	from->m_inas.push_back(inas);
	return inas;
}

bool S101Creator::DeleteFeatureAssociation(R_FeatureRecord* from, F_FASC* association)
{
	return from != nullptr && EraseAndDelete(from->m_fasc, association);
}

bool S101Creator::DeleteInformationAssociation(R_FeatureRecord* from, F_INAS* association)
{
	return from != nullptr && EraseAndDelete(from->m_inas, association);
}

bool S101Creator::DeleteInformationAssociation(R_InformationRecord* from, F_INAS* association)
{
	return from != nullptr && EraseAndDelete(from->m_inas, association);
}

F_FASC* S101Creator::FindFeatureAssociation(R_FeatureRecord* from, R_FeatureRecord* to, const AssociationChoice& choice)
{
	if (from == nullptr || to == nullptr || enc == nullptr)
	{
		return nullptr;
	}

	const int association = enc->m_dsgir.GetFeatureAssociationCode(choice.association);
	const int role = enc->m_dsgir.GetAssociationRoleCode(choice.role);
	for (auto fasc : from->m_fasc)
	{
		if (fasc->m_name.GetName() == to->GetRecordName().GetName() && fasc->m_nfac == association && fasc->m_narc == role)
		{
			return fasc;
		}
	}
	return nullptr;
}

F_INAS* S101Creator::FindInformationAssociation(R_FeatureRecord* from, R_InformationRecord* to, const AssociationChoice& choice)
{
	if (from == nullptr || to == nullptr || enc == nullptr)
	{
		return nullptr;
	}
	return FindIn(from, to->GetRecordName().GetName(),
		enc->m_dsgir.GetInformationAssociationCode(choice.association), enc->m_dsgir.GetAssociationRoleCode(choice.role));
}

F_INAS* S101Creator::FindInformationAssociation(R_InformationRecord* from, R_InformationRecord* to, const AssociationChoice& choice)
{
	if (from == nullptr || to == nullptr || enc == nullptr)
	{
		return nullptr;
	}
	return FindIn(from, to->GetRecordName().GetName(),
		enc->m_dsgir.GetInformationAssociationCode(choice.association), enc->m_dsgir.GetAssociationRoleCode(choice.role));
}

bool S101Creator::DeleteInformation(int rcid)
{
	if (enc == nullptr)
	{
		return false;
	}

	const auto key = RecordName(150, rcid).GetName();
	if (enc->GetInformationRecord((std::int64_t)key) == nullptr)
	{
		return false;
	}

	// What pointed at it is made again in the model, the others are left alone.
	for (auto feature : enc->GetVecFeature())
	{
		if (ErasePointingAt(feature, key) > 0)
		{
			enc->RebuildAssociations(feature);
		}
	}
	for (auto information : enc->GetVecInformation())
	{
		if (information->GetRecordName().GetName() != key && ErasePointingAt(information, key) > 0)
		{
			enc->RebuildAssociations(information);
		}
	}

	enc->RemoveInformationRecord((std::int64_t)key);
	return true;
}
