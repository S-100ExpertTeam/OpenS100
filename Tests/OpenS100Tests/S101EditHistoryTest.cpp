// What is done to the records of an S-101 cell is taken back and done again, down to the file the
// cell is written to (S101EditHistory).
#include <gtest/gtest.h>

#include "TestPaths.h"

#include "FeatureCatalogue.h"
#include "R_FeatureRecord.h"
#include "R_InformationRecord.h"
#include "S100Layer.h"
#include "S101Cell.h"
#include "S101Creator.h"
#include "S101EditHistory.h"
#include "S101VertexEditor.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>

namespace
{
	std::string written(S101Cell& cell)
	{
		const auto file = testpaths::tempDir() / "edit_history.000";
		EXPECT_TRUE(cell.Save(file.wstring()));
		std::ifstream in(file, std::ios::binary);
		return { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
	}
}

TEST(S101EditHistory, EveryStepIsUndoneAndRedone)
{
	FeatureCatalogue fc;
	ASSERT_TRUE(fc.Read((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").wstring()));
	S101Creator creator;
	std::unique_ptr<S100Layer> layer(creator.CreateLayer(std::wstring(L"101XX00EDIT.000"), &fc, nullptr));
	ASSERT_NE(layer, nullptr);
	S101Cell& cell = *creator.enc;
	S101EditHistory history(&cell);

	std::vector<std::string> states{ written(cell) };
	const auto step = [&](auto&& edit) {
		history.Begin();
		edit();
		EXPECT_TRUE(history.End());
		states.push_back(written(cell));
		EXPECT_NE(states.back(), states[states.size() - 2]) << "step " << states.size() - 1;
	};

	int area = 0, buoy = 0, note = 0;
	step([&] {
		auto* feature = creator.AddFeature(std::string("DepthArea"));
		ASSERT_TRUE(creator.SetSurfaceGeometry(feature, { { 126.0, 35.0 }, { 126.2, 35.0 }, { 126.2, 35.2 }, { 126.0, 35.2 } }));
		area = feature->GetRCID();
	});
	step([&] {
		auto* feature = creator.AddFeature(std::string("Obstruction"));
		ASSERT_TRUE(creator.SetPointGeometry(feature, { 126.1, 35.1 }));
		buoy = feature->GetRCID();
	});
	const auto featureOf = [&cell](int id) { return cell.GetFeatureRecord(static_cast<std::int64_t>(RecordName(100, id).GetName())); };
	step([&] {
		auto* information = creator.AddInformation(std::string("NauticalInformation"));
		note = information->GetRCID();
		auto* feature = featureOf(buoy);
		history.Touch(feature);
		const auto choices = creator.GetAssociationChoices(feature, information);
		ASSERT_FALSE(choices.empty());
		ASSERT_NE(creator.AddInformationAssociation(feature, information, choices.front()), nullptr);
	});
	step([&] {
		const auto vertex = S101VertexEditor(&cell).Vertices(featureOf(area)).at(1);
		history.TouchSpatial(static_cast<std::int64_t>(RecordName(vertex.ref.rcnm, vertex.ref.rcid).GetName()));
		ASSERT_TRUE(S101VertexEditor(&cell).Move(vertex.ref, 126.3, 34.9));
	});
	EXPECT_EQ(history.Changed(), std::vector<int>{ area });
	step([&] {
		history.Touch(cell.GetInformationRecord(static_cast<std::int64_t>(RecordName(150, note).GetName())), true);
		ASSERT_TRUE(creator.DeleteInformation(note));
	});
	step([&] {
		history.Touch(featureOf(area), true);
		ASSERT_TRUE(creator.DeleteFeature(area));
	});

	for (std::size_t i = states.size() - 1; i-- > 0;)
	{
		ASSERT_TRUE(history.Undo());
		EXPECT_EQ(written(cell), states[i]) << "undone to step " << i;
	}
	EXPECT_FALSE(history.Undo());
	for (std::size_t i = 1; i < states.size(); i++)
	{
		ASSERT_TRUE(history.Redo());
		EXPECT_EQ(written(cell), states[i]) << "done again to step " << i;
	}
	EXPECT_FALSE(history.Redo());

	// Edits within an edit are one step, and one that is cancelled leaves nothing.
	history.Begin();
	history.Begin();
	creator.AddFeature(std::string("DepthArea"));
	EXPECT_FALSE(history.End());
	history.Touch(featureOf(buoy), true);
	creator.DeleteFeature(buoy);
	history.Cancel();
	EXPECT_EQ(written(cell), states.back());
	EXPECT_EQ(history.UndoCount(), states.size() - 1);
}
