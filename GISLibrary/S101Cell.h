#pragma once
#include "../GeoMetryLibrary/ScreenTypes.h"
#include <cstdint>

#include "S100SpatialObject.h"
#include "R_DSGIR.h"
#include "R_DSCRS.h"
#include "F_CodeWithNumericCode.h"
#include "DDR.h"
#include "GML_DatasetIdentificationInformation.h"
#include "S10XGML.h"
#include "RecordMap.h"

#include "../GeoMetryLibrary/MBR.h"

#include "../FeatureCatalog/Version.h"

#include <unordered_map>
#include <set>
#include <map>

class FeatureCatalogue;
class GeoPoint;
class GeoPointZ;
class Catalog;
class PCOutputSchemaManager;
class SPoint;
class SCurve;
class SSurface;
class SMultiPoint;
class R_InformationRecord;
class R_FeatureRecord;
class R_PointRecord;
class R_MultiPointRecord;
class R_CurveRecord;
class R_CompositeRecord;
class R_SurfaceRecord;
class R_VectorRecord;
class SCompositeCurve;
class TiXmlElement;
class OrientedCurveRecord;
class SCurve;
class F_FASC;
class F_INAS;
class F_C2IL;
class F_C3IL;
class F_COCC;
class F_ATTR;
class SENC_PointInstruction;
class S101Creator;

struct ATTR;
struct SPAS;

// Class for saving 000 information.
// Base and Update save
// What applying an update dataset did.
struct S101UpdateReport
{
	bool applied = false;
	// Why not, in English, when `applied` is false.
	std::string message;
	// Edition and update number the cell has now.
	int edition = 0;
	int updateNumber = 0;
	// Records put in, taken out and changed.
	int inserted = 0;
	int deleted = 0;
	int modified = 0;
	// Records the update names that could not be done: an insert of a record that is there, a
	// delete or modify of one that is not.
	int skipped = 0;
	// Likewise the parts of modified records (attributes, associations, masks ...).
	int missedParts = 0;
};

// What making an update dataset from two states of a cell did.
struct S101UpdateMade
{
	bool made = false;
	// Why not, in English, when `made` is false.
	std::string message;
	// Edition and update number of the update.
	int edition = 0;
	int updateNumber = 0;
	// Records the update puts in, takes out and changes.
	int inserted = 0;
	int deleted = 0;
	int modified = 0;
};

class S101Cell : public S100SpatialObject
{
public:
	S101Cell();
	S101Cell(FeatureCatalogue* fc);
	virtual ~S101Cell();

public:
	S101Cell* updateInformation = nullptr;

	// only have the base.
	std::vector<S101Cell*> updates;

	// Dataset General Information Record 
	R_DSGIR m_dsgir;

	// Dataset Coordinate Reference System Record 
	// Base : O
	// Update : X
	// Comment : It's a record that doesn't exist when it's an update file, so you need to change it to a pointer
	R_DSCRS m_dscrs;

private:
	s100::RecordMap<R_InformationRecord> m_infMap; // Information Type
	s100::RecordMap<R_PointRecord> m_ptMap;              // Point
	s100::RecordMap<R_MultiPointRecord> m_mpMap;    // Multi Point
	s100::RecordMap<R_CurveRecord> m_curMap;             // Curve
	s100::RecordMap<R_CompositeRecord> m_comMap;     // Composite Curve
	s100::RecordMap<R_SurfaceRecord> m_surMap;         // Surface
	s100::RecordMap<R_FeatureRecord> m_feaMap;         // Feature Type

	std::vector<R_InformationRecord*> vecInformation;
	std::vector<R_PointRecord*> vecPoint;
	std::vector<R_MultiPointRecord*> vecMultiPoint;
	std::vector<R_CurveRecord*> vecCurve;
	std::vector<R_CompositeRecord*> vecComposite;
	std::vector<R_SurfaceRecord*> vecSurface;
	std::vector<R_FeatureRecord*> vecFeature;

	std::vector<std::int64_t> m_feaMatchingKeys;
	std::vector<std::int64_t> m_infMatchingKeys;
public:
	R_DSGIR* GetDatasetGeneralInformationRecord();
	void UpdateRemoveAll(void);
	void RemoveAll(void);
	void ClearAll(void);

	bool Open(const std::wstring& _filepath) override;
	bool OpenMetadata(const std::wstring& _filepath) override;
	bool Save(std::wstring path) override;

	bool OpenBy000(const std::wstring& path);
	bool OpenMetadataBy000(const std::wstring& path);
	bool OpenByGML(const std::wstring& path);
	bool OpenMetadataByGML(const std::wstring& path);

	bool Read8211(std::wstring path);
	bool isUpdate();

	bool ConvertFromS101GML(S10XGML* gml);
	bool ConvertFromS101GML(S101Creator* creator, R_FeatureRecord* featureRecord, GF::FeatureType* featureType);
	bool ConvertFromS101GML(S101Creator* creator, R_FeatureRecord* featureRecord, GF::SimpleAttributeType* simpleAttribute);
	bool ConvertFromS101GML(S101Creator* creator, R_FeatureRecord* featureRecord, ATTR* parentATTR, GF::ComplexAttributeType* complexAttribute);
	bool ConvertFeaturesFromS101GML(S10XGML* gml, S101Creator* creator);
	bool ConvertInformationsFromS101GML(S10XGML* gml, S101Creator* creator);
	bool ConvertGeometriesFromS101GML(S10XGML* gml);
	bool InsertPointRecordFromS101GML(GM::Point* point);
	bool InsertMultiPointRecordFromS101GML(GM::MultiPoint* point);
	bool InsertCurveRecordFromS101GML(S10XGML* gml, GM::Curve* curve);
	bool InsertCompositeCurveRecordFromS101GML(S10XGML* gml, GM::CompositeCurve* curve);
	bool InsertSurfaceRecordFromS101GML(S10XGML* gml, GM::Surface* curve);

	bool SaveAsENC(std::wstring path);
	bool SaveAsGML(std::wstring path);
	bool SavePoint(pugi::xml_node& root);
	bool SaveMultiPoint(pugi::xml_node& root);
	bool SaveCurve(pugi::xml_node& root);
	bool SaveCompositeCurve(pugi::xml_node& root);
	bool SaveSurface(pugi::xml_node& root);
	bool SaveMembers(pugi::xml_node& root);
	bool SaveInfomation(pugi::xml_node& root);
	bool SaveFeature(pugi::xml_node& root);
	bool SaveAttribute(pugi::xml_node& root, std::vector<ATTR*> attributes);
	bool SaveInformationAssociation(pugi::xml_node& root, std::vector<F_INAS*> fasc);
	bool SaveFeatureAssociation(pugi::xml_node& root, std::vector<F_FASC*> inas);
	bool SaveGeometry(pugi::xml_node& root, SPAS* spas);
	pugi::xml_node SaveSimpleAttribute(pugi::xml_node root, std::string code, std::string value);
	pugi::xml_node SaveComplexAttribute(pugi::xml_node root, std::string code);

	bool HasOrientableCurve(pugi::xml_node& root, std::string id);
	void AddOrientableCurve(pugi::xml_node& root, pugi::xml_node& prevNode, std::string odID, std::string refID);

	bool ReadDDR(std::uint8_t*& buf);
	void SortByFeatureType();

	bool MakeFullSpatialData();
	bool MakePointData(R_FeatureRecord* fe);
	bool MakeSoundingData(R_FeatureRecord* fe);
	bool MakeLineData(R_FeatureRecord* fe);
	bool MakeAreaData(R_FeatureRecord* fe);

	// Record -> Geometry
	bool GetFullSpatialData(R_PointRecord* r, SPoint* point); // 
	bool GetFullSpatialData(R_MultiPointRecord* r, SMultiPoint* multiPoint); //
	bool GetFullSpatialData(R_CurveRecord* r, std::vector<LongPoint>& geoArr, int ORNT = 1); // 
	bool GetFullSpatialData(R_CurveRecord* r, SCurve* curve, int ORNT = 1); //
	bool GetFullSpatialData(R_CompositeRecord* r, SCompositeCurve* curve, int ORNT = 1); //
	bool GetFullSpatialData(R_CompositeRecord* r, std::vector<LongPoint>& geoArr, int ORNT = 1); // 

	bool GetFullMaskData(R_FeatureRecord* fe);

	MBR CalcMBR();
	MBR ReMBR();

	void SetEncodingSpecification(const std::wstring& value);
	std::wstring GetEncodingSpecification();
	std::string GetEncodingSpecificationToString();

	void SetEncodingSpecificationEdition(const std::wstring& value);
	std::wstring GetEncodingSpecificationEdition();
	std::string GetEncodingSpecificationEditionToString();

	void SetProductIdentifier(const std::wstring& value);
	std::wstring GetProductIdentifier();
	std::string GetProductIdentifierToString();

	void SetProductEdition(const std::wstring& value);
	std::wstring GetProductEdition();
	std::string GetProductEditionToString();

	void SetApplictionProfile(const std::wstring& value);
	std::wstring GetApplicationProfile();
	std::string GetApplicationProfileToString();

	void SetDatasetFileIdentifier(const std::wstring& value);
	std::wstring GetDatasetFileIdentifier();
	std::string GetDatasetFileIdentifierToString();

	void SetDatasetTitle(const std::wstring& value);
	std::wstring GetDatasetTitle();
	std::string GetDatasetTitleToString();

	void SetDatasetReferenceDate(const std::wstring& value);
	std::wstring GetDatasetReferenceDate();
	std::string GetDatasetReferenceDataToString();

	void SetDatasetLanguage(const std::wstring& value);
	std::wstring GetDatasetLanguage();
	std::string GetDatasetLanguageToString();

	void SetDatasetAbstract(const std::wstring& value);
	std::wstring GetDatasetAbstract();
	std::string GetDatasetAbstractToString();

	void SetDatasetEdition(const std::wstring& value);
	std::wstring GetDatasetEdition();
	std::string GetDatasetEditionToString();

	void InsertRecord(Record* record);

	//============================================================================//
	void InsertInformationRecord(std::int64_t key, R_InformationRecord* record);
	void RemoveInformationRecord(std::int64_t key);
	R_InformationRecord* GetInformationRecord(std::int64_t key);
	R_InformationRecord* GetInformationRecord(std::string key);
	R_InformationRecord* GetInformationRecord(std::wstring wstringKey);
	R_InformationRecord* GetInformationRecordByIndex(int index);
	void RemoveAllInfoRecord();
	int GetInfoMapCount();
	//vectorinformation
	std::vector<R_InformationRecord*>& GetVecInformation();

	void InsertInformationFilter(std::int64_t key);
	void InsertInformationFilter(std::string key);
	void InsertInformationFilter(std::wstring wstringKey);
	void RemoveInformationFilter();
	std::vector<std::int64_t>& GetInformationFilter();

	void InsertPointRecord(std::int64_t key, R_PointRecord* record);
	void RemovePointRecord(std::int64_t key, R_PointRecord* record);
	R_PointRecord* GetPointRecord(std::int64_t key);
	R_PointRecord* GetPointRecordByIndex(int index);
	void RemoveAllPointRecord();
	//vecpoint
	std::vector<R_PointRecord*>& GetVecPoint();


	void InsertMultiPointRecord(std::int64_t key, R_MultiPointRecord* record);
	void RemoveMultiPointRecord(std::int64_t key);
	R_MultiPointRecord* GetMultiPointRecord(std::int64_t key);
	R_MultiPointRecord* GetMultiPointRecordByIndex(int index);
	void RemoveAllMultRecord();
	//vecMult
	std::vector<R_MultiPointRecord*>& GetVecMultiPoint();


	bool InsertCurveRecord(std::int64_t key, R_CurveRecord* record);
	void RemoveCurveRecord(std::int64_t key, R_CurveRecord* record);
	R_CurveRecord* GetCurveRecord(std::int64_t key);
	R_CurveRecord* GetCurveRecordByIndex(int index);
	void RemoveAllCurRecord();
	//veccurve
	std::vector<R_CurveRecord*>& GetVecCurve();


	void InsertCompositeCurveRecord(std::int64_t key, R_CompositeRecord* record);
	void RemoveCompositeCurveRecord(std::int64_t key, R_CompositeRecord* record);

	R_CompositeRecord* GetCompositeCurveRecord(std::int64_t key);
	R_CompositeRecord* GetCompositeCurveRecordByIndex(int index);
	void RemoveAllComRecord();
	std::vector<R_CompositeRecord*>& GetVecComposite();


	void InsertSurfaceRecord(std::int64_t key, R_SurfaceRecord* record);
	void RemoveSurfaceRecord(std::int64_t key, R_SurfaceRecord* record);
	R_SurfaceRecord* GetSurfaceRecord(std::int64_t key);
	R_SurfaceRecord* GetSurfaceRecordByIndex(int index);
	void RemoveAllSurRecord();
	std::vector<R_SurfaceRecord*>& GetVecSurface();

	void InsertFeatureRecord(std::int64_t key, R_FeatureRecord* record);
	void RemoveFeatureRecord(std::int64_t key);

	R_FeatureRecord* GetFeatureRecord(std::int64_t key);
	R_FeatureRecord* GetFeatureRecord(std::string key);
	R_FeatureRecord* GetFeatureRecord(std::wstring wstringKey);
	R_FeatureRecord* GetFeatureRecordByIndex(int index);
	void RemoveFeatureMapKey(long long key);
	void RemoveAllFeatureRecord();
	std::vector<R_FeatureRecord*>& GetVecFeature();

	void InsertFeatureFilter(std::int64_t key);
	void InsertFeatureFilter(std::string key);
	void InsertFeatureFilter(std::wstring wstringKey);
	void RemoveFeatureFilter();
	std::vector<std::int64_t>& GetFeatureFilter();

	//============================================================================//
	int GetCount_InformationRecord();
	int GetCount_PointRecord();
	int GetCount_MultiPointRecord();
	int GetCount_CurveRecord();
	int GetCount_CompositeCurveRecord();
	int GetCount_SurfaceRecord();
	int GetCount_FeatureTypeRecord();

	// The number of records in the DSSI field.
	int GetMetaCount_InformationRecord();
	int GetMetaCount_PointRecord();
	int GetMetaCount_MultiPointRecord();
	int GetMetaCount_CurveRecord();
	int GetMetaCount_CompositeCurveRecord();
	int GetMetaCount_SurfaceRecord();
	int GetMetaCount_FeatureTypeRecord();
	bool Check();
	// An update dataset (application profile 2: the ".001", ".002" ... files of a cell) put into
	// this base cell: its records are inserted, deleted and modified as each one says, and the
	// feature model is made again. The update must be the next one of the cell (same edition,
	// update number one more) or nothing is done; `message` then says why.
	S101UpdateReport ApplyUpdate(S101Cell& update);
	// Likewise from a file.
	S101UpdateReport ApplyUpdateFile(const std::wstring& path);
	// The update files next to a base file, in order: ".001", ".002" ... as far as they go on
	// without a gap.
	static std::vector<std::wstring> FindUpdateFiles(const std::wstring& basePath);
	// Fills `update`, an empty cell, with the update dataset that makes `before` - this cell as
	// it was - into this cell: the next update of `before`, dated `referenceDate` (YYYYMMDD;
	// today when empty). Nothing is made when the two do not differ, or are not two states of
	// one base cell of the same edition and update number; `message` then says why.
	S101UpdateMade MakeUpdate(S101Cell& before, S101Cell& update, const std::wstring& referenceDate = L"");
	// Likewise, with the cell as it was read from a file and the update written to one.
	S101UpdateMade MakeUpdateFile(const std::wstring& beforePath, const std::wstring& updatePath, const std::wstring& referenceDate = L"");
	// The file of update `updateNumber` of a base file: ".001" for 1.
	static std::wstring UpdateFilePath(const std::wstring& basePath, int updateNumber);
	// Applies `cell`, which this cell owns from then on.
	bool Update(S101Cell* cell);

	int GetCMFX();
	int GetCMFY();
	int GetCMFZ();

	void SetAllNumericCode(FeatureCatalogue* fc);
	void SetAllCode(FeatureCatalogue* fc);
	void SetAllCode();

private:

	void InitCurveSuppression();

	bool InformationRecordHasAttributeField();
	bool InformationRecordHasInformationAssociationField();
	bool PointRecordHasInformationAssociationField();
	bool MultiPointRecordHasInformationAssociationField();
	bool CurveRecordHasInformationAssociationField();
	bool CompositeCurveHasInformationAssociationField();
	bool SurfaceRecordHasInformationAssociationField();
	bool FeatureRecordHasAttributeField();
	bool FeatureRecordHasInformationAssociationField();
	bool FeatureRecordHasSpatialAssociationField();
	bool FeatureRecordHasFeatureAssociationField();
	bool FeatureRecordHasMaskedSpatialTypeField();

public:
	// Of the dataset identification: the chart's name, its edition, update and date of issue.
	std::wstring GetChartName();
	std::string GetEditionNumber();
	std::string GetUpdateNumber();
	std::wstring GetUpdateNumberW();
	std::wstring GetIssueDateW();

public:
	GF::ObjectType* GetObjectType(int type, std::string id) override;

	std::wstring GetFeatureTypeCodeByID(std::wstring id) override;
	std::wstring GetFeatureTypeCodeByID(std::string id) override;
	std::wstring GetFeatureTypeCodeByID(int id) override;

	std::wstring GetInformationTypeCodeByID(std::wstring id) override;
	std::wstring GetInformationTypeCodeByID(std::string id) override;
	std::wstring GetInformationTypeCodeByID(int id) override;

	int GetFeatureCount() override;
	int GetInformationCount() override;

	// The input of XSLT portrayal rules (the products other than S-101 whose rules are XSLT),
	// in the form the GML model writes: every feature with its primitive and its attributes.
	bool SaveToInputXML(std::string path) override;

	GF::FeatureType* GetFeatureType(std::string id) override;
	GF::FeatureType* GetFeatureTypeByIndex(int index) override;

	GF::InformationType* GetInformationType(std::string id) override;
	GF::InformationType* GetInformationTypeByIndex(int index) override;

	std::string GetFeatureAssociationCode(GF::FeatureType* featureType, int index) override;
	std::string GetFeatureAssociationRoleCode(GF::FeatureType* featureType, int index) override;

	std::string GetInformationAssociationCode(GF::FeatureType* featureType, int index) override;
	std::string GetInformationAssociationRoleCode(GF::FeatureType* featureType, int index) override;

	std::string GetInformationAssociationCode(GF::InformationType* informationType, int index) override;
	std::string GetInformationAssociationRoleCode(GF::InformationType* informationType, int index) override;

	//std::string GetObjectAttributeCode(int type, std::string id, int index) override;

	//int GetFeatureAttributeCount(std::string id) override;
	std::string GetFeatureAttributeCode(std::string id, int index) override;

	//int GetInformationAttributeCount(std::string id) override;
	std::string GetInformationAttributeCode(std::string id, int index) override;

	int CoordinateMultiplicationFactorForX();
	int CoordinateMultiplicationFactorForY();
	int CoordinateMultiplicationFactorForZ();

	std::vector<std::string> Query(MBR mbr) override;
	std::vector<std::string> QueryToSurface(MBR mbr) override;
	std::vector<std::string> QueryToCurve(MBR mbr) override;
	std::vector<std::string> QueryToPoint(MBR mbr) override;
	std::vector<std::string> QueryToMultiPoint(MBR mbr) override;

	// write gml
	S100GML::DatasetIdentificationInformation GetDatasetIdentificationInformation();
	void WritePointRecord(pugi::xml_node& node, R_PointRecord* record);

	bool ATTRtoAttribute();
	bool ATTRtoAttribute(R_FeatureRecord* fr);
	void AddATTRtoAttribute(std::int64_t key);	
	void DeleteATTRtoAttribute(std::int64_t key);
	void UpdateATTRtoAttribute(std::int64_t key);

	// The attributes of the feature model of one record, made again from its ATTR field. The
	// associations of the record are left as they are.
	void RebuildAttributes(R_FeatureRecord* fr);
	void RebuildAttributes(R_InformationRecord* ir);
	// Likewise the associations, from the FASC and INAS fields.
	void RebuildAssociations(R_FeatureRecord* fr);
	// The geometry of a feature, made again from the spatial records it refers to.
	void RebuildGeometry(R_FeatureRecord* fr);
	// Takes out the spatial records in `names` that no feature uses any more, directly or through
	// a curve, a composite curve or a surface. The number taken out.
	int RemoveUnusedSpatialRecords(const std::vector<std::int64_t>& names);
	// The spatial records a feature is made of, down to the points its curves begin and end at.
	std::vector<std::int64_t> SpatialRecordsOf(R_FeatureRecord* fr);
	void RebuildAssociations(R_InformationRecord* ir);

	Version GetVersion() const;

private:
	bool FeatureAttrToAttribute();
	bool FeatureAttrToAttribute(R_FeatureRecord* fr);
	bool InformationAttrToAttribute();
	bool InformationAttrToAttribute(R_InformationRecord* ir);
	bool FeatureFeatureAssociationToGFM();
	bool FeatureFeatureAssociationToGFM(R_FeatureRecord* fr);
	bool FeatureInformationAssociationToGFM();
	bool FeatureInformationAssociationToGFM(R_FeatureRecord* fr);
	bool InformationAssociationToGFM();
	bool InformationAssociationToGFM(R_InformationRecord* ir);
};