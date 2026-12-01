#pragma once 

 

#include <string> 

#include "S100ColorProfile.h" 

#include "S100ColorProfiles.h" 

#include "S100SymbolManager.h" 

#include "AreaFill.h" 

#include "LineStylesPackage.h" 

#include "AreaFillInfo.h" 

#include "../GeoMetryLibrary/Scaler.h" // 추가 

struct ID2D1StrokeStyle1; 

class S100PCManager 

{ 

public: 

S100PCManager(); 

virtual ~S100PCManager(); 

 

public: 

S100ColorProfiles s100ColorProfiles; 

S100SymbolManager s100SymbolManager; 

std::vector<AreaFill> areaFills; 

AreaFillInfo areaFillInfo; 

LineStylesPackage::LineStyles lineStyles; 

CMap<CString, LPCTSTR, IWICBitmap*, IWICBitmap*&> lineImageMap; 

 

private: 

char* ConvertWCtoC(wchar_t* str); 

 

public: 

// Open single color profile 

bool AddS100ColorProfile(const std::string& id, const std::string& path); 

bool AddS100ColorProfile(const std::wstring& id, const std::wstring& path); 

 

// Open single svg 

bool AddS100Symbol(const std::string& path); 

bool AddS100Symbol(const std::wstring& path); 

bool OpenS100Symbol(const std::string& _path); 

bool OpenS100Symbol(const std::wstring& _path); 

 

// Open single line style 

bool AddS100LineStyle(const std::string& path); 

bool AddS100LineStyle(const std::wstring& path); 

bool OpenS100LineStyles(const std::string& _path); 

bool OpenS100LineStyles(const std::wstring& _path); 

 

// Open single area fill 

bool AddS100AreaFill(const std::string& path); 

bool AddS100AreaFill(const std::wstring& path); 

bool OpenS100AreaFills(const std::string& _path); 

bool OpenS100AreaFills(const std::wstring& _path); 

 

void Draw(const std::string& _symbolName, ID2D1RenderTarget* pRenderTarget, ID2D1SolidColorBrush* pBrush, ID2D1StrokeStyle1* pStrokeStyle, D2D1_POINT_2F point, FLOAT rotation = 0, FLOAT scale = 5, const std::string& paletteName = "Day"); 

 

void Draw(const std::string& _symbolName, ID2D1RenderTarget* pRenderTarget, ID2D1SolidColorBrush* pBrush, ID2D1StrokeStyle1* pStrokeStyle, D2D1_POINT_2F point, FLOAT rotation, FLOAT scale, FLOAT yStretch, const std::string& paletteName = "Day"); 

 

void DrawAreaFill(const std::string& _symbolName, ID2D1RenderTarget* pRenderTarget, ID2D1SolidColorBrush* pBrush, ID2D1StrokeStyle1* pStrokeStyle, const std::string& paletteName = "Day"); 

void DrawAreaFill(AreaFill* areaFill, ID2D1RenderTarget* pRenderTarget, ID2D1SolidColorBrush* pBrush, ID2D1StrokeStyle1* pStrokeStyle, const std::string& paletteName = "Day"); 

void DrawLineStyle(const std::string& _name, ID2D1RenderTarget* pRenderTarget, ID2D1SolidColorBrush* pBrush, ID2D1StrokeStyle1* pStrokeStyle, const std::string& paletteName = "Day"); 

void CreateSVGGeometry(ID2D1Factory1* m_pDirect2dFactory); 

void CreateBitmapImage(ID2D1Factory1* pDirect2dFactory, IWICImagingFactory* pImagingFactory, ID2D1StrokeStyle1* pStrokeStyleS101Solid, const std::string& paletteName = "Day"); 

AreaPatternBitmap* CreateBitmapImage(AreaFill* pAreaFill, ID2D1Factory1* pDirect2dFactory, IWICImagingFactory* pImagingFactory, ID2D1StrokeStyle1* pStrokeStyleS101Solid, const std::string& paletteName = "Day"); 

void CreateBitmapBrush(ID2D1RenderTarget* pRenderTarget); 

ID2D1BitmapBrush* CreateBitmapBrush(AreaPatternBitmap* patternBitmap, ID2D1RenderTarget* pRenderTarget); 

void CreateLineImage(ID2D1Factory1* pDirect2dFactory, IWICImagingFactory* pImagingFactory, ID2D1StrokeStyle1* pStrokeStyleS101Solid, const std::string& paletteName = "Day"); 

void DeleteBitmapBrush(); 

void DeleteBitmapImage(); 

void DeleteLineImage(); 

void InverseMatrixBitmapBrush(D2D1::Matrix3x2F matrix); 

 

AreaFill* GetAreaFill(const std::string& _name); 

AreaFill* GetAreaFill(const std::wstring& _name); 

D2D1_RECT_F GetAreaFillRect(AreaFill* pAreaFill, FLOAT scale); 

D2D1_RECT_F GetLineStyleRect(const std::string& _name, FLOAT scale); 

D2D1_RECT_F GetLineStyleRect(const std::wstring& _name, FLOAT scale); 

 

IWICBitmap* GetLineImage(const std::string& key); 

IWICBitmap* GetLineImage(const std::wstring& key); 

 

// Safe pointer. 

S100ColorProfile* GetS100ColorProfile(); 

 

// 심볼 로컬 좌표(SVG user unit) 기준, anchor로부터의 최대 반경. 

// ENCCommon::MM_TO_PIXELS 를 곱하면 화면 픽셀이 된다. 

double m_maxSymbolExtentUnit = 0.0; 

 

//static constexpr double SYMBOL_DRAW_SCALE = 5.0; 

 

// symbolToTarget: 심볼 좌표(mm, S-100 Part 9 Annex: SVG 1 단위 = 1 mm) -> 대상 좌표. strokePixelsPerMm: SVG stroke-width(mm) -> 픽셀 (FIXED stroke 라 transform 이 적용되지 않는다) 

void DrawSymbol(const std::string& _symbolName, ID2D1RenderTarget* pRenderTarget, ID2D1SolidColorBrush* pBrush, ID2D1StrokeStyle1* pStrokeStyle, const D2D1::Matrix3x2F& symbolToTarget, FLOAT strokePixelsPerMm, const std::string& paletteName = "Day"); 

// 무늬 brush 의 transform: latticeTransform + 격자 원점을 (originX, originY) (장치 좌표) 에 둔다 (S-100 Part 9 9-12.5.1.9 GlobalGeometry) 

D2D1::Matrix3x2F GetPatternBrushTransform(const AreaPatternBitmap* pattern, float originX, float originY); 

 

// Scaler를 통해 max Margin을 지리적 크기(Degree)로 변환해 반환 

double GetMaxGlobalGeoOffsetRad(Scaler* scaler); 

}; 
