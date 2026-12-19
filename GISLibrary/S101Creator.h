#pragma once

#include "../FeatureCatalog/AttributeBinding.h"

#include "Enum_SGeometryType.h"

#include <vector>

using namespace GISLibrary;

class F_FASC;
class F_FOID;
enum class SpatialPrimitiveType;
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

	// ---- new features: geometry from positions ----

	// A position in degrees; the depth is that of a sounding (a point of a multi point).
	struct Position
	{
		double lon = 0;
		double lat = 0;
		double depth = 0;
	};

	// Whether the feature catalogue lets a feature of the type have such a geometry
	// (SpatialPrimitiveType::noGeometry: none).
	bool IsPrimitivePermitted(const std::wstring& featureCode, SpatialPrimitiveType primitive);
	// The codes of the feature types that may be made with such a geometry, in catalogue order.
	std::vector<std::wstring> GetFeatureTypesOf(SpatialPrimitiveType primitive);

	// The geometry of a feature, as new spatial records. A point a curve begins or ends at is an
	// existing point record when there is one at the position. What the feature was made of
	// before is taken out of the cell where no other feature uses it. False, and nothing
	// changed, when the positions do not make such a geometry (a curve needs two different
	// points, a ring three) or the feature catalogue does not permit it for the type.
	bool SetPointGeometry(R_FeatureRecord* feature, const Position& position);
	bool SetMultiPointGeometry(R_FeatureRecord* feature, const std::vector<Position>& positions);
	bool SetCurveGeometry(R_FeatureRecord* feature, const std::vector<Position>& positions);
	// A ring is closed by itself; the exterior one is stored clockwise, holes the other way.
	bool SetSurfaceGeometry(R_FeatureRecord* feature, const std::vector<Position>& exterior,
		const std::vector<std::vector<Position>>& holes = {});
	// One more interior ring of a surface feature.
	bool AddHole(R_FeatureRecord* feature, const std::vector<Position>& ring);

	// A new feature of the same type with the same attributes, made of the same spatial records.
	// Its associations are not copied.
	R_FeatureRecord* CopyFeature(R_FeatureRecord* feature);
	// Makes the feature one of another type. Its top attributes the new type does not bind are
	// taken out. False when the type is unknown, abstract, or may not have the geometry.
	bool ChangeFeatureType(R_FeatureRecord* feature, const std::wstring& code);

	// A Sounding feature of the positions and their depths (a multi point). Null when there
	// are none, one is off the earth, or the catalogue has no such type.
	R_FeatureRecord* AddSoundings(const std::vector<Position>& positions);

	// A TextPlacement feature for the feature: where its name is written. It is put at `at`,
	// or, without one, where the feature is (a point feature) or in the middle of its
	// vertices, and the feature gets the text association to it; `textType` is its attribute
	// of that name (1: the name of the feature, 2: its description). Null when the feature has
	// no geometry, has a text placement already, or the catalogue does not let its type have
	// one.
	R_FeatureRecord* AddTextPlacement(R_FeatureRecord* feature, const Position* at = nullptr, int textType = 1);
	// The TextPlacement feature the feature has the text association to, or null.
	R_FeatureRecord* GetTextPlacement(R_FeatureRecord* feature);
	// Whether AddTextPlacement would make one.
	bool CanAddTextPlacement(R_FeatureRecord* feature);

	// An object identifier no feature of the cell has: the agency of the cell's features (280
	// in an empty cell) and the number after the highest one.
	F_FOID NewFeatureObjectIdentifier();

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

	bool ToCoordinate(const Position& position, int& x, int& y);
	R_PointRecord* PointRecordAt(int x, int y);
	R_CurveRecord* NewCurveRecord(const std::vector<Position>& positions, bool ring, bool clockwise);
	bool PermitsGeometry(R_FeatureRecord* feature, SpatialPrimitiveType primitive);
	void ReplaceGeometry(R_FeatureRecord* feature, R_VectorRecord* record);
};
