#include "stdafx.h" 

#include "SENC_TextInstruction.h" 

#include "SENC_CommonFuc.h" 

#include "PCOutputSchemaManager.h" 

#include "SPoint.h" 

#include "SCompositeCurve.h" 

#include "SCommonFuction.h" 

#include "SENC_SpatialReference.h" 

 

#include "../GISLibrary/R_FeatureRecord.h" 

 

#include "../GeoMetryLibrary/GeoCommonFuc.h" 

 

#include "../PortrayalCatalogue/PortrayalCatalogue.h" 

#include "../PortrayalCatalogue/S100_TextInstruction.h" 

 

#include <ctime>  

#include <mmsystem.h>  

 

#include "../LatLonUtility/LatLonUtility.h" //SENC_PointInstruction::GetPortrayedMBR 

#include "../PortrayalCatalogue/InstructionType.h" 

 

SENC_TextInstruction::SENC_TextInstruction() 

{ 

type = InstructionType::Text; 

textPoint = NULL; 

} 

 

SENC_TextInstruction::~SENC_TextInstruction() 

{ 

if (textPoint) delete textPoint; 

if (textMatrix) delete textMatrix; 

} 

 

void rotate_v(double &nx, double &ny, double tx, double ty, double cx, double cy, double rad) 

{ 

double cosRad = cos(rad); 

double sinRad = sin(rad); 

 

tx -= cx; 

ty -= cy; 

 

nx = tx * cosRad - ty * sinRad; 

ny = ty * cosRad + tx * sinRad; 

 

nx += cx, ny += cy; 

} 

 

//#pragma warning(disable:4244) 

//void SENC_TextInstruction::GetDrawPointsDynamic(Scaler *scaler, std::list<D2D1_POINT_2F> &points) 

//{ 

// if (!fr || !fr->GetGeometry()) { 

// return; 

// } 

// 

// auto geom = fr->GetGeometry(); 

//  

// int viewPointNum = 0; 

// D2D1_POINT_2F tempPoint; 

// 

// bool bDraw; 

// 

// DWORD dwWorkStart = timeGetTime(); 

// 

// if (geom->GetType() == SGeometryType::Point) 

// { 

// SPoint* geo = (SPoint*)geom; 

// scaler->WorldToDevice_F(geo->x, geo->y, &tempPoint.x, &tempPoint.y); 

// points.push_back(tempPoint); 

// } 

// else if (geom->GetType() == SGeometryType::Curve) 

// { 

// auto geo = (SCurve*)geom; 

// auto cnt = geo->getNumPoint(); 

// POINT* sPoints = new POINT[cnt]; 

// for (int i = 0; i < cnt; i++) 

// { 

// scaler->WorldToDevice(geo->GetX(i), geo->GetY(i), &sPoints[i].x, &sPoints[i].y); 

// } 

// POINT* symbolPoint = SCommonFuction::GetCenterPointOfCurve(sPoints, cnt, &scaler->GetScreenRect()); 

// delete[] sPoints; 

// if (symbolPoint) 

// { 

// tempPoint.x = (float)symbolPoint[0].x; 

// tempPoint.y = (float)symbolPoint[0].y; 

// points.push_back(tempPoint); 

// 

// delete symbolPoint; 

// } 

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

// 

// break; 

// } 

// } 

//} 

// 

void SENC_TextInstruction::GetDrawPoints(Scaler *scaler, std::list<D2D1_POINT_2F> &points) 

{ 

auto geom = fr->GetGeometry(); 

 

//if (fr->GetIDAsInteger() == 250) 

//{ 

// OutputDebugString(L"A"); 

//} 

 

if (true == HasSpatialReference()) 

{ 

for (auto i = spatialReference.begin(); i != spatialReference.end(); i++) 

{ 

auto sr = *i; 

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

else 

{ 

D2D1_POINT_2F tempPoint; 

 

auto mx = geom->GetX(); 

auto my = geom->GetY(); 

 

scaler->WorldToDevice_F(mx, my, &tempPoint.x, &tempPoint.y); 

points.push_back(tempPoint); 

} 

} 

 

void SENC_TextInstruction::ChangePallete(PortrayalCatalogue* pc) 

{ 

if (textPoint) 

{ 

auto colorProfile = pc->GetS100PCManager()->GetS100ColorProfile(); 

if (colorProfile) 

{ 

auto itorTp = textPoint->elements.begin(); 

 

if (itorTp != textPoint->elements.end()) 

{ 

SENC_Element* element = *itorTp; 

 

if (element->foreground.token.size() > 0) 

{ 

element->pColor = new D2D1_COLOR_F(); 

*element->pColor = colorProfile->GetColor(element->foreground.token); 

} 

else 

{ 

element->pColor = nullptr; 

} 

} 

} 

} 

} 

 

void SENC_TextInstruction::FromS100Instruction(S100_Instruction* s100Instruction, PortrayalCatalogue *pc, PCOutputSchemaManager* output) 

{ 

auto s100TextInstruction = (S100_TextInstruction*)s100Instruction; 

 

output->GetSENCFromS100Common(s100Instruction, this); 

if (s100TextInstruction->GetTextPoint()) 

{ 

textPoint = new SENC_TextPoint(); 

 

textPoint->horizontalAlignment = SENC_CommonFuc::GetHorizontalAlignment(s100TextInstruction->GetTextPoint()->GetHorizontalAlignmentW()); 

textPoint->verticalAlignment = SENC_CommonFuc::GetVerticalAlignment(s100TextInstruction->GetTextPoint()->GetVerticalAlignmentW()); 

if (s100TextInstruction->GetTextPoint()->GetOffset()) 

{ 

textPoint->offset.x = s100TextInstruction->GetTextPoint()->GetOffset()->GetX(); 

textPoint->offset.y = s100TextInstruction->GetTextPoint()->GetOffset()->GetY(); 

} 

 

auto elements = s100TextInstruction->GetTextPoint()->GetElemets(); 

for (auto itor = elements.begin(); itor != elements.end(); itor++) 

{ 

S100_Element* e1 = *itor; 

SENC_Element* e2 = new SENC_Element(); 

 

textPoint->elements.push_back(e2); 

 

e2->bodySize = _wtoi(e1->GetBodySizeW().c_str()); 

e2->verticalOffset = (float)(_wtof(e1->GetVerticalOffsetW().c_str())); 

 

if (e1->GetFont()) 

{ 

e2->font.proportion = SENC_CommonFuc::GetFontProportion(e1->GetFont()->GetProportionW()); 

e2->font.serifs = _wtoi(e1->GetFont()->GetSerifsW().c_str()) != 0 ? true : false; 

 

if (true == e1->GetFont()->isUpright()) 

{ 

e2->font.setUpright(); 

} 

else 

{ 

e2->font.setItalics(); 

} 

 

//e2->font.slant = _wtoi(e1->GetFont()->GetSlant().c_str()); 

e2->font.weight = _wtoi(e1->GetFont()->GetWeightW().c_str()); 

} 

 

if (e1->GetForground()) 

{ 

e2->foreground.token = e1->GetForground()->GetTokenW(); 

e2->foreground.transparency = (int)(_wtof(e1->GetForground()->GetTransparencyW().c_str()) * 100); 

 

auto colorProfile = pc->GetS100PCManager()->GetS100ColorProfile(); 

 

if (colorProfile) 

{ 

auto color = colorProfile->GetColor(e2->foreground.token); 

e2->pColor = new D2D1_COLOR_F(); 

*e2->pColor = color; 

} 

} 

 

if (e1->GetText()) 

{ 

e2->text.value = e1->GetText()->GetValueW(); 

e2->text.useValueOf = e1->GetText()->GetUseValueOfW(); 

} 

} 

} 

} 

 

 

 

MBR SENC_TextInstruction::GetPortrayedMBR(Scaler* scaler, PortrayalCatalogue* pc) 

{ 

    UNREFERENCED_PARAMETER(pc); 

 

    lastMbrStatus = TextMbrStatus::Success; 

    MBR result; 

 

    if (fr == nullptr) 

    { 

        lastMbrStatus = TextMbrStatus::MissingFeature; 

        return result; 

    } 

 

    if (fr->GetGeometry() == nullptr) 

    { 

        lastMbrStatus = TextMbrStatus::MissingGeometry; 

        return result; 

    } 

 

    if (textPoint == nullptr) 

    { 

        lastMbrStatus = TextMbrStatus::MissingTextPoint; 

        return result; 

    } 

 

    if (textPoint->elements.empty() || textPoint->elements.front() == nullptr) 

    { 

        lastMbrStatus = TextMbrStatus::MissingElement; 

        return result; 

    } 

 

    /* 

     * 현재 LayerManager::AddSymbolDrawing()은 

     * textPoint->elements의 첫 번째 element만 그린다. 

     */ 

    SENC_Element* element = textPoint->elements.front(); 

 

    if (element->text.value.empty()) 

    { 

        lastMbrStatus = TextMbrStatus::EmptyText; 

        return result; 

    } 

 

    if (scaler == nullptr || scaler->GetScreenWidth() <= 0 || scaler->GetScreenHeight() <= 0) 

    { 

        lastMbrStatus = TextMbrStatus::InvalidScaler; 

        return result; 

    } 

 

    /* 

     * 실제 Draw와 동일한 폰트 크기 계산. 

     * float 연산 후 int로 절삭된다. 

     */ 

    //const int fontSize = static_cast<int>(element->bodySize * 1.358f); 

    const int fontSize = static_cast<int>(element->bodySize * ENCCommon::MM_PER_INCH / ENCCommon::POINTS_PER_INCH * ENCCommon::MM_TO_PIXELS + 0.5);   // LayerManager 와 같은 pt -> px 

 

    if (fontSize <= 0) 

    { 

        lastMbrStatus = TextMbrStatus::InvalidFontSize; 

        return result; 

    } 

 

 

    //======================= 

    //UNREFERENCED_PARAMETER(pc); 

 

    //MBR result; 

 

    //if (fr == nullptr || 

    //    fr->GetGeometry() == nullptr || 

    //    textPoint == nullptr || 

    //    textPoint->elements.empty() || 

    //    scaler == nullptr || 

    //    scaler->GetScreenWidth() <= 0 || 

    //    scaler->GetScreenHeight() <= 0) 

    //{ 

    //    return result; 

    //} 

 

 

    IDWriteFactory* writeFactory = nullptr; 

    IDWriteTextFormat* textFormat = nullptr; 

    IDWriteTextLayout* textLayout = nullptr; 

 

    HRESULT hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&writeFactory)); 

 

    if (FAILED(hr) || writeFactory == nullptr) 

    { 

        lastMbrStatus = TextMbrStatus::WriteFactoryFailure; 

        return result; 

    } 

 

    /* 

     * D2D1Resources::getWriteTextFormat() 및 

     * getSlantWriteTextFormat()과 같은 생성 조건. 

     * 

     * 현재 실제 Draw는 element->font.weight, 

     * serifs, proportion을 사용하지 않는다. 

     */ 

    const DWRITE_FONT_STYLE fontStyle = 

        element->font.isUpright() 

        ? DWRITE_FONT_STYLE_NORMAL 

        : DWRITE_FONT_STYLE_ITALIC; 

 

    hr = writeFactory->CreateTextFormat( 

        ENCCommon::getDisplayFontNameW().c_str(), 

        nullptr, 

        DWRITE_FONT_WEIGHT_NORMAL, 

        fontStyle, 

        DWRITE_FONT_STRETCH_NORMAL, 

        static_cast<float>(fontSize), 

        L"", 

        &textFormat); 

 

    if (FAILED(hr) || textFormat == nullptr) 

    { 

        SafeRelease(&writeFactory); 

        lastMbrStatus = TextMbrStatus::TextFormatFailure; 

        return result; 

    } 

 

    textFormat->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP); 

 

    /* 

     * 실제 Draw는 renderTargetSize를 layout의 최대 크기로 사용한다. 

     * 타일 생성에서는 Scaler의 화면 크기가 render target 크기와 같다. 

     */ 

    const float layoutWidth = static_cast<float>(scaler->GetScreenWidth()); 

    const float layoutHeight = static_cast<float>(scaler->GetScreenHeight()); 

 

    const std::wstring& text = element->text.value; 

 

    hr = writeFactory->CreateTextLayout( 

        text.c_str(), 

        static_cast<UINT32>(text.length()), 

        textFormat, 

        layoutWidth, 

        layoutHeight, 

        &textLayout); 

 

    if (FAILED(hr) || textLayout == nullptr) 

    { 

        SafeRelease(&textFormat); 

        SafeRelease(&writeFactory); 

        lastMbrStatus = TextMbrStatus::TextLayoutFailure; 

        return result; 

    } 

 

    DWRITE_TEXT_METRICS metrics = {}; 

 

    hr = textLayout->GetMetrics(&metrics); 

 

    SafeRelease(&textLayout); 

    SafeRelease(&textFormat); 

    SafeRelease(&writeFactory); 

 

    if (FAILED(hr) || !std::isfinite(metrics.width) || !std::isfinite(metrics.height) || 

        metrics.width <= 0.0f || metrics.height <= 0.0f) 

    { 

        lastMbrStatus = TextMbrStatus::InvalidMetrics; 

        return result; 

    } 

 

    const double textWidthPixel = static_cast<double>(metrics.width); 

    const double textHeightPixel = static_cast<double>(metrics.height); 

 

    /* 

     * LayerManager와 동일한 TextPoint offset 변환. 

     * 

     * 화면 좌표에서 +X는 오른쪽, 

     * +Y는 아래쪽이다. 

     */ 

    //const double placementOffsetX = (static_cast<double>(textPoint->offset.x) / 0.32) * 1.358; 

    //const double placementOffsetY = -(static_cast<double>(textPoint->offset.y) / 0.32) * 1.358; 

    const double placementOffsetX = static_cast<double>(textPoint->offset.x) * ENCCommon::MM_TO_PIXELS;   // LayerManager 와 같은 mm -> px 

    const double placementOffsetY = -static_cast<double>(textPoint->offset.y) * ENCCommon::MM_TO_PIXELS; 

 

    double alignmentOffsetX = 0.0; 

    double alignmentOffsetY = 0.0; 

 

    switch (textPoint->horizontalAlignment) 

    { 

    case CENTER: 

        alignmentOffsetX = 

            -textWidthPixel / 2.0; 

        break; 

 

    case END: 

        alignmentOffsetX = 

            -textWidthPixel; 

        break; 

 

    case START: 

    default: 

        alignmentOffsetX = 0.0; 

        break; 

    } 

 

    /* 

     * 현재 LayerManager의 실제 구현을 그대로 모방한다. 

     * 

     * 주의: 

     * TOP과 BOTTOM이 모두 -height로 처리되는 것은 

     * 의미상 이상하지만 현재 실제 Draw 동작이다. 

     */ 

    switch (textPoint->verticalAlignment) 

    { 

    case BOTTOM: 

        alignmentOffsetY = 

            -textHeightPixel; 

        break; 

 

    case CENTER: 

        alignmentOffsetY = 

            -textHeightPixel / 2.0; 

        break; 

 

    case TOP: 

        alignmentOffsetY = 

            -textHeightPixel; 

        break; 

 

    default: 

        alignmentOffsetY = 

            -textHeightPixel / 2.0; 

        break; 

    } 

 

    const double totalOffsetX = alignmentOffsetX + placementOffsetX; 

    const double totalOffsetY = alignmentOffsetY + placementOffsetY; 

 

    /* 

     * 실제 Draw 위치를 얻는다. 

     * 

     * 기본 feature 위치뿐 아니라 Surface/CompositeCurve의 

     * spatialReference 위치도 동일하게 반영된다. 

     */ 

    std::list<D2D1_POINT_2F> drawPoints; 

    GetDrawPoints(scaler, drawPoints); 

 

 

    if (drawPoints.empty()) 

    { 

        lastMbrStatus = TextMbrStatus::MissingAnchor; 

        return result; 

    } 

    const size_t originalAnchorCount = drawPoints.size(); 

 

    //추가 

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

    //추가 끝 

 

 

    if (drawPoints.empty()) 

    { 

        lastMbrStatus = 

            originalAnchorCount > 0 ? TextMbrStatus::RejectedAnchor : TextMbrStatus::MissingAnchor; 

        return result; 

    } 

 

 

    /* 

     * Scaler::WorldToDevice_F() 및 DeviceToWorld()는 

     * X/Y 중 큰 map-unit-per-pixel 값을 양축에 사용한다. 

     * 

     * 현재 map 단위는 radian이다. 

     */ 

    const double ratioX = std::abs(scaler->GetMapWidth() / static_cast<double>(scaler->GetScreenWidth())); 

    const double ratioY = std::abs(scaler->GetMapHeight() / static_cast<double>(scaler->GetScreenHeight())); 

 

    const double mapUnitPerPixel = (std::max)(ratioX, ratioY); 

 

    if (!std::isfinite(mapUnitPerPixel) || mapUnitPerPixel <= 0.0) 

    { 

        lastMbrStatus = TextMbrStatus::mapUnitPerPixel; 

        return result; 

    } 

 

    bool hasRenderedText = false; 

 

    for (D2D1_POINT_2F anchor : drawPoints) 

    { 

        double screenLeft = static_cast<double>(anchor.x) + totalOffsetX; 

        double screenTop = static_cast<double>(anchor.y) + totalOffsetY; 

 

        /* 

         * 현재 AddSymbolDrawing()은 텍스트 사각형 전체를 

         * 회전시키지 않고 좌상단 위치만 회전시킨 뒤, 

         * identity transform에서 축 정렬된 텍스트를 그린다. 

         * 

         * 따라서 실제 Draw 동작과 동일하게 좌상단만 회전한다. 

         */ 

        if (scaler->GetRotationDegree() != 0) 

        { 

            const double radian = 

                (180.0 - 

                    scaler->GetRotationDegree()) * 

                DEG2RAD; 

 

            const double rotatedX = 

                (scaler->soy - screenTop) * 

                std::sin(radian) + 

                (scaler->sox - screenLeft) * 

                std::cos(radian); 

 

            const double rotatedY = 

                (scaler->soy - screenTop) * 

                std::cos(radian) - 

                (scaler->sox - screenLeft) * 

                std::sin(radian); 

 

            screenLeft = 

                rotatedX + scaler->sox; 

 

            screenTop = 

                rotatedY + scaler->soy; 

        } 

 

        const double screenRight = screenLeft + textWidthPixel; 

        const double screenBottom = screenTop + textHeightPixel; 

 

        const D2D1_POINT_2F screenCorners[] = 

        { 

            D2D1::Point2F( 

                static_cast<float>(screenLeft), 

                static_cast<float>(screenTop)), 

 

            D2D1::Point2F( 

                static_cast<float>(screenRight), 

                static_cast<float>(screenTop)), 

 

            D2D1::Point2F( 

                static_cast<float>(screenRight), 

                static_cast<float>(screenBottom)), 

 

            D2D1::Point2F( 

                static_cast<float>(screenLeft), 

                static_cast<float>(screenBottom)) 

        }; 

 

        for (const D2D1_POINT_2F& corner : screenCorners) 

        { 

            /* 

             * Scaler::DeviceToWorld()과 같은 계산. 

             * 

             * 화면 Y축은 아래 방향이고, 

             * world Y축은 위 방향이다. 

             */ 

 

             //const double worldX = scaler->mox + (static_cast<double>(corner.x) - scaler->sox) * mapUnitPerPixel; 

             //const double worldY = scaler->moy - (static_cast<double>(corner.y) - scaler->soy) * mapUnitPerPixel; 

             //if (std::isfinite(worldX) && std::isfinite(worldY)) 

             //{ 

             //    result.CalcMBR(worldX, worldY); 

             //    hasRenderedText = true; 

             //} 

 

             //수정 

             // WorldToDevice_F와 동일한 비율을 쓰도록 Scaler에 위임한다. 

            double worldX = 0.0; 

            double worldY = 0.0; 

            scaler->DeviceToWorld(static_cast<long>(std::floor(corner.x)), static_cast<long>(std::floor(corner.y)), &worldX, &worldY); 

            if (std::isfinite(worldX) && std::isfinite(worldY)) 

            { 

                result.CalcMBR(worldX, worldY); 

                hasRenderedText = true; 

            } 

        } 

    } 

 

    if (!hasRenderedText) 

    { 

        lastMbrStatus = TextMbrStatus::CoordinateConversionFailure; 

        return MBR(); 

    } 

    /* 

     * DirectWrite 안티앨리어싱 및 경계 반올림에 대한 

     * 타일 검색용 1px 안전 여백. 

     */ 

    const double safetyPadding = mapUnitPerPixel; 

 

    result.xmin -= safetyPadding; 

    result.xmax += safetyPadding; 

    result.ymin -= safetyPadding; 

    result.ymax += safetyPadding; 

 

 

    lastMbrStatus = TextMbrStatus::Success; 

    return result; 

} 
