#pragma once

#include "../FeatureCatalog/AttributeBinding.h"

#include "Enum_SGeometryType.h"

#include <vector>

using namespace GISLibrary;

class F_FASC;
class F_INAS;

class S101Creator
{
public:
	// An association the feature catalogue lets one record have to another, and the role the
	// other record has in it.
	struct AssociationChoice
	{
		std::wstring association;
		std::wstring role;

		bool operator==(const AssociationChoice&) const = default;
	};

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

	// After the attributes or the associations of a record were changed: those of the feature
	// model, which the portrayal and the panes read, are made again from the record.
	void Refresh(R_FeatureRecord* feature);
	void Refresh(R_InformationRecord* information);

	// ---- associations (FASC and INAS of a record) ----

	// What the bindings of the type of `from` in the feature catalogue allow to `to`. A choice
	// that would be a second association of the same kind to the same record, or one more than
	// the binding takes, is left out.
	std::vector<AssociationChoice> GetAssociationChoices(R_FeatureRecord* from, R_FeatureRecord* to);
	std::vector<AssociationChoice> GetAssociationChoices(R_FeatureRecord* from, R_InformationRecord* to);
	std::vector<AssociationChoice> GetAssociationChoices(R_InformationRecord* from, R_InformationRecord* to);

	// Adds the association to the record `from`. Null, and nothing changed, when it is not one
	// of the choices above. A feature association has two ends: AddFeatureAssociation writes the
	// one of `from`; the other record gets its own with the role `from` has, when asked.
	F_FASC* AddFeatureAssociation(R_FeatureRecord* from, R_FeatureRecord* to, const AssociationChoice& choice);
	// The choice `to` has back to `from` in the same association, if its type has one.
	bool GetReturnChoice(R_FeatureRecord* from, R_FeatureRecord* to, const AssociationChoice& choice, AssociationChoice& back);
	F_INAS* AddInformationAssociation(R_FeatureRecord* from, R_InformationRecord* to, const AssociationChoice& choice);
	F_INAS* AddInformationAssociation(R_InformationRecord* from, R_InformationRecord* to, const AssociationChoice& choice);

	// Takes an association out of the record that has it.
	bool DeleteFeatureAssociation(R_FeatureRecord* from, F_FASC* association);
	bool DeleteInformationAssociation(R_FeatureRecord* from, F_INAS* association);
	bool DeleteInformationAssociation(R_InformationRecord* from, F_INAS* association);

	// The association of the record to another one, or null.
	F_FASC* FindFeatureAssociation(R_FeatureRecord* from, R_FeatureRecord* to, const AssociationChoice& choice);
	F_INAS* FindInformationAssociation(R_FeatureRecord* from, R_InformationRecord* to, const AssociationChoice& choice);
	F_INAS* FindInformationAssociation(R_InformationRecord* from, R_InformationRecord* to, const AssociationChoice& choice);

	// Takes an information record out of the cell, with every association that points at it.
	bool DeleteInformation(int rcid);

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
