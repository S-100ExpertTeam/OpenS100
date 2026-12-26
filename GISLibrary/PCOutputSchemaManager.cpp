#include "stdafx.h"

#include "PCOutputSchemaManager.h"
#include "S101Cell.h"

#include "R_FeatureRecord.h"
#include "S100Layer.h"
#include "SENC_CommonFuc.h"
#include "SENC_LineStyle.h"
#include "SENC_ColorFill.h"
#include "SENC_AreaFillReference.h"
#include "SENC_SymbolFill.h"
#include "SENC_pixmapFill.h"
#include "SENC_HatchFill.h"
#include "SENC_SpatialReference.h"
#include "SENC_DisplayList.h"
#include "S98Interoperability.h"
#include "SENC_Instruction.h"
#include "SENC_NullInstruction.h"
#include "SENC_PointInstruction.h"
#include "SENC_LineInstruction.h"
#include "SENC_AreaInstruction.h"
#include "SENC_TextInstruction.h"
#include "SENC_AugmentedRay.h"
#include "SENC_AugmentedPath.h"
#include "SENC_AlertReference.h"
#include "SENC_ArcByRadius.h"
#include "SPoint.h"
#include "SCoverage.h"

#include "../PortrayalCatalogue/S100_ColorFill.h"
#include "../PortrayalCatalogue/S100_AreaFillReference.h"
#include "../PortrayalCatalogue/PortrayalCatalogue.h"
#include "../PortrayalCatalogue/S100_DisplayList.h"
#include "../PortrayalCatalogue/S100_NullInstruction.h"
#include "../PortrayalCatalogue/S100_PointInstruction.h"
#include "../PortrayalCatalogue/S100_LineInstruction.h"
#include "../PortrayalCatalogue/S100_AreaInstruction.h"
#include "../PortrayalCatalogue/S100_TextInstruction.h"
#include "../PortrayalCatalogue/S100_AugmentedRay.h"
#include "../PortrayalCatalogue/S100_AlertReference.h"

#include "../LatLonUtility/LatLonUtility.h"
#include "../LatLonUtility/cpp_util.h"

#include "../GeoMetryLibrary/GeoCommonFuc.h"

#include <pugixml.hpp>


PCOutputSchemaManager::PCOutputSchemaManager()
{
	displayList = new S100_DisplayList();
	displayListSENC = new SENC_DisplayList();
}

PCOutputSchemaManager::~PCOutputSchemaManager()
{
	delete displayList;
	displayList = nullptr;

	delete displayListSENC;
	displayListSENC = nullptr;
}

void PCOutputSchemaManager::GenerateSENCAlertInstruction(S101Cell* /*cell*/, PortrayalCatalogue* /*pc*/)
{
	// Don't run until the model of drawingCommands is completed

}

void PCOutputSchemaManager::InitDisplayList()
{
	delete displayList;
	displayList = nullptr;
}

void PCOutputSchemaManager::GenerateSENCInstruction(S100SpatialObject* s100so, PortrayalCatalogue* pc)
{
	if (nullptr == displayListSENC)
	{
		displayListSENC = new SENC_DisplayList();
	}

	auto displayInstructions = displayList->GetDisplayInstructions();

 	for (auto itor = displayInstructions.begin();
		itor != displayInstructions.end();
		itor++)
	{
		S100_Instruction* it = *itor;

		/*
		*  Type Of Instruction
		*  0 : Null Instruction
		*  1 : Point Instruction
		*  2 : Line Instruction
		*  3 : Area Instruction
		** 4 : Coverage Instruction
		*  5 : Text Instruction
		** 6 : Augmented Point
		*  7 : Augmented Ray
		*  8 : Augmented Path
		** 9 : Augmented Area
		*/
		SENC_Instruction* sit = nullptr;

		sit = SENC_Instruction::S1002SENC(it, pc, this, s100so);
		auto featureID = it->GetFeatureReference();
		auto featureType = s100so->GetFeatureType(featureID);

		if ((sit) &&
			(featureType))
		{
			displayListSENC->AddInstruction(sit);			
			sit->fr = featureType;
			// The feature code, for drawing that depends on it (S-98 D-1 depth suppression).
			sit->code = s100so->GetFeatureTypeCodeByID(featureID);
		}
	}

	// The interoperability catalogue in use changes the list it is given (S-98).
	if (auto interoperability = S100::S98Interoperability::Active())
	{
		interoperability->Apply(*displayListSENC, S100::S98Interoperability::ProductName(s100so->GetProductNumber()));
	}
}

void PCOutputSchemaManager::GetSENCFromS100Common(S100_Instruction* tp, SENC_Instruction* si)
{
	si->displayPlane = tp->GetDisplayPlane().compare("UNDERRADAR") == 0 ? 0 : 1;
	si->drawingPriority = tp->GetDrawingProiority();
	si->addVewingGroup(static_cast<int>(std::wcstol(tp->GetViewingGroupW(0).c_str(), nullptr, 10)));
	si->featureReference = tp->GetFeatureReference();
	si->scaleMinimum = tp->GetScaleMinimum();
	si->scaleMaximum = tp->GetScaleMaximum();

	// When what the rule draws is in force (date-dependent features).
	for (const S100_TM_Period& period : tp->getTimeValid())
	{
		si->addTimeValid(period);
	}

	// The alert the rule flagged what it draws with.
	if (tp->hasAlertReference())
	{
		auto flagged = tp->getAlertReference();
		SENC_AlertReference alertReference;
		alertReference.setReference(flagged.getReference());
		if (auto plan = flagged.getPlan(); plan && !plan->empty())
		{
			alertReference.setPlan(*plan);
		}
		if (auto monitor = flagged.getMonitor(); monitor && !monitor->empty())
		{
			alertReference.setMonitoring(*monitor);
		}
		si->setAlertReference(alertReference);
	}

	auto spatialReference = tp->GetSpatialReference();
	for (auto itor = spatialReference.begin(); itor != spatialReference.end(); itor++)
	{
		S100_SpatialReference* sr = *itor;
		SENC_SpatialReference* ssr = new SENC_SpatialReference();

		auto reference = sr->GetReference();

		// split reference by '|'
		std::vector<std::string_view> element;
		LatLonUtility::Split(reference, "|", element);

		if (element.size() >= 2)
		{
			auto spatialType = pugi::as_wide(std::string(element[0]));
			ssr->SetRCNM(spatialType);

			// string to int
			ssr->reference = cpp_util::stoi(std::string(element[1]));
		}
		
		//ssr->SetRCNM(sr->GetType());
		//ssr->reference = static_cast<int>(std::wcstol(sr->GetReference().c_str(), nullptr, 10));
		ssr->bForward = sr->isForward();

		si->spatialReference.push_back(ssr);
	}
}
