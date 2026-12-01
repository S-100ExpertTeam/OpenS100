#include "stdafx.h" 

#include "ENCCommon.h" 

#include "comutil.h" 

 

#include "..\\LibMFCUtil\\LibMFCUtil.h" 

#include "..\\LibMFCUtil\\StringTokenizer.h" 

#include "..\\PortrayalCatalogue\\Context.h"            // S-100 Part 9 9-13.3.21 

#include "..\\PortrayalCatalogue\\ContextParameter.h"   // S-100 Part 9 9-13.3.22 ~ 9-13.3.27 

 

#include <filesystem> 

#include <fstream> 

#include <locale> 

#include <unordered_map> 

#include <pugixml.hpp>   // XPath 1.0 (S-100 Part 9 9-10.1) 

#include <sstream>      // std::istringstream (INDEPENDENT_SELECTORS) 

#include <algorithm>    // std::transform, std::all_of (NATIONAL_LANGUAGE) 

#include <cctype>       // std::tolower 

#include <cstdlib>      // std::strtol (ViewingGroupCode) 

#include <cmath>        // std::isfinite 

#include <cstdio>       // sprintf_s 

#include <regex>        // S-100 Part 9 9-13.3.26 regex 

#include <set> 

 

 

 // PC 별 검증된 값, //std::map<std::string, std::string> // settings 옵션 -> 값(문자열로 표현) 

std::map<const Portrayal::Context*, std::map<std::string, std::string>> ENCCommon::CONTEXT_LUA_PARAMETERS; 

 

 

GeoMetryLibrary::DisplayModeTable ENCCommon::DISPLAY_MODE = GeoMetryLibrary::DisplayModeTable::all; //기본값은 standard (S-98 8.2.1) 

GeoMetryLibrary::ColorTable ENCCommon::PALETTE = GeoMetryLibrary::ColorTable::Day; //thema 

std::string ENCCommon::DISPLAY_FONT_NAME = "Malgun Gothic"; 

int ENCCommon::DISPLAY_FONT_SIZE = 15; //D2D1Resources.cpp 126, 148L, GISLibrary.cpp 457, 478L 

 

std::vector<std::string> ENCCommon::FC_PATH_LIST;  

std::vector<std::string> ENCCommon::PC_PATH_LIST;  

std::string ENCCommon::CATALOG_PATH; 

std::vector<std::string> ENCCommon::VIEWING_GROUP_LAYERS; 

 

 

float ENCCommon::DISPLAY_SYMBOL_SCALE = 5; 

 

// 솔루션 전체에서 사용할 단일 mm -> pixel 변환 상수 (런타임에 결정됨) 

// 실제 화면보다 작은 값을 쓰면 심볼이 PC 크기보다 작아져 S-98 9.2.2 를 어기므로 최소값(3.2)이 아니라 96 DPI 로 둔다 

double ENCCommon::MM_TO_PIXELS = ENCCommon::WIN96_PIXELS_PER_MM; 

 

namespace 

{ 

using Portrayal::ParameterType; 

 

// settings 키의 key 를 PC id 스타일과 같이 변형한다. 

// 예:  settings.txt : IGNORE_SCALE_MINIMUM -> IgnoreScaleMinimum(PC 의 id 와 같게)  

std::string NormalizeKey(const std::string& settingsKey) 

{ 

std::string n; 

for (unsigned char c : settingsKey) 

{ 

if (c != '_') n += (char)std::tolower(c); 

} 

return n; 

} 

 

std::string ToLower(std::string s) 

{ 

std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) 

{ 

return (char)std::tolower(c); 

}); 

return s; 

} 

 

// S-100 Part 13 Table 13-7 date: ISO 8601 날짜. 9-13.3.30 ParameterType Date: "A date according to the gregorian calendar". 

// 완전한 달력 날짜만 받는다: YYYY-MM-DD (확장 형식) 또는 YYYYMMDD (기본 형식). 값은 바꾸지 않는다 

bool IsIso8601Date(const std::string& s) 

{ 

std::string digits; 

if (s.size() == 10 && s[4] == '-' && s[7] == '-') digits = s.substr(0, 4) + s.substr(5, 2) + s.substr(8, 2); 

else if (s.size() == 8) digits = s; 

else return false; 

if (!std::all_of(digits.begin(), digits.end(), [](unsigned char c) { return std::isdigit(c) != 0; })) return false; 

 

const int year = std::stoi(digits.substr(0, 4)); 

const int month = std::stoi(digits.substr(4, 2)); 

const int day = std::stoi(digits.substr(6, 2)); 

static const int daysInMonth[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 }; 

if (month < 1 || month > 12 || day < 1) return false; 

const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;   // 그레고리력 윤년 

return day <= daysInMonth[month - 1] + ((month == 2 && leap) ? 1 : 0); 

} 

 

// S-100 Part 13 Table 13-7 (Lua 에 넘기는 값의 문자열 표현(PC 에 정의되어 있다), Part 9a 14.1.4) 

bool VerifyValueWithLuaTypeAndEncode(ParameterType type, const std::string& raw, std::string& encoded) 

{ 

switch (type) 

{ 

case ParameterType::Boolean: 

{ 

const std::string v = ToLower(raw); 

if (v == "1" || v == "true") { encoded = "1"; return true; }   // "1" represents True 

if (v == "0" || v == "false") { encoded = "0"; return true; }   // "0" represents False 

return false; 

} 

case ParameterType::Integer: 

{ 

char* end = nullptr; 

const long n = std::strtol(raw.c_str(), &end, 10); 

if (raw.empty() || *end != '\0') return false; 

encoded = std::to_string(n); 

return true; 

} 

case ParameterType::Double: 

{ 

char* end = nullptr; 

const double d = std::strtod(raw.c_str(), &end); 

if (raw.empty() || *end != '\0' || !std::isfinite(d)) return false; 

char buf[64]; 

sprintf_s(buf, "%.9f", d);   // "Trailing zeros are permitted only if significant" 

std::string s(buf); 

s.erase(s.find_last_not_of('0') + 1); 

if (!s.empty() && s.back() == '.') s.pop_back(); 

encoded = s; 

return true; 

} 

case ParameterType::Date:   // Table 13-7: ISO 8601 날짜. 형식만 검사하고 값은 그대로 넘긴다 (PC Lua 도 문자열 그대로 쓴다) 

if (!IsIso8601Date(raw)) return false; 

encoded = raw; 

return true; 

case ParameterType::String:   // Table 13-7 text: "As provided" 

default: 

encoded = raw; 

return true; 

} 

} 

 

// 9-10.1 2.a 검증용 XML 문서에 넣을 값. encoded 는 S-100 Part 13 Table 13-7 표기 (Lua 에 넘기는 값). 

// XPath 1.0 의 자료형은 문자열, 숫자, 불리언뿐이고 요소 값은 문자열로 읽힌다. 표기가 다른 타입은 Boolean 하나뿐이다. 

//다섯 타입 중 Lua에 넘기는 표기(Part 13)와 검증용 XML에 쓰는 표기가 다른 것은 Boolean 하나 

std::string LuaValueToXmlValue(ParameterType type, const std::string& encoded) 

{ 

switch (type)  

{ 

case ParameterType::Boolean:   // "1"/"0" -> xs:boolean 정규 표기 "true"/"false" (9-10.1 예: <TwoShades>true</TwoShades>) 

return encoded == "1" ? "true" : "false"; 

case ParameterType::Integer:   // "-12": XPath 1.0 Number 표기와 같다 (<, >= 비교에서 숫자로 바뀐다) 

case ParameterType::Double:    // "2.5": 지수 표기가 없으므로 XPath 1.0 Number 표기와 같다 

case ParameterType::String:    // Table 13-7 "As provided" 

case ParameterType::Date:      // ISO 8601 그대로. XPath 1.0 에는 날짜형이 없다 

default: 

return encoded; 

} 

} 

 

//doc 이 expression(XPath 식(ex : enable="//FourShades[1]='true' or //FourShades[1]='1'") 에 맞는지 검사한다.  

// PC 의 식 자체가 잘못된 경우(PC 결함)는 경고만 남기고 그 규칙은 통과시킨다 

bool EvaluateXPath(const pugi::xml_node& doc, const std::string& expression, std::vector<std::string>& messages) 

{ 

try 

{ 

pugi::xpath_query query(expression.c_str()); 

return query.evaluate_boolean(doc); 

} 

catch (const pugi::xpath_exception& e) 

{ 

messages.push_back("invalid XPath in Portrayal Catalogue '" + expression + "': " + e.what()); 

return true; 

} 

} 

 

// 9-13.3.26  

// value 가 pattern 이라는 정규표현식에 맞는지 검사한다.  

// regex 는 W3C XML Schema Part 2 Appendix F 정규식이다. 이 정규식은 값 전체에 맞춰 보므로 regex_match 를 쓴다. 

// PC 는 ^ $ (?:) 같은 ECMAScript 문법을 함께 쓰므로 (예: ^[a-z]{3}(?:\s*,\s*[a-z]{3})*$) ECMAScript 로 해석한다. 

bool MatchRegex(const std::string& value, const std::string& pattern, std::vector<std::string>& messages) 

{ 

try 

{ 

return std::regex_match(value, std::regex(pattern, std::regex::ECMAScript)); 

} 

catch (const std::regex_error&) 

{ 

messages.push_back("invalid regex in Portrayal Catalogue '" + pattern + "'"); 

return true; 

} 

} 

 

// 9-13.3.27 errorMessage 의 text 는 여러 언어일 수 있다.  

// "eng" 를 쓰고, 없으면 첫 번째 (9-13.3.25: language 기본값 "eng") 

std::string ErrorText(const Portrayal::ValidationErrorType& message) 

{ 

const auto& texts = message.GetText(); 

for (const auto& text : texts) 

{ 

if (text.GetLanguage() == "eng") return text.GetValue(); 

} 

return texts.empty() ? std::string("validation failed") : texts.front().GetValue(); 

} 

 

std::wstring ToWidePath(const std::string& path) 

{ 

auto* wide = LibMFCUtil::ConvertCtoWC((char*)path.c_str()); 

std::wstring result(wide); 

delete[] wide; 

return result; 

} 

 

static void ParseBool(const std::string& token, bool& target) 

{ 

if (token.compare("true") == 0) target = true; 

else if (token.compare("false") == 0) target = false; 

} 

 

bool ParseIndex(const std::string& value, int maxValue, int& out) // settings 의 0, 1, 2 같은 정수 값. 숫자가 아니거나 범위 밖이면 false 

{ 

char* end = nullptr; 

const long v = std::strtol(value.c_str(), &end, 10); 

if (value.empty() || *end != '\0' || v < 0 || v > maxValue) return false; 

out = static_cast<int>(v); 

return true; 

} 

 

std::string RestOfLine(const std::string& line, const std::string& key) 

{ 

std::string v = line.substr(line.find(key) + key.size()); 

const char* ws = " \t\r\n"; 

size_t b = v.find_first_not_of(ws); 

if (b == std::string::npos) return ""; 

size_t e = v.find_last_not_of(ws); 

return v.substr(b, e - b + 1); 

} 

 

 

 

//std::string toPascalCase(const std::string& input)  

//{ 

// std::string result; 

// bool capitalizeNext = true; // 첫 글자는 무조건 대문자로 시작 

// 

// for (char c : input)  

// { 

// if (c == '_')  

// { 

// capitalizeNext = true; // 언더바를 만나면 다음 글자를 대문자로 설정 

// } 

// else { 

// if (capitalizeNext)  

// { 

// result += std::toupper(c); 

// capitalizeNext = false; 

// } 

// else  

// { 

// result += std::tolower(c); 

// } 

// } 

// } 

// return result; 

//} 

 

// PC 하나의 context 규칙으로 settings 값을 검사한다 (S-100 Part 9, 9-10.1). 

// context : [in] 현재 검사중인 PC 의 <context> 

// normalizedUserValues : 정규화 키 -> (settings 키, 값). 설치된 모든 PC 의 parameter 를 합친 것이다 (S-98 Annex A 9.2) 

// verifiedValues : [out] 이 PC 의 모든 parameter "id -> 값" (S-100 Part 13 Table 13-7). 

// settings 값, 없거나 enable 이 꺼진 parameter 는 PC default 

// matchedKeys : [out] 이 PC 의 parameter 에 대응된 정규화 키를 더한다 (어느 PC 에도 없는 키를 찾는 데 쓴다) 

// messages : [out] 오류와 경고 (settings 키 이름으로 표시) 

// [return] : type 불일치, constrain 위반, validate 실패가 하나라도 있으면 false (9-10.1: 이 PC 로 portrayal 을 하지 않는다) 

bool ValidateContextParameters( 

Portrayal::Context* context, 

const std::map<std::string, std::pair<std::string, std::string>>& normalizedUserValues, 

std::map<std::string, std::string>& verifiedValues, 

std::set<std::string>& matchedKeys, 

std::vector<std::string>& messages) 

{ 

// [1] 초기화 

verifiedValues.clear(); 

if (context == nullptr || context->GetContextParameter() == nullptr) 

{ 

messages.push_back("the Portrayal Catalogue has no context - context parameters cannot be validated"); 

return false; 

} 

const std::vector<Portrayal::ContextParameter*>& contextParameters = *context->GetContextParameter(); 

 

// [2] 사용자 입력 값 검사 (settings 값, 없으면 PC default), type 인코딩, constrain 검사 (9-10.1 1.) 

bool valid = true; 

 

std::map<std::string, std::string> messageLabel;   // PC id -> 메시지에 쓸 이름 (사용자가 쓴 settings 키) 

std::set<std::string> userGiven;                   // settings 에 값이 있는 PC id 

 

for (auto* contextParameter : contextParameters) 

{ 

if (contextParameter == nullptr) continue; 

 

const std::string cpId = contextParameter->GetId(); // ex: IgnoreScaleMinimum 

const Portrayal::ParameterType cpType = contextParameter->GetType(); // pc 에 정의된 이 contextParameter 의 타입 

 

std::string rawUserValue = contextParameter->GetDefault(); // 초기화 : PC 값 raw, 이후 사용자 입력값 

messageLabel[cpId] = cpId; 

 

auto user = normalizedUserValues.find(NormalizeKey(cpId)); //IgnoreScaleMinimum 

if (user != normalizedUserValues.end()) 

{ 

rawUserValue = user->second.second; 

messageLabel[cpId] = user->second.first; 

userGiven.insert(cpId); 

matchedKeys.insert(user->first); 

} 

 

std::string encodedUserValue; 

if (!VerifyValueWithLuaTypeAndEncode(cpType, rawUserValue, encodedUserValue))   // 9-13.3.22 type 사용자 입력값이 PC 의 규정에 맞는지 검사한다. 

{ 

messages.push_back(messageLabel[cpId] + ": '" + rawUserValue + "' does not match the parameter type in the Portrayal Catalogue"); 

valid = false; 

} 

// 9-13.3.23 ConstraintType: PC 가 <constrain><enumeration value="..."/></constrain> 로 허용 값 목록을 주면 그 중 하나만 허용한다. 

// <constrain> 은 선택 요소다 (9-13.3.22 constrain 0..1). 없으면 목록이 비어 이 검사를 하지 않는다 (현재 S-101 PC 들에는 없다). 

// 목록 값도 같은 type 으로 인코딩해 비교한다 ("30.0" 과 "30" 은 같은 값). PC default 와는 관계없다. 

else if (!contextParameter->GetConstrain().GetEnumeration().empty())   // 9-13.3.23: 열거된 값만 허용 

{ 

bool allowed = false; 

for (const auto& enuemeration : contextParameter->GetConstrain().GetEnumeration()) 

{ 

std::string allowedValue; 

if (VerifyValueWithLuaTypeAndEncode(cpType, enuemeration.GetValue(), allowedValue)  

&& allowedValue == encodedUserValue) 

{ 

allowed = true; 

break; 

} 

} 

if (!allowed) 

{ 

messages.push_back(messageLabel[cpId] + ": '" + rawUserValue + "' is not one of the values allowed by the Portrayal Catalogue"); 

valid = false; 

} 

} 

verifiedValues[cpId] = encodedUserValue;   // valid 가 false 면 [3] 에서 return false 하고, Open 이 CONTEXT_PARAMETERS 를 비우므로 Lua 에 가지 않는다 //FourShades=0, SafetyContour=10, ShallowContour=20, DeepContour=30, SafetyDepth=10, NationalLanguage=eng, ... 

} 

 

// [3] 검사에 실패하면 XPath 평가를 하지 않는다 

if (!valid) 

{ 

return false; 

} 

 

// [4] //ShallowContour <= //SafetyContour 같은 XPath를 이 문서에 물어볼 수 있도록 간단한 XML 문서를 만든다 (9-10.1 2.a) //349p 참고 

pugi::xml_document xmlDoc; 

pugi::xml_node root = xmlDoc.append_child("context"); 

for (auto* contextParameter : contextParameters) 

{ 

if (contextParameter == nullptr) continue; 

std::string cpId = contextParameter->GetId(); 

pugi::xml_node node = root.append_child(cpId.c_str()); 

node.text().set(LuaValueToXmlValue(contextParameter->GetType(), verifiedValues[cpId].c_str())); // 사용자 설정값의 자료형을 XML 형식으로 바꾼다.   

} 

/* 

xmlDoc :  

<context> 

  <SafetyDepth>10</SafetyDepth> 

  <SafetyContour>10</SafetyContour> 

  <ShallowContour>20</ShallowContour> 

  <DeepContour>30</DeepContour> 

  <FourShades>false</FourShades> 

  <NationalLanguage>eng</NationalLanguage> 

  ... 

</context> 

*/ 

 

// [5] 켜진 parameter 의 켜진 validate 를 모두 평가한다: XPath 는 true, regex 는 일치해야 한다 (9-10.1 2.b) 

//     "For each enabled validation of each enabled context parameter" 

//     - 9-13.3.22 enable: 조건부 parameter. 식이 거짓이면 지금 설정에서 쓰이지 않으므로 검증하지 않는다 (잘못된 값이 아니다). 

//       값은 바꾸지 않는다 (규정에 대체 규칙이 없다). 쓸지 말지는 PC 의 Lua 가 정한다 (예: SEABED01.lua 는 FourShades 일 때만 ShallowContour 를 읽는다). 

//     - 9-13.3.26 enable: 조건부 validate. 식이 거짓이면 그 규칙만 건너뛴다. 

//     xmlDoc 과 verifiedValues 는 [4] 이후 바뀌지 않으므로 parameter 순서와 관계없이 결과가 같다. 

for (auto* contextParameter : contextParameters) 

{ 

if (contextParameter == nullptr) continue; 

const std::string cpId = contextParameter->GetId(); 

 

// 9-13.3.22 enable (0..1): 없으면 항상 켜져 있다 

if (!contextParameter->GetEnable().empty() && !EvaluateXPath(xmlDoc, contextParameter->GetEnable(), messages)) 

{ 

if (userGiven.count(cpId)) 

{ 

messages.push_back(messageLabel[cpId] + ": disabled by '" + contextParameter->GetEnable() + "' - not validated"); 

} 

continue; 

} 

 

// [6] 켜진 parameter 의 켜진 validate 를 모두 평가한다: XPath 는 true, regex 는 일치해야 한다 (9-10.1 2.b) 

for (const auto& rule : contextParameter->GetValidate()) 

{ 

if (!rule.GetEnable().empty() && !EvaluateXPath(xmlDoc, rule.GetEnable(), messages)) 

{ 

continue;   // 9-13.3.26 enable: 조건부 검증 

} 

 

bool ok = true; 

if (!rule.GetXpath().empty()) 

{ 

ok = EvaluateXPath(xmlDoc, rule.GetXpath(), messages); 

} 

else if (!rule.GetRegex().empty())   // 9-10.1 2.a 문서와 같은 값 

{ 

ok = MatchRegex(LuaValueToXmlValue(contextParameter->GetType(), verifiedValues[cpId]), rule.GetRegex(), messages); 

} 

 

if (!ok) 

{ 

messages.push_back(messageLabel[cpId] + ": " + ErrorText(rule.GetErrorMessage()));   // 9-10.1: 실패한 규칙의 error message 

valid = false; 

} 

} 

} 

 

return valid; 

} 

 

} 

 

bool ENCCommon::InitPixelsPerMM() 

{ 

// 주 모니터의 화면 DC. (S101App 생성 시점에는 활성 창이 없어 GetActiveWindow() 는 nullptr 이고, GetDC(nullptr) 와 같다) 

HDC hdc = ::GetDC(nullptr); 

if (hdc == nullptr) 

{ 

MM_TO_PIXELS = WIN96_PIXELS_PER_MM; 

return false; 

} 

 

// 1) 모니터 실제 크기 (EDID). HORZRES 는 이 프로세스 좌표계의 픽셀 수라서 Windows 배율(DPI 가상화)도 반영된다. 

const int widthPixels = ::GetDeviceCaps(hdc, HORZRES); 

const int widthMm = ::GetDeviceCaps(hdc, HORZSIZE); 

 

// 2) 논리 DPI(물리 크기x). DPI 를 인식하지 않는 프로세스에서는 항상 96 이다  

const int logicalDpi = ::GetDeviceCaps(hdc, LOGPIXELSX); 

::ReleaseDC(nullptr, hdc); 

 

double pixelsPerMm = 0.0; 

if (widthMm > 0 && widthPixels > 0) 

{ 

pixelsPerMm = (double)widthPixels / widthMm; 

} 

if (!(pixelsPerMm >= 1.0 && pixelsPerMm <= 40.0))   // 잘못된 EDID (0, 가상 머신 등) 

{ 

pixelsPerMm = (logicalDpi > 0) ? logicalDpi / MM_PER_INCH : WIN96_PIXELS_PER_MM; 

} 

MM_TO_PIXELS = pixelsPerMm; 

 

char message[160]; 

sprintf_s(message, "[S101] display: %.3f px/mm (HORZRES %d / HORZSIZE %d mm, LOGPIXELSX %d)%s\n", MM_TO_PIXELS, widthPixels, widthMm, logicalDpi, 

MM_TO_PIXELS < S98_MIN_PIXELS_PER_MM ? " - below S-98 18.1 minimum resolution 3.2 lines/mm" : ""); 

OutputDebugStringA(message); 

 

return true; 

} 

std::vector<std::wstring> ENCCommon::getFCPathsW() 

{ 

std::vector<std::wstring> result; 

for (const auto& path : FC_PATH_LIST) 

{ 

result.push_back(ToWidePath(path)); 

} 

return result; 

} 

 

std::vector<std::wstring> ENCCommon::getPCPathsW() 

{ 

std::vector<std::wstring> result; 

for (const auto& path : PC_PATH_LIST) 

{ 

result.push_back(ToWidePath(path)); 

} 

return result; 

} 

 

std::wstring ENCCommon::getCatalogPathW() 

{ 

if (CATALOG_PATH.empty()) return L""; 

auto* wide = LibMFCUtil::ConvertCtoWC((char*)CATALOG_PATH.c_str()); 

std::wstring result(wide); 

delete[] wide; 

return result; 

} 

 

std::wstring ENCCommon::getDisplayFontNameW() 

{ 

auto* wide = LibMFCUtil::ConvertCtoWC((char*)DISPLAY_FONT_NAME.c_str()); 

std::wstring result(wide); 

delete[] wide; 

return result; 

} 

 

bool ENCCommon::LoadPcFcSettings(std::wstring filePath) 

{ 

auto* narrow = LibMFCUtil::ConvertWCtoC((wchar_t*)filePath.c_str()); 

bool result = LoadPcFcSettings(std::string(narrow)); 

delete[] narrow; 

return result; 

} 

 

bool ENCCommon::LoadPcFcSettings(std::string filePath) 

{ 

std::ifstream ifs; 

ifs.open(filePath, std::ios::in); 

 

if (!ifs.is_open()) 

{ 

OutputDebugString(_T("Can not load (settings.txt)")); 

return false; 

} 

 

FC_PATH_LIST.clear(); 

PC_PATH_LIST.clear(); 

CATALOG_PATH.clear(); 

 

std::string strLine; 

while (getline(ifs, strLine)) 

{ 

if (strLine.empty() || strLine[0] == '*') 

{ 

continue; 

} 

 

StringTokenizer tokenizer(strLine, " \t"); 

if (!tokenizer.hasMoreTokens()) 

{ 

continue; 

} 

const std::string token = tokenizer.nextToken(); 

 

if (token == "FC_PATH")   // (S-98 19.1: 여러 버전의 FC 를 함께 설치) 

{ 

const std::string path = RestOfLine(strLine, "FC_PATH"); 

if (!path.empty()) FC_PATH_LIST.push_back(path); 

} 

else if (token == "PC_PATH")   // (S-98 19.1, 19.2: 여러 버전의 PC 를 함께 설치) 

{ 

const std::string path = RestOfLine(strLine, "PC_PATH"); 

if (!path.empty()) PC_PATH_LIST.push_back(path); 

} 

else if (token == "CATALOG_PATH") 

{ 

CATALOG_PATH = RestOfLine(strLine, "CATALOG_PATH"); 

} 

} 

return true; 

} 

 

bool ENCCommon::LoadSettings(std::wstring filePath, const std::vector<std::pair<std::string, Portrayal::Context*>>& contexts) 

{ 

auto* narrow = LibMFCUtil::ConvertWCtoC((wchar_t*)filePath.c_str()); 

bool result = LoadSettings(std::string(narrow), contexts); 

delete[] narrow; 

return result; 

} 

 

// settings.txt 를 읽는다. 

//  - 호스트(ECDIS) 설정: DISPLAY_MODE, PALETTE, TEXTOUT, DISPLAY_FONT_NAME, VIEWING_GROUP_LAYERS (FC_PATH, PC_PATH, CATALOG_PATH 는 OpenPcFc) 

//  - 그 밖의 "KEY 값" 줄은 PC context parameter 후보다 (예: IGNORE_SCALE_MINIMUM false). 

//    후보는 설치된 모든 PC 의 parameter 를 합친 것이다 (S-98 Annex A 9.2). 각 PC 는 자기가 정의한 parameter 만 가져간다. 

//  - PC 마다 그 PC 의 규칙으로 검사하고 (S-100 Part 9 9-10.1, S-98 19.2), 통과한 값을 PC 별로 CONTEXT_LUA_PARAMETERS 에 둔다. 하나라도 실패하면 false. 

bool ENCCommon::LoadSettings(std::string filePath, const std::vector<std::pair<std::string, Portrayal::Context*>>& contexts) 

{ 

std::ifstream ifs; 

ifs.open(filePath, std::ios::in); 

 

if (!ifs.is_open()) 

{ 

OutputDebugString(_T("Can not load (settings.txt)")); 

return false; 

} 

 

CONTEXT_LUA_PARAMETERS.clear(); 

std::map<std::string, std::string> userLuaValues;   // settings 키 (예: IGNORE_SCALE_MINIMUM) -> 적힌 값 

std::vector<std::string> messages; 

 

std::string strLine; 

while (getline(ifs, strLine)) 

{ 

if (strLine.empty() || strLine[0] == '*') 

{ 

continue; 

} 

 

StringTokenizer tokenizer(strLine, " \t"); 

if (!tokenizer.hasMoreTokens()) 

{ 

continue; 

} 

const std::string token = tokenizer.nextToken(); 

const std::string value = tokenizer.hasMoreTokens() ? tokenizer.nextToken() : std::string(); 

 

// 피처 표시 목록 (OBJECT_SHOW_SETTING_S101_BEGIN ~ END) 은 LayerManager 가 따로 읽는다 

if (token.rfind("OBJECT_SHOW_SETTING", 0) == 0 && token.size() > 6 && token.compare(token.size() - 6, 6, "_BEGIN") == 0) 

{ 

while (getline(ifs, strLine) && strLine.find("OBJECT_SHOW_SETTING") == std::string::npos) 

{ 

} 

continue; 

} 

 

if (token == "DISPLAY_MODE")   // S-98 8.2.1: 0 = Display Base, 1 = Standard Display, 2 = All other information 

{ 

int mode = 0; 

if (ParseIndex(value, 2, mode)) 

{ 

DISPLAY_MODE = static_cast<GeoMetryLibrary::DisplayModeTable>(mode); 

} 

else 

{ 

messages.push_back("DISPLAY_MODE: '" + value + "' is not 0, 1 or 2 - " + std::to_string(static_cast<int>(DISPLAY_MODE)) + " is used"); 

} 

} 

else if (token == "PALETTE")   // S-98 13.1: 0 = Day, 1 = Dusk, 2 = Night 

{ 

int palette = 0; 

if (ParseIndex(value, 2, palette)) 

{ 

PALETTE = static_cast<GeoMetryLibrary::ColorTable>(palette); 

} 

else 

{ 

messages.push_back("PALETTE: '" + value + "' is not 0, 1 or 2 - " + std::to_string(static_cast<int>(PALETTE)) + " is used"); 

} 

} 

else if (token == "MM_TO_PIXELS")   // 현장 보정값 (S-98 9.2.2: 화면에서 CHKSYM01 이 5 mm x 5 mm 가 되는 픽셀/mm) 

{ 

char* end = nullptr; 

const double pixelsPerMm = std::strtod(value.c_str(), &end); 

if (!value.empty() && *end == '\0' && std::isfinite(pixelsPerMm) && pixelsPerMm > 0.0) 

{ 

MM_TO_PIXELS = pixelsPerMm; 

} 

else 

{ 

messages.push_back("MM_TO_PIXELS: '" + value + "' is not a positive number - " + std::to_string(MM_TO_PIXELS) + " is used"); 

} 

} 

else if (token == "DISPLAY_FONT_NAME") 

{ 

std::string name = RestOfLine(strLine, "DISPLAY_FONT_NAME"); 

if (name.size() >= 2 && name.front() == '"' && name.back() == '"') 

{ 

name = name.substr(1, name.size() - 2); 

} 

if (!name.empty()) 

{ 

DISPLAY_FONT_NAME = name; 

} 

} 

else if (token == "VIEWING_GROUP_LAYERS")   // S-100 Part 9 9-13.3.16 

{ 

VIEWING_GROUP_LAYERS.clear(); 

std::string list = RestOfLine(strLine, "VIEWING_GROUP_LAYERS"); 

std::replace(list.begin(), list.end(), ',', ' '); 

std::istringstream iss(list); 

std::string id; 

while (iss >> id) 

{ 

if (id != "none") 

{ 

VIEWING_GROUP_LAYERS.push_back(id); 

} 

} 

} 

else if (token == "FC_PATH" || token == "PC_PATH" || token == "CATALOG_PATH") 

{ 

// OpenPcFc 에서 이미 읽었음. 

} 

else   // 호스트 키가 아니면 PC context parameter 후보. 어느 parameter 인지는 PC 가 판단한다 

{ 

const std::string rest = RestOfLine(strLine, token);   // 값에 공백이 있을 수 있다 (예: PREFERRED_LANGUAGE eng, kor) 

if (!rest.empty()) 

{ 

userLuaValues[token] = rest; 

} 

} 

} 

 

 

// settings 키 정규화 (대소문자와 '_' 무시). 같은 parameter 를 두 번 쓰면 하나만 쓰고 알린다 

std::map<std::string, std::pair<std::string, std::string>> normalizedUserValues;   // 정규화된 키(옵션이름) -> (settings 상 키(옵션이름), 값) 

for (const auto& userLuaValue : userLuaValues) 

{ 

auto inserted = normalizedUserValues.emplace(NormalizeKey(userLuaValue.first), userLuaValue); 

if (!inserted.second) 

{ 

messages.push_back(userLuaValue.first + ": same parameter as " + inserted.first->second.first + " - ignored"); 

} 

} 

 

// S-100 Part 9 9-10.1: portrayal 전에 검사한다.  

// 데이터셋마다 다른 PC 를 쓰므로 (S-98 19.2) 설치된 PC 마다 그 PC 의 규칙으로 검사한다 

bool valid = !contexts.empty(); 

if (contexts.empty()) 

{ 

messages.push_back("no Portrayal Catalogue is installed - context parameters cannot be validated"); 

} 

 

std::set<std::string> matchedKeys;    

for (const auto& context : contexts) // 한 PC의 context 를 처리  

{ 

std::map<std::string, std::string> verifiedValues; 

std::vector<std::string> pcMessages; 

if (ValidateContextParameters(context.second, normalizedUserValues, verifiedValues, matchedKeys, pcMessages)) 

{ 

CONTEXT_LUA_PARAMETERS[context.second] = verifiedValues; 

} 

else 

{ 

valid = false; 

} 

for (const auto& message : pcMessages) 

{ 

messages.push_back("[" + context.first + "] " + message); 

} 

} 

 

// 어느 PC 에도 없는 키 (S-98 Annex A 9.2: settings 는 사용 중인 PC 들의 parameter 합집합이다. settings.txt 의 오타도 여기서 보여준다.) 

for (const auto& entry : normalizedUserValues) 

{ 

if (matchedKeys.count(entry.first) == 0) 

{ 

messages.push_back(entry.second.first + ": not defined in any installed Portrayal Catalogue - ignored"); 

} 

} 

 

for (const auto& message : messages) 

{ 

OutputDebugStringA(("[S101] settings.txt: " + message + "\n").c_str()); 

} 

if (!valid) 

{ 

CONTEXT_LUA_PARAMETERS.clear();   // 9-10.1: 검증에 실패하면 portrayal 을 하지 않는다 

} 

return valid; 

} 

 
