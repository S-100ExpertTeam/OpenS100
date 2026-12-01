#include "stdafx.h" 

#include "GISLibrary.h" 

#include "D2D1Resources.h" 

#include "SENC_AugmentedPath.h" 

#include "SENC_LineStyleReference.h" 

#include "SENC_CompositeLineStyle.h" 

#include "SENC_LineStyle.h" 

#include "PCOutputSchemaManager.h" 

#include "R_FeatureRecord.h" 

#include "SENC_CommonFuc.h" 

#include "SCommonFuction.h" 

 

#include "../PortrayalCatalogue/S100_AugmentedPath.h" 

#include "../PortrayalCatalogue/PortrayalCatalogue.h" 

 

SENC_AugmentedPath::SENC_AugmentedPath() 

{ 

path = NULL; 

type = 8; 

} 

 

SENC_AugmentedPath::~SENC_AugmentedPath() 

{ 

if (path) 

delete path; 

 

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

 

} 

 

#pragma warning(disable:4244) 

void SENC_AugmentedPath::DrawInstruction(D2D1Resources* d2, Scaler *scaler, PortrayalCatalogue* pc) 

{ 

auto factory = d2->Factory(); 

auto rt = d2->RenderTarget(); 

auto brush = d2->SolidColorBrush(); 

auto stroke = d2->SolidStrokeStyle(); 

if (!factory || !rt || !brush || !stroke) 

{ 

return; 

} 

 

if (!fr) { 

return; 

} 

 

auto geom = fr->GetGeometry(); 

 

if (!fr->GetGeometry()) { 

return; 

} 

 

if (!path) { 

return; 

} 

 

if (geom->GetType() == SGeometryType::Point) 

{ 

SPoint* p = (SPoint*)geom; 

 

//scaler->WorldToDevice(p->x, p->y, &SGeometry::viewPoints[0].x, &SGeometry::viewPoints[0].y); 

float screenX = 0; 

float screenY = 0; 

scaler->WorldToDevice_F(p->x, p->y, &screenX, &screenY); // float : the integer floor differs between the tiles 

const float yStretch = (float)scaler->GetPixelStretchY(screenY); 

 

for (auto itor = lineStyles.begin(); itor != lineStyles.end(); itor++) 

{ 

SENC_LineStyleBase *lineStyle = *itor; 

if (lineStyle->type == 1) 

{ 

SENC_LineStyle* ls = (SENC_LineStyle*)lineStyle; 

 

if (ls->geometryVector.size() == 0) 

{ 

for (auto itor = path->arcByRadiuses.begin(); itor != path->arcByRadiuses.end(); itor++) 

{ 

SENC_ArcByRadius* _arcByRadius = *itor; 

ID2D1PathGeometry *pGeometry = nullptr; 

 

HRESULT hr = factory->CreatePathGeometry(&pGeometry); 

ID2D1PathGeometry *pathGeo = (ID2D1PathGeometry*)pGeometry; 

ID2D1GeometrySink* pSink = nullptr; 

hr = pathGeo->Open(&pSink); 

 

//FLOAT displayRadius = _arcByRadius->radius * 3.5; 

FLOAT displayRadius = (FLOAT)(_arcByRadius->radius * ENCCommon::MM_TO_PIXELS);   // S-100 Part 9a ArcByRadius radius: mm (portrayalCRS) 

 

D2D1_POINT_2F startPoint = { 0.0F, displayRadius }; 

D2D1_POINT_2F endPoint = { 0.0F, displayRadius }; 

 

float startAngle = _arcByRadius->sector->startAngle + 180; 

float endAngle = startAngle + _arcByRadius->sector->angularDistance; 

 

D2D1::Matrix3x2F matrix1 = D2D1::Matrix3x2F::Identity(); 

matrix1 = matrix1.Rotation(startAngle); 

startPoint = matrix1.TransformPoint(startPoint); 

 

D2D1::Matrix3x2F matrix2 = D2D1::Matrix3x2F::Identity(); 

matrix2 = matrix2.Rotation(endAngle); 

endPoint = matrix2.TransformPoint(endPoint); 

 

pSink->BeginFigure( 

startPoint, 

D2D1_FIGURE_BEGIN_HOLLOW); 

 

pSink->AddArc( 

D2D1::ArcSegment( 

endPoint, 

D2D1::SizeF(displayRadius, displayRadius), 

0, 

D2D1_SWEEP_DIRECTION_CLOCKWISE, 

(endAngle - startAngle) > 180 ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL 

) 

); 

 

pSink->EndFigure(D2D1_FIGURE_END_OPEN); 

 

hr = pSink->Close(); 

 

SafeRelease(&pSink); 

 

ls->geometryVector.push_back(pGeometry); 

} 

} 

 

//D2D1::Matrix3x2F trans = D2D1::Matrix3x2F::Translation(SGeometry::viewPoints[0].x, SGeometry::viewPoints[0].y); 

//D2D1::Matrix3x2F trans = D2D1::Matrix3x2F::Translation((FLOAT)screenX, (FLOAT)screenY); 

D2D1::Matrix3x2F trans = D2D1::Matrix3x2F::Scale(1.0f, yStretch) * D2D1::Matrix3x2F::Translation(screenX, screenY); 

 

rt->SetTransform(trans); 

 

for (auto iter = ls->geometryVector.begin(); iter != ls->geometryVector.end(); iter++) 

{ 

auto pGeometry = *iter; 

 

//brush->SetColor(D2D1::ColorF((FLOAT)(GetRValue(ls->pen_color) / 255.0), (FLOAT)(GetGValue(ls->pen_color) / 255.0), (FLOAT)(GetBValue(ls->pen_color) / 255.0))); 

brush->SetColor(ls->pen_color); 

 

// Direct2D dash 길이는 선 굵기의 배수다: mm -> px -> / 선 굵기(px) 

const float penWidthPx = (float)(ls->pen_width * ENCCommon::MM_TO_PIXELS); 

float dashes[] = { 

(float)((ls->dashes.front()->length + 0.01) * ENCCommon::MM_TO_PIXELS / penWidthPx), 

(float)((ls->intervalLength - ls->dashes.front()->length + 0.01) * ENCCommon::MM_TO_PIXELS / penWidthPx) 

}; 

 

if (ls->dashes.size() > 0) 

{ 

float dashes[] = { 

(float)(ls->dashes.front()->length + 0.01) / (float)0.32, 

(float)(ls->intervalLength - ls->dashes.front()->length + 0.01) / (float)0.32 

}; 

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

 

//rt->DrawGeometry(pGeometry, brush, ls->pen_width / 0.32, dash); 

rt->DrawGeometry(pGeometry, brush, penWidthPx, dash); 

 

SafeRelease(&dash); 

} 

else 

{ 

//rt->DrawGeometry(pGeometry, brush, ls->pen_width / 0.32, stroke); 

rt->DrawGeometry(pGeometry, brush, (FLOAT)(ls->pen_width * ENCCommon::MM_TO_PIXELS), stroke); 

} 

} 

} 

else if (lineStyle->type == 2) 

{ 

} 

else if (lineStyle->type == 3) 

{ 

} 

} 

} 

} 

 

void SENC_AugmentedPath::ChangePallete(PortrayalCatalogue *pc) 

{ 

for (auto i = lineStyles.begin(); i != lineStyles.end(); i++) 

{ 

(*i)->ChangePallete(pc); 

} 

} 

 

void SENC_AugmentedPath::FromS100Instruction(S100_Instruction* s100Instruction, PortrayalCatalogue *pc, PCOutputSchemaManager* output) 

{ 

auto s100AugmentedPath = (S100_AugmentedPath*)s100Instruction; 

output->GetSENCFromS100Common(s100Instruction, this); 

 

areaCRSType = SENC_CommonFuc::GetAreaCRSType(s100AugmentedPath->GetCrsTypeW()); 

 

if (s100AugmentedPath->GetPath()) 

{ 

path = new SENC_Path(); 

auto poly = s100AugmentedPath->GetPath()->GetPolylines(); 

for (auto itor = poly.begin(); itor != poly.end(); itor++) 

{ 

 

} 

 

auto arc3 = s100AugmentedPath->GetPath()->GetArc3Pointses(); 

for (auto itor = arc3.begin(); itor != arc3.end(); itor++) 

{ 

 

} 

 

auto arcBy = s100AugmentedPath->GetPath()->GetArcByRadiuses(); 

for (auto itor = arcBy.begin(); itor != arcBy.end(); itor++) 

{ 

S100_ArcByRadius* p = &(*itor); 

SENC_ArcByRadius* sp = new SENC_ArcByRadius(); 

sp->center.x = p->GetCenter()->GetX(); 

sp->center.y = p->GetCenter()->GetY(); 

sp->radius = _wtof(p->GetRadiusW().c_str()); 

if (p->GetSector()) 

{ 

sp->sector = new SENC_Sector(); 

sp->sector->angularDistance = _wtof(p->GetSector()->GetAnglearDistanceW().c_str()); 

sp->sector->startAngle = _wtof(p->GetSector()->GetStartAngleW().c_str()); 

} 

path->arcByRadiuses.push_back(sp); 

} 

auto annul = s100AugmentedPath->GetPath()->GetAnnuluses(); 

for (auto itor = annul.begin(); itor != annul.end(); itor++) 

{ 

 

} 

} 

 

if (s100AugmentedPath->GetCompositeLineStyle()) 

{ 

auto lineStyleslist = s100AugmentedPath->GetCompositeLineStyle()->GetLineStyles(); 

for (auto itor = lineStyleslist.begin(); 

itor != lineStyleslist.end(); 

itor++) 

{ 

SENC_LineStyle* ls = new SENC_LineStyle(); 

ls->GetStyleFromS100(*itor, pc); 

lineStyles.push_back(ls); 

} 

} 

 

if (s100AugmentedPath->GetLineStyleReference()) 

{ 

auto lineStylelist = pc->GetLineStyles(); 

auto itorStyle = lineStylelist.find(s100AugmentedPath->GetLineStyleReference()->GetReference()); 

 

S100_LineStyleBase *base = itorStyle->second; 

if (base->GetType() == 1) 

{ 

SENC_LineStyle* ls = new SENC_LineStyle(); 

if (itorStyle != lineStylelist.end()) 

{ 

ls->GetStyleFromS100((S100_LineStyle*)itorStyle->second, pc); 

lineStyles.push_back(ls); 

} 

} 

else if (base->GetType() == 3) { 

 

S100_CompositeLineStyle* cls = (S100_CompositeLineStyle*)base; 

 

auto lineStylesList = cls->GetLineStyles(); 

 

 

for (auto itor = lineStylesList.begin(); 

itor != lineStylesList.end(); 

itor++) 

{ 

S100_LineStyle* ls = *itor; 

SENC_LineStyle* sencls = new SENC_LineStyle(); 

 

sencls->GetStyleFromS100(ls, pc); 

lineStyles.push_back(sencls); 

} 

} 

} 

 

if (s100AugmentedPath->GetLineStyle()) 

{ 

SENC_LineStyle* ls = new SENC_LineStyle(); 

ls->GetStyleFromS100(s100AugmentedPath->GetLineStyle(), pc); 

lineStyles.push_back(ls); 

} 

} 

 

MBR SENC_AugmentedPath::GetPortrayedMBR(Scaler* scaler, PortrayalCatalogue* pc) 

{ 

UNREFERENCED_PARAMETER(pc);  

 

MBR result; 

 

if (fr == nullptr || fr->GetGeometry() == nullptr || path == nullptr || scaler == nullptr || 

scaler->GetScreenWidth() <= 0 || scaler->GetScreenHeight() <= 0) 

{ 

return result; 

} 

 

SGeometry* geometry = fr->GetGeometry(); 

 

if (geometry->GetType() != SGeometryType::Point) 

{ 

return result; 

} 

 

SPoint* point = static_cast<SPoint*>(geometry); 

 

//Scaler::WorldToDevice와 DeviceToWorld는 X/Y 중 더 큰 map-unit-per-pixel 값을 양축에 공통으로 사용한다. 

const double ratioX = scaler->GetMapWidth() / static_cast<double>(scaler->GetScreenWidth()); 

const double ratioY = scaler->GetMapHeight() / static_cast<double>(scaler->GetScreenHeight()); 

 

const double mapUnitPerPixel = (std::max)(ratioX, ratioY); 

 

if (!std::isfinite(mapUnitPerPixel) || mapUnitPerPixel <= 0.0) 

{ 

return result; 

} 

 

//=============================================================== 

// 1. DrawInstruction에서 실제 그려지는 LineStyle 중 가장 굵은 선을 찾는다. 

//=============================================================== 

bool hasDrawableLineStyle = false; 

double maxHalfPenWidthPx = 0.0; 

for (SENC_LineStyleBase* styleBase : lineStyles) 

{ 

if (styleBase == nullptr || styleBase->type != 1) 

{ 

continue; 

} 

 

hasDrawableLineStyle = true; 

 

const SENC_LineStyle* lineStyle = static_cast<SENC_LineStyle*>(styleBase); 

//const double penWidthPx = lineStyle->pen_width / 0.32; //실제 선 굵기는 ls->pen_width / 0.32 픽셀 

const double penWidthPx = lineStyle->pen_width * ENCCommon::MM_TO_PIXELS; 

 

maxHalfPenWidthPx = (std::max)(maxHalfPenWidthPx, penWidthPx / 2.0); 

} 

if (!hasDrawableLineStyle) 

{ 

return result; // DrawInstruction도 아무 원호를 그리지 않는다. 

} 

 

//어떤 각도든 [0,360) 범위로 정규화 

auto normalizeAngle = [](double angleDeg) -> double 

{ 

double normalized = std::fmod(angleDeg, 360.0); 

 

if (normalized < 0.0) 

{ 

normalized += 360.0; 

} 

 

return normalized; 

}; 

 

//특정 각도 `candidateDeg`가 다음 원호 안에 포함되는지 판단한다.  

auto isAngleInsideClockwiseArc = 

[&normalizeAngle](double candidateDeg, double startDeg, double sweepDeg) -> bool 

{ 

if (sweepDeg >= 360.0) 

{ 

return true; 

} 

 

const double delta = normalizeAngle(candidateDeg - startDeg); 

constexpr double epsilon = 1e-9; 

return delta <= sweepDeg + epsilon; 

}; 

 

bool hasRenderedArc = false; 

 

//================================================================== 

// 2. 실제 DrawInstruction과 동일하게 각 ArcByRadius를 독립적으로 계산한다.  

//================================================================== 

for (SENC_ArcByRadius* arc : path->arcByRadiuses) 

{ 

if (arc == nullptr || arc->sector == nullptr || 

!std::isfinite(arc->radius) || 

!std::isfinite(arc->sector->startAngle) || 

!std::isfinite(arc->sector->angularDistance) || 

arc->radius <= 0.0 || arc->sector->angularDistance <= 0.0) 

{ 

continue; 

} 

 

//const double displayRadiusPx = arc->radius * 3.5; 

const double displayRadiusPx = arc->radius * ENCCommon::MM_TO_PIXELS; 

 

/* 

 DrawInstruction : 

 startAngle = sector.startAngle + 180 

 endAngle   = startAngle + angularDistance 

 */ 

const double startAngleDeg = arc->sector->startAngle + 180.0; 

const double sweepAngleDeg = (std::min)(arc->sector->angularDistance, 360.0); 

const double endAngleDeg = startAngleDeg + sweepAngleDeg; 

 

/* 

 * D2D Rotation으로 (0, radius)를 회전했을 때: 

 * 

 * x = -radius * sin(angle) 

 * y =  radius * cos(angle) 

 * 

 * 여기서 x/y는 화면의 로컬 픽셀 좌표이다. 

 */ 

auto includeArcPoint = [&](double angleDeg) 

{ 

const double angleRad = angleDeg * M_PI / 180.0; 

 

const double localPixelX = -displayRadiusPx * std::sin(angleRad); 

const double localPixelY = displayRadiusPx * std::cos(angleRad); 

 

/* 

* 화면 Y는 아래쪽으로 증가하고, 

* World Y는 위쪽으로 증가하므로 부호를 반대로 한다. 

*/ 

const double worldX = point->x + localPixelX * mapUnitPerPixel; 

const double worldY = point->y - localPixelY * mapUnitPerPixel; 

 

result.CalcMBR(worldX, worldY); 

}; 

 

// 원호 양 끝점 

includeArcPoint(startAngleDeg); 

includeArcPoint(endAngleDeg); 

 

/* 

 * 원호 내부에 포함될 수 있는 X/Y 극점도 검사한다. 

 * 끝점만 검사하면 0, 90, 180, 270도를 통과하는 

 * 원호의 MBR을 과소 계산할 수 있다. 

 */ 

constexpr double cardinalAngles[] = 

{ 

0.0, 90.0, 180.0, 270.0 

}; 

 

for (double candidateAngle : cardinalAngles) 

{ 

if (isAngleInsideClockwiseArc(candidateAngle, startAngleDeg, sweepAngleDeg)) 

{ 

includeArcPoint(candidateAngle); 

} 

} 

 

hasRenderedArc = true; 

} 

 

if (!hasRenderedArc) 

{ 

return result; 

} 

 

/* 

 * DrawGeometry의 stroke 중심선 바깥으로 나가는 절반 선 굵기와 

 * Direct2D 안티앨리어싱을 위한 1px 보수 여백을 추가한다. 

 */ 

const double paddingMapUnit = (maxHalfPenWidthPx + 1.0) * mapUnitPerPixel; 

 

result.xmin -= paddingMapUnit; 

result.xmax += paddingMapUnit; 

result.ymin -= paddingMapUnit; 

result.ymax += paddingMapUnit; 

 

return result; 

} 
