#include <gtest/gtest.h>
#include <pugixml.hpp>
#include <fstream>
#include <vector>
#include "TestPaths.h"
#include "FeatureCatalogue.h"
#include "S101Cell.h"
#include "R_FeatureRecord.h"
#include "LayerManager.h"

namespace
{
	std::vector<char> readAll(const std::filesystem::path& p)
	{
		std::ifstream in(p, std::ios::binary);
		return std::vector<char>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	}

	void writeAll(const std::filesystem::path& p, const std::vector<char>& bytes)
	{
		std::ofstream out(p, std::ios::binary | std::ios::trunc);
		out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
	}

	// ISO 8211 leaders are 24 bytes: [0,5) record length, [12,17) base address of field area.
	int leaderInt(const std::vector<char>& b, size_t at, size_t len)
	{
		return std::atoi(std::string(b.begin() + at, b.begin() + at + len).c_str());
	}
}

class S101CellKorTds : public ::testing::Test
{
protected:
	void SetUp() override
	{
		cellPath = testpaths::korS101Cell();
		if (!std::filesystem::exists(cellPath))
		{
			GTEST_SKIP() << "reference cell not found: " << cellPath;
		}
		auto fcPath = testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml";
		ASSERT_TRUE(fc.Read(fcPath.string()));
	}

	std::filesystem::path cellPath;
	FeatureCatalogue fc;
};

TEST_F(S101CellKorTds, ParsesSmallestKoreanCell)
{
	S101Cell cell(&fc);
	ASSERT_TRUE(cell.Read8211(cellPath.wstring()));

	EXPECT_GT(cell.GetCount_FeatureTypeRecord(), 0);
	const int spatial = cell.GetCount_PointRecord() + cell.GetCount_MultiPointRecord()
		+ cell.GetCount_CurveRecord() + cell.GetCount_CompositeCurveRecord() + cell.GetCount_SurfaceRecord();
	EXPECT_GT(spatial, 0);
}

// Regression for the record loop in S101Cell::Read8211 / OpenMetadataBy000:
// a data record whose leader declares zero length and a field-area offset that
// yields no directory entries used to spin forever. The reader must return.
// Opening a dataset must not require a renderer: what a backend keeps for a geometry is
// made when it is first drawn.
TEST_F(S101CellKorTds, OpensSmallestKoreanCellWithoutRenderer)
{
	S101Cell cell(&fc);
	ASSERT_TRUE(cell.Open(cellPath.wstring()));

	EXPECT_GT(cell.GetCount_FeatureTypeRecord(), 0);
	EXPECT_GT(cell.GetFeatureCount(), 0);
	ASSERT_GT(cell.GetCount_CurveRecord(), 0);
}

// The ISO 8211 writer now streams through s100::io::BinaryWriter. Writing a cell and
// reading it back must preserve the record counts.
TEST_F(S101CellKorTds, SaveAsEncRoundTrip)
{
	S101Cell cell(&fc);
	ASSERT_TRUE(cell.Open(cellPath.wstring()));

	auto out = testpaths::tempDir() / "roundtrip.000";
	ASSERT_TRUE(cell.SaveAsENC(out.wstring()));
	ASSERT_GT(std::filesystem::file_size(out), 0u);

	S101Cell again(&fc);
	ASSERT_TRUE(again.Read8211(out.wstring()));
	EXPECT_EQ(again.GetCount_FeatureTypeRecord(), cell.GetCount_FeatureTypeRecord());
	EXPECT_EQ(again.GetCount_InformationRecord(), cell.GetCount_InformationRecord());
	EXPECT_EQ(again.GetCount_PointRecord(), cell.GetCount_PointRecord());
	EXPECT_EQ(again.GetCount_CurveRecord(), cell.GetCount_CurveRecord());
	EXPECT_EQ(again.GetCount_SurfaceRecord(), cell.GetCount_SurfaceRecord());
}

TEST_F(S101CellKorTds, MalformedRecordLeaderDoesNotHang)
{
	auto bytes = readAll(cellPath);
	ASSERT_GT(bytes.size(), 48u);

	const int ddrLength = leaderInt(bytes, 0, 5);
	ASSERT_GT(ddrLength, 24);
	ASSERT_LT(static_cast<size_t>(ddrLength) + 24, bytes.size());

	// First data record: record length 0, field area at 0 -> subFieldCount < 1.
	const std::string zeros = "00000";
	std::copy(zeros.begin(), zeros.end(), bytes.begin() + ddrLength);
	std::copy(zeros.begin(), zeros.end(), bytes.begin() + ddrLength + 12);

	auto corrupt = testpaths::tempDir() / "malformed_leader.000";
	writeAll(corrupt, bytes);

	S101Cell cell(&fc);
	(void)cell.Open(corrupt.wstring());   // must return; result is unspecified
	SUCCEED();
}

TEST_F(S101CellKorTds, RecordLengthBeyondBufferDoesNotCrash)
{
	auto bytes = readAll(cellPath);
	const int ddrLength = leaderInt(bytes, 0, 5);
	ASSERT_LT(static_cast<size_t>(ddrLength) + 24, bytes.size());

	// First data record claims to be 99998 bytes long, far past the end of the file.
	const std::string huge = "99998";
	std::copy(huge.begin(), huge.end(), bytes.begin() + ddrLength);

	auto corrupt = testpaths::tempDir() / "oversized_record.000";
	writeAll(corrupt, bytes);

	S101Cell cell(&fc);
	(void)cell.Open(corrupt.wstring());
	SUCCEED();
}

TEST_F(S101CellKorTds, TruncatedFileDoesNotCrash)
{
	auto bytes = readAll(cellPath);
	bytes.resize(bytes.size() / 2);

	auto corrupt = testpaths::tempDir() / "truncated.000";
	writeAll(corrupt, bytes);

	S101Cell cell(&fc);
	(void)cell.Open(corrupt.wstring());
	SUCCEED();
}

// An attribute of the cell that the feature catalogue does not have is left out alone: the
// attributes of the same record, and of the records after it, are still read.
TEST_F(S101CellKorTds, AnAttributeNotInTheCatalogueIsLeftOutAlone)
{
	// The code of the first simple attribute of the cell, and how many attributes have it.
	std::string code;
	size_t all = 0;
	size_t withTheCode = 0;
	{
		S101Cell cell(&fc);
		ASSERT_TRUE(cell.Open(cellPath.wstring()));
		for (int i = 0; i < cell.GetFeatureCount(); i++)
		{
			for (auto attribute : cell.GetFeatureRecordByIndex(i)->attributes)
			{
				if (code.empty() && fc.GetSimpleAttribute(pugi::as_wide(attribute->GetCode())))
				{
					code = attribute->GetCode();
				}
				all++;
				if (attribute->GetCode() == code)
				{
					withTheCode++;
				}
			}
		}
	}
	ASSERT_FALSE(code.empty());
	ASSERT_GT(all, withTheCode);

	// The feature catalogue without that attribute.
	pugi::xml_document document;
	ASSERT_TRUE(document.load_file((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").c_str()));
	auto simpleAttributes = document.document_element().child("S100FC:S100_FC_SimpleAttributes");
	bool removed = false;
	for (auto node = simpleAttributes.first_child(); node; node = node.next_sibling())
	{
		if (code == node.child_value("S100FC:code"))
		{
			simpleAttributes.remove_child(node);
			removed = true;
			break;
		}
	}
	ASSERT_TRUE(removed);
	const auto reducedPath = testpaths::tempDir() / "S-101_FC_without_one_attribute.xml";
	ASSERT_TRUE(document.save_file(reducedPath.c_str()));
	FeatureCatalogue reduced;
	ASSERT_TRUE(reduced.Read(reducedPath.string()));
	ASSERT_EQ(reduced.GetSimpleAttribute(pugi::as_wide(code)), nullptr);

	S101Cell cell(&reduced);
	ASSERT_TRUE(cell.Open(cellPath.wstring()));
	size_t left = 0;
	for (int i = 0; i < cell.GetFeatureCount(); i++)
	{
		for (auto attribute : cell.GetFeatureRecordByIndex(i)->attributes)
		{
			EXPECT_NE(attribute->GetCode(), code);
			left++;
		}
	}
	EXPECT_EQ(left, all - withTheCode);
}

// A file named .000 is an S-57 cell or an S-100 dataset: the second field of its first record
// tells which ("0001" or "DSID"), so that the viewer can say why an S-57 cell is not opened.
TEST(S101Cell, AnS57CellIsToldFromAnS100Dataset)
{
	const auto fileOf = [](const std::string& secondTag) {
		// A leader of 24 bytes (field lengths of 3 digits, positions of 4), then the directory.
		std::string text = "010243LE1 0900100 ! 3404";
		text += "00000100000";
		text += secondTag + "0200010";
		std::vector<char> bytes(text.begin(), text.end());
		bytes.resize(1024, ' ');
		const auto path = testpaths::tempDir() / ("sniff_" + secondTag + ".000");
		writeAll(path, bytes);
		return path;
	};

	EXPECT_EQ(LayerManager::CheckFileType(fileOf("0001").wstring()), S100_FileType::FILE_S_57);
	EXPECT_EQ(LayerManager::CheckFileType(fileOf("DSID").wstring()), S100_FileType::FILE_S_100_VECTOR);
	EXPECT_EQ(LayerManager::CheckFileType(fileOf("XXXX").wstring()), S100_FileType::FILE_NONE);
	if (std::filesystem::exists(testpaths::korS101Cell()))
	{
		EXPECT_EQ(LayerManager::CheckFileType(testpaths::korS101Cell().wstring()), S100_FileType::FILE_S_100_VECTOR);
	}
}

TEST(S101Cell, MissingFileReturnsFalse)
{
	FeatureCatalogue fc;
	S101Cell cell(&fc);
	EXPECT_FALSE(cell.Read8211(LR"(Z:\does\not\exist\101XX000.000)"));
	EXPECT_FALSE(cell.Open(std::wstring(LR"(Z:\does\not\exist\101XX000.000)")));
}

TEST(S101Cell, ReadTwiceIntoSameCellIsStable)
{
	auto cellPath = testpaths::korS101Cell();
	if (!std::filesystem::exists(cellPath))
	{
		GTEST_SKIP() << "reference cell not found: " << cellPath;
	}
	FeatureCatalogue fc;
	ASSERT_TRUE(fc.Read((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()));

	// Read8211() calls RemoveAll() first and the destructor calls it again; the
	// record maps and updateInformation must survive that sequence (double delete fix).
	S101Cell cell(&fc);
	ASSERT_TRUE(cell.Read8211(cellPath.wstring()));
	const int first = cell.GetCount_FeatureTypeRecord();
	ASSERT_TRUE(cell.Read8211(cellPath.wstring()));
	EXPECT_EQ(first, cell.GetCount_FeatureTypeRecord());
}
