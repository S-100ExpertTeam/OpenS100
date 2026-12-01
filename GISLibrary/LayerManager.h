#pragma once 

 

#include "S101Cell.h" 

#include "Layer.h" 

 

#include "../FeatureCatalog/FeatureCatalogue.h" 

 

#include "../GeoMetryLibrary/ENCCommon.h" 

 

#include <vector> 

#include <list> 

#include <functional> 

#include <unordered_map> 

 

using namespace GISLibrary; 

 

class Scaler; 

class ENCCell; 

class PortrayalCatalogue; 

class SENC_Instruction; 

class DrawingSet; 

class CatalogManager; 

 

class LayerManager 

{ 

public: 

LayerManager(D2D1Resources* d2d1); 

LayerManager(Scaler* scaler, CatalogManager* catalogManager, D2D1Resources* d2d1); 

virtual ~LayerManager(); 

 

public: 

Scaler* scaler = nullptr; 

CatalogManager* catalogManager = nullptr; 

 

// Background layer 

Layer backgroundLayer; 

 

std::list<Layer*> layers; 

std::unordered_map<int, Layer*> mapLayer; // Key : ID 

std::unordered_map<std::wstring, Layer*> existLayer; // 08.05 어떤 이름의 파일이 존자해는지 확인하기 위해 추가 

 

MBR mbr; 

 

// RCID of already rendered curveRecords 

//std::set<int> lineSuppressionMap; 

bool m_baseMapOn = true; 

bool onIC = false;  //false; 

bool m_isScreenFitEnabled = true; 

 

protected: 

D2D1Resources* D2 = nullptr; 

 

private: 

// S-101 Filter  

// Key : FeatureType code 

// Value : On/Off 

std::unordered_map<std::wstring, bool> featureOnOffMap; 

 

double s100Scale = -1; 

 

public: 

void MoveLayerFromList(int from, int to); 

bool IsContainFilePathToLayer(std::wstring _filepath); 

 

void SetViewMBR(RECT r); 

 

bool AddBackgroundLayer(CString _filepath); 

 

// Success : id (> 0) 

// Fail : -1 

int AddLayer(CString _filepath); 

int AddLayer(Layer* layer); 

int AddLayer(Layer* _layer, CString FilePath, bool InsertBack = true); 

 

int AddLayerFront(CString _filepath); 

int AddLayerFront(Layer* _layer); 

 

int isUpdate(CString filePath); 

bool AddUpdateLayer(Layer* Base, Layer* Update); 

 

void BuildPortrayalCatalogue(Layer* l); 

void S101RebuildPortrayal(); 

void Draw(HDC &hDC, int offset = 0); 

void DrawBackground(HDC &hDC, int offset = 0); 

 

void DrawS100Datasets(HDC &hDC, int offset = 0); 

void DrawECDISMode(HDC& hDC, int offset = 0); 

void DrawNonS100Datasets(HDC &hDC, int offset = 0); 

void DrawS100Layer(HDC& hDC, int offset, S100Layer* layer); 

void SetDrawingInstruction(S100Layer* layer); 

void DrawS100Layer(HDC& hDC, int offset, S100Layer* layer, int minPriority, int maxPriority); 

 

void AddSymbolDrawing( 

int , 

HDC &hdc, 

int offset, 

std::list<SENC_Instruction*>* augmentedRay, 

std::list<SENC_Instruction*>* augmentedPath, 

std::list<SENC_Instruction*>* point, 

std::list<SENC_Instruction*>* line, 

std::list<SENC_Instruction*>* area, 

std::list<SENC_Instruction*>* text, 

PortrayalCatalogue *pc = nullptr); 

 

void DrawInformationLayer(HDC& hDC, Layer* layer); 

void DrawInformationLayer(HDC& hDC, int nIndex); 

void DrawInformationLayerByKey(HDC& hDC, int key); 

 

Layer* GetLayer(int index); 

Layer* GetLayerByKey(int key); 

 

CString GetLayerName(int index); 

CString GetLayerNameByKey(int key); 

 

bool IsOn(int index); 

bool IsOnByKey(int key); 

 

void DeleteLayer(int index); 

void DeleteLayer(CString filepath); 

void DeleteLayerByKey(int key); 

void FindPathDeleteLayer(CString FindLayerPath); 

 

void ReMBR(); 

 

void ChangeS100ColorPalette(GeoMetryLibrary::ColorTable value); 

void ChangeS100ColorPalette(std::wstring paletteName); 

 

Scaler* GetScaler(); 

//D2D1Resources* GetD2D1Resources(); 

 

void SuppressS101Lines(std::set<int>& drawingPriority, DrawingSet* drawingSet); 

 

int LayerCount(); 

 

// Return type : enum S100_FileType 

static S100_FileType CheckFileType(CString path, int update); 

static S100_FileType CheckFileType(CString path); 

 

int CreateLayerID(); 

 

int pathToProductNumber(CString path); 

 

void SetS100Scale(double value); 

int GetS100Scale(); 

 

void DrawNoDataBackground(HDC& hDC);   // S-98 Ed 3.0.0 11.5.1 no data area 

void ApplyViewingGroupSettings();   // DISPLAY_MODE, TEXT 등 사용자 설정을 PC 의 필터에 전달 

 

void InitFeatureOnOffMap(); 

//void SetFeatureOnOff(std::wstring code, bool on); 

bool IsFeatureOn(std::wstring& featureTypeCode); 

bool IsFeatureOn(SENC_Instruction* instruction, PortrayalCatalogue* pc);   // OBJECT_SHOW_SETTING_S101 + display base 보호 (S-98 6.1.4) 

 

void OffAllSymbols(); // 추가 

bool SetFeatureTypesOnOff(std::wstring path); // 추가 

 

// 파일 하나를 읽어 완성된 레이어(Open + 포트레이얼)를 만든다. 

Layer* CreateLayer(CString _filepath); 

//int AddLayerByMulti(CString _filepath); 

}; 
