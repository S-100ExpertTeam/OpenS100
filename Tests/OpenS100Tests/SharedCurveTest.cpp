// Which curves are one curve of the dataset (SCurve::GetSharedID), and the suppression of the
// lines that are drawn along them by more than one feature (s100::render::SuppressSharedCurves).
#include <gtest/gtest.h>
#include <pugixml.hpp>

#include "../GeoMetryLibrary/GeoPoint.h"
#include "DrawingOrder.h"
#include "DrawingSet.h"
#include "GF_FeatureType.h"
#include "GM_Curve.h"
#include "S10XGML.h"
#include "SCurve.h"
#include "SENC_LineInstruction.h"

#include <memory>
#include <set>
#include <vector>

namespace
{
	// Features with a curve each, and line instructions on them in a drawing set.
	struct Lines
	{
		std::vector<std::unique_ptr<GF::FeatureType>> features;
		std::vector<std::unique_ptr<SENC_LineInstruction>> instructions;
		// A drawing set is six lists for each of a hundred priorities: not for the stack.
		std::unique_ptr<DrawingSet> set = std::make_unique<DrawingSet>();
		std::set<int> priorities;

		// A feature with a curve that has the record identifier and the shared identifier given.
		SCurve* Feature(int rcid, int sharedID)
		{
			auto curve = new SCurve();
			curve->Init(2);
			curve->Set(0, 0, 0);
			curve->Set(1, 1, 1);
			if (rcid != 0)
			{
				curve->SetRCID(rcid);
			}
			if (sharedID != 0)
			{
				curve->SetSharedID(sharedID);
			}
			features.push_back(std::make_unique<GF::FeatureType>());
			features.back()->SetGeometry(curve);   // the feature owns it
			return curve;
		}

		void Instruction(int feature, int priority)
		{
			instructions.push_back(std::make_unique<SENC_LineInstruction>());
			instructions.back()->fr = features[feature].get();
			set->GetLineList(priority)->push_back(instructions.back().get());
			priorities.insert(priority);
		}

		void Suppress()
		{
			s100::render::SuppressSharedCurves(priorities, *set);
		}
	};
}

TEST(SharedCurve, TheCurveOfTheLowerPriorityIsSuppressed)
{
	Lines lines;
	SCurve* low = lines.Feature(0, 7);
	SCurve* high = lines.Feature(0, 7);
	SCurve* other = lines.Feature(0, 8);
	lines.Instruction(0, 3);
	lines.Instruction(1, 5);
	lines.Instruction(2, 3);
	lines.Suppress();

	EXPECT_TRUE(low->GetSuppress());
	EXPECT_FALSE(high->GetSuppress());
	EXPECT_FALSE(other->GetSuppress());
}

TEST(SharedCurve, TheRecordIdentifierTellsTheCurvesOfAnIso8211Dataset)
{
	Lines lines;
	SCurve* low = lines.Feature(12, 0);
	SCurve* high = lines.Feature(12, 0);
	SCurve* other = lines.Feature(13, 0);
	EXPECT_EQ(low->GetSharedID(), 12);
	lines.Instruction(0, 3);
	lines.Instruction(1, 5);
	lines.Instruction(2, 3);
	lines.Suppress();

	EXPECT_TRUE(low->GetSuppress());
	EXPECT_FALSE(high->GetSuppress());
	EXPECT_FALSE(other->GetSuppress());
}

// The curves of a GML dataset had no identifier, and every one after the first was taken for
// the first again: suppression was kept to S-101 by the product number instead.
TEST(SharedCurve, ACurveWithNoIdentifierIsSharedWithNone)
{
	Lines lines;
	SCurve* first = lines.Feature(0, 0);
	SCurve* second = lines.Feature(0, 0);
	EXPECT_EQ(first->GetSharedID(), 0);
	lines.Instruction(0, 5);
	lines.Instruction(1, 3);
	lines.Suppress();

	EXPECT_FALSE(first->GetSuppress());
	EXPECT_FALSE(second->GetSuppress());
}

TEST(SharedCurve, TwoInstructionsOfOneFeatureBothDrawItsCurve)
{
	Lines lines;
	SCurve* curve = lines.Feature(0, 7);
	lines.Instruction(0, 5);
	lines.Instruction(0, 3);
	lines.Suppress();

	EXPECT_FALSE(curve->GetSuppress());
}

TEST(SharedCurve, WhatAnEarlierFrameSuppressedIsDrawnWhenItIsAlone)
{
	Lines lines;
	SCurve* low = lines.Feature(0, 7);
	lines.Feature(0, 7);
	lines.Instruction(0, 3);
	lines.Instruction(1, 5);
	lines.Suppress();
	ASSERT_TRUE(low->GetSuppress());

	// The next frame has the feature of the lower priority only.
	lines.set->Init();
	lines.priorities.clear();
	lines.Instruction(0, 3);
	lines.Suppress();
	EXPECT_FALSE(low->GetSuppress());
}

// The features of a GML dataset that refer to one Curve element (xlink:href) have the same
// curve; a Curve element of its own gml:id is another curve, and one with no gml:id is shared
// with none.
TEST(SharedCurve, TheFeaturesThatReferToOneGmlCurveShareIt)
{
	S10XGML gml;
	const std::string gmlPrefix = "gml";
	gml.s100namespace.namespace_gml = gmlPrefix;   // what opening a dataset reads from its root

	auto curveXml = [&](const std::string& id, const std::string& positions) {
		return "<" + gmlPrefix + ":Curve" + (id.empty() ? "" : " " + gmlPrefix + ":id=\"" + id + "\"") + "><" + gmlPrefix
			+ ":segments><" + gmlPrefix + ":LineStringSegment><" + gmlPrefix + ":posList>" + positions + "</" + gmlPrefix
			+ ":posList></" + gmlPrefix + ":LineStringSegment></" + gmlPrefix + ":segments></" + gmlPrefix + ":Curve>";
	};
	pugi::xml_document document;
	ASSERT_TRUE(document.load_string(("<root>" + curveXml("C1", "126 36 127 37") + curveXml("C2", "126 36 127 37")
		+ curveXml("", "126 36 127 37") + "</root>").c_str()));

	std::vector<GM::Curve*> read;
	for (pugi::xml_node node : document.child("root").children())
	{
		GM::Curve* curve = gml.ReadCurve(node);
		ASSERT_NE(curve, nullptr);
		read.push_back(curve);
		gml.AddGeometry(curve);   // the dataset owns it
	}
	EXPECT_EQ(read[0]->sourceID, "C1");
	EXPECT_EQ(read[1]->sourceID, "C2");
	EXPECT_TRUE(read[2]->sourceID.empty());

	// A copy under another identifier, as an orientable curve that refers to C1 is read.
	auto orientable = new GM::Curve(*read[0]);
	orientable->SetID("O1");
	gml.AddGeometry(orientable);
	EXPECT_EQ(orientable->sourceID, "C1");

	for (const char* geometryID : { "C1", "C1", "O1", "C2", "" })
	{
		auto feature = new GF::FeatureType();   // the dataset owns it
		feature->SetGeometryID(geometryID);
		gml.features.push_back(feature);
	}
	gml.SetGeometry();

	std::vector<int> shared;
	for (GF::FeatureType* feature : gml.features)
	{
		auto curve = dynamic_cast<SCurve*>(feature->GetGeometry());
		ASSERT_NE(curve, nullptr);
		shared.push_back(curve->GetSharedID());
	}
	EXPECT_NE(shared[0], 0);
	EXPECT_EQ(shared[1], shared[0]);
	EXPECT_EQ(shared[2], shared[0]);
	EXPECT_NE(shared[3], 0);
	EXPECT_NE(shared[3], shared[0]);
	EXPECT_EQ(shared[4], 0);
}
