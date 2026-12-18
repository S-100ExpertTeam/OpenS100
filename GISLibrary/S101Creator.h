#pragma once

#include "../FeatureCatalog/AttributeBinding.h"

#include "Enum_SGeometryType.h"

#include <vector>

using namespace GISLibrary;

class S101Creator
{
public:
	S101Creator() = default;
	S101Creator(S101Cell* enc);
	S101Creator(FeatureCatalogue* fc, S101Cell* enc);
	~S101Creator();

public:
	FeatureCatalogue* fc = nullptr;
	S101Cell* enc = nullptr;
	S100Layer* layer = nullptr;

protected:

public:
	void Set(FeatureCatalogue* fc, S101Cell* enc);
	void SetFC(FeatureCatalogue* fc);
	void SetENC(S101Cell* enc);

	S100Layer* CreateLayer(std::string name, FeatureCatalogue* fc, PortrayalCatalogue* pc);
	S100Layer* CreateLayer(std::wstring name, FeatureCatalogue* fc, PortrayalCatalogue* pc);

	R_FeatureRecord* AddFeature(std::string code);
	R_FeatureRecord* AddFeature(std::wstring code);
	R_FeatureRecord* AddFeature(R_FeatureRecord* feature);

	R_InformationRecord* AddInformation(std::string code);
	R_InformationRecord* AddInformation(std::wstring code);

	bool DeleteFeature(int rcid);

	ATTR* AddSimpleAttribute(R_FeatureRecord* feature, std::string code, std::string value);
	ATTR* AddSimpleAttribute(R_FeatureRecord* feature, std::wstring code, std::wstring value);

	ATTR* AddSimpleAttribute(R_InformationRecord* information, std::string code, std::string value);
	ATTR* AddSimpleAttribute(R_InformationRecord* information, std::wstring code, std::wstring value);

	ATTR* AddSimpleAttribute(R_FeatureRecord* feature, ATTR* parentATTR, std::string code, std::string value);
	ATTR* AddSimpleAttribute(R_FeatureRecord* feature, ATTR* parentATTR, std::wstring code, std::wstring value);

	ATTR* AddSimpleAttribute(R_InformationRecord* information, ATTR* parentATTR, std::string code, std::string value);
	ATTR* AddSimpleAttribute(R_InformationRecord* information, ATTR* parentATTR, std::wstring code, std::wstring value);

	ATTR* AddComplexAttribute(R_FeatureRecord* feature, std::string code);
	ATTR* AddComplexAttribute(R_FeatureRecord* feature, std::wstring code);

	ATTR* AddComplexAttribute(R_InformationRecord* information, std::string code);
	ATTR* AddComplexAttribute(R_InformationRecord* information, std::wstring code);

	ATTR* AddComplexAttribute(R_FeatureRecord* feature, ATTR* parentATTR, std::string code);
	ATTR* AddComplexAttribute(R_FeatureRecord* feature, ATTR* parentATTR, std::wstring code);

	ATTR* AddComplexAttribute(R_InformationRecord* information, ATTR* parentATTR, std::string code);
	ATTR* AddComplexAttribute(R_InformationRecord* information, ATTR* parentATTR, std::wstring code);

	// The value of a simple attribute. An enumeration takes the code or the label of a listed
	// value, a boolean 1, 0, true or false, an integer or a real a number. An empty value is
	// taken as it is (unknown). False, and nothing changed, when the value does not fit or the
	// attribute is a complex one.
	bool SetAttributeValue(ATTR* attr, const std::wstring& value);

	// Takes the attribute out of the record, with everything under it. The attributes left are
	// renumbered: PAIX to where the parents now are, ATIX of the later ones of the same code
	// under the same parent.
	bool DeleteAttribute(R_FeatureRecord* feature, ATTR* attr);
	bool DeleteAttribute(R_InformationRecord* information, ATTR* attr);

	// After the attributes of a record were changed: the attributes of the feature model, which
	// the portrayal and the pick report read, are made again from the record.
	void Refresh(R_FeatureRecord* feature);
	void Refresh(R_InformationRecord* information);

	SGeometry* SetGeometry(R_FeatureRecord* feature, SGeometryType type, unsigned char* value, int size);
	SGeometry* SetPointGeometry(R_FeatureRecord* feature, unsigned char* value, int size);
	SGeometry* SetMultiPointGeometry(R_FeatureRecord* feature, unsigned char* value, int size);
	SGeometry* SetCurveGeometry(R_FeatureRecord* feature, unsigned char* value, int size);
	SGeometry* SetCompositeCurveGeometry(R_FeatureRecord* feature, unsigned char* value, int size);
	SGeometry* SetSurfaceGeometry(R_FeatureRecord* feature, unsigned char* value, int size);

	RecordName NewFeatureRecordName();
	RecordName NewInformationRecordName();
	RecordName NewPointRecordName();
	RecordName NewMultiPointRecordName();
	RecordName NewCurveRecordName();
	RecordName NewCompositeCurveRecordName();
	RecordName NewSurfaceRecordName();

	int GetATIXofNewRootAttribute(R_FeatureRecord* feature, int numericCode);
	int GetATIXofNewRootAttribute(R_InformationRecord* information, int numericCode);

	int GetATIXofNewChildAttribute(R_FeatureRecord* feature, ATTR* parentATTR, int numericCode);
	int GetATIXofNewChildAttribute(R_InformationRecord* information, ATTR* parentATTR, int numericCode);

	R_PointRecord* ConvertInsertVectorRecord(SPoint* geom);
	R_MultiPointRecord* ConvertInsertVectorRecord(SMultiPoint* geom);
	R_CurveRecord* ConvertInsertVectorRecord(SCurve* geom);
	R_CompositeRecord* ConvertInsertVectorRecord(SCompositeCurve* geom);
	R_SurfaceRecord* ConvertInsertVectorRecord(SSurface* geom);


	std::list<AttributeBinding*> GetAddableAttributes(R_FeatureRecord* feature);
	std::list<AttributeBinding*> GetAddableAttributes(R_FeatureRecord* feature, ATTR* parentATTR);

	void AddDefaultChildAttributes(R_FeatureRecord* feature);
	void AddDefaultChildAttributes(R_FeatureRecord* feature, ATTR* attr);

private:
	S101Cell* CreateENC(std::wstring name);
};
