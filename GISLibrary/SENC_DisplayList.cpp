#include "stdafx.h" 

#include "SENC_DisplayList.h" 

#include "LayerManager.h" 

#include "R_FeatureRecord.h" 

#include "SENC_Instruction.h" 

#include "SENC_NullInstruction.h" 

#include "SENC_PointInstruction.h" 

#include "SENC_LineInstruction.h" 

#include "SENC_TextInstruction.h" 

#include "SENC_AreaInstruction.h" 

#include "SENC_AugmentedRay.h" 

#include "SENC_AugmentedPath.h" 

#include "SENC_AlertReference.h" 

#include "GISLibrary.h" 

#include "SGeometry.h" 

 

#include "../GeoMetryLibrary/Scaler.h" 

#include "../GeoMetryLibrary/ENCCommon.h" 

#include "../FeatureCatalog/FeatureCatalogue.h" 

#include "../PortrayalCatalogue/InstructionType.h" 

 

SENC_DisplayList::SENC_DisplayList() 

{ 

 

} 

 

SENC_DisplayList::~SENC_DisplayList() 

{ 

for (auto itor = displayInstructions.begin(); itor != displayInstructions.end(); itor++) 

{ 

SENC_Instruction* it = itor->second; 

 

/* 

*  Type Of Instruction 

*  0 : Null Instruction 

*  1 : Point Instruction 

*  2 : Line Instruction 

*  3 : Area Instruction 

** 4 : Coverage Instruction 

*  5 : Text Instruction 

** 6 : Augmented Point 

** 7 : Augmented Ray 

** 8 : Augmented Path 

** 9 : Augmented Area 

*/ 

switch (it->type) 

{ 

case InstructionType::Null:  

delete (SENC_NullInstruction*)it; 

break; 

case InstructionType::Point: 

delete (SENC_PointInstruction*)it; 

break; 

case InstructionType::Line: 

delete (SENC_LineInstruction*)it; 

break; 

case InstructionType::Area: 

delete (SENC_AreaInstruction*)it; 

break; 

case InstructionType::Text: 

delete (SENC_TextInstruction*)it; 

break; 

case InstructionType::AugmentedRay: 

delete (SENC_AugmentedRay*)it; 

break; 

case InstructionType::AugmentedPath: 

delete (SENC_AugmentedPath*)it; 

break; 

} 

} 

displayInstructions.clear(); 

for (auto itor = alertInstructions.begin(); itor != alertInstructions.end(); itor++) 

{ 

delete (SENC_AlertReference*)itor->second; 

} 

alertInstructions.clear(); 

} 

 

//9-11.1.3 "filter on the list of drawing instructions" 

void SENC_DisplayList::GetDrawingInstruction( 

int priority, int type, int currentScale, Scaler* scaler, std::list<SENC_Instruction*>& itList, PortrayalCatalogue* pc) 

{ 

itList.clear(); 

 

SENC_Instruction* instruction = nullptr; 

auto startIndex = displayInstructions.lower_bound(GetKey(priority, type)); 

auto lastIndex = displayInstructions.upper_bound(GetKey(priority, type)); 

 

// 이 PC 의 필터 (S-100 Part 9 9-11.1.3). 루프 밖에서 한 번만 얻는다. 

const Portrayal::ViewingGroupFilter* vgFilter = pc ? &pc->GetViewingGroupFilter() : nullptr; 

 

for (auto i = startIndex; 

i != lastIndex; 

i++) 

{ 

instruction = i->second; 

 

if (!instruction->isViewingGroupEnabled(vgFilter))   // 9-11.1.3 

{ 

continue; 

} 

 

// ==== GetPortrayedMBR 을 사용하는 피처잘림 현상제거 방법 ==== 

//MBR portrayedMBR = instruction->GetPortrayedMBR(scaler, pc); // 기존 : auto geom = instruction->fr->GetGeometry(); 호출 후 CheckOverlap 의 두 번재 인자로 geom->m_mbr 사용 

// 

// 정밀 MBR 산출에 실패하면 원본 OpenS100.exe와 동일하게 geometry MBR로 폴백한다. 

// (기본 생성된 MBR은 xmin=DBL_MAX/xmax=-DBL_MAX라 CheckOverlap이 항상 false → 피처가 조용히 사라진다) 

//if (portrayedMBR.IsEmpty()) 

//{ 

// auto geom = instruction->fr ? instruction->fr->GetGeometry() : nullptr; 

// if (geom == nullptr) 

// { 

// continue; 

// } 

// portrayedMBR = geom->m_mbr; 

//} 

// 

//if (ENCCommon::APPLY_SCALE_MIN == TRUE) { 

// if ((instruction->scaleMinimum == 0 || currentScale <= (int)instruction->scaleMinimum) && 

// (instruction->scaleMaximum == 0 || currentScale >= (int)instruction->scaleMaximum) && 

// (MBR::CheckOverlap(scaler->GetMap(), portrayedMBR)))  

// { 

// itList.push_back(instruction); 

// } 

//} 

//else { 

// // 텍스트, 등대, 심볼 등 각각 자기 물리적 한계점까지를 비교하여 정확히 판정 

// if (MBR::CheckOverlap(scaler->GetMap(), portrayedMBR)) { 

// itList.push_back(instruction); 

// } 

//} 

 

auto geom = instruction->fr->GetGeometry(); 

 

if (geom) 

{ 

// scaleMaximum 은 IgnoreScaleMinimum 과 무관하게 항상 적용 (S-100 Part 9 11.2.2, PC main.lua) 

const bool scaleMinOk = instruction->scaleMinimum == 0 || currentScale <= (int)instruction->scaleMinimum;   // S-98 11.8: Lua 가 낸 scaleMinimum 만 적용 

const bool scaleMaxOk = instruction->scaleMaximum == 0 || currentScale >= (int)instruction->scaleMaximum; 

if (scaleMinOk && scaleMaxOk && MBR::CheckOverlap(scaler->GetMap(), geom->m_mbr)) 

{ 

itList.push_back(instruction); 

} 

} 

 

} 

} 

 

 

void SENC_DisplayList::ChangePallete(PortrayalCatalogue *pc) 

{ 

for (auto i = displayInstructions.begin(); i != displayInstructions.end(); i++) 

{ 

i->second->ChangePallete(pc); 

} 

} 

 

void SENC_DisplayList::AddInstruction(SENC_Instruction* value) 

{ 

/* 

* Type Of Instruction : InstructionType.h 

*/ 

displayInstructions.insert({ GetKey(value->drawingPriority, value->type), value}); 

} 

 

void SENC_DisplayList::AddAlertIndication(SENC_Instruction* value) 

{ 

/* 

* Type Of Instruction : InstructionType.h 

*/ 

 

if (alertInstructions.find(value->fr->GetID()) == alertInstructions.end()) 

{ 

alertInstructions.insert({ value->fr->GetID(), (SENC_AlertReference*)value}); 

} 

else 

{ 

delete (SENC_AlertReference*)value; 

} 

} 

 

int SENC_DisplayList::GetType(int type) 

{ 

if (type == 3) 

{ 

return 0; 

} 

else if (type == 2) 

{ 

return 1; 

} 

else if (type == 1) 

{ 

return 2; 

} 

else if (type == 7) 

{ 

return 3; 

} 

else if (type == 8) 

{ 

return 4; 

} 

else if (type == 5) 

{ 

return 5; 

} 

 

return 10; 

} 

 

__int64 SENC_DisplayList::GetKey(int priority, int type) 

{ 

return ((__int64)priority) << 32 | GetType(type); 

} 

 

 
