// The reference of the ECDIS Update Status Report read from S-128 datasets
// (GISLibrary/S128Catalogue.h, S-98 Appendix C).
#include <gtest/gtest.h>

#include "S128Catalogue.h"
#include "SdbReaders.h"
#include "TestPaths.h"
#include "SystemDatabase/Importer.h"
#include "SystemDatabase/ResourceStore.h"
#include "SystemDatabase/SystemDatabase.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace s100::sdb;

namespace
{
	// An S-128 dataset of two charts and a withdrawn one, in the S-100 GML profile.
	const char* const kCatalogue = R"(<?xml version="1.0" encoding="UTF-8"?>
<S128:Dataset xmlns:S128="http://www.iho.int/S128/2.0" xmlns:S100="http://www.iho.int/s100gml/5.0"
	xmlns:gml="http://www.opengis.net/gml/3.2" gml:id="KR128">
	<S100:DatasetIdentificationInformation>
		<S100:productIdentifier>S-128</S100:productIdentifier>
		<S100:datasetReferenceDate>2026-12-20</S100:datasetReferenceDate>
	</S100:DatasetIdentificationInformation>
	<S128:members>
		<S128:ElectronicProduct gml:id="p1">
			<S128:editionNumber>5</S128:editionNumber>
			<S128:updateNumber>8</S128:updateNumber>
			<S128:distributionStatus>Production</S128:distributionStatus>
			<S128:datasetName>101KR004G3A40.000</S128:datasetName>
			<S128:productSpecification>
				<S128:name>S-101</S128:name>
				<S128:version>2.0.0</S128:version>
			</S128:productSpecification>
		</S128:ElectronicProduct>
		<S128:ElectronicProduct gml:id="p2">
			<S128:editionNumber>2</S128:editionNumber>
			<S128:updateNumber>0</S128:updateNumber>
			<S128:datasetName>101KR001F0000</S128:datasetName>
		</S128:ElectronicProduct>
		<S128:ElectronicProduct gml:id="p3">
			<S128:editionNumber>1</S128:editionNumber>
			<S128:distributionStatus>2</S128:distributionStatus>
			<S128:datasetName>102KR00OLD001.h5</S128:datasetName>
			<S128:productSpecification><S128:name>S-102</S128:name></S128:productSpecification>
		</S128:ElectronicProduct>
		<S128:PhysicalProduct gml:id="p4">
			<S128:editionNumber>3</S128:editionNumber>
		</S128:PhysicalProduct>
	</S128:members>
</S128:Dataset>)";

	DatasetRecord Dataset(const char* product, const char* name, int edition, int update)
	{
		DatasetRecord record;
		record.product = product;
		record.name = name;
		record.edition = edition;
		record.updateNumber = update;
		return record;
	}
}

TEST(S128Catalogue, ReadsTheElectronicProducts)
{
	const auto reference = GISLibrary::ReadS128Reference(std::string_view(kCatalogue));
	ASSERT_TRUE(reference);
	EXPECT_EQ(reference->issueDate, "2026-12-20");
	ASSERT_EQ(reference->datasets.size(), 3u);

	EXPECT_EQ(reference->datasets[0].product, "S-101");
	EXPECT_EQ(reference->datasets[0].name, "101KR004G3A40");
	EXPECT_EQ(reference->datasets[0].edition, 5);
	EXPECT_EQ(reference->datasets[0].updateNumber, 8);
	EXPECT_FALSE(reference->datasets[0].withdrawn);
	EXPECT_EQ(reference->datasets[0].referenceDate, "2026-12-20");

	// No product specification: the product is what the name starts with.
	EXPECT_EQ(reference->datasets[1].product, "S-101");
	EXPECT_EQ(reference->datasets[1].name, "101KR001F0000");

	EXPECT_EQ(reference->datasets[2].product, "S-102");
	EXPECT_EQ(reference->datasets[2].name, "102KR00OLD001");
	EXPECT_TRUE(reference->datasets[2].withdrawn);
}

TEST(S128Catalogue, TheIssueDateOfTheCatalogueWinsOverTheReferenceDate)
{
	const auto reference = GISLibrary::ReadS128Reference(std::string_view(kCatalogue), "2026-12-24");
	ASSERT_TRUE(reference);
	EXPECT_EQ(reference->issueDate, "2026-12-24");
	EXPECT_EQ(reference->datasets[0].referenceDate, "2026-12-24");
}

TEST(S128Catalogue, OtherTextIsNoReference)
{
	EXPECT_FALSE(GISLibrary::ReadS128Reference(std::string_view("not xml")));
	EXPECT_FALSE(GISLibrary::ReadS128Reference(std::string_view(
		R"(<S124:Dataset xmlns:S124="http://www.iho.int/S124/2.0"><S124:members/></S124:Dataset>)")));
	EXPECT_FALSE(GISLibrary::ReadS128Reference(std::filesystem::path("no-such-file.gml")));
}

TEST(S128Catalogue, GivesTheReportItsStatuses)
{
	UpdateReportRequest request;
	request.reportDate = "2026-12-27";
	request.reference = GISLibrary::ReadS128Reference(std::string_view(kCatalogue));
	ASSERT_TRUE(request.reference);

	EXPECT_EQ(UpdateStatusOf(Dataset("S-101", "101KR004G3A40", 5, 7), request), UpdateStatus::NotUpToDate);
	EXPECT_EQ(UpdateStatusOf(Dataset("S-101", "101KR004G3A40", 5, 8), request), UpdateStatus::UpToDate);
	EXPECT_EQ(UpdateStatusOf(Dataset("S-101", "101KR001F0000", 2, 0), request), UpdateStatus::UpToDate);
	EXPECT_EQ(UpdateStatusOf(Dataset("S-102", "102KR00OLD001", 1, 0), request), UpdateStatus::Withdrawn);
	EXPECT_EQ(UpdateStatusOf(Dataset("S-101", "101KR00NOTSAID", 1, 0), request), UpdateStatus::Unknown);
}

TEST(S128Catalogue, CombinesByTheLatestThatSpeaksOfADataset)
{
	UpdateReference mixed;
	mixed.issueDate = "2026-11-01";
	mixed.datasets = { { "S-101", "101KR004G3A40", 5, 7, false, "" }, { "S-104", "104KR00AAAA", 1, 0, false, "" } };
	UpdateReference tides;
	tides.issueDate = "2026-12-20";
	tides.datasets = { { "S-104", "104KR00AAAA", 2, 0, false, "" } };

	const std::vector<UpdateReference> both = { tides, mixed };
	const UpdateReference combined = CombineUpdateReferences(both);
	EXPECT_EQ(combined.issueDate, "2026-12-20");
	ASSERT_EQ(combined.datasets.size(), 2u);

	UpdateReportRequest request;
	request.reportDate = "2026-12-27";
	request.reference = combined;
	// The later S-128 of the tides says nothing of the chart: its reference stays the older one,
	// which is more than four weeks ago.
	EXPECT_EQ(UpdateStatusOf(Dataset("S-101", "101KR004G3A40", 5, 7), request), UpdateStatus::NotUpToDate);
	EXPECT_EQ(UpdateStatusOf(Dataset("S-104", "104KR00AAAA", 2, 0), request), UpdateStatus::UpToDate);
	EXPECT_EQ(UpdateStatusOf(Dataset("S-104", "104KR00AAAA", 1, 0), request), UpdateStatus::NotUpToDate);
}

TEST(S128Catalogue, IsReadFromTheSystemDatabaseItIsInstalledIn)
{
	namespace fs = std::filesystem;
	const auto root = testpaths::tempDir() / L"S128Catalogue" / L"Installed";
	fs::remove_all(root);
	fs::create_directories(root / L"in");
	const fs::path file = root / L"in" / L"128KR00CATALOG.gml";
	std::ofstream(file, std::ios::binary) << kCatalogue;

	ResourceStore store(root / L"sdb");
	auto database = SystemDatabase::open(store.databaseFile());
	EXPECT_FALSE(GISLibrary::InstalledUpdateReference(database, store));

	const GISLibrary::GmlDatasetInspector gml;
	const GISLibrary::XmlCatalogueInspector catalogues;
	Importer importer(database, store, Importer::Readers{ { &gml }, &catalogues, nullptr });
	const auto result = importer.importDataset(file);
	ASSERT_EQ(result.outcome, ImportOutcome::Added) << result.message;

	const auto reference = GISLibrary::InstalledUpdateReference(database, store);
	ASSERT_TRUE(reference);
	EXPECT_EQ(reference->issueDate, "2026-12-20");
	EXPECT_EQ(reference->datasets.size(), 3u);
}
