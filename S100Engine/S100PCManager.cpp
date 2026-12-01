#include "stdafx.h" 

#include "S100PCManager.h" 

#include "SVGReader.h" 

#include "S100PCLineStylesReader.h" 

#include "LineStylesPackage.h" 

 

#include "../GeoMetryLibrary/ENCCommon.h" 

 

#include <algorithm> 

#include <cmath> 

#include <string> 

#include <vector> 

 

namespace 

{ 

// S-100 Part 9 9-12.5.1.6 SymbolFill: 심볼은 격자점 m*v1 + n*v2 (mm) 마다 놓인다. S-101 PC 의 areaFill 은 모두 v1 = (v1.x, 0) 이다. 

// 무늬 비트맵 한 칸은 가로 v1.x, 세로 rows * v2.y 이다. 

// - rows: n 줄 내려간 격자점의 가로 밀림 n * v2.x 가 v1.x 의 배수(0.5 px 이내)가 되는 가장 작은 n (직사각 격자는 1, NODATA03 은 2). 

//         그러면 직사각형 비트맵을 그대로 반복해도 격자가 맞는다. 

// - 그런 n 이 없으면 (AIRARE02, DQUALA11, FSHFAC03 ...) rows = 1 로 두고 brush 를 기울여 한 줄마다 v2.x 만큼 민다. 

// 비트맵 크기는 정수 픽셀이므로 tileToTarget 에 크기 보정을 넣어 격자 간격이 v1.x, v2.y 와 정확히 같게 한다 (누적 어긋남 방지). 

struct AreaFillTile 

{ 

UINT width = 0; 

UINT height = 0; 

int rows = 1; 

D2D1::Matrix3x2F tileToTarget = D2D1::Matrix3x2F::Identity(); 

}; 

 

AreaFillTile GetAreaFillTile(const AreaFill* areaFill, float pixelsPerMm) 

{ 

AreaFillTile tile; 

const float a = areaFill->v1_x; 

const float b = areaFill->v2_x; 

const float c = areaFill->v2_y; 

if (a <= 0.0f || c <= 0.0f || pixelsPerMm <= 0.0f) 

{ 

return tile; 

} 

 

float shear = 0.0f; 

if (std::fabs(b) >= 0.0001f) 

{ 

tile.rows = 0; 

for (int n = 1; n * c * pixelsPerMm <= 2048.0f; n++) 

{ 

float r = std::fmod(n * b, a); 

if (r < 0.0f) r += a; 

if ((std::min)(r, a - r) * pixelsPerMm < 0.5f) 

{ 

tile.rows = n; 

break; 

} 

} 

if (tile.rows == 0) 

{ 

tile.rows = 1; 

shear = b / c; 

} 

} 

 

tile.width = (UINT)(std::max)(1.0f, std::round(a * pixelsPerMm)); 

tile.height = (UINT)(std::max)(1.0f, std::round(tile.rows * c * pixelsPerMm)); 

tile.tileToTarget = 

D2D1::Matrix3x2F::Scale(a * pixelsPerMm / tile.width, tile.rows * c * pixelsPerMm / tile.height) * 

D2D1::Matrix3x2F(1.0f, 0.0f, shear, 1.0f, 0.0f, 0.0f); 

return tile; 

} 

} 

 

S100PCManager::S100PCManager() 

{ 

 

} 

 

S100PCManager::~S100PCManager() 

{ 

 

} 

 

bool S100PCManager::AddS100ColorProfile(const std::string& id, const std::string& path) 

{ 

return s100ColorProfiles.AddColorProfile(id, path); 

} 

 

bool S100PCManager::AddS100ColorProfile(const std::wstring& id, const std::wstring& path) 

{ 

return s100ColorProfiles.AddColorProfile(id, path); 

} 

 

//bool S100PCManager::OpenS100ColorProfile(std::wstring _path) 

//{ 

// char* path = ConvertWCtoC((wchar_t*)_path.c_str()); 

// bool ret = s100ColorProfile.OpenByPugi(path); 

// delete[] path; 

// return ret; 

//} 

 

bool S100PCManager::AddS100LineStyle(const std::string& path) 

{ 

return S100XMLReader::S100PCLineStylesReader::AddByPugi(path, &lineStyles); 

} 

 

bool S100PCManager::AddS100LineStyle(const std::wstring& path) 

{ 

return S100XMLReader::S100PCLineStylesReader::AddByPugi(path, &lineStyles); 

} 

 

bool S100PCManager::OpenS100LineStyles(const std::string& _path) 

{ 

S100XMLReader::S100PCLineStylesReader::OpenByPugi(_path, &lineStyles); 

return true; 

} 

 

bool S100PCManager::OpenS100LineStyles(const std::wstring& _path) 

{ 

S100XMLReader::S100PCLineStylesReader::OpenByPugi(_path, &lineStyles); 

return true; 

} 

 

bool S100PCManager::AddS100AreaFill(const std::string& path) 

{ 

AreaFill areaFill; 

areaFill.ReadByPugi(path); 

 

auto item = GetAreaFill(areaFill._name); 

if (nullptr == item) 

{ 

areaFills.push_back(areaFill); 

return true; 

} 

return false; 

} 

 

bool S100PCManager::AddS100AreaFill(const std::wstring& path) 

{ 

return AddS100AreaFill(LibMFCUtil::WStringToString(path)); 

} 

 

bool S100PCManager::OpenS100AreaFills(const std::string& _path) 

{ 

CFileFind finder; 

BOOL bWorking = finder.FindFile(LibMFCUtil::StringToWString(_path).c_str()); 

while (bWorking) 

{ 

bWorking = finder.FindNextFile(); 

std::string path = LibMFCUtil::WStringToString(std::wstring(finder.GetFilePath())); 

if (path.find(".xml") != std::string::npos) 

{ 

AreaFill areaFill; 

areaFill.ReadByPugi(path); 

 

auto item = GetAreaFill(areaFill._name); 

if (nullptr == item) 

{ 

areaFills.push_back(areaFill); 

} 

} 

} 

return true; 

} 

 

bool S100PCManager::OpenS100AreaFills(const std::wstring& _path) 

{ 

return OpenS100AreaFills(LibMFCUtil::WStringToString(_path)); 

} 

 

bool S100PCManager::AddS100Symbol(const std::string& path) 

{ 

SVGReader svg; 

svg.OpenByPugi(const_cast<char*>(path.c_str())); 

 

if (s100SymbolManager.svgSymbols.find(svg.name) != s100SymbolManager.svgSymbols.end()) 

{ 

return false; 

} 

 

auto name = svg.name; 

s100SymbolManager.svgSymbols.emplace(name, std::move(svg)); 

 

//// 추가된 심볼의 개별 Margin 계산하여 전체 Max Margin 갱신 

//double marginX = (double)s100SymbolManager.svgSymbols[name].bounding_width; 

//double marginY = (double)s100SymbolManager.svgSymbols[name].bounding_height; 

//double currentMax = marginX > marginY ? marginX : marginY; 

//if (currentMax > m_maxSymbolMarginMM) 

//{ 

// m_maxSymbolMarginMM = currentMax; 

//} 

 

const auto& sym = s100SymbolManager.svgSymbols[name]; 

const double x0 = sym.bounding_x; 

const double y0 = sym.bounding_y; 

const double x1 = x0 + sym.bounding_width; 

const double y1 = y0 + sym.bounding_height; 

// anchor(0,0)에서 가장 먼 모서리까지의 거리 → 임의 회전에도 덮이는 반경 

const double radius = std::sqrt((std::max)(x0 * x0, x1 * x1) +(std::max)(y0 * y0, y1 * y1)); 

m_maxSymbolExtentUnit = (std::max)(m_maxSymbolExtentUnit, radius); 

 

 

return true; 

} 

 

bool S100PCManager::AddS100Symbol(const std::wstring& path) 

{ 

return AddS100Symbol(LibMFCUtil::WStringToString(path)); 

} 

 

bool S100PCManager::OpenS100Symbol(const std::string& _path) 

{ 

bool bRet = s100SymbolManager.Open(_path); 

if (bRet) 

{ 

double newMarginItem = s100SymbolManager.GetMaxSymbolMarginMM(); 

if (newMarginItem > m_maxSymbolExtentUnit) 

m_maxSymbolExtentUnit = newMarginItem; 

} 

return bRet; 

} 

 

bool S100PCManager::OpenS100Symbol(const std::wstring& _path) 

{ 

bool bRet = s100SymbolManager.Open(_path); 

if (bRet) 

{ 

double newMarginItem = s100SymbolManager.GetMaxSymbolMarginMM(); 

if (newMarginItem > m_maxSymbolExtentUnit) 

m_maxSymbolExtentUnit = newMarginItem; 

} 

return bRet; 

} 

 

 

//void S100PCManager::DrawLineStyle(const std::string& _name, ID2D1RenderTarget* pRenderTarget, ID2D1SolidColorBrush* pBrush, ID2D1StrokeStyle1* pStrokeStyle, const std::string& paletteName) 

//{ 

// auto i = lineStyles.mapLineStyle.find(_name); 

// 

// if (i != lineStyles.mapLineStyle.end()) 

// { 

// int cntLineStyles = i->second->GetLineStyleCount(); 

// 

// if (cntLineStyles > 1) 

// { 

// for (int j = 0; j < cntLineStyles; j++) 

// { 

// LineStylesPackage::LineStyle* pLineStyle = i->second->GetLineStyle(j); 

// 

// D2D1_POINT_2F p1, p2; 

// p1.x = 0; 

// p2.x = 100; 

// p1.y = (FLOAT)(pLineStyle->offset / 0.32); 

// p2.y = (FLOAT)(pLineStyle->offset / 0.32); 

// FLOAT width = 1; 

// D2D1_COLOR_F color; 

// if (pLineStyle->pen) 

// { 

// width = (FLOAT)(pLineStyle->pen->width / 0.32); 

// color = GetS100ColorProfile()->GetColor(pLineStyle->pen->color.GetToken()); 

// pBrush->SetColor(color); 

// pBrush->SetOpacity(1 - pLineStyle->pen->color.GetTransparency()); 

// } 

// pRenderTarget->DrawLine(p1, p2, pBrush, width, pStrokeStyle); 

// } 

// } 

// else if (cntLineStyles == 1) 

// { 

// LineStylesPackage::LineStyle* pLineStyle = i->second->GetLineStyle(0); 

// 

// if (pLineStyle) 

// { 

// pBrush->SetColor(GetS100ColorProfile()->GetColor(pLineStyle->pen->color.GetToken())); 

// pBrush->SetOpacity(1 - pLineStyle->pen->color.GetTransparency()); 

// D2D1_RECT_F rect = GetLineStyleRect(_name, 2); 

// 

// for (auto j = pLineStyle->dash.begin(); j != pLineStyle->dash.end(); j++) 

// { 

// D2D1_POINT_2F p1, p2; 

// p1.x = (FLOAT)((*j)->start / 0.32) * 2; 

// p2.x = (FLOAT)((*j)->length / 0.32) * 2 + p1.x; 

// p1.y = (rect.bottom - rect.top) / 2; 

// p2.y = (rect.bottom - rect.top) / 2; 

// pRenderTarget->DrawLine(p1, p2, pBrush, 1, pStrokeStyle); 

// } 

// 

// for (auto k = pLineStyle->symbol.begin(); k != pLineStyle->symbol.end(); k++) 

// { 

// D2D1_POINT_2F pSymbol; 

// pSymbol.x = (FLOAT)((*k)->position / 0.32) * 2; 

// pSymbol.y = (rect.bottom - rect.top) / 2; 

// Draw((*k)->reference, pRenderTarget, pBrush, pStrokeStyle, pSymbol, (FLOAT)((*k)->_rotation), ENCCommon::DISPLAY_SYMBOL_SCALE, paletteName); 

// } 

// } 

// } 

// } 

//} 

void S100PCManager::DrawLineStyle(const std::string& _name, ID2D1RenderTarget* pRenderTarget, ID2D1SolidColorBrush* pBrush, ID2D1StrokeStyle1* pStrokeStyle, const std::string& paletteName) 

{ 

// S-100 Part 9 9-12.4 LineStyle: 굵기, 오프셋, 대시 시작/길이, 심볼 위치는 모두 mm 이다 

const FLOAT pixelsPerMm = (FLOAT)ENCCommon::MM_TO_PIXELS; 

 

auto i = lineStyles.mapLineStyle.find(_name); 

 

if (i != lineStyles.mapLineStyle.end()) 

{ 

int cntLineStyles = i->second->GetLineStyleCount(); 

 

if (cntLineStyles > 1) 

{ 

for (int j = 0; j < cntLineStyles; j++) 

{ 

LineStylesPackage::LineStyle* pLineStyle = i->second->GetLineStyle(j); 

 

D2D1_POINT_2F p1, p2; 

p1.x = 0; 

p2.x = 100; 

p1.y = (FLOAT)(pLineStyle->offset * pixelsPerMm); 

p2.y = (FLOAT)(pLineStyle->offset * pixelsPerMm); 

FLOAT width = 1; 

D2D1_COLOR_F color; 

if (pLineStyle->pen) 

{ 

width = (FLOAT)(pLineStyle->pen->width * pixelsPerMm); 

color = GetS100ColorProfile()->GetColor(pLineStyle->pen->color.GetToken()); 

pBrush->SetColor(color); 

pBrush->SetOpacity(1 - pLineStyle->pen->color.GetTransparency()); 

} 

pRenderTarget->DrawLine(p1, p2, pBrush, width, pStrokeStyle); 

} 

} 

else if (cntLineStyles == 1) 

{ 

LineStylesPackage::LineStyle* pLineStyle = i->second->GetLineStyle(0); 

 

if (pLineStyle) 

{ 

pBrush->SetColor(GetS100ColorProfile()->GetColor(pLineStyle->pen->color.GetToken())); 

pBrush->SetOpacity(1 - pLineStyle->pen->color.GetTransparency()); 

D2D1_RECT_F rect = GetLineStyleRect(_name, pixelsPerMm); 

const FLOAT penWidth = (FLOAT)(pLineStyle->pen->width * pixelsPerMm); 

 

for (auto j = pLineStyle->dash.begin(); j != pLineStyle->dash.end(); j++) 

{ 

D2D1_POINT_2F p1, p2; 

p1.x = (FLOAT)((*j)->start * pixelsPerMm); 

p2.x = (FLOAT)((*j)->length * pixelsPerMm) + p1.x; 

p1.y = (rect.bottom - rect.top) / 2; 

p2.y = (rect.bottom - rect.top) / 2; 

pRenderTarget->DrawLine(p1, p2, pBrush, penWidth, pStrokeStyle); 

} 

 

for (auto k = pLineStyle->symbol.begin(); k != pLineStyle->symbol.end(); k++) 

{ 

D2D1_POINT_2F pSymbol; 

pSymbol.x = (FLOAT)((*k)->position * pixelsPerMm); 

pSymbol.y = (rect.bottom - rect.top) / 2; 

Draw((*k)->reference, pRenderTarget, pBrush, pStrokeStyle, pSymbol, (FLOAT)((*k)->_rotation), pixelsPerMm, paletteName); 

} 

} 

} 

} 

} 

 

void S100PCManager::DrawAreaFill(const std::string& _symbolName, ID2D1RenderTarget* pRenderTarget, ID2D1SolidColorBrush* pBrush, ID2D1StrokeStyle1* pStrokeStyle, const std::string& paletteName) 

{ 

AreaFill* pAreaFill = GetAreaFill(_symbolName); 

if (!pAreaFill) 

{ 

return; 

} 

DrawAreaFill(pAreaFill, pRenderTarget, pBrush, pStrokeStyle, paletteName); 

} 

 

//void S100PCManager::DrawAreaFill(AreaFill* areaFill, ID2D1RenderTarget* pRenderTarget, ID2D1SolidColorBrush* pBrush, ID2D1StrokeStyle1* pStrokeStyle, const std::string& paletteName) 

//{ 

// SVGReader* pSVG = s100SymbolManager.GetSVG(areaFill->_symbolReference); //현재 처리 중인 면 채우기 패턴(AreaFills/*.xml)의 <symbol reference="…"/> 값 

// 

// if (!pSVG) return; 

// 

// //float width = areaFill->v1_x; 

// //float height = areaFill->v2_y; 

// 

// if (areaFill->v1_y < 0.0001 && areaFill->v2_x < 0.0001) //엇갈림이 없는 직사각형 격자(v1이 가로, v2가 세로)인 경우 

// { 

// D2D1_POINT_2F point1 = { 

// 0, 

// 0 

// }; 

// point1.x += areaFill->offset_x; 

// point1.y += areaFill->offset_y; 

// 

// D2D1_POINT_2F point2 = { 

// areaFill->v1_x, 

// 0 

// }; 

// point2.x += areaFill->offset_x; 

// point2.y += areaFill->offset_y; 

// 

// D2D1_POINT_2F point3 = { 

// areaFill->v1_x, 

// areaFill->v2_y 

// }; 

// point3.x += areaFill->offset_x; 

// point3.y += areaFill->offset_y; 

// 

// D2D1_POINT_2F point4 = { 

// 0, 

// areaFill->v2_y 

// }; 

// point4.x += areaFill->offset_x; 

// point4.y += areaFill->offset_y; 

// 

// point1.x *= ENCCommon::DISPLAY_SYMBOL_SCALE; 

// point1.y *= ENCCommon::DISPLAY_SYMBOL_SCALE; 

// point2.x *= ENCCommon::DISPLAY_SYMBOL_SCALE; 

// point2.y *= ENCCommon::DISPLAY_SYMBOL_SCALE; 

// point3.x *= ENCCommon::DISPLAY_SYMBOL_SCALE; 

// point3.y *= ENCCommon::DISPLAY_SYMBOL_SCALE; 

// point4.x *= ENCCommon::DISPLAY_SYMBOL_SCALE; 

// point4.y *= ENCCommon::DISPLAY_SYMBOL_SCALE; 

// 

// Draw(areaFill->_symbolReference, pRenderTarget, pBrush, pStrokeStyle, point1, 0, ENCCommon::DISPLAY_SYMBOL_SCALE, paletteName); 

// Draw(areaFill->_symbolReference, pRenderTarget, pBrush, pStrokeStyle, point2, 0, ENCCommon::DISPLAY_SYMBOL_SCALE, paletteName); 

// Draw(areaFill->_symbolReference, pRenderTarget, pBrush, pStrokeStyle, point3, 0, ENCCommon::DISPLAY_SYMBOL_SCALE, paletteName); 

// Draw(areaFill->_symbolReference, pRenderTarget, pBrush, pStrokeStyle, point4, 0, ENCCommon::DISPLAY_SYMBOL_SCALE, paletteName); 

// } 

// else // 수정 

// { 

// const float width = areaFill->v1_x; 

// const float height = areaFill->v2_y * 2; 

// const D2D1_POINT_2F lattice[2] = { { 0.0f, 0.0f }, { areaFill->v2_x, areaFill->v2_y } }; 

// 

// for (const auto& pPoint : lattice) 

// { 

// for (int i = -1; i <= 1; i++) 

// { 

// for (int j = -1; j <= 1; j++) 

// { 

// D2D1_POINT_2F point =  

// { 

// (pPoint.x + i * width + areaFill->offset_x) * ENCCommon::DISPLAY_SYMBOL_SCALE, 

// (pPoint.y + j * height + areaFill->offset_y) * ENCCommon::DISPLAY_SYMBOL_SCALE  

// }; 

// 

// Draw(areaFill->_symbolReference, pRenderTarget, pBrush, pStrokeStyle, point, 0, ENCCommon::DISPLAY_SYMBOL_SCALE, paletteName); 

// } 

// } 

// } 

// } 

//} 

void S100PCManager::DrawAreaFill(AreaFill* areaFill, ID2D1RenderTarget* pRenderTarget, ID2D1SolidColorBrush* pBrush, ID2D1StrokeStyle1* pStrokeStyle, const std::string& paletteName) 

{ 

if (!s100SymbolManager.GetSVG(areaFill->_symbolReference)) 

{ 

return; 

} 

 

const float pixelsPerMm = (float)ENCCommon::MM_TO_PIXELS; 

const AreaFillTile tile = GetAreaFillTile(areaFill, pixelsPerMm); 

if (tile.width == 0) 

{ 

return; 

} 

 

// 비트맵 좌표 = tileToTarget 의 역변환(화면의 격자점). 심볼도 역변환으로 그려 brush 가 다시 변환했을 때 원래 모양이 된다. 

D2D1::Matrix3x2F targetToTile = tile.tileToTarget; 

targetToTile.Invert(); 

D2D1::Matrix3x2F targetToTileLinear = targetToTile; 

targetToTileLinear._31 = 0.0f; 

targetToTileLinear._32 = 0.0f; 

const D2D1::Matrix3x2F symbolScale = D2D1::Matrix3x2F::Scale(pixelsPerMm, pixelsPerMm); 

 

// 한 칸과 그 둘레의 격자점을 모두 그린다 (칸 경계에 걸친 심볼이 잘리지 않게). 칸 밖의 부분은 비트맵 밖이라 그려지지 않는다. 

for (int n = -1; n <= tile.rows; n++) 

{ 

const int m0 = (int)std::floor(-(n * areaFill->v2_x) / areaFill->v1_x); 

for (int m = m0 - 2; m <= m0 + 3; m++) 

{ 

const D2D1_POINT_2F target = { 

(m * areaFill->v1_x + n * areaFill->v2_x + areaFill->offset_x) * pixelsPerMm, 

(m * areaFill->v1_y + n * areaFill->v2_y + areaFill->offset_y) * pixelsPerMm }; 

const D2D1_POINT_2F p = targetToTile.TransformPoint(target); 

if (p.x < -(float)tile.width || p.x > 2.0f * tile.width) 

{ 

continue; 

} 

 

DrawSymbol(areaFill->_symbolReference, pRenderTarget, pBrush, pStrokeStyle, 

symbolScale * targetToTileLinear * D2D1::Matrix3x2F::Translation(p.x, p.y), pixelsPerMm, paletteName); 

} 

} 

} 

 

void S100PCManager::Draw( 

const std::string& _symbolName, 

ID2D1RenderTarget* pRenderTarget, 

ID2D1SolidColorBrush* pBrush, 

ID2D1StrokeStyle1* pStrokeStyle, 

D2D1_POINT_2F point, 

FLOAT rotation, 

FLOAT scale, 

const std::string& paletteName) 

{ 

Draw(_symbolName, pRenderTarget, pBrush, pStrokeStyle, point, rotation, scale, 1.0f, paletteName); 

} 

 

//void S100PCManager::Draw( 

// const std::string& _symbolName, 

// ID2D1RenderTarget* pRenderTarget, 

// ID2D1SolidColorBrush* pBrush, 

// ID2D1StrokeStyle1* pStrokeStyle, 

// D2D1_POINT_2F point, 

// FLOAT rotation, 

// FLOAT scale, 

// FLOAT yStretch, 

// const std::string& paletteName) 

//{ 

// SVGReader* pSVG = s100SymbolManager.GetSVG(_symbolName); 

// 

// if (_symbolName == "INFORM01") 

// { 

// //if (ENCCommon::Show_INFORM01 == false) //INFORM01 는 HIGHLIGHT_INFO || HIGHLIGHT_DOCUMENT 

// const std::vector<std::string>& selected = ENCCommon::VIEWING_GROUP_LAYERS; 

// if ((std::find(selected.begin(), selected.end(), "920a") == selected.end()) &&  

// (std::find(selected.begin(), selected.end(), "920b") == selected.end())) 

// { 

// return; 

// } 

// } 

// 

// if (!pSVG) 

// { 

// pSVG = s100SymbolManager.GetSVG("QUESMRK1"); 

// if (!pSVG) 

// { 

// return; 

// } 

// } 

// 

// D2D1::Matrix3x2F rot = D2D1::Matrix3x2F::Rotation(rotation); 

// D2D1::Matrix3x2F trans = D2D1::Matrix3x2F::Translation(point.x, point.y); 

// D2D1::Matrix3x2F scale11 = D2D1::Matrix3x2F::Scale(D2D1::SizeF(scale, scale)); 

// 

// //pRenderTarget->SetTransform(scale11 * rot * trans); 

// D2D1::Matrix3x2F squeeze = D2D1::Matrix3x2F::Scale(1.0f, yStretch);  

// pRenderTarget->SetTransform(scale11 * rot * squeeze * trans); 

// 

// for (auto i = pSVG->geometry.begin(); i != pSVG->geometry.end(); i++) 

// { 

// if (i->pGeometry) 

// { 

// if (i->bFill) 

// { 

// pBrush->SetColor(GetS100ColorProfile()->GetColor(i->fillColorName)); 

// pBrush->SetOpacity(i->alpha); 

// pRenderTarget->FillGeometry(i->pGeometry, pBrush); 

// } 

// 

// if (i->bStoke) 

// { 

// pBrush->SetColor(GetS100ColorProfile()->GetColor(i->strokeColorName)); 

// pBrush->SetOpacity(i->alpha); 

// pRenderTarget->DrawGeometry(i->pGeometry, pBrush, i->width * 0.03937f * 96, pStrokeStyle); 

// } 

// } 

// else 

// { 

// if (i->bFill) 

// { 

// pBrush->SetColor(GetS100ColorProfile()->GetColor(i->fillColorName)); 

// pBrush->SetOpacity(i->alpha); 

// pRenderTarget->FillEllipse(i->ellipse, pBrush); 

// } 

// 

// if (i->bStoke) 

// { 

// pBrush->SetColor(GetS100ColorProfile()->GetColor(i->strokeColorName)); 

// pBrush->SetOpacity(i->alpha); 

// pRenderTarget->DrawEllipse(i->ellipse, pBrush, i->width * 0.03937f * 96, pStrokeStyle); 

// } 

// } 

// } 

//} 

void S100PCManager::Draw( 

const std::string& _symbolName, 

ID2D1RenderTarget* pRenderTarget, 

ID2D1SolidColorBrush* pBrush, 

ID2D1StrokeStyle1* pStrokeStyle, 

D2D1_POINT_2F point, 

FLOAT rotation, 

FLOAT scale, 

FLOAT yStretch, 

const std::string& paletteName) 

{ 

const D2D1::Matrix3x2F symbolToTarget = 

D2D1::Matrix3x2F::Scale(D2D1::SizeF(scale, scale)) * 

D2D1::Matrix3x2F::Rotation(rotation) * 

D2D1::Matrix3x2F::Scale(1.0f, yStretch) * 

D2D1::Matrix3x2F::Translation(point.x, point.y); 

 

DrawSymbol(_symbolName, pRenderTarget, pBrush, pStrokeStyle, symbolToTarget, scale, paletteName); 

} 

void S100PCManager::DrawSymbol( 

const std::string& _symbolName, 

ID2D1RenderTarget* pRenderTarget, 

ID2D1SolidColorBrush* pBrush, 

ID2D1StrokeStyle1* pStrokeStyle, 

const D2D1::Matrix3x2F& symbolToTarget, 

FLOAT strokePixelsPerMm, 

const std::string& paletteName) 

{ 

SVGReader* pSVG = s100SymbolManager.GetSVG(_symbolName); 

 

if (_symbolName == "INFORM01") 

{ 

//if (ENCCommon::Show_INFORM01 == false) 

//INFORM01 : HIGHLIGHT_INFO || HIGHLIGHT_DOCUMENT 

const std::vector<std::string>& selected = ENCCommon::VIEWING_GROUP_LAYERS; 

if ((std::find(selected.begin(), selected.end(), "920a") != selected.end()) || 

(std::find(selected.begin(), selected.end(), "920b") != selected.end())) 

{ 

return; 

} 

} 

 

if (!pSVG) 

{ 

pSVG = s100SymbolManager.GetSVG("QUESMRK1"); 

if (!pSVG) 

{ 

return; 

} 

} 

 

pRenderTarget->SetTransform(symbolToTarget); 

 

// SVG stroke-width 는 mm 이다. FIXED stroke 는 transform 을 받지 않으므로 심볼과 같은 배율로 픽셀로 바꾼다. 

for (auto i = pSVG->geometry.begin(); i != pSVG->geometry.end(); i++) 

{ 

const FLOAT strokeWidth = i->width * strokePixelsPerMm; 

if (i->pGeometry) 

{ 

if (i->bFill) 

{ 

pBrush->SetColor(GetS100ColorProfile()->GetColor(i->fillColorName)); 

pBrush->SetOpacity(i->alpha); 

pRenderTarget->FillGeometry(i->pGeometry, pBrush); 

} 

 

if (i->bStoke) 

{ 

pBrush->SetColor(GetS100ColorProfile()->GetColor(i->strokeColorName)); 

pBrush->SetOpacity(i->alpha); 

pRenderTarget->DrawGeometry(i->pGeometry, pBrush, strokeWidth, pStrokeStyle); 

} 

} 

else 

{ 

if (i->bFill) 

{ 

pBrush->SetColor(GetS100ColorProfile()->GetColor(i->fillColorName)); 

pBrush->SetOpacity(i->alpha); 

pRenderTarget->FillEllipse(i->ellipse, pBrush); 

} 

 

if (i->bStoke) 

{ 

pBrush->SetColor(GetS100ColorProfile()->GetColor(i->strokeColorName)); 

pBrush->SetOpacity(i->alpha); 

pRenderTarget->DrawEllipse(i->ellipse, pBrush, strokeWidth, pStrokeStyle); 

} 

} 

} 

} 

 

 

 

char* S100PCManager::ConvertWCtoC(wchar_t* str) 

{ 

//Declaration of char* variable to return 

char* pStr = nullptr; 

 

//Find the length of the input wchar_t variable. 

int strSize = WideCharToMultiByte(CP_ACP, 0, str, -1, NULL, 0, NULL, NULL); 

 

if (strSize <= 0) 

{ 

//OutputDebugString(_T("Failed to WideCharToMultiByte()\n")); 

return nullptr; 

} 

 

//Char* Memory allocation. 

pStr = new char[strSize]; 

 

//Change your mind. 

WideCharToMultiByte(CP_ACP, 0, str, -1, pStr, strSize, 0, 0); 

return pStr; 

} 

 

void S100PCManager::CreateSVGGeometry(ID2D1Factory1* m_pDirect2dFactory) 

{ 

s100SymbolManager.CreateSVGGeometry(m_pDirect2dFactory); 

} 

 

AreaFill* S100PCManager::GetAreaFill(const std::string& _name) 

{ 

for (auto i = areaFills.begin(); i != areaFills.end(); i++) 

{ 

if (i->_name == _name) 

{ 

return &(*i); 

} 

} 

return nullptr; 

} 

 

AreaFill* S100PCManager::GetAreaFill(const std::wstring& _name) 

{ 

return GetAreaFill(LibMFCUtil::WStringToString(_name)); 

} 

 

//D2D1_RECT_F S100PCManager::GetLineStyleRect(const std::string& _name, FLOAT scale) 

//{ 

// D2D1_RECT_F rect = { 0, 0, 100, 100 }; 

// 

// auto keyValue = lineStyles.mapLineStyle.find(_name); 

// if (keyValue != lineStyles.mapLineStyle.end()) 

// { 

// if (keyValue->second->subClassType == LineStylesPackage::SubClassTypeOfAbstractLineStyle::eLineStyle) 

// { 

// LineStylesPackage::LineStyle *pLineStyle = (LineStylesPackage::LineStyle *)keyValue->second; 

// rect.left = 0; 

// rect.right = (FLOAT)(pLineStyle->intervalLength / 0.32 * scale); 

// 

// for (auto i = pLineStyle->symbol.begin(); i != pLineStyle->symbol.end(); i++) 

// { 

// SVGReader *pSVGSymbol = s100SymbolManager.GetSVG((*i)->reference); 

// if (pSVGSymbol) 

// { 

// if (i == pLineStyle->symbol.begin()) 

// { 

// rect.top = (pSVGSymbol->bounding_y / 0.32f - 10); 

// rect.bottom = (pSVGSymbol->bounding_height / 0.32f + rect.top + 10); 

// } 

// else 

// { 

// if (rect.top > pSVGSymbol->bounding_y / 0.32) 

// { 

// rect.top = pSVGSymbol->bounding_y / 0.32f - 10; 

// } 

// 

// if (rect.bottom < (pSVGSymbol->bounding_height / 0.32 + pSVGSymbol->bounding_y / 0.32)) 

// { 

// rect.bottom = pSVGSymbol->bounding_height / 0.32f + pSVGSymbol->bounding_y / 0.32f + 10; 

// } 

// } 

// 

// rect.top *= scale; 

// rect.bottom *= scale; 

// } 

// else 

// { 

// //OutputDebugString(_T("Null symbol\n")); 

// } 

// } 

// 

// if (pLineStyle->symbol.size() == 0) 

// { 

// rect.top = 0; 

// rect.bottom = 100; 

// } 

// } 

// else if (keyValue->second->subClassType == LineStylesPackage::SubClassTypeOfAbstractLineStyle::eLineStyleReference) 

// { 

// // TDB 

// } 

// else if (keyValue->second->subClassType == LineStylesPackage::SubClassTypeOfAbstractLineStyle::eCompositeLineStyle) 

// { 

// rect.left = 0; 

// rect.top = 0; 

// rect.right = 100; 

// rect.bottom = 100; 

// } 

// else 

// { 

// //OutputDebugString(_T("Invalied line style\n")); 

// } 

// } 

// 

// return rect; 

//} 

D2D1_RECT_F S100PCManager::GetLineStyleRect(const std::string& _name, FLOAT scale) 

{ 

// scale: 픽셀/mm (ENCCommon::MM_TO_PIXELS). intervalLength 와 심볼 크기는 mm 이다 (S-100 Part 9 9-12.4) 

D2D1_RECT_F rect = { 0, 0, 100, 100 }; 

 

auto keyValue = lineStyles.mapLineStyle.find(_name); 

if (keyValue != lineStyles.mapLineStyle.end()) 

{ 

if (keyValue->second->subClassType == LineStylesPackage::SubClassTypeOfAbstractLineStyle::eLineStyle) 

{ 

LineStylesPackage::LineStyle* pLineStyle = (LineStylesPackage::LineStyle*)keyValue->second; 

rect.left = 0; 

rect.right = (FLOAT)(pLineStyle->intervalLength * scale); 

 

bool hasSymbol = false; 

FLOAT top = 0, bottom = 0; 

for (auto i = pLineStyle->symbol.begin(); i != pLineStyle->symbol.end(); i++) 

{ 

SVGReader* pSVGSymbol = s100SymbolManager.GetSVG((*i)->reference); 

if (pSVGSymbol) 

{ 

const FLOAT symbolTop = (FLOAT)(pSVGSymbol->bounding_y * scale); 

const FLOAT symbolBottom = (FLOAT)((pSVGSymbol->bounding_y + pSVGSymbol->bounding_height) * scale); 

top = hasSymbol ? (std::min)(top, symbolTop) : symbolTop; 

bottom = hasSymbol ? (std::max)(bottom, symbolBottom) : symbolBottom; 

hasSymbol = true; 

} 

} 

 

if (hasSymbol) 

{ 

rect.top = top - 10;          // 여백 10 px 

rect.bottom = bottom + 10; 

} 

else 

{ 

rect.top = 0; 

rect.bottom = 100; 

} 

} 

else if (keyValue->second->subClassType == LineStylesPackage::SubClassTypeOfAbstractLineStyle::eLineStyleReference) 

{ 

// TDB 

} 

else if (keyValue->second->subClassType == LineStylesPackage::SubClassTypeOfAbstractLineStyle::eCompositeLineStyle) 

{ 

rect.left = 0; 

rect.top = 0; 

rect.right = 100; 

rect.bottom = 100; 

} 

else 

{ 

OutputDebugString(_T("Invalied line style\n")); 

} 

} 

 

return rect; 

} 

 

D2D1_RECT_F S100PCManager::GetLineStyleRect(const std::wstring& _name, FLOAT scale) 

{ 

return GetLineStyleRect(LibMFCUtil::WStringToString(_name), scale); 

} 

 

void S100PCManager::CreateLineImage(ID2D1Factory1* pDirect2dFactory, IWICImagingFactory* pImagingFactory, ID2D1StrokeStyle1* pStrokeStyleS101Solid, const std::string& paletteName) 

{ 

for ( 

auto i = lineStyles.mapLineStyle.begin(); 

i != lineStyles.mapLineStyle.end(); 

i++ 

) 

{ 

IWICBitmap *pBitmap = nullptr; 

//D2D1_RECT_F lineStyleRect = GetLineStyleRect(i->second->name, 2); 

D2D1_RECT_F lineStyleRect = GetLineStyleRect(i->second->name, (FLOAT)ENCCommon::MM_TO_PIXELS); 

HRESULT hr = pImagingFactory->CreateBitmap((UINT)(lineStyleRect.right - lineStyleRect.left), (UINT)(lineStyleRect.bottom - lineStyleRect.top), GUID_WICPixelFormat32bppPRGBA, WICBitmapCacheOnDemand, &pBitmap); 

 

if (!SUCCEEDED(hr)) 

{ 

//OutputDebugString(_T("FAILED to create bitmap\n")); 

} 

 

ID2D1RenderTarget* pCurrentRenderTarget = nullptr; 

hr = pDirect2dFactory->CreateWicBitmapRenderTarget(pBitmap, D2D1::RenderTargetProperties(), &pCurrentRenderTarget); 

 

if (SUCCEEDED(hr)) 

{ 

ID2D1SolidColorBrush* pCurrentBrush = nullptr; 

pCurrentRenderTarget->CreateSolidColorBrush( 

D2D1::ColorF(D2D1::ColorF::Crimson), 

&pCurrentBrush 

); 

 

pCurrentRenderTarget->BeginDraw(); 

DrawLineStyle(i->second->name, pCurrentRenderTarget, pCurrentBrush, pStrokeStyleS101Solid, paletteName); 

pCurrentRenderTarget->EndDraw(); 

} 

 

lineImageMap.SetAt(CString(LibMFCUtil::StringToWString(i->second->name).c_str()), pBitmap); 

} 

} 

 

AreaPatternBitmap* S100PCManager::CreateBitmapImage(AreaFill* pAreaFill, ID2D1Factory1* pDirect2dFactory, IWICImagingFactory* pImagingFactory, ID2D1StrokeStyle1* pStrokeStyleS101Solid, const std::string& paletteName) 

{ 

//D2D1_RECT_F rect = GetAreaFillRect(pAreaFill, ENCCommon::DISPLAY_SYMBOL_SCALE); 

D2D1_RECT_F rect = GetAreaFillRect(pAreaFill, (FLOAT)ENCCommon::MM_TO_PIXELS); 

 

AreaPatternBitmap* areaPatternBitmap = new AreaPatternBitmap(); 

HRESULT hr = pImagingFactory->CreateBitmap((UINT)(rect.right - rect.left), (UINT)(rect.bottom - rect.top), GUID_WICPixelFormat32bppPRGBA, WICBitmapCacheOnDemand, &areaPatternBitmap->pIWICBitmap); 

 

if (SUCCEEDED(hr)) 

{ 

ID2D1RenderTarget* pCurrentRenderTarget = nullptr; 

D2D1_RENDER_TARGET_PROPERTIES prop = D2D1::RenderTargetProperties(); 

hr = pDirect2dFactory->CreateWicBitmapRenderTarget(areaPatternBitmap->pIWICBitmap, prop, &pCurrentRenderTarget); 

 

if (SUCCEEDED(hr)) 

{ 

ID2D1SolidColorBrush* pCurrentBrush = nullptr; 

pCurrentRenderTarget->CreateSolidColorBrush( 

D2D1::ColorF(D2D1::ColorF::Crimson), 

&pCurrentBrush 

); 

 

pCurrentRenderTarget->BeginDraw(); 

DrawAreaFill(pAreaFill, pCurrentRenderTarget, pCurrentBrush, pStrokeStyleS101Solid, paletteName); 

pCurrentRenderTarget->EndDraw(); 

 

SafeRelease(&pCurrentBrush); 

SafeRelease(&pCurrentRenderTarget); 

 

areaPatternBitmap->latticeTransform = GetAreaFillTile(pAreaFill, (float)ENCCommon::MM_TO_PIXELS).tileToTarget; 

} 

else 

{ 

OutputDebugString(L"Failed to create a iwic bitmap in AreaFill\n"); 

delete areaPatternBitmap; 

areaPatternBitmap = nullptr; 

} 

} 

else 

{ 

OutputDebugString(L"Failed to create a bitmap in AreaFill\n"); 

delete areaPatternBitmap; 

areaPatternBitmap = nullptr; 

} 

 

return areaPatternBitmap; 

} 

 

void S100PCManager::CreateBitmapBrush(ID2D1RenderTarget* pRenderTarget) 

{ 

for (auto i = areaFillInfo.patternMap.begin(); i != areaFillInfo.patternMap.end(); i++) 

{ 

if (i->second) 

{ 

auto bitmapBrush = CreateBitmapBrush(i->second, pRenderTarget); 

i->second->pBitmapBrush = bitmapBrush; 

} 

} 

} 

 

ID2D1BitmapBrush* S100PCManager::CreateBitmapBrush(AreaPatternBitmap* patternBitmap, ID2D1RenderTarget* pRenderTarget) 

{ 

ID2D1Bitmap* pCurrentBitmap = nullptr; 

HRESULT hr = pRenderTarget->CreateBitmapFromWicBitmap(patternBitmap->pIWICBitmap, nullptr, &pCurrentBitmap); 

 

if (SUCCEEDED(hr)) 

{ 

ID2D1BitmapBrush* pCurrentBitmapBrush = nullptr; 

hr = pRenderTarget->CreateBitmapBrush(pCurrentBitmap, &pCurrentBitmapBrush); 

 

if (SUCCEEDED(hr)) 

{ 

pCurrentBitmapBrush->SetExtendModeX(D2D1_EXTEND_MODE_WRAP); 

pCurrentBitmapBrush->SetExtendModeY(D2D1_EXTEND_MODE_WRAP); 

pCurrentBitmapBrush->SetInterpolationMode(D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR); 

SafeRelease(&pCurrentBitmap); 

return pCurrentBitmapBrush; 

} 

 

SafeRelease(&pCurrentBitmap); 

} 

 

return nullptr; 

} 

 

void S100PCManager::CreateBitmapImage(ID2D1Factory1* pDirect2dFactory, IWICImagingFactory* pImagingFactory, ID2D1StrokeStyle1* pStrokeStyleS101Solid, const std::string& paletteName) 

{ 

for (auto i = areaFills.begin(); i != areaFills.end(); i++) 

{ 

AreaFill* pAreaFill = GetAreaFill(i->_name); 

if (pAreaFill) 

{ 

auto areaPatternBitmap = CreateBitmapImage(pAreaFill, pDirect2dFactory, pImagingFactory, pStrokeStyleS101Solid, paletteName); 

if (areaPatternBitmap) 

{ 

areaFillInfo.patternMap.insert({ CString(LibMFCUtil::StringToWString(pAreaFill->_name).c_str()), areaPatternBitmap }); 

} 

} 

} 

} 

 

 

//D2D1_RECT_F S100PCManager::GetAreaFillRect(AreaFill* pAreaFill, FLOAT scale) 

//{ 

// D2D1_RECT_F rect = { 0, 0, 0, 0 }; 

// 

// SVGReader* pSVG = s100SymbolManager.GetSVG(pAreaFill->_symbolReference); 

// 

// if (pSVG) 

// { 

// if (pAreaFill->v1_y < 0.0001 && pAreaFill->v2_x < 0.0001) 

// { 

// rect.left = 0; 

// rect.top = 0; 

// rect.right = pAreaFill->v1_x; 

// rect.bottom = pAreaFill->v2_y; 

// } 

// else 

// { 

// rect.left = 0; 

// rect.top = 0; 

//  

// rect.right = pAreaFill->v1_x; 

// rect.bottom = pAreaFill->v2_y * 2; 

// } 

// 

// rect.left *= scale; 

// rect.top *= scale; 

// rect.right = rect.right * scale; 

// rect.bottom = rect.bottom * scale; 

// } 

// 

// return rect; 

//} 

D2D1_RECT_F S100PCManager::GetAreaFillRect(AreaFill* pAreaFill, FLOAT scale) 

{ 

D2D1_RECT_F rect = { 0, 0, 0, 0 }; 

 

if (s100SymbolManager.GetSVG(pAreaFill->_symbolReference)) 

{ 

const AreaFillTile tile = GetAreaFillTile(pAreaFill, scale); 

rect.right = (FLOAT)tile.width; 

rect.bottom = (FLOAT)tile.height; 

} 

 

return rect; 

} 

 

void S100PCManager::DeleteBitmapBrush() 

{ 

for (auto i = areaFillInfo.patternMap.begin(); i != areaFillInfo.patternMap.end(); i++) 

{ 

SafeRelease(&i->second->pBitmapBrush); 

} 

} 

 

void S100PCManager::DeleteBitmapImage() 

{ 

for (auto i = areaFillInfo.patternMap.begin(); i != areaFillInfo.patternMap.end(); i++) 

{ 

delete i->second; 

} 

 

areaFillInfo.patternMap.clear(); 

} 

 

void S100PCManager::DeleteLineImage() 

{ 

auto pos = lineImageMap.GetStartPosition(); 

while (pos) 

{ 

CString key; 

IWICBitmap* bitmap = nullptr; 

lineImageMap.GetNextAssoc(pos, key, bitmap); 

 

SafeRelease(&bitmap); 

} 

 

lineImageMap.RemoveAll(); 

} 

 

 

void S100PCManager::InverseMatrixBitmapBrush(D2D1::Matrix3x2F matrix) 

{ 

for (auto i = areaFillInfo.patternMap.begin(); i != areaFillInfo.patternMap.end(); i++) 

{ 

i->second->pBitmapBrush->SetTransform(i->second->latticeTransform * matrix);//i->second->pBitmapBrush->SetTransform(matrix); 

} 

} 

 

D2D1::Matrix3x2F S100PCManager::GetPatternBrushTransform(const AreaPatternBitmap* pattern, float originX, float originY) 

{ 

const D2D1::Matrix3x2F& lattice = pattern->latticeTransform; 

 

UINT w = 0, h = 0; 

if (pattern->pIWICBitmap) 

{ 

pattern->pIWICBitmap->GetSize(&w, &h); 

} 

 

// 무늬는 격자 벡터만큼 옮겨도 같다. 큰 장치 좌표를 원점 근처로 옮겨 float 정밀도를 지킨다. 

if (w > 0 && h > 0) 

{ 

const float colX = w * lattice._11;                              // 비트맵 (w, 0) -> 화면 

const float rowX = h * lattice._21, rowY = h * lattice._22;      // 비트맵 (0, h) -> 화면 

const float k = std::floor(originY / rowY); 

originX -= k * rowX; 

originY -= k * rowY; 

originX -= std::floor(originX / colX) * colX; 

} 

 

return lattice * D2D1::Matrix3x2F::Translation(originX, originY); 

} 

 

 

IWICBitmap* S100PCManager::GetLineImage(const std::string& key) 

{ 

IWICBitmap* result; 

CString wkey(LibMFCUtil::StringToWString(key).c_str()); 

if (0 == lineImageMap.Lookup(wkey, result)) 

{ 

return nullptr; 

} 

return result; 

} 

 

IWICBitmap* S100PCManager::GetLineImage(const std::wstring& key) 

{ 

return GetLineImage(LibMFCUtil::WStringToString(key)); 

} 

 

S100ColorProfile* S100PCManager::GetS100ColorProfile() 

{ 

if (s100ColorProfiles.colorProfileMap.size() > 0) 

{ 

return s100ColorProfiles.colorProfileMap.begin()->second; 

} 

 

return nullptr; 

} 

 

double S100PCManager::GetMaxGlobalGeoOffsetRad(Scaler* scaler) 

{ 

if (scaler == nullptr) return 0.0; 

if (scaler->GetScreenWidth() <= 0 || scaler->GetScreenHeight() <= 0) return 0.0; 

 

const double resX = std::abs(scaler->GetMapWidth() / (double)scaler->GetScreenWidth()); //(resX 단위 : rad/pixel) 

const double resY = std::abs(scaler->GetMapHeight() / (double)scaler->GetScreenHeight()); 

const double mapUnitPerPixel = (std::max)(resX, resY); 

 

if (!std::isfinite(mapUnitPerPixel) || mapUnitPerPixel <= 0.0) 

{ 

return 0.0; 

} 

 

//// SVG user unit은 mm이고, Draw()가 Scale(5,5)로 그리므로 5 px/mm가 실제 렌더 해상도다. 

//const double marginPx = m_maxSymbolExtentUnit * SYMBOL_DRAW_SCALE; 

 

// SVG user unit 은 mm 이고, Draw() 는 ENCCommon::MM_TO_PIXELS 배율로 그린다 

const double marginPx = m_maxSymbolExtentUnit * ENCCommon::MM_TO_PIXELS; 

const double offsetRad = marginPx * mapUnitPerPixel; 

 

//TRACE(_T("[PC] maxExtent=%.2fmm  margin=%.1fpx  offset=%.6frad(%.4fdeg)\n"), 

// m_maxSymbolExtentUnit, marginPx, offsetRad, offsetRad * 180.0 / M_PI); 

 

return offsetRad; 

} 

 

//double S100PCManager::GetMaxGlobalGeoOffsetRad(Scaler* scaler) //2 

//{ 

// if (scaler == nullptr) return 0.0; 

// if (scaler->GetScreenWidth() <= 0 || scaler->GetScreenHeight() <= 0) return 0.0; 

// 

// // 현재 화면의 DC(Device Context) 

// HWND hWnd = ::GetActiveWindow(); 

// HDC hdc = GetDC(hWnd); 

// // 모니터의 실제 DPI 값  

// double dpiX = GetDeviceCaps(hdc, LOGPIXELSX); 

// double dpiY = GetDeviceCaps(hdc, LOGPIXELSY); 

// ReleaseDC(hWnd, hdc); 

// 

// const double INCH_TO_MM = 25.4; 

// 

// // 모니터 픽셀 변환값(X축, Y축 각각을 따로 계산) 

// double marginPixels_X = m_maxSymbolExtentUnit * (dpiX / INCH_TO_MM); 

// double marginPixels_Y = m_maxSymbolExtentUnit * (dpiY / INCH_TO_MM); 

// /* 

// S-100 카탈로그의 SVG 심볼 크기 단위(mm)를 현재 컴퓨터 화면의 픽셀(px) 크기로 환산한다.  

// `m_maxSymbolExtentUnit`: 엔진에 로드된 모든 심볼 중 체격이 가장 큰 심볼의 크기(Bounding Box의 넓이/높이 밀리미터 값)가 들어있는 변수 

// dpiX : 윈도우(Windows) 등 많은 OS 디스플레이 드라이버가 표준으로 가정한 기본 화면 DPI(Dots Per Inch). 대개 96.0 

// 물리적 화면 1인치(Inch) 안에 96개의 픽셀이 들어간다고 약속한 숫자. 

// 

// `25.4`: 1인치(Inch)를 밀리미터(mm)로 바꿀 때 나오는 절대적인 수학 상수. (1 inch = 25.4 mm) 

// `(96.0 / 25.4)`: 1 밀리미터가 화면에서 몇 픽셀인지 구하는 단위 변환계수(약 3.77대). 

// 즉, "최대 기호 크기(mm) × 3.77"을 하면 모니터 상의 "최대 기호 픽셀 크기(`marginPx`)" 를 알 수 있다.  

// */ 

// 

// // 하한선(128.0) 방어 

// if (marginPixels_X < 128.0) marginPixels_X = 128.0; 

// if (marginPixels_Y < 128.0) marginPixels_Y = 128.0; 

// 

// double resX = scaler->GetMapWidth() / (double)scaler->GetScreenWidth(); //MapWidth(위경도)/ScreenWidth(픽셀) 

// double resY = scaler->GetMapHeight() / (double)scaler->GetScreenHeight(); 

// // 현재 화면에 보이는 지도의 총 '도(Degree)' 너비 / 내 모니터의 실제 픽셀 너비 

// // 단위: Degree/Pixel (1픽셀이 지도상에서 몇 도(Degree)의 거리를 차지하는가?) 

// 

// double geoOffsetX = marginPixels_X * resX; 

// double geoOffsetY = marginPixels_Y * resY; 

// 

// // 가로와 세로 계산 결과 중 가장 넓은 각도를 커버하는 값을 취함 

// double maxOffset = geoOffsetX > geoOffsetY ? geoOffsetX : geoOffsetY; //0.20004462771394305 

// 

// // =============== 위험한 부분 =============== 

// // SVG 심볼 최대 크기(m_maxSymbolMarginMM)에는 Augmented Ray(조명 호)의 광달거리가 집계되어 있지 않음. 

// // 즉 타일 밖에 떨어진 30해리 등대 불빛이 내 타일에 보일 수 있도록 강제 고정 버퍼를 올려주어야 

// // LayerManager 상위 최적화단에서 레이어가 드롭(Skip)되지 않는다.  

// 

// // 대형 등대 한계 광달거리 기준: 대략 30해리(NM) -> 도(Degree) 환산 시 약 0.5도 

// double maxRayOffsetDegrees = 2.0; 

// 

// if (maxOffset < maxRayOffsetDegrees) 

// { 

// maxOffset = maxRayOffsetDegrees; 

// } 

// 

// return maxOffset; 

//} 

 
