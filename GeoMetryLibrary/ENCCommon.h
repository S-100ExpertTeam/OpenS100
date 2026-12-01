#pragma once 

 

//#include <functional> 

#include <map> 

#include <vector> 

#include <string> 

 

#include "Enum_ColorTable.h" 

#include "Enum_DisplayModeTable.h" 

 

namespace Portrayal { class Context;} // S-100 Part 9 9-13.3.21. 정의(Context.h)는 ENCCommon.cpp 에서만 include 한다 (헤더 순환 방지) 

 

class ENCCommon 

{ 

public: 

 

// (S-100 Part 9 9-10.1, "2b-4 IHO Portrayal Register" <context>  

// 특정 버전의 PC 의 규칙으로 검증을 통과한 사용자 설정 context parameter 값 (for LUA input)  

// key   = 특정 버전 PC의 <context> (9-13.3.21). 데이터셋마다 다른 PC 를 쓰므로 (S-98 19.2) PC 별로 따로 <context> 가 있다.  

// value = 그 PC 의 "<parameter id> -> 값" (S-100 Part 13 Table 13-7). 그 PC 의 모든 parameter 가 들어 있다 

//         (settings 에 없거나 enable 이 꺼진 parameter 는 PC default). Open 이 실패하면 비어 있다. 

static std::map<const Portrayal::Context*, std::map<std::string, std::string>> CONTEXT_LUA_PARAMETERS; 

 

//S-100 Part 9 9-13.3.16 

static std::vector<std::string> VIEWING_GROUP_LAYERS;  

 

// S-98_S-100 ECDIS and Interoperability_Ed 3.0.0.pdf 의 20p “8.2.1 Priority layers” :  

// 0 = Display Base, 1 = Standard Display, 2 = All other information. 

// PC 의 displayMode (S-100 Part 9 9-13.3.18) 는 ViewingGroupFilter::Build 가 켜지는 VG 수 순서로 이 범주에 대응시킨다. 

// 기본값은 standard (S-98 8.2.1). 

static GeoMetryLibrary::DisplayModeTable DISPLAY_MODE;  

 

// S-98 16p 의 “7.2.2 Colour coding scheme”, S-98 40p 13.1 Colour palettes implemented by the portrayal catalogue :  

// Day / Dusk / Night. palette 자체는 PC 의 colour profile 에 있다 (PortrayalCatalogue::SetCurrentPaletteName 이 확인). 

static GeoMetryLibrary::ColorTable PALETTE;  

 

//=============== 호스트 렌더링 값 (규정의 사용자 선택 항목이 아니다) ======================= 

static std::string DISPLAY_FONT_NAME;   // 해도 텍스트 글꼴. S-100 Part 9a TextStyle 의 FontReference(PC font 파일)를 쓰지 않을 때의 호스트 글꼴 

static int DISPLAY_FONT_SIZE;           // Lua 밖의 기본 글자 크기 (교환 카탈로그 라벨 등). 해도 텍스트 크기는 Lua 의 FontSize (9a) 를 쓴다 

//=============== port 

 

//=============== mm->px =============== 

// 심볼 mm -> 픽셀 배율 (S-98 9.2.2: CHKSYM01 은 100% 에서 5mm x 5mm) 

static float DISPLAY_SYMBOL_SCALE;       

 

 

//=============== mm->px =============== 

// 화면의 픽셀/mm. 심볼, 선, 글자, 무늬 등 PC 의 모든 mm 단위 값을 픽셀로 바꿀 때 이 값 하나만 쓴다. 

// S-100 Part 9: 심볼(SVG 1 단위 = 1 mm), 선 굵기/대시(mm), 오프셋(mm).  

// S-98 9.2.2: CHKSYM01 은 100% 에서 5 mm x 5 mm. 

// 최종 픽셀 = mm x (지시문의 ScaleFactor, S-100 Part 9a, 기본 1) x MM_TO_PIXELS 

static double MM_TO_PIXELS; // 솔루션 전체에서 사용할 단일 mm -> pixel 변환 상수 (런타임에 결정됨) 

 

// Direct2D는 과거 윈도우 모니터의 표준 픽셀 밀도였던 '1인치=96픽셀'을 본따, 1 DIP(논리 픽셀)의 물리적 길이를 절대값인 1/96인치로 고정해두었음. 

// Direct2D가 규정한 1인치당 논리 픽셀(DIP) 수.렌더 타겟에 적용 시 OS의 자동 확대를 막고 1 DIP = 1 물리 픽셀로 강제함. 

static constexpr double D2D_DIPS_PER_INCH = 96.0; 

static constexpr double MM_PER_INCH = 25.4; // 인치 당 밀리미터 상수 

static constexpr double POINTS_PER_INCH = 72.0;                      // 글자 크기(pt) -> mm (S-100 Part 9a TextStyle FontSize 는 pt) 

static constexpr double S98_MIN_PIXELS_PER_MM = 864.0 / 270.0;       // S-98 18.1 : ECDIS 최소 디스플레이 요구사항 기준 (864 pixels / 270 mm) 

static constexpr double WIN96_PIXELS_PER_MM = D2D_DIPS_PER_INCH / MM_PER_INCH;    // Windows 기준 96 DPI (3.78 px/mm) 

 

// MM_TO_PIXELS 를 화면에서 구한다. 순서: 모니터 실제 크기(HORZRES / HORZSIZE) -> 논리 DPI(LOGPIXELSX) -> 96 DPI 

static bool InitPixelsPerMM(); 

//=============== mm->px =============== 

 

 

//static bool TEXTOUT; // 없애기 - 규정이 없음. // S-164 Text Groups > "Chart text" 마스터 스위치. false 면 텍스트를 그리지 않는다. 

//static bool AREA_SYMBOL_DYNAMIC_POSITION_MODE; // true:  center Point(fluid) false: All AREA center point(fixed) 

 

// settings.txt: FC_PATH / PC_PATH 는 여러 줄 쓸 수 있다 (S-98 19.1: 여러 버전의 FC, PC 를 함께 설치). 절대 경로. 

static std::vector<std::string> FC_PATH_LIST; 

static std::vector<std::string> PC_PATH_LIST; 

static std::string CATALOG_PATH; 

static std::vector<std::wstring> getFCPathsW(); 

static std::vector<std::wstring> getPCPathsW(); 

static std::wstring getCatalogPathW(); 

 

static std::wstring getDisplayFontNameW(); //? 

 

public: 

// settings.txt 를 읽고, context parameter 값을 설치된 PC 마다 그 PC 의 규칙으로 검사한다 (S-100 Part 9 9-10.1: portrayal 전에 검사) 

// contexts: ("PC 이름 (메시지용, 예: S-101 2.0.0)", 그 PC 의 <context>) 목록 

static bool LoadSettings(std::wstring filePath, const std::vector<std::pair<std::string, Portrayal::Context*>>& contexts); 

static bool LoadSettings(std::string filePath, const std::vector<std::pair<std::string, Portrayal::Context*>>& contexts); 

 

static bool LoadPcFcSettings(std::string filePath); 

static bool LoadPcFcSettings(std::wstring filePath); 

}; 
