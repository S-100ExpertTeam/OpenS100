#include "stdafx.h" 

#include "LayerManager.h" 

#include "F_ATTR.h" 

#include "R_FeatureRecord.h" 

#include "ATTR.h" 

#include "CodeWithNumericCode.h" 

#include "DrawingSet.h" 

#include "ProcessS101.h" 

#include "PCOutputSchemaManager.h" 

#include "SENC_SpatialReference.h" 

#include "SENC_DisplayList.h" 

#include "SENC_Instruction.h" 

#include "SENC_LineInstruction.h" 

#include "SENC_PointInstruction.h" 

#include "SENC_TextInstruction.h" 

#include "SENC_AlertReference.h" 

#include "SENC_Define.h" 

#include "DRReader.h" 

#include "S100Utilities.h" 

#include "GISLibrary.h" 

#include "F_FASC.h" 

#include "F_INAS.h" 

#include "R_InformationRecord.h" 

#include "S100Layer.h" 

#include "SSurface.h" 

#include "SMultiPoint.h" 

#include "SCompositeCurve.h" 

#include "SPoint.h" 

#include "SCommonFuction.h" 

 

#include "../FeatureCatalog/FeatureCatalogue.h" 

 

#include "../LibMFCUtil/LibMFCUtil.h" 

 

#include "../GeoMetryLibrary/GeometricFuc.h" 

 

#include "../PortrayalCatalogue/PortrayalCatalogue.h" 

 

#include "../LatLonUtility/LatLonUtility.h" 

#include "..\\LatLonUtility\\cpp_util.h" 

 

#include "../PortrayalCatalogue/InstructionType.h" 

 

#include <ctime>  

#include <mmsystem.h>  

#include <string> 

#include <vector> 

#include <map> 

#include <algorithm> 

#include <future> 

#include <chrono> 

#include "S100ExchangeCatalogue.h" 

#include <filesystem> //IsContainFilePathToLayer 수정하면서 추가함.  

 

#include "S101DebugTrace.h" 

 

LayerManager::LayerManager(D2D1Resources* d2d1) 

{ 

CString strFolderPath; 

::GetModuleFileName(NULL, strFolderPath.GetBuffer(MAX_PATH), MAX_PATH); 

strFolderPath.ReleaseBuffer(); 

if (strFolderPath.Find('\\') != -1) 

{ 

for (int i = strFolderPath.GetLength() - 1; i >= 0; i--) 

{ 

TCHAR ch = strFolderPath[i]; 

strFolderPath.Delete(i); 

if (ch == '\\') break; 

} 

} 

 

D2 = d2d1; 

} 

 

LayerManager::LayerManager(Scaler* scaler, CatalogManager* catalogManager, D2D1Resources* d2d1) : LayerManager(d2d1) 

{ 

this->scaler = scaler; 

this->catalogManager = catalogManager; 

} 

 

LayerManager::~LayerManager() 

{ 

for (auto i = layers.begin(); i != layers.end(); i++) 

{ 

delete* i; 

} 

layers.clear(); 

 

featureOnOffMap.clear(); 

} 

 

void LayerManager::MoveLayerFromList(int from, int to) { 

if (from == to) return; 

 

auto fromIt = std::next(layers.begin(), from); 

auto toIt = std::next(layers.begin(), to); 

 

layers.splice(toIt, layers, fromIt); 

} 

 

bool LayerManager::IsContainFilePathToLayer(std::wstring _filepath) 

{ 

std::filesystem::path p(_filepath); 

std::wstring fileName = p.filename().wstring(); 

auto item = existLayer.find(fileName); 

if (item != existLayer.end()) 

{ 

return true; 

} 

 

return false; 

} 

 

bool LayerManager::AddBackgroundLayer(CString _filepath) 

{ 

CString file_extension = LibMFCUtil::GetExtension(_filepath); 

 

if (file_extension.CompareNoCase(_T("SHP")) == 0)  

{ 

if (backgroundLayer.Open(_filepath, D2) == false) 

{ 

return false; 

} 

} 

 

double xmin = scaler->mxMinLimit; 

double xmax = scaler->mxMaxLimit; 

double ymin = scaler->myMinLimit; 

double ymax = scaler->myMaxLimit; 

 

MBR _mbr(xmin, ymin, xmax, ymax); 

if (m_isScreenFitEnabled) 

scaler->SetMap(_mbr); 

mbr.SetMBR(_mbr); 

 

return TRUE; 

} 

 

int LayerManager::AddLayer(Layer* _layer , CString FilePath, bool InsertBack) 

{ 

if (_layer == nullptr) 

{ 

return -1; 

} 

 

_layer->SetID(CreateLayerID()); 

 

if (LayerCount() == 0) 

{ 

MBR newMBR = _layer->GetMBR(); 

if (newMBR.IsEmpty()) 

{ 

newMBR.Extent(0.001); 

} 

 

mbr.SetMBR(newMBR); 

if (m_isScreenFitEnabled) 

scaler->SetMap(mbr); 

} 

else 

{ 

mbr.CalcMBR(_layer->m_mbr); 

} 

 

if (FilePath == "") 

layers.push_back(_layer); 

else 

{ 

for (auto it = layers.begin(); it != layers.end(); ++it) { 

if ((*it)->GetLayerPath() == FilePath) 

{ 

if (InsertBack) { 

it++; 

layers.insert(it, _layer); 

break; 

} 

else 

{ 

layers.insert(it, _layer); 

break; 

} 

 

} 

} 

} 

 

 

mapLayer.insert({ _layer->GetID(), _layer }); 

 

// (08_06) 추가 

// Layer* 가 정상적으로 생성되고 ID를 받은 시점에 해시맵에 등록 

std::filesystem::path p((LPCTSTR)_layer->GetLayerPath()); 

std::wstring fileName = p.filename().wstring(); 

existLayer[fileName] = _layer;  

 

 

return _layer->GetID(); 

} 

 

int LayerManager::AddLayer(Layer* _layer) 

{ 

if (_layer == nullptr) 

{ 

return -1; 

} 

 

_layer->SetID(CreateLayerID()); 

 

if (LayerCount() == 0) 

{ 

MBR newMBR = _layer->GetMBR(); 

if (newMBR.IsEmpty()) 

{ 

newMBR.Extent(0.001); 

} 

 

mbr.SetMBR(newMBR); 

if (m_isScreenFitEnabled) 

scaler->SetMap(mbr); 

} 

else 

{ 

mbr.CalcMBR(_layer->m_mbr); 

} 

 

layers.push_back(_layer); 

mapLayer.insert({ _layer->GetID(), _layer }); 

 

// neusi(08_06) 

// Layer* 가 정상적으로 생성되고 ID를 받은 시점에 해시맵에 등록 

std::filesystem::path p((LPCTSTR)_layer->GetLayerPath()); 

std::wstring fileName = p.filename().wstring(); 

existLayer[fileName] = _layer; 

 

return _layer->GetID(); 

} 

 

 

int LayerManager::AddLayerFront(Layer* _layer) 

{ 

if (_layer == nullptr) 

{ 

return -1; 

} 

 

_layer->SetID(CreateLayerID()); 

 

if (LayerCount() == 0) 

{ 

MBR newMBR = _layer->GetMBR(); 

if (newMBR.IsEmpty()) 

{ 

newMBR.Extent(0.001); 

} 

 

mbr.SetMBR(newMBR); 

if (m_isScreenFitEnabled) 

scaler->SetMap(mbr); 

} 

else 

{ 

mbr.CalcMBR(_layer->m_mbr); 

} 

 

layers.push_front(_layer); 

mapLayer.insert({ _layer->GetID(), _layer }); 

 

return _layer->GetID(); 

} 

 

bool LayerManager::AddUpdateLayer(Layer* Base, Layer* Update) 

{ 

 

return false; 

} 

 

int LayerManager::isUpdate(CString filePath) 

{ 

CString file_extension = LibMFCUtil::GetExtension(filePath); 

 

try 

{ 

int value = _ttoi(file_extension); 

return value; 

} 

catch (std::exception e) 

{ 

return 0; 

} 

 

return 0; 

} 

 

int LayerManager::AddLayer(CString _filepath) //in 

{ 

Layer* layer = nullptr; 

size_t fitor = std::wstring::npos; 

 

S100_FileType fileType = CheckFileType(_filepath); 

 

if (fileType == S100_FileType::FILE_Shape || 

fileType == S100_FileType::FILE_ETC) // out 

{ 

layer = new Layer(); 

if (layer->Open(_filepath, D2, this) == false) 

{ 

delete layer; 

return -1; 

} 

} 

else if (fileType == S100_FileType::FILE_S_100_VECTOR || fileType == S100_FileType::FILE_S_100_GRID_H5) // in 

{ 

auto productNumber = pathToProductNumber(_filepath); 

FeatureCatalogue* fc = nullptr; 

PortrayalCatalogue* pc = nullptr; 

fc = catalogManager->getFC(productNumber); 

pc = catalogManager->getPC(productNumber); 

 

if (fc) 

{ 

layer = new S100Layer(productNumber, fc, pc); 

if ((S100Layer*)layer->Open(_filepath, D2, this) == false) //  

{ 

delete layer; 

return -1; 

} 

 

BuildPortrayalCatalogue(layer); 

} 

} 

 

if (!layer || 

!layer->m_spatialObject) 

{ 

if (layer) 

{ 

delete layer; 

} 

 

return -1; 

} 

 

auto tempTypePtr = dynamic_cast<S100ExchangeCatalogue*>(layer->m_spatialObject); 

if (tempTypePtr != nullptr) 

{ 

CString firstlayerfilepath = tempTypePtr->GetFirstLayerFilePath(); 

AddLayer(layer, firstlayerfilepath, false); 

} 

else 

{ 

AddLayer(layer); 

} 

 

return layer->GetID(); 

} 

 

int LayerManager::AddLayerFront(CString _filepath) 

{ 

Layer* layer = nullptr; 

size_t fitor = std::wstring::npos; 

 

S100_FileType fileType = CheckFileType(_filepath); 

 

if (fileType == S100_FileType::FILE_Shape || 

fileType == S100_FileType::FILE_ETC) 

{ 

layer = new Layer(); 

if (layer->Open(_filepath, D2, this) == false) 

{ 

delete layer; 

return -1; 

} 

} 

else if (fileType == S100_FileType::FILE_S_100_VECTOR || fileType == S100_FileType::FILE_S_100_GRID_H5) 

{ 

auto productNumber = pathToProductNumber(_filepath); 

auto fc = catalogManager->getFC(productNumber); 

auto pc = catalogManager->getPC(productNumber); 

 

if (fc) 

{ 

layer = new S100Layer(fc, pc); 

if ((S100Layer*)layer->Open(_filepath, D2, this) == false) 

{ 

delete layer; 

return -1; 

} 

 

BuildPortrayalCatalogue(layer); 

} 

} 

 

if (!layer || 

!layer->m_spatialObject) 

{ 

if (layer) 

{ 

delete layer; 

} 

 

return -1; 

} 

 

 

AddLayerFront(layer); 

 

return layer->GetID(); 

} 

 

 

// 멀티스레드용, int LayerManager::AddLayer(CString _filepath) 를 모방. AddLayer 는 순서대로 해야 하므로, 밖으로 뺌 

Layer* LayerManager::CreateLayer(CString _filepath) 

{ 

Layer* layer = nullptr; 

 

S100_FileType fileType = CheckFileType(_filepath); 

 

if (fileType == S100_FileType::FILE_Shape || 

fileType == S100_FileType::FILE_ETC) 

{ 

layer = new Layer(); 

if (layer->Open(_filepath, D2, this) == false) 

{ 

delete layer; 

return nullptr; 

} 

} 

else if (fileType == S100_FileType::FILE_S_100_VECTOR || fileType == S100_FileType::FILE_S_100_GRID_H5) 

{ 

auto productNumber = pathToProductNumber(_filepath); 

FeatureCatalogue* fc = catalogManager->getFC(productNumber); 

PortrayalCatalogue* pc = catalogManager->getPC(productNumber); 

 

if (fc) 

{ 

layer = new S100Layer(productNumber, fc, pc); 

if (layer->Open(_filepath, D2, this) == false) 

{ 

delete layer; 

return nullptr; 

} 

 

BuildPortrayalCatalogue(layer); 

} 

} 

 

if (!layer || !layer->m_spatialObject) 

{ 

delete layer; 

return nullptr; 

} 

 

return layer; 

} 

 

//===================================================== 

 

void LayerManager::Draw(HDC& hdc, int offset) 

{ 

DrawBackground(hdc, offset); 

 

DrawS100Datasets(hdc, offset); 

 

DrawNonS100Datasets(hdc, offset); 

 

//gisLib->D2.Begin(hdc, rectView); 

//gisLib->DrawS100Symbol(101, L"NORTHAR1", 30, 50, 0); 

//gisLib->DrawScaleBar(); 

//gisLib->D2.End(); 

} 

 

void LayerManager::DrawInformationLayer(HDC& hDC, Layer* layer) 

{ 

if (nullptr == layer) 

{ 

return; 

} 

 

if (false == MBR::CheckOverlap(scaler->GetMap(), layer->m_mbr)) 

{ 

return; 

} 

 

Gdiplus::Graphics graphics(hDC); 

graphics.SetSmoothingMode(SmoothingModeHighQuality); 

 

Color internalColor(50, 255, 0, 0); 

Color lineColor(255, 255, 0, 0); 

 

SolidBrush internalBrush(internalColor); 

Pen linePen(lineColor); 

 

auto mbr = layer->GetMBR(); 

long sxmin = 0; 

long symax = 0; 

 

// Internal coordinate system -> Screen coordinate system. 

scaler->WorldToDevice(mbr.xmin, mbr.ymin, &sxmin, &symax); 

 

long sxmax = 0; 

long symin = 0; 

scaler->WorldToDevice(mbr.xmax, mbr.ymax, &sxmax, &symin); 

 

RectF position = { 

(float)sxmin, 

(float)symin, 

(float)sxmax - sxmin, 

(float)symax - symin 

}; 

 

Gdiplus::Font F(L"Arial", 20, FontStyleRegular, UnitPixel); 

SolidBrush B(Color(0, 0, 255)); 

StringFormat sf; 

 

CString layername; 

layername.Format(_T("LayerName : %s \n"), layer->GetLayerName()); 

CString strLayer; 

strLayer.Format(_T("LayerType : %s \n"), layer->GetLayerType()); 

layername += strLayer; 

 

sf.SetAlignment(StringAlignmentNear); 

sf.SetLineAlignment(StringAlignmentNear); 

 

graphics.DrawRectangle(&linePen, position.X, position.Y, position.Width, position.Height); 

graphics.FillRectangle(&internalBrush, position.X, position.Y, position.Width, position.Height); 

graphics.DrawString(layername, -1, &F, position, &sf, &B); 

} 

 

void LayerManager::DrawInformationLayer(HDC& hDC, int nindex) 

{ 

auto selectedLayer = GetLayer(nindex); 

 

if (nullptr == selectedLayer) 

{ 

return; 

} 

 

DrawInformationLayer(hDC, selectedLayer); 

} 

 

void LayerManager::DrawInformationLayerByKey(HDC& hDC, int key) 

{ 

auto selectedLayer = GetLayerByKey(key); 

 

if (nullptr == selectedLayer) 

{ 

return; 

} 

 

DrawInformationLayer(hDC, selectedLayer); 

} 

 

void LayerManager::AddSymbolDrawing( 

int drawingPrioriy, 

HDC& hdc, 

int offset, 

std::list<SENC_Instruction*>* augmentedRay, 

std::list<SENC_Instruction*>* augmentedPath, 

std::list<SENC_Instruction*>* point, 

std::list<SENC_Instruction*>* line, 

std::list<SENC_Instruction*>* area, 

std::list<SENC_Instruction*>* text, 

PortrayalCatalogue* pc) 

{ 

std::list<D2D1_POINT_2F> points; 

 

D2->pRT->SetTransform(scaler->GetMatrix()); 

 

// Area 

for (auto i = area[drawingPrioriy].begin(); i != area[drawingPrioriy].end(); i++) 

{ 

auto instruction = *i; 

 

D2->pBrush->SetOpacity(1.0f); 

instruction->DrawInstruction( 

D2, 

scaler, 

pc); 

} 

 

// Line 

for (auto i = line[drawingPrioriy].begin(); i != line[drawingPrioriy].end(); i++) 

{ 

auto instruction = *i; 

instruction->DrawInstruction( 

D2, 

scaler, 

pc); 

} 

 

D2->pRT->SetTransform(D2D1::Matrix3x2F::Identity()); 

 

// AugmentedRay 

for (auto i = augmentedRay[drawingPrioriy].begin(); i != augmentedRay[drawingPrioriy].end(); i++) 

{ 

auto instruction = *i; 

instruction->DrawInstruction(D2, scaler, pc); 

} 

 

// AugmentedPath 

for (auto i = augmentedPath[drawingPrioriy].begin(); i != augmentedPath[drawingPrioriy].end(); i++) 

{ 

auto instruction = *i; 

instruction->DrawInstruction(D2, scaler, pc); 

} 

 

// Point 

for (auto i = point[drawingPrioriy].begin(); i != point[drawingPrioriy].end(); i++) 

{ 

auto instruction = (SENC_PointInstruction*)*i; 

 

points.clear(); 

instruction->GetDrawPoints(scaler, points); 

 

for (auto pi = points.begin(); pi != points.end(); pi++) 

{ 

// rotate Point 

if (scaler->GetRotationDegree()) 

{ 

double radian = (180 - scaler->GetRotationDegree()) * DEG2RAD; 

 

FLOAT tempX = (float)(scaler->soy - pi->y) * (float)sin(radian) + (float)(scaler->sox - pi->x) * (float)cos(radian); 

FLOAT tempY = (float)(scaler->soy - pi->y) * (float)cos(radian) - (float)(scaler->sox - pi->x) * (float)sin(radian); 

 

pi->x = tempX + (float)scaler->sox; 

pi->y = tempY + (float)scaler->soy; 

} 

 

float rotation = 0; 

 

if ((instruction->symbol)->rotation) 

{ 

rotation = (float)(instruction->symbol)->rotation; 

} 

 

float instructionScale = (instruction->symbol)->scaleFactor; 

 

if (instruction && instruction->symbol) 

{ 

auto s100PCManager = pc->GetS100PCManager(); 

 

if (s100PCManager) 

{ 

 

#if S101_DEBUG_TRACE 

S101Dbg::LogDraw(instruction); 

#endif 

auto pRenderTarget = D2->RenderTarget(); 

 

D2D1::Matrix3x2F oldTransform; 

pRenderTarget->GetTransform(&oldTransform); 

 

s100PCManager->Draw( 

pugi::as_utf8(instruction->symbol->reference), 

pRenderTarget, 

D2->SolidColorBrush(), 

D2->SolidStrokeStyle(), 

D2D1::Point2F(pi->x, pi->y), 

rotation, 

5, 

(FLOAT)scaler->GetPixelStretchY(pi->y)); 

 

pRenderTarget->SetTransform(oldTransform); 

} 

} 

} 

} 

 

// Text  

// (표시 여부는 PC 의 text viewing group layer 100/101/102 로 정한다: S-100 Part 9 9-11.1.3) 

{ 

D2->pBrush->SetOpacity(1.0f); 

D2->pBrush->SetColor(D2D1::ColorF(D2D1::ColorF::Black)); 

if (text[drawingPrioriy].size() > 0) 

{ 

HWND hWnd = ::GetActiveWindow(); 

HDC hdc = ::GetDC(hWnd); 

 

int dpiX = GetDeviceCaps(hdc, LOGPIXELSX);    // Monitor x axis dpi. 

int dpiY = GetDeviceCaps(hdc, LOGPIXELSY);    // Monitor y axis dpi. 

::ReleaseDC(hWnd, hdc); 

D2D1_SIZE_F renderTargetSize = D2->pRT->GetSize(); 

 

for (auto i = text[drawingPrioriy].begin(); i != text[drawingPrioriy].end(); i++) 

{ 

auto instruction = (SENC_TextInstruction*)*i; 

points.clear(); 

instruction->GetDrawPoints(scaler, points); 

 

SENC_TextPoint* textPoint = instruction->textPoint; 

auto itorTp = textPoint->elements.begin(); 

 

if (itorTp != textPoint->elements.end()) 

{ 

unsigned textSize = 1; 

SENC_Element* element = *itorTp; 

 

std::wstring viewString = element->text.value; 

 

int angle = element->font.slant; 

double radian = 0; 

if (angle) 

{ 

radian = -angle / 180. * M_PI; 

} 

 

int bodySize = (int)(element->bodySize * (float)1.358); 

 

IDWriteTextFormat* useWTF = nullptr; 

 

if (element->font.isUpright()) 

{ 

useWTF = D2->getWriteTextFormat(bodySize); 

} 

else 

{ 

useWTF = D2->getSlantWriteTextFormat(bodySize); 

} 

 

useWTF->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP); 

 

if (!instruction->textMatrix) 

{ 

IDWriteTextLayout* textLayout = nullptr; 

float caretX = renderTargetSize.width; 

float caretY = renderTargetSize.height; 

 

const wchar_t* vText = element->text.value.c_str(); 

int vTextSize = (int)element->text.value.size(); 

D2->pDWriteFactory->CreateTextLayout( 

vText, 

vTextSize, 

useWTF, 

caretX, 

caretY, 

&textLayout 

); 

 

instruction->textMatrix = new DWRITE_TEXT_METRICS(); 

textLayout->GetMetrics(instruction->textMatrix); 

 

SafeRelease(&textLayout); 

} 

 

float width = instruction->textMatrix->width; 

float height = instruction->textMatrix->height; 

 

float offset_x = 0; 

float offset_y = 0; 

 

//// INCH to mm 

/* float offsetUnitX = (dpiX / (float)25.4); 

float offsetUnitY = (dpiY / (float)25.4);*/ 

 

// Determine the size of the Offset 

//float XOFFS = ((float)textPoint->offset.x * offsetUnitX); 

//float YOFFS = -((float)textPoint->offset.y * offsetUnitY); 

float XOFFS = (float)(((float)textPoint->offset.x / 0.32) * 1.358); 

float YOFFS = (float)(-((float)textPoint->offset.y / 0.32) * 1.358); 

 

// HJUST  

// CENTRE 

if (textPoint->horizontalAlignment == CENTER) 

{ 

offset_x = -width / (float)2.; 

} 

// RIGHT 

else if (textPoint->horizontalAlignment == END) 

{ 

offset_x = -width; 

} 

// LEFT 

else if (textPoint->horizontalAlignment == START) 

{ 

offset_x = 0; 

} 

else 

{ 

offset_x = 0; 

} 

 

// VJUST 

// BOTTOM 

if (textPoint->verticalAlignment == BOTTOM) 

{ 

offset_y = -height; 

} 

// CENTRE 

else if (textPoint->verticalAlignment == CENTER) 

{ 

offset_y = -height / (float)2.; 

} 

// TOP 

else if (textPoint->verticalAlignment == TOP) 

{ 

offset_y = -height; 

} 

else 

{ 

offset_y = -height / (float)2.; 

} 

 

offset_x += XOFFS; 

offset_y += YOFFS; 

 

if (element->pColor) 

{ 

D2->pBrush->SetColor(element->pColor); 

D2->pBrush->SetOpacity(1 - element->foreground.transparency); 

} 

 

for (auto itor = points.begin(); itor != points.end(); itor++) 

{ 

D2D1_POINT_2F* p = &(*itor); 

 

float x = p->x + offset_x; 

float y = p->y + offset_y; 

float width = instruction->textMatrix->width; 

float height = instruction->textMatrix->height; 

 

const wchar_t* vText = element->text.value.c_str(); 

 

int vTextSize = (int)element->text.value.size(); 

 

 

// rotate Point 

if (scaler->GetRotationDegree()) 

{ 

double radian = (180 - scaler->GetRotationDegree()) * DEG2RAD; 

 

FLOAT tempX = (float)(scaler->soy - y) * (float)sin(radian) + (float)(scaler->sox - x) * (float)cos(radian); 

FLOAT tempY = (float)(scaler->soy - y) * (float)cos(radian) - (float)(scaler->sox - x) * (float)sin(radian); 

 

x = tempX + (float)scaler->sox; 

y = tempY + (float)scaler->soy; 

} 

 

D2->pRT->SetTransform(D2D1::Matrix3x2F::Scale(1.0f, (float)scaler->GetPixelStretchY(p->y), D2D1::Point2F(p->x, p->y))); 

D2->pRT->DrawText( 

vText, 

vTextSize, 

useWTF, 

D2D1::RectF(x, y, x + width, y + height), 

D2->pBrush 

); 

} 

} 

} 

} 

} 

} 

 

 

void LayerManager::DrawBackground(HDC &hDC, int offset) 

{ 

if (m_baseMapOn) 

{ 

if (backgroundLayer.IsOn()) 

{ 

if (MBR::CheckOverlap(scaler->GetMap(), backgroundLayer.m_mbr)) 

{ 

backgroundLayer.Draw(hDC, scaler, offset - 360); 

backgroundLayer.Draw(hDC, scaler, offset); 

backgroundLayer.Draw(hDC, scaler, offset + 360); 

} 

} 

} 

} 

 

void LayerManager::DrawS100Datasets(HDC& hdc, int offset) 

{ 

ApplyViewingGroupSettings(); 

DrawNoDataBackground(hdc); 

 

if (onIC == false) 

{ 

for (auto i = layers.begin(); i != layers.end(); i++) 

{ 

auto layer = (*i); 

 

if (layer->IsOn()) 

{ 

if (layer->IsS100Layer()) 

{ 

if (layer->GetFileType() == S100_FileType::FILE_S_100_VECTOR) 

{ 

DrawS100Layer(hdc, offset, (S100Layer*)layer); 

} 

//else if (layer->GetFileType() == S100_FileType::FILE_S_100_GRID_H5) // 원본 디버깅용 빨간박스는 필요없음 

//{ 

// DrawInformationLayer(hdc, layer); 

//} 

} 

} 

} 

} 

else 

{ 

for (auto i = layers.begin(); i != layers.end(); i++) 

{ 

auto layer = (*i); 

 

if (layer->IsOn()) 

{ 

if (layer->IsS100Layer()) 

{ 

if (layer->GetFileType() == S100_FileType::FILE_S_100_VECTOR) 

{ 

SetDrawingInstruction((S100Layer*)layer); 

} 

} 

} 

} 

 

for (auto i = layers.begin(); i != layers.end(); i++) 

{ 

auto layer = (*i); 

 

if (layer->IsOn()) 

{ 

if (layer->IsS100Layer()) 

{ 

if (layer->GetFileType() == S100_FileType::FILE_S_100_VECTOR) 

{ 

DrawS100Layer(hdc, offset, (S100Layer*)layer, 0, 3); 

} 

} 

} 

} 

 

for (auto i = layers.begin(); i != layers.end(); i++) 

{ 

auto layer = (*i); 

 

if (layer->IsOn()) 

{ 

if (layer->IsS100Layer()) 

{ 

if (layer->GetFileType() == S100_FileType::FILE_S_100_GRID_H5) 

{ 

layer->Draw(hdc, scaler); 

} 

} 

} 

} 

 

for (auto i = layers.begin(); i != layers.end(); i++) 

{ 

auto layer = (*i); 

 

if (layer->IsOn()) 

{ 

if (layer->IsS100Layer()) 

{ 

if (layer->GetFileType() == S100_FileType::FILE_S_100_VECTOR) 

{ 

DrawS100Layer(hdc, offset, (S100Layer*)layer, 4, 100); 

} 

} 

} 

} 

 

for (auto i = layers.begin(); i != layers.end(); i++) 

{ 

auto layer = (*i); 

 

if (layer->IsOn()) 

{ 

if (layer->IsS100Layer()) 

{ 

if (layer->GetFileType() == S100_FileType::FILE_S_100_VECTOR) 

{ 

auto s100Layer = (S100Layer*)layer; 

s100Layer->InitDraw(); 

} 

} 

} 

} 

} 

} 

 

void LayerManager::DrawECDISMode(HDC& hDC, int offset) 

{ 

for (auto i = layers.begin(); i != layers.end(); i++) 

{ 

auto layer = (*i); 

 

if (!layer->IsS100Layer()) 

{ 

layer->Draw(hDC, scaler, offset); 

} 

} 

} 

 

void LayerManager::DrawNonS100Datasets(HDC& hDC, int offset) 

{ 

for (auto i = layers.begin(); i != layers.end(); i++) 

{ 

auto layer = (*i); 

 

if (!layer->IsS100Layer()) 

{ 

layer->Draw(hDC, scaler, offset); 

} 

} 

} 

 

// onIC = false 일 경우 실행 

void LayerManager::DrawS100Layer(HDC& hDC, int offset, S100Layer* layer) 

{ 

auto fc = layer->GetFeatureCatalog(); 

auto pc = layer->GetPC(); 

layer->InitDraw(); 

 

auto cell = (S101Cell*)layer->GetSpatialObject(); 

if (nullptr == cell->pcManager || 

nullptr == cell->pcManager->displayListSENC) 

{ 

return; 

} 

 

if (false == MBR::CheckOverlap(scaler->GetMap(), layer->m_mbr)) 

{ 

return; 

} 

 

std::list<SENC_Instruction*> itList; 

for (int i = 0; i < DrawingSet::PRIORITY_COUNT; i++) 

{ 

/* 

* Type Of Instruction : InstructionType.h 

* Null(0), Coverage(4), AugmentedPoint(6), AugmentedArea(9)는 조회하지 않는다. 

*/ 

 

int cnt = 0; 

 

// Augmented Ray 

cell->pcManager->displayListSENC->GetDrawingInstruction(i, InstructionType::AugmentedRay, GetS100Scale(), scaler, itList, pc); 

if (itList.size() > 0) 

{ 

auto instructionList = layer->drawingSet.GetAugmentedRayList(i); 

for (const auto& iter : itList) 

{ 

if (!IsFeatureOn(iter, pc))//if (!IsFeatureOn(iter->code)) 

continue; 

instructionList->push_back(iter); 

cnt++; 

} 

} 

 

// Augmented Path 

cell->pcManager->displayListSENC->GetDrawingInstruction(i, InstructionType::AugmentedPath, GetS100Scale(), scaler, itList, pc); 

if (itList.size() > 0) 

{ 

auto instructionList = layer->drawingSet.GetAugmentedPathList(i); 

for (const auto& iter : itList) 

{ 

if (!IsFeatureOn(iter, pc)) 

continue; 

instructionList->push_back(iter); 

cnt++; 

} 

} 

 

// Point 

cell->pcManager->displayListSENC->GetDrawingInstruction(i, InstructionType::Point, GetS100Scale(), scaler, itList, pc); 

if (itList.size() > 0) 

{ 

auto instructionList = layer->drawingSet.GetPointList(i); 

for (const auto& iter : itList) 

{ 

if (!IsFeatureOn(iter, pc)) 

continue; 

instructionList->push_back(iter); 

cnt++; 

} 

} 

 

// Line 

cell->pcManager->displayListSENC->GetDrawingInstruction(i, InstructionType::Line, GetS100Scale(), scaler, itList, pc); 

if (itList.size() > 0) 

{ 

auto instructionList = layer->drawingSet.GetLineList(i); 

for (const auto& iter : itList) 

{ 

if (!IsFeatureOn(iter, pc)) 

continue; 

instructionList->push_back(iter); 

cnt++; 

} 

} 

 

// Area 

cell->pcManager->displayListSENC->GetDrawingInstruction(i, InstructionType::Area, GetS100Scale(), scaler, itList, pc); 

if (itList.size() > 0) 

{ 

auto instructionList = layer->drawingSet.GetAreaList(i); 

for (const auto& iter : itList) 

{ 

if (!IsFeatureOn(iter, pc)) 

continue; 

instructionList->push_back(iter); 

cnt++; 

} 

} 

 

// Text 

cell->pcManager->displayListSENC->GetDrawingInstruction(i, InstructionType::Text, GetS100Scale(), scaler, itList, pc); 

if (itList.size() > 0) 

{ 

auto instructionList = layer->drawingSet.GetTextList(i); 

for (const auto& iter : itList) 

{ 

if (!IsFeatureOn(iter, pc)) 

continue; 

instructionList->push_back(iter); 

cnt++; 

} 

} 

 

if (cnt) 

{ 

layer->drawingPriority.insert(i); 

} 

} 

 

itList.clear(); 

 

// Line Suppression 

SuppressS101Lines(layer->drawingPriority, &layer->drawingSet); 

 

auto rt = D2->pRT; 

rt->BindDC(hDC, scaler->GetScreenRect()); 

rt->BeginDraw(); 

D2->pDWriteTextFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER); 

D2->pDWriteTextFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER); 

 

pc->GetS100PCManager()->CreateBitmapBrush(D2->pRT); 

pc->GetS100PCManager()->InverseMatrixBitmapBrush(scaler->GetInverseMatrix()); 

 

for (auto dp = layer->drawingPriority.begin(); dp != layer->drawingPriority.end(); dp++) 

{ 

AddSymbolDrawing(*dp, hDC, offset, 

layer->drawingSet.GetAugmentedRayList(), 

layer->drawingSet.GetAugmentedPathList(), 

layer->drawingSet.GetPointList(), 

layer->drawingSet.GetLineList(), 

layer->drawingSet.GetAreaList(), 

layer->drawingSet.GetTextList(), 

pc); 

} 

 

pc->GetS100PCManager()->DeleteBitmapBrush(); 

 

rt->EndDraw(); 

} 

 

void LayerManager::SetDrawingInstruction(S100Layer* layer) 

{ 

auto fc = layer->GetFeatureCatalog(); 

auto pc = layer->GetPC(); 

 

auto cell = (S100SpatialObject*)layer->GetSpatialObject(); 

if (nullptr == cell->pcManager || 

nullptr == cell->pcManager->displayListSENC) 

{ 

return; 

} 

 

if (false == MBR::CheckOverlap(scaler->GetMap(), layer->m_mbr)) 

{ 

return; 

} 

 

std::list<SENC_Instruction*> itList; 

for (int i = 0; i < DrawingSet::PRIORITY_COUNT; i++) 

{ 

/* 

* Type Of Instruction 

* 0 : Null Instruction 

* 1 : Point Instruction 

* 2 : Line Instruction 

* 3 : Area Instruction 

* 4 : Text Instruction 

*/ 

int cnt = 0; 

 

// Augmented Ray 

cell->pcManager->displayListSENC->GetDrawingInstruction(i, 7, GetS100Scale(), scaler, itList, pc); 

if (itList.size() > 0) 

{ 

auto instructionList = layer->drawingSet.GetAugmentedRayList(i); 

for (const auto& iter : itList) 

{ 

if (!IsFeatureOn(iter, pc)) //if (!IsFeatureOn(iter->code)) 

continue; 

instructionList->push_back(iter); 

cnt++; 

} 

} 

 

// Augmented Path 

cell->pcManager->displayListSENC->GetDrawingInstruction(i, 8, GetS100Scale(), scaler, itList, pc); 

if (itList.size() > 0) 

{ 

auto instructionList = layer->drawingSet.GetAugmentedPathList(i); 

for (const auto& iter : itList) 

{ 

if (!IsFeatureOn(iter, pc)) 

continue; 

instructionList->push_back(iter); 

cnt++; 

} 

} 

 

// Point 

cell->pcManager->displayListSENC->GetDrawingInstruction(i, 1, GetS100Scale(), scaler, itList, pc); 

if (itList.size() > 0) 

{ 

auto instructionList = layer->drawingSet.GetPointList(i); 

for (const auto& iter : itList) 

{ 

if (!IsFeatureOn(iter, pc)) 

continue; 

instructionList->push_back(iter); 

cnt++; 

} 

} 

 

// Line 

cell->pcManager->displayListSENC->GetDrawingInstruction(i, 2, GetS100Scale(), scaler, itList, pc); 

if (itList.size() > 0) 

{ 

auto instructionList = layer->drawingSet.GetLineList(i); 

for (const auto& iter : itList) 

{ 

if (!IsFeatureOn(iter, pc)) 

continue; 

instructionList->push_back(iter); 

cnt++; 

} 

} 

 

// Area 

cell->pcManager->displayListSENC->GetDrawingInstruction(i, 3, GetS100Scale(), scaler, itList, pc); 

if (itList.size() > 0) 

{ 

auto instructionList = layer->drawingSet.GetAreaList(i); 

for (const auto& iter : itList) 

{ 

if (!IsFeatureOn(iter, pc)) 

continue; 

instructionList->push_back(iter); 

cnt++; 

} 

} 

 

// Text 

cell->pcManager->displayListSENC->GetDrawingInstruction(i, 5, GetS100Scale(), scaler, itList, pc); 

if (itList.size() > 0) 

{ 

auto instructionList = layer->drawingSet.GetTextList(i); 

for (const auto& iter : itList) 

{ 

if (!IsFeatureOn(iter, pc)) 

continue; 

instructionList->push_back(iter); 

cnt++; 

} 

} 

 

if (cnt) 

{ 

layer->drawingPriority.insert(i); 

} 

} 

 

itList.clear(); 

 

// Line Suppression 

if (101 == layer->GetProductNumber()) { 

SuppressS101Lines(layer->drawingPriority, &layer->drawingSet); 

} 

} 

 

// onIC= true 일 때 피처잘림 방지 

void LayerManager::DrawS100Layer(HDC& hDC, int offset, S100Layer* layer, int minPriority, int maxPriority) 

{ 

auto pc = layer->GetPC(); 

if (nullptr == pc) 

{ 

return; 

} 

 

// 레이어 단위 Culling 시 심볼 잘림 방지를 위해 버퍼 적용 

double maxLayerOffsetGeoRad = pc->GetS100PCManager()->GetMaxGlobalGeoOffsetRad(scaler); 

MBR searchArea = scaler->GetMap(); 

searchArea.xmin -= maxLayerOffsetGeoRad; 

searchArea.xmax += maxLayerOffsetGeoRad; 

searchArea.ymin -= maxLayerOffsetGeoRad; 

searchArea.ymax += maxLayerOffsetGeoRad; 

 

if (false == MBR::CheckOverlap(searchArea, layer->m_mbr)) { 

return; 

} 

//if (false == MBR::CheckOverlap(scaler->GetMap(), layer->m_mbr)) { 

// return; 

//} 

 

auto rt = D2->pRT; 

rt->BindDC(hDC, scaler->GetScreenRect()); 

rt->BeginDraw(); 

D2->pDWriteTextFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER); 

D2->pDWriteTextFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER); 

 

pc->GetS100PCManager()->CreateBitmapBrush(D2->pRT); 

pc->GetS100PCManager()->InverseMatrixBitmapBrush(scaler->GetInverseMatrix()); 

 

for (auto dp = layer->drawingPriority.begin(); dp != layer->drawingPriority.end(); dp++) 

{ 

if (*dp >= minPriority && *dp <= maxPriority) 

{ 

AddSymbolDrawing(*dp, hDC, offset, 

layer->drawingSet.GetAugmentedRayList(), 

layer->drawingSet.GetAugmentedPathList(), 

layer->drawingSet.GetPointList(), 

layer->drawingSet.GetLineList(), 

layer->drawingSet.GetAreaList(), 

layer->drawingSet.GetTextList(), 

pc); 

} 

} 

 

pc->GetS100PCManager()->DeleteBitmapBrush(); 

 

rt->EndDraw(); 

} 

 

//void LayerManager::DrawS100Layer(HDC& hDC, int offset, S100Layer* layer) 

//{ 

// auto fc = layer->GetFeatureCatalog(); 

// auto pc = layer->GetPC(); 

// layer->InitDraw(); 

// 

// auto cell = (S101Cell*)layer->GetSpatialObject(); 

// if (nullptr == cell->pcManager || 

// nullptr == cell->pcManager->displayListSENC) 

// { 

// return; 

// } 

// 

// if (false == MBR::CheckOverlap(scaler->GetMap(), layer->m_mbr)) 

// { 

// return; 

// } 

// 

// std::list<SENC_Instruction*> itList; 

// for (int i = 0; i < 100; i++) 

// { 

// /* 

// * Type Of Instruction 

// * 0 : Null Instruction 

// * 1 : Point Instruction 

// * 2 : Line Instruction 

// * 3 : Area Instruction 

// * 4 : Text Instruction 

// */ 

// int cnt = 0; 

// 

// // Augmented Ray 

// cell->pcManager->displayListSENC->GetDrawingInstruction(i, 7, GetS100Scale(), scaler, itList); 

// if (itList.size() > 0) 

// { 

// auto instructionList = layer->drawingSet.GetAugmentedRayList(i); 

// for (const auto& iter : itList) 

// { 

// if (!IsFeatureOn(iter->code)) 

// continue; 

// instructionList->push_back(iter); 

// cnt++; 

// } 

// } 

// 

// // Augmented Path 

// cell->pcManager->displayListSENC->GetDrawingInstruction(i, 8, GetS100Scale(), scaler, itList); 

// if (itList.size() > 0) 

// { 

// auto instructionList = layer->drawingSet.GetAugmentedPathList(i); 

// for (const auto& iter : itList) 

// { 

// if (!IsFeatureOn(iter->code)) 

// continue; 

// instructionList->push_back(iter); 

// cnt++; 

// } 

// } 

// 

// // Point 

// cell->pcManager->displayListSENC->GetDrawingInstruction(i, 1, GetS100Scale(), scaler, itList); 

// if (itList.size() > 0) 

// { 

// auto instructionList = layer->drawingSet.GetPointList(i); 

// for (const auto& iter : itList) 

// { 

// if (!IsFeatureOn(iter->code)) 

// continue; 

// instructionList->push_back(iter); 

// cnt++; 

// } 

// } 

// 

// // Line 

// cell->pcManager->displayListSENC->GetDrawingInstruction(i, 2, GetS100Scale(), scaler, itList); 

// if (itList.size() > 0) 

// { 

// auto instructionList = layer->drawingSet.GetLineList(i); 

// for (const auto& iter : itList) 

// { 

// if (!IsFeatureOn(iter->code)) 

// continue; 

// instructionList->push_back(iter); 

// cnt++; 

// } 

// } 

// 

// // Area 

// cell->pcManager->displayListSENC->GetDrawingInstruction(i, 3, GetS100Scale(), scaler, itList); 

// if (itList.size() > 0) 

// { 

// auto instructionList = layer->drawingSet.GetAreaList(i); 

// for (const auto& iter : itList) 

// { 

// if (!IsFeatureOn(iter->code)) 

// continue; 

// instructionList->push_back(iter); 

// cnt++; 

// } 

// } 

// 

// // Text 

// cell->pcManager->displayListSENC->GetDrawingInstruction(i, 5, GetS100Scale(), scaler, itList); 

// if (itList.size() > 0) 

// { 

// auto instructionList = layer->drawingSet.GetTextList(i); 

// for (const auto& iter : itList) 

// { 

// if (!IsFeatureOn(iter->code)) 

// continue; 

// instructionList->push_back(iter); 

// cnt++; 

// } 

// } 

// 

// if (cnt) 

// { 

// layer->drawingPriority.insert(i); 

// } 

// } 

// 

// itList.clear(); 

// 

// // Line Suppression 

// SuppressS101Lines(layer->drawingPriority, &layer->drawingSet); 

// 

// auto rt = D2->pRT; 

// rt->BindDC(hDC, scaler->GetScreenRect()); 

// rt->BeginDraw(); 

// D2->pDWriteTextFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER); 

// D2->pDWriteTextFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER); 

// 

// pc->GetS100PCManager()->CreateBitmapBrush(D2->pRT); 

// pc->GetS100PCManager()->InverseMatrixBitmapBrush(scaler->GetInverseMatrix()); 

// 

// for (auto dp = layer->drawingPriority.begin(); dp != layer->drawingPriority.end(); dp++) 

// { 

// AddSymbolDrawing(*dp, hDC, offset, 

// layer->drawingSet.GetAugmentedRayList(), 

// layer->drawingSet.GetAugmentedPathList(), 

// layer->drawingSet.GetPointList(), 

// layer->drawingSet.GetLineList(), 

// layer->drawingSet.GetAreaList(), 

// layer->drawingSet.GetTextList(), 

// pc); 

// } 

// 

// pc->GetS100PCManager()->DeleteBitmapBrush(); 

// 

// rt->EndDraw(); 

//} 

 

 

void LayerManager::S101RebuildPortrayal() 

{ 

for (auto i = layers.begin(); i != layers.end(); i++) 

{ 

auto layer = (*i); 

 

if (layer->m_spatialObject->m_FileType == S100_FileType::FILE_S_100_VECTOR) 

{ 

BuildPortrayalCatalogue(layer); 

} 

else if (layer->m_spatialObject->m_FileType == S100_FileType::FILE_S_100_GRID_H5) 

{ 

BuildPortrayalCatalogue(layer); 

} 

else if (layer->m_spatialObject->m_FileType == S100_FileType::FILE_S_100_GRID_BAG) 

{ 

BuildPortrayalCatalogue(layer); 

} 

} 

} 

 

void LayerManager::BuildPortrayalCatalogue(Layer* l) //LayerManager::AddLayer 

{ 

auto pc = ((S100Layer*)l)->GetPC(); 

 

if (pc && 

l->GetFileType() == S100_FileType::FILE_S_100_VECTOR)  

{ 

auto mainRuleFile = pc->GetMainRuleFile(); 

auto fileName = mainRuleFile->GetFileNameW(); 

auto rootPath = pc->GetRootPathW(); 

auto mainRulePath = rootPath + L"Rules\\" + fileName; 

 

if (pc->GetRuleFileFormat() == Portrayal::FileFormat::LUA)  

{ 

ProcessS101::ProcessS101_LUA(mainRulePath, (S100Layer*)l); 

} 

else if (pc->GetRuleFileFormat() == Portrayal::FileFormat::XSLT) //out 

{ 

auto gml = (S10XGML*)l->GetSpatialObject(); 

//gml->SaveToInputXML("..\\TEMP\\input.xml"); 

//ProcessS101::ProcessS100_XSLT("..\\TEMP\\input.xml", pugi::as_utf8(mainRulePath), "..\\TEMP\\output.xml"); 

//auto s100so = (S100SpatialObject*)l->GetSpatialObject(); 

//s100so->OpenOutputXML("..\\TEMP\\output.xml"); 

} 

} 

} 

 

Layer* LayerManager::GetLayer(int index) 

{ 

if (index < 0 || index >= LayerCount()) 

{ 

return nullptr; 

} 

 

auto it = layers.begin(); 

 

std::advance(it, index); 

 

return *it; 

} 

 

Layer* LayerManager::GetLayerByKey(int key) 

{ 

auto item = mapLayer.find(key); 

if (item == mapLayer.end()) 

{ 

return nullptr; 

} 

 

return item->second; 

} 

 

CString LayerManager::GetLayerName(int index) 

{ 

auto layer = GetLayer(index); 

 

if (layer) 

{ 

layer->GetLayerName(); 

} 

 

return L""; 

} 

 

CString LayerManager::GetLayerNameByKey(int key) 

{ 

auto layer = GetLayerByKey(key); 

 

if (layer) 

{ 

layer->GetLayerName(); 

} 

 

return L""; 

} 

 

bool LayerManager::IsOn(int index) 

{ 

auto layer = GetLayer(index); 

 

if (layer) 

{ 

return layer->IsOn(); 

} 

 

return false; 

} 

 

bool LayerManager::IsOnByKey(int key) 

{ 

auto layer = GetLayerByKey(key); 

 

if (layer) 

{ 

return layer->IsOn(); 

} 

 

return nullptr; 

} 

 

//void LayerManager::DeleteLayer(int index) 

//{ 

// if (index < 0 || index >= LayerCount()) 

// { 

// return; 

// } 

// 

// auto it = layers.begin(); 

// 

// std::advance(it, index); 

// 

// auto id = (*it)->GetID(); 

// 

// delete (*it); 

// 

// layers.erase(it); 

// mapLayer.erase(id); 

// 

// ReMBR(); 

// 

// return; 

//} 

void LayerManager::DeleteLayer(int index) 

{ 

if (index < 0 || index >= LayerCount()) 

{ 

return; 

} 

 

auto it = layers.begin(); 

std::advance(it, index); 

 

Layer* layerToErase = *it; 

auto id = layerToErase->GetID(); 

 

std::filesystem::path p((LPCTSTR)layerToErase->GetLayerPath()); 

std::wstring fileName = p.filename().wstring(); 

 

delete layerToErase; 

 

//neusi 

// 해시맵에서도 삭제 

layers.erase(it); 

mapLayer.erase(id); 

existLayer.erase(fileName);  

 

ReMBR(); 

 

return; 

} 

 

void LayerManager::FindPathDeleteLayer(CString FindLayerPath) 

{ 

for (auto i = layers.begin(); i != layers.end(); i++) 

{ 

auto layer = *i; 

if(std::string::npos != layer->GetLayerPath().Find(FindLayerPath)) 

{ 

mapLayer.erase(layer->GetID()); 

delete layer; 

layer = nullptr; 

layers.erase(i); 

ReMBR(); 

return; 

} 

} 

} 

 

void LayerManager::DeleteLayer(CString filepath) 

{ 

for (auto i = layers.begin(); i != layers.end(); i++) 

{ 

auto layer = *i; 

if (layer->GetLayerPath().Compare(filepath) == 0) 

{ 

mapLayer.erase(layer->GetID()); 

delete layer; 

layer = nullptr; 

layers.erase(i); 

ReMBR(); 

 

//neusi (10.01) 

// 해시맵에서도 삭제 

std::filesystem::path p((LPCTSTR)filepath); 

std::wstring fileName = p.filename().wstring(); 

existLayer.erase(fileName); 

 

return; 

} 

} 

} 

 

void LayerManager::DeleteLayerByKey(int key) 

{ 

for (auto i = layers.begin(); i != layers.end(); i++) 

{ 

auto layer = (*i); 

if (layer->GetID() == key) 

{ 

mapLayer.erase(layer->GetID()); 

delete layer; 

layer = nullptr; 

layers.erase(i); 

ReMBR(); 

return; 

} 

} 

} 

 

void LayerManager::ReMBR() 

{ 

if (LayerCount() == 0) 

{ 

double xmin = -170.0; 

double ymin = -30.0; 

double xmax = 170.0; 

double ymax = 30.0; 

 

projection(xmin, ymax); 

projection(xmax, ymin); 

 

mbr.xmin = xmin; 

mbr.ymin = ymin; 

mbr.xmax = xmax; 

mbr.ymax = ymax; 

} 

else 

{ 

mbr.InitMBR(); 

 

for (auto i = layers.begin(); i != layers.end(); i++) 

{ 

mbr.CalcMBR((*i)->GetMBR()); 

} 

} 

} 

 

void LayerManager::SetViewMBR(RECT r) 

{ 

scaler->SetMap(r); 

} 

 

void LayerManager::ChangeS100ColorPalette(GeoMetryLibrary::ColorTable value) 

{ 

if (value == GeoMetryLibrary::ColorTable::Day) 

{ 

ChangeS100ColorPalette(L"Day"); 

} 

else if (value == GeoMetryLibrary::ColorTable::Dusk) 

{ 

ChangeS100ColorPalette(L"Dusk"); 

} 

else if (value == GeoMetryLibrary::ColorTable::Night) 

{ 

ChangeS100ColorPalette(L"Night"); 

} 

} 

 

void LayerManager::ChangeS100ColorPalette(std::wstring paletteName) 

{ 

for (auto i = layers.begin(); i != layers.end(); i++) 

{ 

auto layer = *i; 

if (layer && true == layer->IsS100Layer()) 

{ 

auto s100layer = (S100Layer*)layer; 

auto pc = s100layer->GetPC(); 

if (nullptr != pc) 

{ 

pc->SetCurrentPaletteName(paletteName); 

pc->DeletePatternImage(); 

pc->CreatePatternImages(D2->pD2Factory, D2->pImagingFactory, D2->D2D1StrokeStyleGroup.at(0)); 

pc->DeleteLineImages(); 

pc->CreateLineImages(D2->pD2Factory, D2->pImagingFactory, D2->D2D1StrokeStyleGroup.at(0)); 

} 

 

auto s100so = (S100SpatialObject*)layer->GetSpatialObject(); 

if (nullptr != s100so) 

{ 

auto pcOutputManager = s100so->GetPCOutputManager(); 

if (nullptr != pcOutputManager) 

{ 

pcOutputManager->ChangePallete(pc); 

} 

} 

} 

} 

 

catalogManager->ChangeColorPallete(paletteName, D2->pD2Factory, D2->pImagingFactory, D2->D2D1StrokeStyleGroup.at(0)); 

} 

 

Scaler* LayerManager::GetScaler() 

{ 

return scaler; 

} 

/* 

D2D1Resources* LayerManager::GetD2D1Resources() 

{ 

return D2; 

} 

*/ 

 

//원본 

//void LayerManager::SuppressS101Lines(std::set<int>& drawingPriority, DrawingSet* drawingSet) 

//{ 

// lineSuppressionMap.clear(); 

// 

// // Drawing priority : High -> Low 

// for (auto i = drawingPriority.rbegin(); i != drawingPriority.rend(); i++) 

// { 

// int drawingPriority = *i; 

// 

// auto lineInstructions = drawingSet->GetLineList()[drawingPriority]; 

// 

// for (auto j = lineInstructions.begin(); j != lineInstructions.end(); j++) 

// { 

// auto lineInstruction = (SENC_LineInstruction*)*j; 

// 

// auto featureRecord = lineInstruction->fr; 

// auto geom = featureRecord->GetGeometry(); 

// 

// std::list<SCurve*> curListCurveLink; 

// 

// if (lineInstruction->spatialReference.size() > 0) 

// { 

// if (geom->GetType() == SGeometryType::Surface) 

// { 

// auto surface = (SSurface*)geom; 

// 

// for (auto iterLi = lineInstruction->spatialReference.begin(); iterLi != lineInstruction->spatialReference.end(); iterLi++) 

// { 

// SENC_SpatialReference* sred = *iterLi; 

// int referencedID = sred->reference; 

// 

// auto curve = surface->GetCurve(referencedID); 

// if (curve) { 

// curListCurveLink.push_back(curve); 

// } 

// } 

// } 

// else if (geom->GetType() == SGeometryType::CompositeCurve) 

// { 

// auto compositeCurve = (SCompositeCurve*)geom; 

// 

// for (auto iterLi = lineInstruction->spatialReference.begin(); iterLi != lineInstruction->spatialReference.end(); iterLi++) 

// { 

// SENC_SpatialReference* sred = *iterLi; 

// int referencedID = sred->reference; 

// 

// auto curve = compositeCurve->GetCurveByRCID(referencedID); 

// if (curve) { 

// curListCurveLink.push_back(curve); 

// } 

// } 

// } 

// else if (geom->GetType() == SGeometryType::Curve) 

// { 

// auto curveHasOrient = (SCurve*)geom; 

// 

// for (auto iterLi = lineInstruction->spatialReference.begin(); iterLi != lineInstruction->spatialReference.end(); iterLi++) 

// { 

// SENC_SpatialReference* sred = *iterLi; 

// int referencedID = sred->reference; 

// 

// if (curveHasOrient->GetRCID() == referencedID) 

// { 

// curListCurveLink.push_back(curveHasOrient); 

// } 

// } 

// } 

// } 

// else if (geom->GetType() == SGeometryType::Surface) 

// { 

// auto surface = (SSurface*)geom; 

// surface->GetCurveList(curListCurveLink); 

// } 

// else if (geom->GetType() == SGeometryType::CompositeCurve) 

// { 

// auto compositeCurve = (SCompositeCurve*)geom; 

// compositeCurve->GetCurveList(curListCurveLink); 

// } 

// else if (geom->GetType() == SGeometryType::Curve) 

// { 

// curListCurveLink.push_back(((SCurve*)geom)); 

// } 

// 

// for (auto m = curListCurveLink.begin(); m != curListCurveLink.end(); m++) 

// { 

// auto curve = *m; 

// if (false == curve->GetMasking()) 

// { 

// int id = curve->GetRCID(); 

// 

// auto item = lineSuppressionMap.find(id); 

// 

// if (item == lineSuppressionMap.end()) 

// { 

// lineSuppressionMap.insert(id); 

// } 

// else if (item != lineSuppressionMap.end()) 

// { 

// curve->SetSuppress(true); 

// 

// } 

// } 

// } 

// } 

// } 

//} 

 

// 수정 

void LayerManager::SuppressS101Lines(std::set<int>& drawingPriority, DrawingSet* drawingSet) 

{ 

//lineSuppressionMap.clear(); 

 

// 규정은 "higher display priority"만 말한다. 같은 우선순위(다른 피처)끼리의 승자는 Part 9 9-11.1.6 의 neutral criterion. 

// true: 먼저 처리된 쪽이 남김(현재 검증된 동작)  

// false: 규정 문언 그대로(같은 우선순위는 서로 억제 안 함) 

static constexpr bool kSuppressEqualPriority = true; 

 

for (int p : drawingPriority) // 추가 : 이전 프레임의 결과를 지운다 

{ 

for (auto* it : drawingSet->GetLineList()[p]) 

{ 

static_cast<SENC_LineInstruction*>(it)->suppressedCurve.clear(); 

} 

} 

 

std::unordered_map<int, std::pair<int, void*>> claimed;   // curve RCID -> (priority, feature) 

 

// Drawing priority : High -> Low 

for (auto i = drawingPriority.rbegin(); i != drawingPriority.rend(); i++) 

{ 

int drawingPriority = *i; 

 

auto lineInstructions = drawingSet->GetLineList()[drawingPriority]; 

 

for (auto j = lineInstructions.begin(); j != lineInstructions.end(); j++) 

{ 

auto lineInstruction = (SENC_LineInstruction*)*j; 

 

auto featureRecord = lineInstruction->fr; 

auto geom = featureRecord->GetGeometry(); 

 

std::list<SCurve*> curListCurveLink; 

 

if (lineInstruction->spatialReference.size() > 0) 

{ 

if (geom->GetType() == SGeometryType::Surface) 

{ 

auto surface = (SSurface*)geom; 

 

for (auto iterLi = lineInstruction->spatialReference.begin(); iterLi != lineInstruction->spatialReference.end(); iterLi++) 

{ 

SENC_SpatialReference* sred = *iterLi; 

int referencedID = sred->reference; 

 

auto curve = surface->GetCurve(referencedID); 

if (curve) { 

curListCurveLink.push_back(curve); 

} 

} 

} 

else if (geom->GetType() == SGeometryType::CompositeCurve) 

{ 

auto compositeCurve = (SCompositeCurve*)geom; 

 

for (auto iterLi = lineInstruction->spatialReference.begin(); iterLi != lineInstruction->spatialReference.end(); iterLi++) 

{ 

SENC_SpatialReference* sred = *iterLi; 

int referencedID = sred->reference; 

 

auto curve = compositeCurve->GetCurveByRCID(referencedID); 

if (curve) { 

curListCurveLink.push_back(curve); 

} 

} 

} 

else if (geom->GetType() == SGeometryType::Curve) 

{ 

auto curveHasOrient = (SCurve*)geom; 

 

for (auto iterLi = lineInstruction->spatialReference.begin(); iterLi != lineInstruction->spatialReference.end(); iterLi++) 

{ 

SENC_SpatialReference* sred = *iterLi; 

int referencedID = sred->reference; 

 

if (curveHasOrient->GetRCID() == referencedID) 

{ 

curListCurveLink.push_back(curveHasOrient); 

} 

} 

} 

} 

else if (geom->GetType() == SGeometryType::Surface) 

{ 

auto surface = (SSurface*)geom; 

surface->GetCurveList(curListCurveLink); 

} 

else if (geom->GetType() == SGeometryType::CompositeCurve) 

{ 

auto compositeCurve = (SCompositeCurve*)geom; 

compositeCurve->GetCurveList(curListCurveLink); 

} 

else if (geom->GetType() == SGeometryType::Curve) 

{ 

curListCurveLink.push_back(((SCurve*)geom)); 

} 

 

 

for (SCurve* curve : curListCurveLink) 

{ 

if (curve->GetMasking()) continue;                   // 그려지지 않으므로 점유하지 않음 

const int id = curve->GetRCID(); 

 

auto found = claimed.find(id); 

if (found == claimed.end()) 

{ 

claimed.emplace(id, std::make_pair(*i, (void*)lineInstruction->fr)); // 억제 불가 선(LineInstructionUnsuppressed)도 그려지므로 점유한다 

continue; 

} 

 

const bool claimantHigher = found->second.first > *i; 

const bool equalOtherFeature = found->second.first == *i 

&& found->second.second != (void*)lineInstruction->fr;   // 같은 피처의 같은 우선순위 중복선은 제외 

if (!(claimantHigher || (kSuppressEqualPriority && equalOtherFeature))) continue; 

 

if (lineInstruction->GetSuppression())               // Part 9 9-11.2.8: false 이면 억제될 수 없음 

{ 

lineInstruction->suppressedCurve.insert(id); 

} 

} 

} 

} 

} 

 

 

int LayerManager::LayerCount() 

{ 

return (int)layers.size(); 

} 

 

S100_FileType LayerManager::CheckFileType(CString path, int update) 

{ 

CFile file; 

S100_FileType ret = S100_FileType::FILE_NONE; 

 

CString file_extension = LibMFCUtil::GetExtension(path); 

auto isUpdatFile = update > 0 ? true : false; 

 

if (file_extension.CompareNoCase(_T("000")) == 0 || isUpdatFile) 

{ 

if (file.Open(path, CFile::modeRead)) 

{ 

if (file.GetLength() > 1024) 

{ 

BYTE *lpBuf, *sBuf; 

lpBuf = new BYTE[1024]; 

file.Read(lpBuf, 1024); 

sBuf = lpBuf; 

DRReader drReader; 

drReader.ReadReader(lpBuf); 

lpBuf += drReader.m_fieldPosition; 

lpBuf += drReader.m_fieldLength; 

lpBuf += 4; 

int tag = *((unsigned int*)lpBuf); 

 

if (tag == *((unsigned int*)"0001")) 

{ 

ret = S100_FileType::FILE_S_57; 

} 

else if (tag == *((unsigned int*)"DSID")) 

{ 

ret = S100_FileType::FILE_S_100_VECTOR; 

} 

delete sBuf; 

} 

 

file.Close(); 

} 

} 

else if (file_extension.CompareNoCase(_T("XML")) == 0 || file_extension.CompareNoCase(_T("GML")) == 0) 

{ 

if (!path.IsEmpty()) 

{ 

pugi::xml_document doc; 

pugi::xml_parse_result result = doc.load_file(path); 

pugi::xml_node nodeList = doc.first_child(); 

 

std::wstring nodeName = pugi::as_wide(nodeList.name()); 

if ((nodeName.find(L"DataSet") != std::wstring::npos) || 

(nodeName.find(L"Dataset") != std::wstring::npos)) 

{ 

ret = S100_FileType::FILE_S_100_VECTOR; 

} 

} 

} 

else if (file_extension.CompareNoCase(_T("h5")) == 0) 

{ 

ret = S100_FileType::FILE_S_100_GRID_H5; 

} 

 

return ret; 

} 

 

S100_FileType LayerManager::CheckFileType(CString path) 

{ 

CFile file; 

S100_FileType ret = S100_FileType::FILE_NONE; 

 

CString file_extension = LibMFCUtil::GetExtension(path); 

 

 

if ((file_extension.CompareNoCase(_T("000")) >= 0) && 

(file_extension.CompareNoCase(_T("999")) <= 0)) 

{ 

if (file.Open(path, CFile::modeRead)) 

{ 

if (file.GetLength() > 1024) 

{ 

BYTE* lpBuf = nullptr; 

BYTE* sBuf = nullptr; 

lpBuf = new BYTE[1024]; 

file.Read(lpBuf, 1024); 

sBuf = lpBuf; 

DRReader drReader; 

drReader.ReadReader(lpBuf); 

lpBuf += drReader.m_fieldPosition; 

lpBuf += drReader.m_fieldLength; 

lpBuf += 4; 

int tag = *((unsigned int*)lpBuf); 

 

if (tag == *((unsigned int*)"0001")) 

{ 

delete sBuf; 

return S100_FileType::FILE_S_57; 

} 

else if (tag == *((unsigned int*)"DSID")) 

{ 

delete sBuf; 

return S100_FileType::FILE_S_100_VECTOR; 

} 

} 

 

file.Close(); 

} 

} 

else if (file_extension.CompareNoCase(_T("XML")) == 0 || file_extension.CompareNoCase(_T("GML")) == 0) 

{ 

if (!path.IsEmpty()) 

{ 

pugi::xml_document doc; 

pugi::xml_parse_result result = doc.load_file(path); 

pugi::xml_node nodeList = doc.first_child(); 

 

std::wstring nodeName = pugi::as_wide(nodeList.name()); 

 

nodeName = LatLonUtility::To_Lowercase(nodeName); 

 

//if ((nodeName.find(L"DataSet") != std::wstring::npos) || 

// (nodeName.find(L"Dataset") != std::wstring::npos)) 

if (nodeName.find(L"dataset") != std::wstring::npos) 

{ 

return S100_FileType::FILE_S_100_VECTOR; 

} 

else 

{ 

return S100_FileType::FILE_ETC; 

} 

} 

} 

else if (file_extension.CompareNoCase(_T("h5")) == 0) 

{ 

return S100_FileType::FILE_S_100_GRID_H5; 

} 

else if (file_extension.CompareNoCase(L"SHP") == 0) 

{ 

return S100_FileType::FILE_Shape; 

} 

 

return ret; 

} 

 

int LayerManager::CreateLayerID() 

{ 

std::set<int> IDs; 

 

for (auto i = layers.begin(); i != layers.end(); i++) 

{ 

auto layer = (*i); 

auto id = layer->GetID(); 

IDs.insert(id); 

} 

 

 

if (IDs.size() > 0) 

{ 

for (int i = 1; i <= INT_MAX && i >= 0; i++) 

{ 

auto item = IDs.find(i); 

if (item == IDs.end()) 

{ 

return i; 

} 

} 

} 

 

return 1; 

} 

 

int LayerManager::pathToProductNumber(CString path) 

{ 

auto name = LibMFCUtil::GetFileName(path); 

if (name.GetLength() >= 3) 

{ 

std::wstring strProductNumber = name.Left(3); 

 

try { 

return cpp_util::stoi(strProductNumber); 

} 

catch (const std::exception& e) { 

} 

} 

 

return 0; 

} 

 

void LayerManager::SetS100Scale(double value) 

{ 

s100Scale = value; 

} 

 

int LayerManager::GetS100Scale() 

{ 

if (s100Scale > 0) 

{ 

return (int)s100Scale; 

} 

 

auto currentScale = scaler->GetCurrentScale(); 

 

return currentScale; 

} 

 

 

//================SymbolsOnOff============================ 

 

void LayerManager::InitFeatureOnOffMap() 

{ 

auto fc = catalogManager->getFC("S-101"); 

if (fc) 

{ 

featureOnOffMap.clear(); 

 

auto vector = fc->GetFeatureTypes()->GetVecFeatureType(); 

for (auto i = vector.begin(); i != vector.end(); i++) 

{ 

featureOnOffMap.insert({ (*i)->GetCodeAsWString(), true }); 

} 

} 

} 

 

void LayerManager::OffAllSymbols() // 테스트를 위해 추가 

{ 

auto fc = catalogManager->getFC("S-101"); 

if (fc) 

{ 

featureOnOffMap.clear(); 

 

auto vector = fc->GetFeatureTypes()->GetVecFeatureType(); 

for (auto i = vector.begin(); i != vector.end(); i++) 

{ 

featureOnOffMap.insert({ (*i)->GetCodeAsWString(), false }); 

} 

} 

} 

 

bool LayerManager::SetFeatureTypesOnOff(std::wstring path) 

{ 

std::ifstream ifs(path); 

if (!ifs.is_open())  

{ 

return false; 

} 

 

featureOnOffMap.clear(); 

 

std::set<std::wstring> featureTypeCodes; 

for (auto fc : catalogManager->FCs) 

{ 

if (fc == nullptr || fc->getProductId() != "S-101") continue;   

for (auto featureType : fc->GetFeatureTypes()->GetVecFeatureType()) 

{ 

featureTypeCodes.insert(featureType->GetCodeAsWString()); 

} 

} 

 

bool valid = true; 

 

std::string line; 

bool isInsideS101Block = false; 

 

while (std::getline(ifs, line)) 

{ 

if (line.find("OBJECT_SHOW_SETTING_S101_BEGIN") != std::string::npos) 

{ 

isInsideS101Block = true; 

continue; 

} 

 

if (line.find("OBJECT_SHOW_SETTING_S101_END") != std::string::npos) 

{ 

isInsideS101Block = false; 

break; 

} 

 

if (isInsideS101Block) 

{ 

std::istringstream iss(line); 

int enableValue = 1; 

 

std::string code, value, extra; 

 

if (!(iss >> code)) continue;   // 빈 줄 

 

iss >> value; 

if ((value != "0" && value != "1") || (iss >> extra)) 

{ 

OutputDebugStringA(("[S101] settings.txt: " + code + ": '" + value + "' is not 0 or 1\n").c_str()); 

valid = false; 

continue; 

} 

 

const std::wstring wcode(code.begin(), code.end()); 

if (featureTypeCodes.count(wcode) == 0) 

{ 

OutputDebugStringA(("[S101] settings.txt: " + code + ": not a feature type of any installed S-101 Feature Catalogue - ignored\n").c_str()); 

continue; 

} 

featureOnOffMap[wcode] = (value == "1"); 

} 

} 

 

if (!valid) 

{ 

featureOnOffMap.clear(); 

} 

 

ifs.close(); 

return valid; 

} 

 

// settings.txt 의 OBJECT_SHOW_SETTING_S101_BEGIN ~ END:  

// "<feature type code> 0|1" (호스트 기능. 규정의 표시 스위치는 viewing group layer 다: S-98 7.2.11~7.2.13) 

// - feature type code 는 FC 가 정의하고 (S-100 Part 5) FC 버전마다 다르다 -> 설치된 S-101 FC 들(S-98 19.1)의 feature type 합집합으로 검사한다. 

// - 어느 FC 에도 없는 code 는 쓰지 않고 알린다. 블록에 없는 feature type 은 켠다 (IsFeatureOn). 

// - 값이 0, 1 이 아니면 실패: 검증하지 못한 사용자 값으로 portrayal 하지 않는다 (S-100 Part 9 9-10.1 을 준용). 

 

 

//void LayerManager::SetFeatureOnOff(std::wstring code, bool on) 

//{ 

// auto itor = featureOnOffMap.find(code); 

// if (itor != featureOnOffMap.end()) 

// { 

// itor->second = on; 

// } 

// else 

// { 

// featureOnOffMap.insert({ code, on }); 

// } 

//} 

 

bool LayerManager::IsFeatureOn(std::wstring& featureTypeCode) 

{ 

auto item = featureOnOffMap.find(featureTypeCode); 

if (item != featureOnOffMap.end()) 

{ 

return item->second; 

} 

 

return true; 

} 

 

// OBJECT_SHOW_SETTING_S101 + display base 보호 (S-98 6.1.4) 

// OBJECT_SHOW_SETTING_S101 은 S-101 지시문에만 적용한다. 

// S-98 6.1.4: display base 는 화면에서 지울 수 없다 -> viewing group 이 모두 foundationMode (S-100 Part 9 9-13.3.14) 인 지시문은 끄지 않는다. 

bool LayerManager::IsFeatureOn(SENC_Instruction* instruction, PortrayalCatalogue* pc) 

{ 

if (instruction == nullptr || pc == nullptr || pc->GetProduct() != "S-101") 

{ 

return true; 

} 

if (IsFeatureOn(instruction->code)) 

{ 

return true; 

} 

 

const auto& filter = pc->GetViewingGroupFilter(); 

const auto& vgs = instruction->viewingGroup; 

return !vgs.empty() && std::all_of(vgs.begin(), vgs.end(), [&](const std::string& vg) { return filter.IsFoundation(vg); }); 

} 

 

// S-98 Ed 3.0.0 11.5.1: 설치된 ENC 커버리지가 없는 곳은 NODATA03 무늬 + NODTA 색으로 칠한다. 

// 커버리지(DataCoverage) 안쪽은 NODTA 단색 바탕으로 두고, 그 위에 피처를 그린다. 

// 색과 무늬는 S-101 PC 의 현재 팔레트(settings.txt PALETTE)에서 가져온다. 

// S100PCManager::DrawAreaFill: 무늬 "한 칸" 그림을 만드는 함수(이 함수는 PC를 읽을 때와 팔레트를 바꿀 때 무늬마다 한 번씩 호출된다. ) 

void LayerManager::DrawNoDataBackground(HDC& hDC) 

{ 

PortrayalCatalogue* pc = catalogManager ? catalogManager->getPC("S-101") : nullptr; //PC가 여러 개일 때 사용하지 않는 PC의 팔레트로 NODTA를 칠함 

S100PCManager* pcm = pc ? pc->GetS100PCManager() : nullptr; 

S100ColorProfile* colorProfile = pcm ? pcm->GetS100ColorProfile() : nullptr; 

if (colorProfile == nullptr || D2 == nullptr || D2->pRT == nullptr) 

{ 

return; 

} 

 

const D2D1_COLOR_F nodta = colorProfile->GetColor(std::string("NODTA")); 

const RECT screen = scaler->GetScreenRect(); 

 

auto rt = D2->pRT; 

rt->BindDC(hDC, &screen); 

rt->BeginDraw(); 

rt->SetTransform(D2D1::Matrix3x2F::Identity()); 

rt->Clear(nodta); 

 

// 1) 화면 전체에 NODATA03 무늬 

pcm->CreateBitmapBrush(rt); //무늬 그림(NODATA03 한 칸짜리 WIC 비트맵)은 PC를 읽을 때 미리 만들어 둔다.  

auto pattern = pcm->areaFillInfo.patternMap.find(L"NODATA03"); 

if (pattern != pcm->areaFillInfo.patternMap.end() && pattern->second && pattern->second->pBitmapBrush) 

{ 

//S-100 9-12.5.1.9 globalGeometry: "anchor point … at a common location". 무늬의 기준점을 맞춘다. 무늬를 타일마다 새로 그리는 것이 아니라, 세계 좌표 원점(0,0)에 맞춘다. 타일 경계에서 무늬가 이어지게 된다.  

// 이유 : 브러시를 그대로 쓰면 무늬가 각 타일 화면의 왼쪽 위 (0,0)에서 시작한다. PlanetView는 타일을 따로 그려 이어 붙이므로, 타일 경계에서 무늬가 끊기고 어긋난다. 그래서 모든 타일이 공유하는 기준인 세계 좌표(0, 0)을 무늬의 시작점으로 한다.  

ID2D1Bitmap* patternBitmap = nullptr; 

pattern->second->pBitmapBrush->GetBitmap(&patternBitmap); 

float anchorX = 0.0f, anchorY = 0.0f; 

if (patternBitmap) 

{ 

const D2D1_SIZE_F size = patternBitmap->GetSize(); 

scaler->WorldToDevice_F(0.0, 0.0, &anchorX, &anchorY); 

anchorX = fmodf(anchorX, size.width); 

anchorY = fmodf(anchorY, size.height); 

SafeRelease(&patternBitmap); 

} 

pattern->second->pBitmapBrush->SetTransform(D2D1::Matrix3x2F::Translation(anchorX, anchorY)); 

rt->FillRectangle(D2D1::RectF(0.0f, 0.0f, (FLOAT)(screen.right - screen.left), (FLOAT)(screen.bottom - screen.top)), pattern->second->pBitmapBrush);//화면 전체를 NODATA03 무늬로 채운다.  

} 

 

rt->SetTransform(D2D1::Matrix3x2F::Identity()); 

pcm->DeleteBitmapBrush(); 

rt->EndDraw(); 

} 

 

void LayerManager::ApplyViewingGroupSettings() 

{ 

// 이전 구현 

//// OpenS100 원본: 텍스트 VG(100 미만)는 표시 모드와 무관하게 통과하고, 텍스트 on/off 는 TEXTOUT 이 그리는 단계(691행)에서 처리한다. 

//// PC 에서 텍스트 VG 는 어느 displayMode 에도 속하지 않는 레이어 "100"(Chart text)에 있으므로 항상 선택해 둔다. ("어느 모드에도 속하지 않는 레이어") 

//std::vector<std::string> selected = { "100" }; //PC id를 코드에 쓰는 유일한 곳. 지금은 이렇게 해두고 나중에 처리할 것.  

////if (ENCCommon::TEXTOUT) selected.push_back("100");  

 

// 표시 모드 외에 사용자가 켠 viewingGroupLayer (settings.txt VIEWING_GROUP_LAYERS, S-100 Part 9 9-13.3.16). 

// 텍스트 그룹(S-164 Ed 2.0.0 TextGrouping: Important Text / Other Text)도 이 목록으로 고른다. 

// TEXTOUT 은 "Chart text" 마스터 스위치로 그리기 단계(691행)에서 따로 적용된다. 

// 키가 없으면 모든 텍스트가 표현된다.  

const std::vector<std::string>& selected = ENCCommon::VIEWING_GROUP_LAYERS; 

 

std::set<PortrayalCatalogue*> done; 

for (auto* layer : layers) 

{ 

if (!layer->IsS100Layer()) continue; 

 

auto* pc = static_cast<S100Layer*>(layer)->GetPC(); 

if (pc == nullptr || !done.insert(pc).second) continue; 

 

pc->GetViewingGroupFilter().Configure((int)ENCCommon::DISPLAY_MODE, selected); 

 

static std::set<std::string> warnedLayers; 

for (const auto& lid : selected) 

{ 

if (!pc->GetViewingGroupFilter().HasLayer(lid) && warnedLayers.insert(lid).second) 

{ 

OutputDebugStringA(("[VG] VIEWING_GROUP_LAYERS: layer '" + lid + "' is not defined in this PC - ignored\n").c_str()); 

} 

} 

 

if (!pc->GetViewingGroupFilter().IsConfigured()) 

{ 

OutputDebugStringA("[VG] filter not built for this PC - viewing groups are NOT filtered\n"); 

} 

} 

} 
