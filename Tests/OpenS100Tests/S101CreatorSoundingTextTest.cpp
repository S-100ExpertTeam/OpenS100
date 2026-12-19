// Soundings read from text (XyzReader) and made a Sounding feature, and the TextPlacement
// feature of a feature (S101Creator).
#include <gtest/gtest.h>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "TestPaths.h"
#include "FeatureCatalogue.h"
#include "S101Cell.h"
#include "S101Creator.h"
#include "S101VertexEditor.h"
#include "XyzReader.h"
#include "R_FeatureRecord.h"
#include "R_MultiPointRecord.h"
#include "ATTR.h"
#include "F_C3IL.h"
#include "C3IL.h"
#include "F_FASC.h"
#include "F_SPAS.h"
#include "SPAS.h"
#include "RecordName.h"
#include "SMultiPoint.h"

namespace
{
	using Position = S101Creator::Position;

	GISLibrary::XyzResult Read(const std::string& text, GISLibrary::XyzOrder order = GISLibrary::XyzOrder::LonLatDepth)
	{
		std::istringstream stream(text);
		return GISLibrary::ReadXyz(stream, order);
	}
}

TEST(XyzReader, ReadsDegreesInTheOrderAskedFor)
{
	auto result = Read("129.5 35.25 12.3\n-70.5,-33.1;8\n");
	ASSERT_EQ(result.points.size(), 2u);
	EXPECT_EQ(result.skipped, 0u);
	EXPECT_DOUBLE_EQ(result.points[0].lon, 129.5);
	EXPECT_DOUBLE_EQ(result.points[0].lat, 35.25);
	EXPECT_DOUBLE_EQ(result.points[0].depth, 12.3);
	EXPECT_DOUBLE_EQ(result.points[1].lon, -70.5);
	EXPECT_DOUBLE_EQ(result.points[1].lat, -33.1);
	EXPECT_DOUBLE_EQ(result.points[1].depth, 8);

	result = Read("35.25\t129.5\t12.3\r\n", GISLibrary::XyzOrder::LatLonDepth);
	ASSERT_EQ(result.points.size(), 1u);
	EXPECT_DOUBLE_EQ(result.points[0].lon, 129.5);
	EXPECT_DOUBLE_EQ(result.points[0].lat, 35.25);
}

TEST(XyzReader, ReadsDegreesMinutesAndSecondsWithTheirHemisphere)
{
	// The letters say which is the latitude, whatever the order asked for.
	auto result = Read("34-30-15N 129-05E 20.5\n129-05-30W 34-30S 7\n");
	ASSERT_EQ(result.points.size(), 2u);
	EXPECT_NEAR(result.points[0].lat, 34.0 + 30.0 / 60 + 15.0 / 3600, 1e-12);
	EXPECT_NEAR(result.points[0].lon, 129.0 + 5.0 / 60, 1e-12);
	EXPECT_NEAR(result.points[1].lon, -(129.0 + 5.0 / 60 + 30.0 / 3600), 1e-12);
	EXPECT_NEAR(result.points[1].lat, -34.5, 1e-12);

	// Without letters the order holds.
	result = Read("34-30 129-05 3\n", GISLibrary::XyzOrder::LatLonDepth);
	ASSERT_EQ(result.points.size(), 1u);
	EXPECT_NEAR(result.points[0].lat, 34.5, 1e-12);
}

TEST(XyzReader, PassesOverWhatIsNoSounding)
{
	const auto result = Read(
		"\xEF\xBB\xBF# soundings of the survey\n"
		"\n"
		"// lon lat depth\n"
		"lon lat depth\n"        // a heading
		"129.5 35.25\n"          // no depth
		"229.5 35.25 4\n"        // off the earth
		"34-30N 35-10N 4\n"      // two latitudes
		"34-70N 129-05E 4\n"     // seventy minutes
		"129.5 35.25 4\n");
	EXPECT_EQ(result.points.size(), 1u);
	EXPECT_EQ(result.skipped, 5u);
}

TEST(XyzReader, ReadsAFile)
{
	const auto path = testpaths::tempDir() / "soundings.xyz";
	{
		std::ofstream file(path);
		file << "129.5 35.25 12.3\n129.6 35.3 14\n";
	}
	EXPECT_EQ(GISLibrary::ReadXyzFile(path).points.size(), 2u);
	EXPECT_TRUE(GISLibrary::ReadXyzFile(testpaths::tempDir() / "none.xyz").points.empty());
}

class S101CreatorSoundingText : public ::testing::Test
{
protected:
	void SetUp() override
	{
		cellPath = testpaths::korS101Cell().parent_path().parent_path() / "101KR005G3E12" / "101KR005G3E12.000";
		if (!std::filesystem::exists(cellPath))
		{
			GTEST_SKIP() << "reference cell not found: " << cellPath;
		}
		auto fcPath = testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml";
		ASSERT_TRUE(fc.Read(fcPath.string()));
		ASSERT_TRUE(cell.Open(cellPath.wstring()));
		creator.Set(&fc, &cell);
	}

	std::wstring CodeOf(R_FeatureRecord* feature)
	{
		return std::wstring(cell.m_dsgir.GetFeatureCode(feature->GetNumericCode()));
	}

	// A feature of the cell that may be given a text placement, made of such a record.
	R_FeatureRecord* Placeable(int rcnm)
	{
		for (auto feature : cell.GetVecFeature())
		{
			if (!feature->m_spas.empty() && feature->GetSPASRCNM() == rcnm && creator.CanAddTextPlacement(feature))
			{
				return feature;
			}
		}
		return nullptr;
	}

	bool HasTextAssociationTo(R_FeatureRecord* from, R_FeatureRecord* to)
	{
		const int association = cell.m_dsgir.GetFeatureAssociationCode(std::wstring(L"TextAssociation"));
		for (auto fasc : from->m_fasc)
		{
			if (fasc->m_nfac == association && fasc->m_name.GetName() == to->GetRecordName().GetName())
			{
				return true;
			}
		}
		return false;
	}

	std::filesystem::path cellPath;
	FeatureCatalogue fc;
	S101Cell cell{ &fc };
	S101Creator creator;
};

TEST_F(S101CreatorSoundingText, SoundingsBecomeOneSoundingFeature)
{
	EXPECT_EQ(creator.AddSoundings({}), nullptr);

	const auto features = cell.GetFeatureCount();
	EXPECT_EQ(creator.AddSoundings({ { 131.0, 37.0, 5 }, { 231.0, 37.0, 5 } }), nullptr);
	EXPECT_EQ(cell.GetFeatureCount(), features);

	auto feature = creator.AddSoundings({ { 131.0, 37.0, 12.5 }, { 131.1, 37.1, 7.25 }, { 131.2, 37.2, 30 } });
	ASSERT_NE(feature, nullptr);
	EXPECT_EQ(cell.GetFeatureCount(), features + 1);
	EXPECT_EQ(CodeOf(feature), L"Sounding");
	EXPECT_EQ(feature->GetSPASRCNM(), 115);

	auto geometry = dynamic_cast<SMultiPoint*>(feature->geometry);
	ASSERT_NE(geometry, nullptr);
	EXPECT_EQ(geometry->GetNumPoints(), 3);

	auto out = testpaths::tempDir() / "soundings" / cellPath.filename();
	std::filesystem::create_directories(out.parent_path());
	ASSERT_TRUE(cell.SaveAsENC(out.wstring()));

	S101Cell again(&fc);
	ASSERT_TRUE(again.Open(out.wstring()));
	auto read = again.GetFeatureRecord((std::int64_t)feature->GetRecordName().GetName());
	ASSERT_NE(read, nullptr);
	auto record = again.GetMultiPointRecord(read->GetSPAS()->m_name.GetName());
	ASSERT_NE(record, nullptr);
	ASSERT_EQ(record->m_c3il.size(), 1u);
	std::vector<int> depths;
	for (auto c : record->m_c3il.front()->m_arr)
	{
		depths.push_back(c->m_zcoo);
	}
	const int cmfz = again.GetCMFZ();
	EXPECT_EQ(depths, (std::vector<int>{ (int)std::llround(12.5 * cmfz), (int)std::llround(7.25 * cmfz), 30 * cmfz }));
}

TEST_F(S101CreatorSoundingText, APointFeatureGetsItsTextPlacementWhereItIs)
{
	auto feature = Placeable(110);
	ASSERT_NE(feature, nullptr);
	EXPECT_EQ(creator.GetTextPlacement(feature), nullptr);

	const auto features = cell.GetFeatureCount();
	auto text = creator.AddTextPlacement(feature);
	ASSERT_NE(text, nullptr);
	EXPECT_EQ(cell.GetFeatureCount(), features + 1);
	EXPECT_EQ(CodeOf(text), L"TextPlacement");
	EXPECT_EQ(feature->m_foid.AGEN, text->m_foid.AGEN);

	// At the place of the feature, of a point record of its own.
	S101VertexEditor editor(&cell);
	const auto at = editor.Vertices(feature);
	const auto placed = editor.Vertices(text);
	ASSERT_EQ(at.size(), 1u);
	ASSERT_EQ(placed.size(), 1u);
	EXPECT_NEAR(placed[0].lon, at[0].lon, 1e-7);
	EXPECT_NEAR(placed[0].lat, at[0].lat, 1e-7);
	EXPECT_NE(text->GetSPAS()->m_name.GetName(), feature->GetSPAS()->m_name.GetName());

	EXPECT_TRUE(HasTextAssociationTo(feature, text));
	EXPECT_EQ(creator.GetTextPlacement(feature), text);

	const int textType = cell.m_dsgir.GetAttributeCode(std::wstring(L"textType"));
	const auto attributes = text->GetRootAttributes(textType);
	ASSERT_EQ(attributes.size(), 1u);
	EXPECT_EQ(std::wstring(attributes.front()->m_atvl), L"1");

	// One is enough; and a text placement has none of its own.
	EXPECT_FALSE(creator.CanAddTextPlacement(feature));
	EXPECT_EQ(creator.AddTextPlacement(feature), nullptr);
	EXPECT_FALSE(creator.CanAddTextPlacement(text));
	EXPECT_EQ(cell.GetFeatureCount(), features + 1);

	// Deleted, the feature may have another.
	ASSERT_TRUE(creator.DeleteFeature(text->GetRCID()));
	EXPECT_EQ(creator.GetTextPlacement(feature), nullptr);
	EXPECT_TRUE(creator.CanAddTextPlacement(feature));
}

TEST_F(S101CreatorSoundingText, ATextPlacementIsPutWhereAsked)
{
	auto feature = Placeable(130);
	if (feature == nullptr)
	{
		feature = Placeable(120);
	}
	ASSERT_NE(feature, nullptr);

	// Without a place: in the middle of the vertices of the feature.
	S101VertexEditor editor(&cell);
	const auto vertices = editor.Vertices(feature);
	ASSERT_FALSE(vertices.empty());
	double lon = 0;
	double lat = 0;
	for (const auto& vertex : vertices)
	{
		lon += vertex.lon / (double)vertices.size();
		lat += vertex.lat / (double)vertices.size();
	}
	auto text = creator.AddTextPlacement(feature);
	ASSERT_NE(text, nullptr);
	auto placed = editor.Vertices(text);
	ASSERT_EQ(placed.size(), 1u);
	EXPECT_NEAR(placed[0].lon, lon, 1e-6);
	EXPECT_NEAR(placed[0].lat, lat, 1e-6);
	ASSERT_TRUE(creator.DeleteFeature(text->GetRCID()));

	const Position at{ vertices[0].lon + 0.01, vertices[0].lat - 0.01 };
	EXPECT_EQ(creator.AddTextPlacement(feature, nullptr, 2) != nullptr, true);
	ASSERT_TRUE(creator.DeleteFeature(creator.GetTextPlacement(feature)->GetRCID()));

	text = creator.AddTextPlacement(feature, &at, 2);
	ASSERT_NE(text, nullptr);
	placed = editor.Vertices(text);
	EXPECT_NEAR(placed[0].lon, at.lon, 1e-7);
	EXPECT_NEAR(placed[0].lat, at.lat, 1e-7);
	const auto attributes = text->GetRootAttributes(cell.m_dsgir.GetAttributeCode(std::wstring(L"textType")));
	ASSERT_EQ(attributes.size(), 1u);
	EXPECT_EQ(std::wstring(attributes.front()->m_atvl), L"2");

	// Off the earth: nothing is left behind.
	ASSERT_TRUE(creator.DeleteFeature(text->GetRCID()));
	const auto features = cell.GetFeatureCount();
	const Position nowhere{ 500, 0 };
	EXPECT_EQ(creator.AddTextPlacement(feature, &nowhere), nullptr);
	EXPECT_EQ(cell.GetFeatureCount(), features);
	EXPECT_TRUE(feature->m_fasc.empty() || creator.GetTextPlacement(feature) == nullptr);
}

TEST_F(S101CreatorSoundingText, ATextPlacementIsWrittenAndReadBack)
{
	auto feature = Placeable(110);
	ASSERT_NE(feature, nullptr);
	auto text = creator.AddTextPlacement(feature);
	ASSERT_NE(text, nullptr);

	auto out = testpaths::tempDir() / "text" / cellPath.filename();
	std::filesystem::create_directories(out.parent_path());
	ASSERT_TRUE(cell.SaveAsENC(out.wstring()));

	S101Cell again(&fc);
	ASSERT_TRUE(again.Open(out.wstring()));
	S101Creator reader(&fc, &again);
	auto readFeature = again.GetFeatureRecord((std::int64_t)feature->GetRecordName().GetName());
	ASSERT_NE(readFeature, nullptr);
	auto readText = reader.GetTextPlacement(readFeature);
	ASSERT_NE(readText, nullptr);
	EXPECT_EQ(readText->GetRCID(), text->GetRCID());
	EXPECT_FALSE(reader.CanAddTextPlacement(readFeature));
}
