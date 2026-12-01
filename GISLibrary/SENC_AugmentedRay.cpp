#include "stdafx.h" 

#include "SENC_AugmentedRay.h" 

#include "SENC_LineStyle.h" 

#include "SENC_LineStyleReference.h" 

#include "SENC_CompositeLineStyle.h" 

#include "SENC_CommonFuc.h" 

#include "PCOutputSchemaManager.h" 

#include "D2D1Resources.h" 

 

#include "../GISLibrary/R_FeatureRecord.h" 

 

#include "SCommonFuction.h" 

 

#include "../GeoMetryLibrary/ENCCommon.h" 

#include "../GeoMetryLibrary/GeoCommonFuc.h" 

 

#include "../PortrayalCatalogue/S100_AugmentedRay.h" 

#include "../PortrayalCatalogue/PortrayalCatalogue.h" 

 

#include "../LatLonUtility/LatLonUtility.h" 

 

#include <ctime>  

#include <mmsystem.h>  

 

const float factor = 3.5; 

 

SENC_AugmentedRay::SENC_AugmentedRay() 

{ 

type = 7; 

} 

 

SENC_AugmentedRay::~SENC_AugmentedRay() 

{ 

for (auto itor = lineStyles.begin(); itor != lineStyles.end(); itor++) 

{ 

switch ((*itor)->type) 

{ 

case 0: 

delete *itor; 

break; 

case 1: 

delete ((SENC_LineStyle*)*itor); 

break; 

case 2: 

delete ((SENC_LineStyleReference*)*itor); 

break; 

case 3: 

delete ((SENC_CompositeLineStyle*)*itor); 

break; 

} 

} 

 

if (pGeometry) 

SafeRelease(& pGeometry); 

} 

 

DWORD dwTimeCheck_AumentedRayInstruction[100] = { 0 }; 

int iDebugCount_AumentedRayInstruction[100] = { 0 }; 

 

#pragma warning(disable:4244) 

#pragma warning(disable:4838) 

void SENC_AugmentedRay::DrawInstruction(D2D1Resources* d2, Scaler *scaler, PortrayalCatalogue* pc) 

{ 

auto factory = d2->Factory(); 

auto brush = d2->SolidColorBrush(); 

auto rt = d2->RenderTarget(); 

auto solidStroke = d2->SolidStrokeStyle(); 

 

if (!factory || !brush || !rt || !solidStroke) 

{ 

return; 

} 

 

if (nullptr == fr || nullptr == fr->GetGeometry()) 

{ 

return; 

} 

 

auto geom = fr->GetGeometry(); 

 

if (geom->GetType() == SGeometryType::Point) 

{ 

auto p = (SPoint*)geom; 

 

//scaler->WorldToDevice(p->x, p->y, &SGeometry::viewPoints[0].x, &SGeometry::viewPoints[0].y); 

//long screenX = 0; 

//long screenY = 0; 

//scaler->WorldToDevice(p->x, p->y, &screenX, &screenY); 

float screenX = 0; 

float screenY = 0; 

scaler->WorldToDevice_F(p->x, p->y, &screenX, &screenY); 

const float yStretch = (float)scaler->GetPixelStretchY(screenY); 

 

for (auto i = lineStyles.begin(); i != lineStyles.end(); i++) 

{ 

auto lineStyle = *i; 

 

if (lineStyle->IsLineStyle() == true) 

{ 

SENC_LineStyle* ls = (SENC_LineStyle*)lineStyle; 

//int PEN_COLOR = ls->GetPenColor(); 

 

//int PEN_WIDTH = (int)(ls->pen_width / 0.319); 

const float PEN_WIDTH = (float)(ls->pen_width * ENCCommon::MM_TO_PIXELS);   // S-100 Part 9 9-12.4 Pen width: mm 

 

//D2D1_POINT_2F pBeginningPt = { (FLOAT)SGeometry::viewPoints[0].x, (FLOAT)SGeometry::viewPoints[0].y }; 

//D2D1_POINT_2F pBeginningPt = { (FLOAT)screenX, (FLOAT)screenY }; 

D2D1_POINT_2F pBeginningPt = { screenX, screenY }; 

D2D1_POINT_2F pEndPt; 

 

// Point rotate 

if (scaler->GetRotationDegree()) 

{ 

double radian = (180 - scaler->GetRotationDegree()) * DEG2RAD; 

 

FLOAT tempX = (scaler->soy - pBeginningPt.y) * sin(radian) + (scaler->sox - pBeginningPt.x) * cos(radian); 

FLOAT tempY = (scaler->soy - pBeginningPt.y) * cos(radian) - (scaler->sox - pBeginningPt.x) * sin(radian); 

 

pBeginningPt.x = tempX + scaler->sox; 

pBeginningPt.y = tempY + scaler->soy; 

} 

 

//long ix = 0; 

//long iy = 0;  

float ix = 0; 

float iy = 0; 

double mx = p->x; 

double my = p->y; 

 

if (!lengthInGeographicCRS) //if (false == ENCCommon::FULL_SECTORS) 

{ 

//ix = pBeginningPt.x + (int)((cos((((int)direction - 90) % 360) * M_PI / 180) * length) * factor); 

//iy = pBeginningPt.y + (int)((sin((((int)direction - 90) % 360) * M_PI / 180) * length) * factor); 

const double rayAngle = (((int)direction - 90) % 360) * M_PI / 180; 

ix = pBeginningPt.x + (float)(cos(rayAngle) * length * factor); 

iy = pBeginningPt.y + (float)(sin(rayAngle) * length * factor * yStretch); 

 

// Point rotate 

if (scaler->GetRotationDegree()) 

{ 

double radian = (180 - scaler->GetRotationDegree()) * DEG2RAD; 

 

FLOAT tempX = (pBeginningPt.y - iy) * sin(radian) + (pBeginningPt.x - ix) * cos(radian); 

FLOAT tempY = (pBeginningPt.y - iy) * cos(radian) - (pBeginningPt.x - ix) * sin(radian); 

 

ix = tempX + pBeginningPt.x; 

iy = tempY + pBeginningPt.y; 

} 

} 

else 

{ 

inverseProjection(mx, my); 

auto dest = LatLonUtility::GetDestinationPointRhumbLineMercatorByGeographicLib(my, mx, direction, length); 

projection(dest.lon, dest.lat); 

//scaler->WorldToDevice(dest.lon, dest.lat, &ix, &iy); 

scaler->WorldToDevice_F(dest.lon, dest.lat, &ix, &iy); 

 

// Point rotate 

if (scaler->GetRotationDegree()) 

{ 

double radian = (180 - scaler->GetRotationDegree()) * DEG2RAD; 

 

FLOAT tempX = (scaler->soy - iy) * sin(radian) + (scaler->sox - ix) * cos(radian); 

FLOAT tempY = (scaler->soy - iy) * cos(radian) - (scaler->sox - ix) * sin(radian); 

 

ix = tempX + scaler->sox; 

iy = tempY + scaler->soy; 

} 

} 

 

HRESULT hr = factory->CreatePathGeometry(&pGeometry); 

 

pEndPt.x = (FLOAT)ix; 

pEndPt.y = (FLOAT)iy; 

 

 

if (SUCCEEDED(hr)) 

{ 

ID2D1GeometrySink *pSink = nullptr; 

 

hr = pGeometry->Open(&pSink); 

 

if (SUCCEEDED(hr)) 

{ 

pSink->SetFillMode(D2D1_FILL_MODE_ALTERNATE); 

pSink->BeginFigure( 

pBeginningPt, 

D2D1_FIGURE_BEGIN_FILLED 

); 

 

pSink->AddLine(pEndPt); 

 

pSink->EndFigure(D2D1_FIGURE_END_OPEN); 

 

hr = pSink->Close(); 

 

if (SUCCEEDED(hr)) 

{ 

 

} 

else 

{ 

pGeometry = NULL; 

} 

} 

} 

 

brush->SetColor(ls->pen_color); 

 

if (ls->dashes.size() > 0 || ls->symbols.size() > 0) 

{ 

//float dashes[] = { (ls->dashes.front()->length + 0.01) / (0.32 * PEN_WIDTH), (ls->intervalLength - ls->dashes.front()->length + 0.01) / (0.32 * PEN_WIDTH) }; 

float dashes[] = { (float)((ls->dashes.front()->length + 0.01) * ENCCommon::MM_TO_PIXELS / PEN_WIDTH), (float)((ls->intervalLength - ls->dashes.front()->length + 0.01) * ENCCommon::MM_TO_PIXELS / PEN_WIDTH) }; 

 

ID2D1StrokeStyle1* dash = nullptr; 

factory->CreateStrokeStyle( 

D2D1::StrokeStyleProperties1( 

D2D1_CAP_STYLE_FLAT, 

D2D1_CAP_STYLE_FLAT, 

D2D1_CAP_STYLE_ROUND, 

D2D1_LINE_JOIN_MITER, 

10.0f, 

D2D1_DASH_STYLE_CUSTOM, 

0.0f 

), 

dashes, 

ARRAYSIZE(dashes), 

&dash 

); 

rt->DrawGeometry(pGeometry, brush, PEN_WIDTH, dash); 

SafeRelease(&dash); 

} 

else 

{ 

rt->DrawGeometry(pGeometry, brush, PEN_WIDTH, solidStroke); 

} 

 

SafeRelease(&pGeometry); 

} 

else if (lineStyle->IsLineStyleReference() == true) 

{ 

} 

else if (lineStyle->IsCompositeLineStyle() == true) 

{ 

} 

} 

} 

} 

 

void SENC_AugmentedRay::ChangePallete(PortrayalCatalogue *pc) 

{ 

for (auto i = lineStyles.begin(); i != lineStyles.end(); i++) 

{ 

(*i)->ChangePallete(pc); 

} 

} 

 

void SENC_AugmentedRay::FromS100Instruction(S100_Instruction* s100Instruction, PortrayalCatalogue *pc, PCOutputSchemaManager* output) 

{ 

auto s100AugmentedRay = (S100_AugmentedRay*)s100Instruction; 

 

output->GetSENCFromS100Common(s100Instruction, this); 

 

direction = _wtof(s100AugmentedRay->GetDirectionW().c_str()); 

length = _wtof(s100AugmentedRay->GetLengthW().c_str()); 

 

areaCRSType = SENC_CommonFuc::GetAreaCRSType(s100AugmentedRay->GetCrsTypeW()); 

 

lengthInGeographicCRS = (s100AugmentedRay->GetCrsType() == "GeographicCRS"); 

 

if (s100AugmentedRay->GetCompositeLineStyle()) 

{ 

auto linestyleslist = s100AugmentedRay->GetCompositeLineStyle()->GetLineStyles(); 

for (auto itor = linestyleslist.begin(); 

itor != linestyleslist.end(); 

itor++) 

{ 

SENC_LineStyle* ls = new SENC_LineStyle(); 

ls->GetStyleFromS100(*itor, pc); 

 

//for (auto itorSymbol = ls->symbols.begin(); itorSymbol != ls->symbols.end(); itorSymbol++) 

//{ 

// SENC_LineSymbol* symbol = *itorSymbol; 

// auto svgsymbolManager = pc->GetSVGManager(); 

// auto itor = svgsymbolManager->m_svgMap.find(symbol->reference); 

// if (itor != svgsymbolManager->m_svgMap.end()) 

// { 

// symbol->pSvg = itor->second; 

// } 

// else 

// { 

// itor = svgsymbolManager->m_svgMap.find(L"QUESMRK1"); 

// if (itor != svgsymbolManager->m_svgMap.end()) 

// { 

// symbol->pSvg = itor->second; 

// } 

// } 

//} 

 

lineStyles.push_back(ls); 

} 

} 

 

if (s100AugmentedRay->GetLineStyleReference()) 

{ 

auto lineStylelist = pc->GetLineStyles(); 

auto itorStyle = lineStylelist.find(s100AugmentedRay->GetLineStyleReference()->GetReference()); 

 

S100_LineStyleBase *base = itorStyle->second; 

if (base->GetType() == 1) 

{ 

SENC_LineStyle* ls = new SENC_LineStyle(); 

if (itorStyle != lineStylelist.end()) 

{ 

ls->GetStyleFromS100((S100_LineStyle*)itorStyle->second, pc); 

 

//for (auto itorSymbol = ls->symbols.begin(); itorSymbol != ls->symbols.end(); itorSymbol++) 

//{ 

// SENC_LineSymbol* symbol = *itorSymbol; 

// auto svgsymbolManager = pc->GetSVGManager(); 

// auto itor = svgsymbolManager->m_svgMap.find(symbol->reference); 

// if (itor != svgsymbolManager->m_svgMap.end()) 

// { 

// symbol->pSvg = itor->second; 

// } 

// else 

// { 

// itor = svgsymbolManager->m_svgMap.find(L"QUESMRK1"); 

// if (itor != svgsymbolManager->m_svgMap.end()) 

// { 

// symbol->pSvg = itor->second; 

// } 

// } 

//} 

lineStyles.push_back(ls); 

} 

} 

else if (base->GetType() == 3) 

{ 

S100_CompositeLineStyle* cls = (S100_CompositeLineStyle*)base; 

auto lineStyleList = cls->GetLineStyles(); 

for (auto itor = lineStyleList.begin(); 

itor != lineStyleList.end(); 

itor++) 

{ 

S100_LineStyle* ls = *itor; 

SENC_LineStyle* sencls = new SENC_LineStyle(); 

 

sencls->GetStyleFromS100(ls, pc); 

 

//for (auto itorSymbol = sencls->symbols.begin(); itorSymbol != sencls->symbols.end(); itorSymbol++) 

//{ 

// SENC_LineSymbol* symbol = *itorSymbol; 

// auto svgsymbolManager = pc->GetSVGManager(); 

// auto itor = svgsymbolManager->m_svgMap.find(symbol->reference); 

// if (itor != svgsymbolManager->m_svgMap.end()) 

// { 

// symbol->pSvg = itor->second; 

// } 

// else 

// { 

// itor = svgsymbolManager->m_svgMap.find(L"QUESMRK1"); 

// if (itor != svgsymbolManager->m_svgMap.end()) 

// { 

// symbol->pSvg = itor->second; 

// } 

// } 

//} 

lineStyles.push_back(sencls); 

} 

} 

} 

 

if (s100AugmentedRay->GetLineStyle()) 

{ 

SENC_LineStyle* ls = new SENC_LineStyle(); 

ls->GetStyleFromS100(s100AugmentedRay->GetLineStyle(), pc); 

 

//for (auto itorSymbol = ls->symbols.begin(); itorSymbol != ls->symbols.end(); itorSymbol++) 

//{ 

// SENC_LineSymbol* symbol = *itorSymbol; 

// auto svgsymbolManager = pc->GetSVGManager(); 

// auto itor = svgsymbolManager->m_svgMap.find(symbol->reference); 

// if (itor != svgsymbolManager->m_svgMap.end()) 

// { 

// symbol->pSvg = itor->second; 

// } 

// else 

// { 

// itor = svgsymbolManager->m_svgMap.find(L"QUESMRK1"); 

// if (itor != svgsymbolManager->m_svgMap.end()) 

// { 

// symbol->pSvg = itor->second; 

// } 

// } 

//} 

 

lineStyles.push_back(ls); 

} 

 

 

 

} 

 

 

MBR SENC_AugmentedRay::GetPortrayedMBR(Scaler* scaler, PortrayalCatalogue* pc) 

{ 

MBR mbr; 

 

if (fr == nullptr || fr->GetGeometry() == nullptr) 

{ 

return mbr; 

} 

 

SGeometry* geometry = fr->GetGeometry(); 

mbr = geometry->m_mbr; 

 

if (geometry->GetType() != SGeometryType::Point || 

!std::isfinite(direction) || 

!std::isfinite(length) || 

length <= 0.0) 

{ 

return mbr; 

} 

 

SPoint* point = static_cast<SPoint*>(geometry); //auto point = (SPoint*)geometry; 

 

if (lengthInGeographicCRS) 

{ 

/* 

 * DrawInstruction과 동일: 

 * 내부 라디안 -> degree -> GeographicLib 종점 계산 

 * -> 내부 라디안 

 */ 

double startLonDeg = point->x; 

double startLatDeg = point->y; 

inverseProjection(startLonDeg, startLatDeg); 

 

const LatLonUtility::Pos destination = 

LatLonUtility::GetDestinationPointRhumbLineMercatorByGeographicLib( 

startLatDeg, 

startLonDeg, 

direction, 

length); //direction : 150.00000000000000, length : 25.000000000000000 

 

double endLonRad = destination.lon; 

double endLatRad = destination.lat; 

projection(endLonRad, endLatRad); 

 

if (std::isfinite(endLonRad) && std::isfinite(endLatRad)) 

{ 

mbr.CalcMBR(point->x, point->y); // 실제로 그리는 선의 양 끝점을 포함한다. 

mbr.CalcMBR(endLonRad, endLatRad); 

} 

} 

else if (scaler != nullptr && scaler->GetScreenWidth() > 0 && scaler->GetScreenHeight() > 0) 

{ 

/* 

 * Scaler::WorldToDevice와 동일하게 양축에서 하나의 

 * currentRatio를 사용한다. 

 */ 

const double ratioX = scaler->GetMapWidth() / static_cast<double>(scaler->GetScreenWidth()); 

const double ratioY = scaler->GetMapHeight() / static_cast<double>(scaler->GetScreenHeight()); 

 

const double currentRatio = 

(std::max)(std::abs(ratioX), std::abs(ratioY)); 

 

/* 

 * DrawInstruction은 다음과 같이 계산한다. 

 * 

 * ((int)direction - 90) % 360 

 * length * factor 

 * 

 * 이 정수 변환까지 맞춰 실제 Draw와 동일한 방향을 사용한다. 

 */ 

const int drawDirection = 

(static_cast<int>(direction) - 90) % 360; 

 

const double angleRad = 

drawDirection * M_PI / 180.0; 

 

const int offsetPixelX = static_cast<int>( 

std::cos(angleRad) * length * factor); 

 

const int offsetPixelY = static_cast<int>( 

std::sin(angleRad) * length * factor); 

 

/* 

 * 화면에서는 Y가 아래쪽으로 증가하지만 World 좌표에서는 

 * Y가 위쪽으로 증가하므로 Y 부호를 반대로 적용한다. 

 */ 

const double endX = 

point->x + offsetPixelX * currentRatio; 

 

const double endY = 

point->y - offsetPixelY * currentRatio; 

 

if (std::isfinite(endX) && std::isfinite(endY)) 

{ 

mbr.CalcMBR(point->x, point->y); 

mbr.CalcMBR(endX, endY); 

} 

} 

 

/* 

 * Direct2D는 중심선에 PEN_WIDTH를 적용하므로 

 * 선 두께와 안티앨리어싱 여백을 추가한다. 

 */ 

if (scaler != nullptr && 

scaler->GetScreenWidth() > 0 && 

scaler->GetScreenHeight() > 0) 

{ 

const double ratioX = 

scaler->GetMapWidth() / 

static_cast<double>(scaler->GetScreenWidth()); 

 

const double ratioY = 

scaler->GetMapHeight() / 

static_cast<double>(scaler->GetScreenHeight()); 

 

const double currentRatio = 

(std::max)(std::abs(ratioX), std::abs(ratioY)); 

 

double maxHalfPenWidthPixel = 0.0; 

 

for (SENC_LineStyleBase* styleBase : lineStyles) 

{ 

if (styleBase == nullptr || 

!styleBase->IsLineStyle()) 

{ 

continue; 

} 

 

const SENC_LineStyle* lineStyle = 

static_cast<SENC_LineStyle*>(styleBase); 

 

/* 

 * DrawInstruction: 

 * int PEN_WIDTH = (int)(pen_width / 0.319); 

 */ 

//const int penWidthPixel = static_cast<int>(lineStyle->pen_width / 0.319); 

const double penWidthPixel = lineStyle->pen_width * ENCCommon::MM_TO_PIXELS; 

 

maxHalfPenWidthPixel = (std::max)( 

maxHalfPenWidthPixel, 

penWidthPixel / 2.0); 

} 

 

// Direct2D 안티앨리어싱에 대한 보수적 1px 여백 

const double padding = (maxHalfPenWidthPixel + 1.0) * currentRatio; 

 

mbr.xmin -= padding; 

mbr.xmax += padding; 

mbr.ymin -= padding; 

mbr.ymax += padding; 

} 

 

return mbr; 

} 

 

 

////8월 

//MBR SENC_AugmentedRay::GetPortrayedMBR(Scaler* scaler, PortrayalCatalogue* pc) 

//{ 

// MBR mbr; 

// if (fr && fr->GetGeometry())  

// { 

// mbr = fr->GetGeometry()->m_mbr; 

// } 

// else  

// { 

// return mbr; 

// } 

// 

// double geoOffset = 0.0; 

// 

// if (ENCCommon::FULL_SECTORS) 

// { 

// // FULL_SECTORS 모드일 경우 length는 '미터(Meters)' 단위.  

// // 위도 1도는 대략 111,320 미터이므로 지리적 반경(Degree)으로 환산한다.  

// geoOffset = length / 111320.0; 

// } 

// else 

// { 

// // 픽셀(화면) 기준 작도 모드일 경우 (factor 변수에 맞춤) 

// if (scaler)  

// { 

// const float factor = 3.5; 

// double lengthPx = length * factor; 

// 

// double resX = scaler->GetMapWidth() / (double)scaler->GetScreenWidth(); 

// double resY = scaler->GetMapHeight() / (double)scaler->GetScreenHeight(); 

// 

// geoOffset = lengthPx * (resX > resY ? resX : resY); 

// } 

// } 

// 

// // 빛이 뻗어 나가는 길이(거리 한계선) 반경만큼 사방으로 영역을 넓히기 

// mbr.xmin -= geoOffset; 

// mbr.xmax += geoOffset; 

// mbr.ymin -= geoOffset; 

// mbr.ymax += geoOffset; 

// 

// return mbr; 

//} 
