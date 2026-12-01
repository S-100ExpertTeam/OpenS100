#include "stdafx.h" 

#include "SENC_PointInstruction.h" 

#include "SENC_SpatialReference.h" 

#include "SENC_CommonFuc.h" 

#include "PCOutputSchemaManager.h" 

#include "SCommonFuction.h" 

#include "SCurve.h" 

 

#include "../GISLibrary/R_FeatureRecord.h" 

#include "../GeoMetryLibrary/GeoCommonFuc.h" 

#include "../PortrayalCatalogue/S100_PointInstruction.h" 

#include "../PortrayalCatalogue/PortrayalCatalogue.h" 

#include "../LatLonUtility/LatLonUtility.h" //SENC_PointInstruction::GetPortrayedMBR 

#include "../PortrayalCatalogue/InstructionType.h" 

#include "..\\GeoMetryLibrary\\ENCCommon.h" 

 

#include <ctime>  

#include <mmsystem.h>  

 

 

SENC_PointInstruction::SENC_PointInstruction() 

{ 

type = InstructionType::Point; 

} 

 

SENC_PointInstruction::~SENC_PointInstruction() 

{ 

if (symbol) 

{ 

delete symbol; 

} 

 

if (vectorPoint) 

{ 

delete vectorPoint; 

} 

} 

 

//#pragma warning(disable:4244) 

//void SENC_PointInstruction::GetDrawPointsDynamic(Scaler *scaler, std::list<D2D1_POINT_2F> &points) 

//{ 

// if (nullptr == fr || nullptr == fr->GetGeometry()) { 

// return; 

// } 

// 

// auto geom = fr->GetGeometry(); 

// 

// double rotation = 0; 

// double scaleFactor = 1; 

// int viewPointNum = 0; 

// int partsIndex = 1; 

// int lastPointIndex = -1; 

// unsigned preLoc = -1, curLoc = 0; 

// D2D1_POINT_2F tempPoint; 

// 

// bool bDraw; 

// 

// if (symbol) 

// { 

// rotation = symbol->rotation; 

// scaleFactor = symbol->scaleFactor; 

// } 

// 

// if (vectorPoint) 

// { 

// SPoint geo; 

// geo.x = vectorPoint->x; 

// geo.y = vectorPoint->y; 

// projection(geo.x, geo.y); 

// scaler->WorldToDevice_F(geo.x, geo.y, &tempPoint.x, &tempPoint.y); 

// points.push_back(tempPoint); 

// } 

// else if (HasSpatialReference() == true) 

// { 

// for (auto i = spatialReference.begin(); i != spatialReference.end(); i++) 

// { 

// auto sr = *i; 

//  

// // Point 

// if (sr->RCNM == 110) 

// { 

//  

// } 

// // Multi point 

// else if (sr->RCNM == 115) 

// { 

// } 

// else if (sr->RCNM == 120) 

// { 

// // Curve 

// if (geom->GetType() == SGeometryType::CompositeCurve) 

// { 

// SCompositeCurve* geo = (SCompositeCurve*)geom; 

// 

// std::list<SCurve*> curveList; 

// geo->GetCurveList(curveList); 

// 

// //int curveCnt = geo->GetCurveCount(); 

// //for (int j = 0; j < curveCnt; j++) 

// for (auto j = curveList.begin(); j != curveList.end(); j++) 

// { 

// //auto curve = geo->GetCurve(j); 

// auto curve = (*j); 

// auto rcid = curve->GetIDAsInt(); 

// if (rcid == sr->reference) 

// { 

// int numPoints = curve->getNumPoint(); 

// 

// POINT* screenPoints = new POINT[numPoints]; 

// 

// for (int k = 0; k < numPoints; k++) 

// { 

// scaler->WorldToDevice( 

// curve->GetX(k), curve->GetY(k), 

// &screenPoints[k].x, &screenPoints[k].y); 

// } 

// 

// POINT* symbolPoint = SCommonFuction::GetCenterPointOfCurve(screenPoints, numPoints, &scaler->GetScreenRect()); 

// 

// if (symbolPoint) 

// { 

// D2D1_POINT_2F d2Point; 

// d2Point.x = symbolPoint->x; 

// d2Point.y = symbolPoint->y; 

// delete symbolPoint; 

// points.push_back(d2Point); 

// } 

// 

// delete[] screenPoints; 

// screenPoints = nullptr; 

// } 

// } 

// } 

// else if (geom->GetType() == SGeometryType::Curve) 

// { 

// SCurve* curve = (SCurve*)geom; 

// 

// auto rcid = curve->GetRCID(); 

// if (rcid == sr->reference) 

// { 

// int numPoints = curve->GetNumPoints(); 

// 

// POINT* screenPoints = new POINT[numPoints]; 

// 

// for (int k = 0; k < numPoints; k++) 

// { 

// scaler->WorldToDevice( 

// curve->GetX(k), curve->GetY(k), 

// &screenPoints[k].x, &screenPoints[k].y); 

// } 

// 

// POINT* symbolPoint = SCommonFuction::GetCenterPointOfCurve(screenPoints, numPoints, &scaler->GetScreenRect()); 

// 

// if (symbolPoint) 

// { 

// D2D1_POINT_2F d2Point; 

// d2Point.x = symbolPoint->x; 

// d2Point.y = symbolPoint->y; 

// delete symbolPoint; 

// points.push_back(d2Point); 

// } 

// 

// delete[] screenPoints; 

// screenPoints = nullptr; 

// } 

// } 

// else if (geom->GetType() == SGeometryType::Surface) 

// { 

// SSurface* geo = (SSurface*)geom; 

// 

// std::list<SCurve*> curveList; 

// geo->GetCurveList(curveList); 

// 

// for (auto j = curveList.begin(); j != curveList.end(); j++) 

// { 

// auto curve = (*j); 

// auto rcid = curve->GetRCID(); 

// if (rcid == sr->reference) 

// { 

// int numPoints = curve->GetNumPoints(); 

// POINT* screenPoints = new POINT[numPoints]; 

// 

// for (int k = 0; k < numPoints; k++) 

// { 

// scaler->WorldToDevice( 

// curve->GetX(k), curve->GetY(k), 

// &screenPoints[k].x, &screenPoints[k].y); 

// } 

// 

// POINT* symbolPoint = SCommonFuction::GetCenterPointOfCurve(screenPoints, numPoints, &scaler->GetScreenRect()); 

// 

// if (symbolPoint) 

// { 

// D2D1_POINT_2F d2Point; 

// d2Point.x = symbolPoint->x; 

// d2Point.y = symbolPoint->y; 

// delete symbolPoint; 

// points.push_back(d2Point); 

// } 

// 

// delete[] screenPoints; 

// screenPoints = nullptr; 

// } 

// } 

// } 

// } 

// // Composite curve 

// else if (sr->RCNM == 125) 

// { 

// } 

// // Surface 

// else if (sr->RCNM == 130) 

// { 

// } 

// } 

// } 

// // When the feature is the point type, 

// else if (geom->GetType() == SGeometryType::Point) 

// { 

// SPoint* geo = (SPoint*)geom; 

// scaler->WorldToDevice_F(geo->x, geo->y, &tempPoint.x, &tempPoint.y); 

// points.push_back(tempPoint); 

// } 

// else if (geom->GetType() == SGeometryType::CompositeCurve) 

// { 

// SCompositeCurve* geo = (SCompositeCurve*)geom; 

// std::list<SCurve*> curveList; 

// geo->GetCurveList(curveList); 

// 

// //int curveCnt = geo->GetCurveCount(); 

// //for (int i = 0; i < curveCnt; i++) 

// for (auto i = curveList.begin(); i != curveList.end(); i++) 

// { 

// bDraw = false; 

// //auto c = geo->GetCurve(i); 

// auto c = (*i); 

// if (!c->GetMasking()) 

// { 

// for (auto index = 0; index < c->GetNumPoints(); index++) 

// { 

// if (scaler->GetMap().PtInMBR(c->m_pPoints[index].x, c->m_pPoints[index].y)) 

// { 

// if(viewPointNum == 0 && index > 1) 

// { 

// scaler->WorldToDevice(c->m_pPoints[index - 1].x, c->m_pPoints[index - 1].y, 

// &SGeometry::viewPoints[viewPointNum].x, &SGeometry::viewPoints[viewPointNum].y); 

// viewPointNum++; 

// } 

// scaler->WorldToDevice(c->m_pPoints[index].x, c->m_pPoints[index].y, 

// &SGeometry::viewPoints[viewPointNum].x, &SGeometry::viewPoints[viewPointNum].y); 

// viewPointNum++; 

// }  

// } 

// } 

// else 

// { 

// bDraw = true; 

// } 

//  

// if (viewPointNum || bDraw) 

// { 

// POINT *symbolPoint = SCommonFuction::GetCenterPointOfCurve(SGeometry::viewPoints, viewPointNum, &scaler->GetScreenRect()); 

// if (symbolPoint) 

// { 

// tempPoint.x = (float)symbolPoint[0].x; 

// tempPoint.y = (float)symbolPoint[0].y; 

// points.push_back(tempPoint); 

// 

// delete symbolPoint; 

// } 

// viewPointNum = 0; 

// } 

// } 

// 

// if (viewPointNum) 

// { 

// POINT *symbolPoint = SCommonFuction::GetCenterPointOfCurve(SGeometry::viewPoints, viewPointNum, &scaler->GetScreenRect()); 

// if (symbolPoint) 

// { 

// tempPoint.x = (float)symbolPoint[0].x; 

// tempPoint.y = (float)symbolPoint[0].y; 

// points.push_back(tempPoint); 

// 

// delete symbolPoint; 

// } 

// viewPointNum = 0; 

// } 

// } 

// else if (geom->GetType() == SGeometryType::Surface) 

// { 

// SSurface* geo = (SSurface*)geom; 

// 

// // need coordinates that are not clipped. 

// std::vector<POINT> vp; 

// SCommonFuction::CalculateCenterOfGravityOfSurface(vp, geo, &CRect(scaler->sxMin, scaler->syMin, scaler->sxMax, scaler->syMax), scaler); 

// 

// for (auto itor = vp.begin(); itor != vp.end(); itor++) 

// { 

// tempPoint.x = (float)(*itor).x; 

// tempPoint.y = (float)(*itor).y; 

// points.push_back(tempPoint); 

// } 

// } 

// else if (geom->GetType() == SGeometryType::Curve) 

// { 

// SCurve* c = (SCurve*)geom; 

// 

// for (auto index = 0; index < c->GetNumPoints(); index++) 

// { 

// if (scaler->GetMap().PtInMBR(c->m_pPoints[index].x, c->m_pPoints[index].y)) 

// { 

// if (viewPointNum == 0 && index > 1) 

// { 

// scaler->WorldToDevice(c->m_pPoints[index - 1].x, c->m_pPoints[index - 1].y, 

// &SGeometry::viewPoints[viewPointNum].x, &SGeometry::viewPoints[viewPointNum].y); 

// viewPointNum++; 

// } 

// scaler->WorldToDevice(c->m_pPoints[index].x, c->m_pPoints[index].y, 

// &SGeometry::viewPoints[viewPointNum].x, &SGeometry::viewPoints[viewPointNum].y); 

// viewPointNum++; 

// } 

// } 

// 

// if (viewPointNum) 

// { 

// POINT* symbolPoint = SCommonFuction::GetCenterPointOfCurve(SGeometry::viewPoints, viewPointNum, &scaler->GetScreenRect()); 

// if (symbolPoint) 

// { 

// tempPoint.x = (float)symbolPoint[0].x; 

// tempPoint.y = (float)symbolPoint[0].y; 

// points.push_back(tempPoint); 

// 

// delete symbolPoint; 

// } 

// viewPointNum = 0; 

// } 

// } 

//} 

// 

//#pragma warning(disable:4244) 

//void SENC_PointInstruction::GetDrawPoints(Scaler *scaler, std::list<D2D1_POINT_2F> &points) 

//{ 

// 

// double rotation = 0; 

// double scaleFactor = 1; 

// int viewPointNum = 0; 

// int partsIndex = 1; 

// int lastPointIndex = -1; 

// bool bDraw; 

// 

// if (symbol) 

// { 

// rotation = symbol->rotation; 

// scaleFactor = symbol->scaleFactor; 

// } 

// 

// if (vectorPoint) 

// { 

// SPoint geo; 

// geo.x = vectorPoint->x; 

// geo.y = vectorPoint->y; 

// projection(geo.x, geo.y); 

// D2D1_POINT_2F tempPoint; 

// scaler->WorldToDevice_F(geo.x, geo.y, &tempPoint.x, &tempPoint.y); 

// points.push_back(tempPoint); 

// } 

// else if (true == HasSpatialReference()) 

// { 

// for (auto i = spatialReference.begin(); i != spatialReference.end(); i++) 

// { 

// auto sr = *i; 

// if (sr->RCNM == 120 &&  

// geom->GetType() == SGeometryType::CompositeCurve) 

// { 

// SCompositeCurve* geo = (SCompositeCurve*)geom; 

// std::list<SCurve*> curveList; 

// geo->GetCurveList(curveList); 

// for (auto j = curveList.begin(); j != curveList.end(); j++) 

// { 

// auto curve = *j; 

// auto rcid = curve->GetRCID(); 

// if (rcid == sr->reference) 

// { 

// int numPoints = curve->GetNumPoints(); 

// 

// POINT *screenPoints = new POINT[numPoints]; 

// 

// for (int k = 0; k < numPoints; k++) 

// { 

// scaler->WorldToDevice( 

// curve->GetX(k), curve->GetY(k), 

// &screenPoints[k].x, &screenPoints[k].y); 

// } 

// 

// POINT *symbolPoint = SCommonFuction::GetCenterPointOfCurve(screenPoints, numPoints, &scaler->GetScreenRect()); 

// 

// if (symbolPoint) 

// { 

// D2D1_POINT_2F d2Point; 

// d2Point.x = symbolPoint->x; 

// d2Point.y = symbolPoint->y; 

// delete symbolPoint; 

// points.push_back(d2Point); 

// } 

// 

// delete[] screenPoints; 

// screenPoints = nullptr; 

// } 

// } 

// } 

// else if (sr->RCNM == 120 &&  

// geom->GetType() == SGeometryType::Surface) 

// { 

// SSurface* geo = (SSurface*)geom; 

// std::list<SCurve*> curveList; 

// geo->GetCurveList(curveList); 

// 

// for (auto j = curveList.begin(); j != curveList.end(); j++) 

// { 

// auto curve = (*j); 

// auto rcid = curve->GetRCID(); 

// if (rcid == sr->reference) 

// { 

// int numPoints = curve->GetNumPoints(); 

// POINT *screenPoints = new POINT[numPoints]; 

// 

// for (int k = 0; k < numPoints; k++) 

// { 

// scaler->WorldToDevice( 

// curve->GetX(k), curve->GetY(k), 

// &screenPoints[k].x, &screenPoints[k].y); 

// } 

// 

// POINT *symbolPoint = SCommonFuction::GetCenterPointOfCurve(screenPoints, numPoints, &scaler->GetScreenRect()); 

// 

// if (symbolPoint) 

// { 

// D2D1_POINT_2F d2Point; 

// d2Point.x = symbolPoint->x; 

// d2Point.y = symbolPoint->y; 

// delete symbolPoint; 

// points.push_back(d2Point); 

// } 

// 

// delete[] screenPoints; 

// screenPoints = nullptr; 

// } 

// } 

// } 

// else if (sr->RCNM == 125) 

// { 

// } 

// else if (sr->RCNM == 130) 

// { 

// } 

// } 

// } 

// else if (geom->GetType() == SGeometryType::Point) 

// { 

// D2D1_POINT_2F tempPoint; 

// 

// auto mx = geom->GetX(); 

// auto my = geom->GetY(); 

// 

// scaler->WorldToDevice_F(mx, my, &tempPoint.x, &tempPoint.y); 

// points.push_back(tempPoint); 

// } 

// else if (geom->GetType() == SGeometryType::CompositeCurve) 

// { 

// SCompositeCurve* geo = (SCompositeCurve*)geom; 

// std::list<SCurve*> curveList; 

// geo->GetCurveList(curveList); 

// 

// for (auto i = curveList.begin(); i != curveList.end(); i++) 

// { 

// bDraw = false; 

// auto c = (*i); 

//  

// if (!c->GetMasking()) 

// { 

// for (auto index = 0; index < c->GetNumPoints(); index++) 

// { 

// scaler->WorldToDevice(c->m_pPoints[index].x, c->m_pPoints[index].y, 

// &SGeometry::viewPoints[viewPointNum].x, &SGeometry::viewPoints[viewPointNum].y); 

// 

// viewPointNum++; 

// } 

// } 

// else 

// { 

// bDraw = true; 

// } 

//  

// if (viewPointNum || bDraw) 

// { 

// POINT *symbolPoint = SCommonFuction::GetCenterPointOfCurve(SGeometry::viewPoints, viewPointNum, &scaler->GetScreenRect()); 

// if (symbolPoint) 

// { 

// D2D1_POINT_2F tempPoint; 

// tempPoint.x = (float)symbolPoint[0].x; 

// tempPoint.y = (float)symbolPoint[0].y; 

// points.push_back(tempPoint); 

// 

// delete symbolPoint; 

// } 

// viewPointNum = 0; 

// } 

// } 

// 

// if (viewPointNum) 

// { 

// POINT *symbolPoint = SCommonFuction::GetCenterPointOfCurve(SGeometry::viewPoints, viewPointNum, &scaler->GetScreenRect()); 

// if (symbolPoint) 

// { 

// D2D1_POINT_2F tempPoint; 

// tempPoint.x = (float)symbolPoint[0].x; 

// tempPoint.y = (float)symbolPoint[0].y; 

// points.push_back(tempPoint); 

// 

// delete symbolPoint; 

// } 

// viewPointNum = 0; 

// } 

// } 

// else if (geom->GetType() == SGeometryType::Surface) 

// { 

// SSurface* geo = (SSurface*)geom; 

// 

// if (geo->m_centerPoint) 

// { 

// D2D1_POINT_2F tempPoint; 

// scaler->WorldToDevice_F(geo->m_centerPoint->x, geo->m_centerPoint->y, &tempPoint.x, &tempPoint.y); 

// points.push_back(tempPoint); 

// } 

// } 

//} 

 

void SENC_PointInstruction::GetDrawPoints(Scaler* scaler, std::list<D2D1_POINT_2F>& points) 

{ 

auto geom = fr->GetGeometry();  

 

if (true == HasSpatialReference()) 

{ 

for (auto i = spatialReference.begin(); i != spatialReference.end(); i++) 

{ 

auto sr = *i; 

// if Spatial Reference == Curve Record && Feature Type == Composite Curve 

if (sr->RCNM == 120 && geom->GetType() == SGeometryType::CompositeCurve) 

{ 

SCompositeCurve* geo = (SCompositeCurve*)geom; 

std::list<SCurve*> curveList; 

geo->GetCurveList(curveList); 

for (auto j = curveList.begin(); j != curveList.end(); j++) 

{ 

auto curve = *j; 

auto rcid = curve->GetRCID(); 

if (rcid == sr->reference) 

{ 

double mx = curve->getCenterPoint().GetX(); 

double my = curve->getCenterPoint().GetY(); 

D2D1_POINT_2F sp; 

scaler->WorldToDevice_F(mx, my, &sp.x, &sp.y); 

points.push_back(sp); 

} 

} 

} 

// if Spatial Reference == Curve Record && Feature Type == Surface 

else if (sr->RCNM == 120 && geom->GetType() == SGeometryType::Surface) 

{ 

SSurface* geo = (SSurface*)geom; 

std::list<SCurve*> curveList; 

geo->GetCurveList(curveList); 

 

for (auto j = curveList.begin(); j != curveList.end(); j++) 

{ 

auto curve = (*j); 

auto rcid = curve->GetRCID(); 

if (rcid == sr->reference) 

{ 

double mx = curve->getCenterPoint().GetX(); 

double my = curve->getCenterPoint().GetY(); 

D2D1_POINT_2F sp; 

scaler->WorldToDevice_F(mx, my, &sp.x, &sp.y); 

points.push_back(sp); 

} 

} 

} 

else if (sr->RCNM == 125) 

{ 

} 

else if (sr->RCNM == 130) 

{ 

} 

} 

} 

 

if (vectorPoint) 

{ 

D2D1_POINT_2F tempPoint; 

double mx = vectorPoint->GetX(); 

double my = vectorPoint->GetY(); 

 

projection(mx, my); 

scaler->WorldToDevice_F(mx, my, &tempPoint.x, &tempPoint.y); 

points.push_back(tempPoint); 

} 

else  

{ 

D2D1_POINT_2F tempPoint; 

 

auto mx = geom->GetX(); 

auto my = geom->GetY(); 

 

scaler->WorldToDevice_F(mx, my, &tempPoint.x, &tempPoint.y); 

points.push_back(tempPoint); 

} 

} 

 

void SENC_PointInstruction::FromS100Instruction(S100_Instruction* s100Instruction, PortrayalCatalogue *pc, PCOutputSchemaManager* output) 

{ 

auto s100PointInstruction = (S100_PointInstruction*)s100Instruction; 

output->GetSENCFromS100Common(s100Instruction, this); 

 

if (s100PointInstruction->GetSymbol()) 

{ 

symbol = new SENC_Symbol(); 

 

SENC_Symbol* s = symbol; 

 

s->reference = s100PointInstruction->GetSymbol()->GetReferenceW(); 

 

if (s100PointInstruction->GetSymbol()->GetRotation()) 

{ 

s->rotation = s100PointInstruction->GetSymbol()->GetRotation(); 

} 

s->rotationCRS = SENC_CommonFuc::GetRotationCRS(s100PointInstruction->GetSymbol()->GetRotationCRS()); 

 

s->scaleFactor = s100PointInstruction->GetSymbol()->GetScaleFactor(); 

 

//if (s100PointInstruction->GetSymbol()->GetLinePlacement()) 

//{ 

// s->linePlacement = new SENC_LinePlacement(); 

// s->linePlacement->offset = (float)(_wtof(s100PointInstruction->GetSymbol()->GetLinePlacement()->GetOffset().c_str())); 

// s->linePlacement->placementMode = SENC_CommonFuc::GetLinePlacement(s100PointInstruction->GetSymbol()->GetLinePlacement()->GetPlacementMode()); 

//} 

//if (s100PointInstruction->GetSymbol()->GetAreaPlacement()) 

//{ 

// s->areaPlacement = new SENC_AreaPlacement(); 

// s->areaPlacement->placementMode = SENC_CommonFuc::GetAreaPlacement(s100PointInstruction->GetSymbol()->GetAreaPlacement()->GetPlacementMode()); 

//} 

 

if (s100PointInstruction->GetVectorPoint()) 

{ 

if (!vectorPoint) 

{ 

vectorPoint = new SENC_VectorPoint(); 

} 

vectorPoint->x = s100PointInstruction->GetVectorPoint()->GetX(); 

vectorPoint->y = s100PointInstruction->GetVectorPoint()->GetY(); 

} 

} 

 

} 

 

MBR SENC_PointInstruction::GetPortrayedMBR(Scaler* scaler, PortrayalCatalogue* pc) 

{ 

    MBR result; 

 

    if (fr == nullptr || 

        fr->GetGeometry() == nullptr || 

        symbol == nullptr || 

        scaler == nullptr || 

        pc == nullptr || 

        pc->GetS100PCManager() == nullptr || 

        scaler->GetScreenWidth() <= 0 || 

        scaler->GetScreenHeight() <= 0) 

    { 

        return result; 

    } 

 

    S100PCManager* pcManager = pc->GetS100PCManager(); 

    std::string symbolName = pugi::as_utf8(symbol->reference.c_str()); 

    SVGReader* svg = pcManager->s100SymbolManager.GetSVG(symbolName); 

 

    if (svg == nullptr) 

    { 

        svg = pcManager->s100SymbolManager.GetSVG("QUESMRK1"); // S100PCManager::Draw()와 같은 fallback 처리 

    } 

 

    if (svg == nullptr) 

    { 

        return result; 

    } 

 

    /* 

     * AddSymbolDrawing()의 실제 호출: pcManager->Draw(..., rotation, 5); 

     * instructionScale 변수에는 symbol->scaleFactor가 들어가지만 현재 실제 Draw 호출에서는 사용되지 않는다. 

     */ 

    //constexpr float drawScale = 5.0f; 

    // LayerManager::AddSymbolDrawing 과 같은 배율: mm -> px x ScaleFactor (S-100 Part 9a, 기본 1) 

    const float drawScale = (float)ENCCommon::MM_TO_PIXELS * (symbol->scaleFactor > 0.0f ? symbol->scaleFactor : 1.0f); 

    const float rotation = static_cast<float>(symbol->rotation); 

 

    /* 

     * S100PCManager::Draw()와 같은 local 변환: 

     * Scale * Rotation * Translation 

     * 여기서는 Translation을 anchor에 직접 더하므로 Scale * Rotation까지만 구성한다. 

     */ 

    const D2D1::Matrix3x2F localTransform = 

        D2D1::Matrix3x2F::Scale(D2D1::SizeF(drawScale, drawScale)) * D2D1::Matrix3x2F::Rotation(rotation); 

 

    const double ratioX = std::abs(scaler->GetMapWidth() / static_cast<double>(scaler->GetScreenWidth())); 

    const double ratioY = std::abs(scaler->GetMapHeight() / static_cast<double>(scaler->GetScreenHeight())); 

 

    /* 

     * Scaler::WorldToDevice_F()는 X/Y 비율 중 큰 값 하나를 양축에 공통으로 사용한다. 

     */ 

    const double mapUnitPerPixel = (std::max)(ratioX, ratioY); 

 

    if (!std::isfinite(mapUnitPerPixel) || mapUnitPerPixel <= 0.0) 

    { 

        return result; 

    } 

 

    /* 

     * 실제 Draw 위치를 가져온다 

     * 이를 통해 다음 경우가 모두 반영된다. 

     * - 기본 feature geometry 

     * - vectorPoint 

     * - spatialReference가 참조하는 curve 중심 

     */ 

    std::list<D2D1_POINT_2F> drawPoints; 

    GetDrawPoints(scaler, drawPoints); 

 

    // 추가 3 

    const MBR& geomMBR = fr->GetGeometry()->m_mbr; 

    const double toleranceRad = 1.0 * DEG2RAD; 

    for (auto it = drawPoints.begin(); it != drawPoints.end(); ) 

    { 

        double wx = 0.0; 

        double wy = 0.0; 

        scaler->DeviceToWorld((long)it->x, (long)it->y, &wx, &wy); 

 

        const bool valid = 

            std::isfinite(wx) && std::isfinite(wy) && 

            wx >= geomMBR.xmin - toleranceRad && wx <= geomMBR.xmax + toleranceRad && 

            wy >= geomMBR.ymin - toleranceRad && wy <= geomMBR.ymax + toleranceRad; 

 

        it = valid ? std::next(it) : drawPoints.erase(it); 

    } 

    // 추가 3 완료 

 

    if (drawPoints.empty()) 

    { 

        return result; 

    } 

 

    /* 

     * SVG의 svgBox layout. 

     * bounding_x/y는 Draw anchor를 기준으로 한 SVG local 좌표이고, 

     * width/height는 그 local 사각형의 크기다. 

     */ 

    const float left = svg->bounding_x; 

    const float top = svg->bounding_y; 

    const float right = svg->bounding_x + svg->bounding_width; 

    const float bottom = svg->bounding_y + svg->bounding_height; 

 

    const D2D1_POINT_2F localCorners[] = 

    { 

        D2D1::Point2F(left,  top), 

        D2D1::Point2F(right, top), 

        D2D1::Point2F(right, bottom), 

        D2D1::Point2F(left,  bottom) 

    }; 

 

    for (D2D1_POINT_2F anchor : drawPoints) 

    { 

        /* 

         AddSymbolDrawing()에서 심볼을 그리기 전에 수행하는 지도 회전을 동일하게 적용한다. 

         */ 

        if (scaler->GetRotationDegree() != 0) 

        { 

            const double radian = (180.0 - scaler->GetRotationDegree()) * DEG2RAD; 

 

            const float rotatedX = static_cast<float>((scaler->soy - anchor.y) * std::sin(radian) + (scaler->sox - anchor.x) * std::cos(radian)); 

            const float rotatedY = static_cast<float>((scaler->soy - anchor.y) * std::cos(radian) - (scaler->sox - anchor.x) * std::sin(radian)); 

 

            anchor.x = rotatedX + static_cast<float>(scaler->sox); 

            anchor.y = rotatedY + static_cast<float>(scaler->soy); 

        } 

 

        for (const D2D1_POINT_2F& localCorner : localCorners) 

        { 

            //SVG local 좌표에 실제 Draw와 같은 scale 및 symbol rotation을 적용한다. 

            const D2D1_POINT_2F transformedCorner = localTransform.TransformPoint(localCorner); 

            const double screenX = anchor.x + transformedCorner.x; 

            const double screenY = anchor.y + transformedCorner.y; 

 

            /* 

             * Scaler::DeviceToWorld()와 동일한 관계: 

             * 

             * worldX = mapCenterX 

             *        + (screenX - screenCenterX) * ratio 

             * 

             * worldY = mapCenterY 

             *        - (screenY - screenCenterY) * ratio 

             */ 

             //const double worldX = scaler->mox + (screenX - scaler->sox) * mapUnitPerPixel; 

             //const double worldY = scaler->moy - (screenY - scaler->soy) * mapUnitPerPixel; 

             //if (std::isfinite(worldX) && std::isfinite(worldY)) 

             //{ 

             //    result.CalcMBR(worldX, worldY); 

             //} 

 

             //수정 

             // WorldToDevice_F와 동일한 비율을 쓰도록 Scaler에 위임한다. 

            double worldX = 0.0; 

            double worldY = 0.0; 

            scaler->DeviceToWorld(static_cast<long>(std::floor(screenX)), static_cast<long>(std::floor(screenY)), 

                &worldX, &worldY); 

            if (std::isfinite(worldX) && std::isfinite(worldY)) 

            { 

                result.CalcMBR(worldX, worldY); 

            } 

        } 

    } 

 

    if (!result.IsEmpty()) 

    { 

        //svgBox가 stroke 외곽을 완전히 포함하지 않는 잘못된 PC 리소스와 rasterization 오차에 대한 보수적인 1px 여유. 

        const double safetyPadding = mapUnitPerPixel; 

        result.xmin -= safetyPadding; 

        result.xmax += safetyPadding; 

        result.ymin -= safetyPadding; 

        result.ymax += safetyPadding; 

    } 

 

    return result; 

} 

 

 

//MBR SENC_PointInstruction::GetPortrayedMBR(Scaler* scaler, PortrayalCatalogue* pc) 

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

// if (symbol && pc && scaler)  

// { 

// std::string ref = pugi::as_utf8(symbol->reference.c_str()); 

// auto svg = pc->GetS100PCManager()->s100SymbolManager.GetSVG(ref); 

// 

// if (svg)  

// { 

// double widthPx = svg->bounding_width * (DPI_X / INCH_TO_MM); //(96.0 / 25.4); 

// double heightPx = svg->bounding_height * (DPI_X / INCH_TO_MM); 

// 

// if (symbol->scaleFactor > 0)  

// { 

// widthPx *= symbol->scaleFactor; 

// heightPx *= symbol->scaleFactor; 

// } 

// 

// // 회전(Rotation)이나 Anchor 편향에 상관없이 절대 잘리지 않도록 안전 반경(대각선 길이 전체)으로 MBR을 확장 

// double safeRadiusPx = sqrt((widthPx * widthPx) + (heightPx * heightPx)); 

// 

// double resX = scaler->GetMapWidth() / (double)scaler->GetScreenWidth(); 

// double resY = scaler->GetMapHeight() / (double)scaler->GetScreenHeight(); 

// 

// // geoOffset을 안전 반경 상수로 적용 

// double geoOffsetX = safeRadiusPx * resX; 

// double geoOffsetY = safeRadiusPx * resY; 

// 

// mbr.xmin -= geoOffsetX; 

// mbr.xmax += geoOffsetX; 

// mbr.ymin -= geoOffsetY; 

// mbr.ymax += geoOffsetY; 

// } 

// } 

// return mbr; 

// 

//} 

 

//MBR SENC_PointInstruction::GetPortrayedMBR(Scaler* scaler, PortrayalCatalogue* pc) 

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

// if (symbol && pc && scaler) 

// { 

// std::string ref = pugi::as_utf8(symbol->reference.c_str()); 

// auto svg = pc->GetS100PCManager()->s100SymbolManager.GetSVG(ref); 

// 

// if (svg) 

// { 

// double widthPx = svg->bounding_width * (96.0 / 25.4); 

// double heightPx = svg->bounding_height * (96.0 / 25.4); 

// 

// if (symbol->scaleFactor > 0) { 

// widthPx *= symbol->scaleFactor; 

// heightPx *= symbol->scaleFactor; 

// } 

// 

// // 회전(Rotation)이나 Anchor 편향에 상관없이 절대 잘리지 않도록 안전 반경(대각선 길이 전체)으로 MBR을 확장 

// double safeRadiusPx = sqrt((widthPx * widthPx) + (heightPx * heightPx)); 

// 

// double resX = scaler->GetMapWidth() / (double)scaler->GetScreenWidth(); 

// double resY = scaler->GetMapHeight() / (double)scaler->GetScreenHeight(); 

// 

// // geoOffset을 안전 반경 상수로 적용 

// double geoOffsetX = safeRadiusPx * resX; 

// double geoOffsetY = safeRadiusPx * resY; 

// 

// mbr.xmin -= geoOffsetX; 

// mbr.xmax += geoOffsetX; 

// mbr.ymin -= geoOffsetY; 

// mbr.ymax += geoOffsetY; 

// } 

// } 

// return mbr; 

// 

//} 
