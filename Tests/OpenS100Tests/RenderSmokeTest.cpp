// Off-screen render smoke test.
//
// Draws an S-101 cell through the same path the viewer uses (DrawOnDeviceContext, into an HDC),
// but into a memory bitmap, so it needs no window and no interactive desktop. The picture is
// saved as PNG for a human (or an agent) to look at:
//
//   set S100_RENDER_OUT=<directory>     default: the per-run temp directory of the tests
//   set S100_RENDER_SOFTWARE=1          rasterise in software: the same bytes whatever the display
//                                       adapter or the session state (use it to compare pictures)
//
// The assertion is deliberately coarse (the chart is not blank); pixel-exact golden images
// come with the display-list work in Phase 3.
#include <gtest/gtest.h>

#include <windows.h>
#include <objidl.h>
// Skia's headers use std::min and std::max; the Windows headers before them define macros of those names.
#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkColorSpace.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkPixmap.h"
#include "include/core/SkStream.h"
#include "include/encode/SkPngEncoder.h"
#pragma pop_macro("max")
#pragma pop_macro("min")
#include <fstream>
#include <psapi.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <iostream>
#include <map>
#include <numeric>
#include <optional>
#include <set>
#include <vector>

#include "TestPaths.h"
#include "GISLibrary.h"
#include "PortrayalRenderCache.h"
#include "S100ExchangeCatalogue.h"
#include "CoverageDataset.h"
#include "DatasetOpening.h"
#include "DisplayListJson.h"
#include "DisplayListPainter.h"
#include "DrawingOrder.h"
#include "DrawingSet.h"
#include "PCOutputSchemaManager.h"
#include "S100Layer.h"
#include "SENC_DisplayList.h"
#include "SENC_TextInstruction.h"
#include "SkiaViewFrame.h"
#include "../RenderSkia/SkiaFonts.h"
#include "../RenderSkia/SkiaRenderer.h"
#include "../OpenS100/DeviceContextTarget.h"
#include "S10XGML.h"
#include "SystemDatabaseSession.h"
#include "AlertCatalogue.h"
#include "AlertDisplayList.h"
#include "RouteCheck.h"
#include "RouteCheckLayer.h"
#include "RouteLayer.h"
#include "../Route/Corridor.h"
#include "../GeoMetryLibrary/GeoCommonFuc.h"
#include "../PortrayalCatalogue/Context.h"
#include "../PortrayalCatalogue/ContextParameter.h"

namespace
{
	// 32-bit top-down DIB selected into a memory DC.
	class MemoryCanvas
	{
	public:
		MemoryCanvas(int width, int height) : m_width(width), m_height(height)
		{
			BITMAPINFO info{};
			info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
			info.bmiHeader.biWidth = width;
			info.bmiHeader.biHeight = -height;
			info.bmiHeader.biPlanes = 1;
			info.bmiHeader.biBitCount = 32;
			info.bmiHeader.biCompression = BI_RGB;
			m_dc = ::CreateCompatibleDC(nullptr);
			m_bitmap = ::CreateDIBSection(m_dc, &info, DIB_RGB_COLORS, reinterpret_cast<void**>(&m_bits), nullptr, 0);
			m_old = ::SelectObject(m_dc, m_bitmap);
			Clear();
		}
		// White all over, as the view leaves its surface before a frame. A frame does not clear:
		// drawn over the one before, antialiased edges and texts outside the data get heavier.
		void Clear()
		{
			const RECT all{ 0, 0, m_width, m_height };
			::FillRect(m_dc, &all, static_cast<HBRUSH>(::GetStockObject(WHITE_BRUSH)));
		}
		~MemoryCanvas()
		{
			::SelectObject(m_dc, m_old);
			::DeleteObject(m_bitmap);
			::DeleteDC(m_dc);
		}
		HDC& dc() { return m_dc; }
		bool valid() const { return m_dc && m_bitmap && m_bits; }

		// Pixels that are not plain white, and how many distinct colours appear (capped).
		void Measure(std::size_t& nonWhite, std::size_t& distinctColours) const
		{
			::GdiFlush();
			std::vector<std::uint32_t> seen;
			nonWhite = 0;
			for (int i = 0; i < m_width * m_height; ++i)
			{
				const std::uint32_t rgb = m_bits[i] & 0x00FFFFFF;
				if (rgb != 0x00FFFFFF)
				{
					++nonWhite;
				}
				if (seen.size() < 4096 && std::find(seen.begin(), seen.end(), rgb) == seen.end())
				{
					seen.push_back(rgb);
				}
			}
			distinctColours = seen.size();
		}

		// Pixels that differ from the same pixel of `other` (of the same size).
		std::size_t DifferingPixels(const MemoryCanvas& other) const
		{
			::GdiFlush();
			std::size_t count = 0;
			for (int i = 0; i < m_width * m_height; ++i)
			{
				if ((m_bits[i] & 0x00FFFFFF) != (other.m_bits[i] & 0x00FFFFFF)) ++count;
			}
			return count;
		}

		// The colour of a pixel (blue in the low byte); the fourth byte is cleared.
		std::uint32_t Pixel(int x, int y) const
		{
			return m_bits[y * m_width + x] & 0x00FFFFFF;
		}

		bool SavePng(const std::filesystem::path& path) const
		{
			::GdiFlush();
			// The fourth byte of a pixel is whatever GDI left there: the picture is opaque.
			const SkPixmap pixels(SkImageInfo::Make(m_width, m_height, kBGRA_8888_SkColorType, kOpaque_SkAlphaType), m_bits,
				static_cast<size_t>(m_width) * 4);
			SkDynamicMemoryWStream encoded;
			if (!SkPngEncoder::Encode(&encoded, pixels, SkPngEncoder::Options()))
			{
				return false;
			}
			std::vector<char> bytes(encoded.bytesWritten());
			encoded.copyTo(bytes.data());
			std::ofstream out(path, std::ios::binary | std::ios::trunc);
			out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
			return out.good();
		}

	private:
		int m_width;
		int m_height;
		HDC m_dc = nullptr;
		HBITMAP m_bitmap = nullptr;
		HGDIOBJ m_old = nullptr;
		std::uint32_t* m_bits = nullptr;
	};

	std::filesystem::path OutputDirectory()
	{
		char* value = nullptr;
		std::size_t length = 0;
		if (_dupenv_s(&value, &length, "S100_RENDER_OUT") == 0 && value)
		{
			std::filesystem::path dir(value);
			free(value);
			std::error_code ec;
			std::filesystem::create_directories(dir, ec);
			return dir;
		}
		return testpaths::tempDir();
	}
}

namespace
{
	constexpr int kWidth = 1600;
	constexpr int kHeight = 1000;

	// Opens `cell` in a fresh library instance, draws it fitted to the canvas and saves a PNG.
	void RenderCell(const std::filesystem::path& cell, std::size_t& nonWhite, std::size_t& colours)
	{
		using Clock = std::chrono::steady_clock;
		const auto ms = [](Clock::time_point a, Clock::time_point b)
		{
			return std::chrono::duration_cast<std::chrono::milliseconds>(b - a).count();
		};

		CGISLibraryApp gis;

		const auto t0 = Clock::now();
		auto cm = gis.GetCatalogManager();
		ASSERT_NE(cm->addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()), nullptr);
		auto pc = cm->addPC((testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal" / "portrayal_catalogue.xml").wstring());
		ASSERT_NE(pc, nullptr);
		// S100_RENDER_FC, S100_RENDER_PC: the catalogues of another product (a feature catalogue
		// file and a portrayal_catalogue.xml), to draw a dataset that is not S-101.
		{
			char* value = nullptr;
			std::size_t length = 0;
			if (_dupenv_s(&value, &length, "S100_RENDER_FC") == 0 && value)
			{
				EXPECT_NE(cm->addFC(std::string(value)), nullptr) << value;
				free(value);
			}
			value = nullptr;
			if (_dupenv_s(&value, &length, "S100_RENDER_PC") == 0 && value)
			{
				EXPECT_NE(cm->addPC(std::filesystem::path(value).wstring()), nullptr) << value;
				free(value);
			}
		}
		const auto t1 = Clock::now();

		const ScreenRect view{ 0, 0, kWidth, kHeight };
		gis.SetScreen(view);

		// Opening a layer parses the dataset and runs the portrayal rules.
		ASSERT_TRUE(gis.AddLayer(cell.wstring())) << cell.string();
		gis.SetViewMBR(view);
		const auto t2 = Clock::now();
		// How much the portrayal rules gave to draw: a blank picture with instructions is a
		// drawing fault, one without is a fault of the rules or of the dataset.
		for (Layer* opened : gis.GetLayerManager()->layers)
		{
			auto* dataset = dynamic_cast<S100SpatialObject*>(opened->m_spatialObject);
			if (dataset && dataset->pcManager && dataset->pcManager->displayListSENC)
			{
				const std::string json = GISLibrary::DisplayListToJson(*dataset->pcManager->displayListSENC);
				std::cout << "[ list     ] " << cell.stem().string() << "  instructions: "
					<< std::count(json.begin(), json.end(), '\n') - 2
					<< ", extent: " << opened->m_mbr.xmin << " " << opened->m_mbr.ymin << " " << opened->m_mbr.xmax << " " << opened->m_mbr.ymax << std::endl;
				std::ofstream(OutputDirectory() / (cell.stem().string() + ".json"), std::ios::binary) << json;
			}
		}

		// S100_RENDER_TEXT, S100_RENDER_ZOOM: the view closes in on the first text that reads as
		// given, halving what it shows as many times as the number says (4 unless given), to
		// look at one text of a chart that is crowded when seen whole.
		{
			char* value = nullptr;
			std::size_t length = 0;
			std::wstring wanted;
			int halvings = 4;
			if (_dupenv_s(&value, &length, "S100_RENDER_TEXT") == 0 && value)
			{
				const std::string given(value);   // plain letters and digits
				wanted.assign(given.begin(), given.end());
				free(value);
			}
			value = nullptr;
			if (_dupenv_s(&value, &length, "S100_RENDER_ZOOM") == 0 && value)
			{
				halvings = std::atoi(value);
				free(value);
			}
			SENC_TextInstruction* found = nullptr;
			for (Layer* opened : gis.GetLayerManager()->layers)
			{
				auto* dataset = dynamic_cast<S100SpatialObject*>(opened->m_spatialObject);
				if (wanted.empty() || found || !dataset || !dataset->pcManager || !dataset->pcManager->displayListSENC)
				{
					continue;
				}
				for (const auto& [key, instruction] : dataset->pcManager->displayListSENC->displayInstructions)
				{
					auto* text = dynamic_cast<SENC_TextInstruction*>(instruction);
					if (text && text->textPoint && !text->textPoint->elements.empty()
						&& text->textPoint->elements.front()->text.value == wanted)
					{
						found = text;
						break;
					}
				}
			}
			for (int i = 0; found && i < halvings; i++)
			{
				std::vector<GISLibrary::PointF> points;
				found->GetDrawPoints(gis.GetScaler(), points);
				if (points.empty())
				{
					break;
				}
				// The text is brought to the middle, and the view closes in about it.
				double mx = 0;
				double my = 0;
				gis.GetScaler()->DeviceToWorld(static_cast<long>(points.front().x), static_cast<long>(points.front().y), &mx, &my);
				gis.MoveMap(kWidth / 2, kHeight / 2, mx, my);
				gis.ZoomIn(50, kWidth / 2, kHeight / 2);
			}
			if (!wanted.empty())
			{
				std::cout << "[ text     ] " << (found ? "found" : "not found") << ", 1:" << gis.GetScaler()->GetCurrentScale() << std::endl;
			}
		}

		MemoryCanvas canvas(kWidth, kHeight);
		ASSERT_TRUE(canvas.valid());
		DrawOnDeviceContext(gis, canvas.dc());
		::GdiFlush();
		const auto t3 = Clock::now();

		// Further frames of the same view: these must not get slower.
		std::string frames;
		// S100_RENDER_FRAMES: how many further frames (4 unless given).
		int further = 4;
		{
			char* value = nullptr;
			size_t length = 0;
			if (_dupenv_s(&value, &length, "S100_RENDER_FRAMES") == 0 && value)
			{
				further = std::atoi(value);
				free(value);
			}
		}
		for (int i = 0; i < further; ++i)
		{
			canvas.Clear();
			const auto a = Clock::now();
			DrawOnDeviceContext(gis, canvas.dc());
			::GdiFlush();
			frames += " " + std::to_string(ms(a, Clock::now()));
		}

		const auto png = OutputDirectory() / (cell.stem().string() + ".png");
		EXPECT_TRUE(canvas.SavePng(png)) << png.string();
		canvas.Measure(nonWhite, colours);
		std::cout << "[ render   ] " << png.string() << "  non-white pixels: " << nonWhite
			<< ", distinct colours: " << colours << std::endl;
		std::cout << "[ timing   ] " << cell.stem().string() << "  catalogues " << ms(t0, t1) << " ms, open+portrayal "
			<< ms(t1, t2) << " ms, first draw " << ms(t2, t3) << " ms, next frames" << frames << " ms" << std::endl;
	}
}

TEST(RenderSmoke, DrawsKoreanS101CellOffscreen)
{
	const auto cell = testpaths::korS101Cell();
	if (!std::filesystem::exists(cell))
	{
		GTEST_SKIP() << "reference cell not available: " << cell.string();
	}

	std::size_t nonWhite = 0;
	std::size_t colours = 0;
	RenderCell(cell, nonWhite, colours);
	if (HasFatalFailure())
	{
		return;
	}
	EXPECT_GT(nonWhite, static_cast<std::size_t>(kWidth) * kHeight / 50) << "the chart is (almost) blank";
	EXPECT_GT(colours, 8u) << "expected more than a handful of colours in a portrayed chart";
}

// Drawing instructions carry colour tokens, not colours: the renderer looks a token up in the
// current palette each time it draws. So switching the palette of an open chart must give the
// picture the chart has when it is opened under that palette, with no portrayal run in between.
TEST(RenderSmoke, PaletteSwitchRedrawsAnOpenChartInTheNewColours)
{
	const auto cell = testpaths::korS101Cell();
	if (!std::filesystem::exists(cell))
	{
		GTEST_SKIP() << "reference cell not available: " << cell.string();
	}

	const ScreenRect view{ 0, 0, kWidth, kHeight };
	const auto open = [&](CGISLibraryApp& gis, bool nightBeforeOpening)
	{
		auto cm = gis.GetCatalogManager();
		ASSERT_NE(cm->addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()), nullptr);
		auto pc = cm->addPC((testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal" / "portrayal_catalogue.xml").wstring());
		ASSERT_NE(pc, nullptr);
		gis.SetScreen(view);
		if (nightBeforeOpening)
		{
			gis.GetLayerManager()->ChangeS100ColorPalette(L"Night");
		}
		ASSERT_TRUE(gis.AddLayer(cell.wstring()));
		gis.SetViewMBR(view);
	};

	CGISLibraryApp switched;
	open(switched, false);
	ASSERT_FALSE(HasFatalFailure());
	MemoryCanvas day(kWidth, kHeight);
	DrawOnDeviceContext(switched, day.dc());
	switched.GetLayerManager()->ChangeS100ColorPalette(L"Night");
	MemoryCanvas nightAfterSwitch(kWidth, kHeight);
	DrawOnDeviceContext(switched, nightAfterSwitch.dc());

	CGISLibraryApp openedAtNight;
	open(openedAtNight, true);
	ASSERT_FALSE(HasFatalFailure());
	MemoryCanvas nightFromTheStart(kWidth, kHeight);
	DrawOnDeviceContext(openedAtNight, nightFromTheStart.dc());

	EXPECT_GT(nightAfterSwitch.DifferingPixels(day), static_cast<std::size_t>(kWidth) * kHeight / 50) << "the palette switch changed (almost) nothing";
	EXPECT_EQ(nightAfterSwitch.DifferingPixels(nightFromTheStart), 0u);
	EXPECT_TRUE(nightAfterSwitch.SavePng(OutputDirectory() / "palette_night_after_switch.png"));
	EXPECT_TRUE(nightFromTheStart.SavePng(OutputDirectory() / "palette_night_from_the_start.png"));
}

// A context parameter the application sets on the catalogue before a cell is opened is told to
// the rules: with a safety contour of 2 m the depth areas of a harbour are shaded otherwise than
// with the 30 m of the catalogue. (The rules were given the defaults only.)
TEST(RenderSmoke, AContextParameterSetOnTheCatalogueChangesTheChart)
{
	// A harbour cell: it has depths on both sides of 2 m (the overview cell of the other tests has not).
	const auto cell = testpaths::korS101Cell().parent_path().parent_path() / "101KR00659C71" / "101KR00659C71.000";
	if (!std::filesystem::exists(cell))
	{
		GTEST_SKIP() << "reference cell not available: " << cell.string();
	}

	const ScreenRect view{ 0, 0, kWidth, kHeight };
	const auto open = [&](CGISLibraryApp& gis, const char* safetyContour)
	{
		auto cm = gis.GetCatalogManager();
		ASSERT_NE(cm->addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()), nullptr);
		auto pc = cm->addPC((testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal" / "portrayal_catalogue.xml").wstring());
		ASSERT_NE(pc, nullptr);
		if (safetyContour)
		{
			auto parameter = pc->GetContext()->GetContextParameter(std::string("SafetyContour"));
			ASSERT_NE(parameter, nullptr);
			parameter->setValue(std::string(safetyContour));
		}
		gis.SetScreen(view);
		ASSERT_TRUE(gis.AddLayer(cell.wstring()));
		gis.SetViewMBR(view);
	};

	CGISLibraryApp byDefault;
	open(byDefault, nullptr);
	ASSERT_FALSE(HasFatalFailure());
	MemoryCanvas defaults(kWidth, kHeight);
	DrawOnDeviceContext(byDefault, defaults.dc());

	CGISLibraryApp shallow;
	open(shallow, "2");
	ASSERT_FALSE(HasFatalFailure());
	MemoryCanvas twoMetres(kWidth, kHeight);
	DrawOnDeviceContext(shallow, twoMetres.dc());

	EXPECT_GT(twoMetres.DifferingPixels(defaults), static_cast<std::size_t>(kWidth) * kHeight / 200) << "the safety contour changed (almost) nothing";
}

// The chart projection is the user's choice: cells about the North Pole, which Mercator cannot
// show, are read again and drawn about the pole when the projection changes.
TEST(RenderSmoke, DrawsPolarCellsAboutThePole)
{
	const auto cells = testpaths::polarCells();
	if (!std::filesystem::exists(cells))
	{
		GTEST_SKIP() << "polar cells not available: " << cells.string();
	}
	struct Restore
	{
		~Restore() { SetMapProjection(MapProjection::Mercator); }
	} restore;

	CGISLibraryApp gis;
	auto cm = gis.GetCatalogManager();
	ASSERT_NE(cm->addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()), nullptr);
	auto pc = cm->addPC((testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal" / "portrayal_catalogue.xml").wstring());
	ASSERT_NE(pc, nullptr);

	const ScreenRect view{ 0, 0, kWidth, kHeight };
	gis.SetScreen(view);
	std::size_t opened = 0;
	for (const auto& entry : std::filesystem::directory_iterator(cells))
	{
		if (entry.path().extension() == L".000")
		{
			ASSERT_TRUE(gis.AddLayer(entry.path().wstring())) << entry.path().string();
			++opened;
		}
	}
	ASSERT_GT(opened, 0u);

	const auto draw = [&](const char* name) {
		MemoryCanvas canvas(kWidth, kHeight);
		DrawOnDeviceContext(gis, canvas.dc());
		::GdiFlush();
		std::size_t nonWhite = 0;
		std::size_t colours = 0;
		canvas.Measure(nonWhite, colours);
		const auto png = OutputDirectory() / (std::string("polar-") + name + ".png");
		EXPECT_TRUE(canvas.SavePng(png));
		MBR ground = gis.GetLayerManager()->mbr;
		inverseProjection(ground);
		std::cout << "[ polar ] " << name << ": 1:" << gis.GetScaler()->GetCurrentScale() << ", layers " << gis.GetLayerManager()->LayerCount()
			<< ", ground " << ground.xmin << " " << ground.ymin << " " << ground.xmax << " " << ground.ymax
			<< ", non-white " << nonWhite << ", colours " << colours << ", " << png.string() << std::endl;
		return nonWhite;
	};

	gis.SetMap(gis.GetLayerManager()->mbr);
	draw("mercator");

	gis.SetMapProjection(MapProjection::PolarStereographicNorth);
	EXPECT_EQ(static_cast<std::size_t>(gis.GetLayerManager()->LayerCount()), opened) << "every cell is read again";
	// The view keeps its place on the ground, which with these cells is by the pole: it is on
	// the screen (the origin of the world).
	EXPECT_TRUE(gis.GetScaler()->PtInMap(0.0, 0.0));
	draw("region");

	// The cells fitted to the screen: they are drawn, and the pole (the origin) is among them.
	MBR extent = gis.GetLayerManager()->mbr;
	gis.SetMap(extent);
	EXPECT_GT(draw("north"), static_cast<std::size_t>(kWidth) * kHeight / 50) << "the chart is (almost) blank";
	inverseProjection(extent);
	EXPECT_GT(extent.ymax, 89.0);

	// Back on Mercator the cells are read again there.
	gis.SetMapProjection(MapProjection::Mercator);
	EXPECT_EQ(static_cast<std::size_t>(gis.GetLayerManager()->LayerCount()), opened);
	EXPECT_FALSE(IsPolarProjection());
}

// Charts about the pole installed in the System Database are drawn in the polar view: those of
// the edition the catalogues are of, and those of an older one, which are drawn with the
// catalogues there are.
TEST(RenderSmoke, SystemDatabaseChartDrawsPolarCellsAboutThePole)
{
	const auto data = testpaths::polarCells().parent_path().parent_path().parent_path().parent_path();
	const std::filesystem::path folders[] = {
		testpaths::polarCells(),
		data / L"ExchangeSets" / L"S-100" / L"PolarData" / L"S-101" / L"DATASET_FILES",
	};
	struct Restore
	{
		~Restore() { SetMapProjection(MapProjection::Mercator); }
	} restore;

	for (const auto& cells : folders)
	{
		if (!std::filesystem::exists(cells))
		{
			continue;
		}
		SCOPED_TRACE(cells.string());
		const auto root = testpaths::tempDir() / L"SystemDatabasePolar";
		std::filesystem::remove_all(root);
		std::size_t installed = 0;
		{
			GISLibrary::SystemDatabaseSession session(root);
			ASSERT_EQ(session.importer().importFeatureCatalogue(testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").outcome,
				s100::sdb::ImportOutcome::Added);
			ASSERT_EQ(session.importer().importPortrayalCatalogue(testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal").outcome,
				s100::sdb::ImportOutcome::Added);
			for (const auto& entry : std::filesystem::directory_iterator(cells))
			{
				if (entry.path().extension() == L".000")
				{
					const auto result = session.importer().importDataset(entry.path());
					EXPECT_EQ(result.outcome, s100::sdb::ImportOutcome::Added) << entry.path().string();
					++installed;
				}
			}
		}
		ASSERT_GT(installed, 0u);

		CGISLibraryApp gis;
		auto* catalogues = gis.GetCatalogManager();
		const ScreenRect view{ 0, 0, kWidth, kHeight };
		gis.SetScreen(view);

		GISLibrary::SystemDatabaseSession session(root);
		session.attach(*gis.GetLayerManager(), *catalogues);
		auto* chart = session.chart();
		ASSERT_NE(chart, nullptr);
		gis.SetMapProjection(MapProjection::PolarStereographicNorth);
		chart = session.chart();
		ASSERT_NE(chart, nullptr);

		// The view about a place, at a scale the cells are made for.
		const auto drawAround = [&](double longitude, double latitude, const char* name) {
			projection(longitude, latitude);
			gis.SetMap(MBR(longitude, latitude, longitude, latitude));
			gis.SetScale(3000000);
			MemoryCanvas canvas(kWidth, kHeight);
			DrawOnDeviceContext(gis, canvas.dc());
			std::size_t nonWhite = 0;
			std::size_t colours = 0;
			canvas.Measure(nonWhite, colours);
			const auto png = OutputDirectory() / (std::string("sdb-polar-") + cells.parent_path().parent_path().filename().string() + "-" + name + ".png");
			EXPECT_TRUE(canvas.SavePng(png));
			std::cout << "[ sdb polar ] " << name << " 1:" << gis.GetScaler()->GetCurrentScale() << " shown "
				<< chart->GetLayerSet().shownCount() << ", opened " << chart->GetLayerSet().openCount() << ", non-white " << nonWhite
				<< ", " << png.string() << std::endl;
			EXPECT_GT(nonWhite, static_cast<std::size_t>(kWidth) * kHeight / 50) << name << ": the chart is (almost) blank";
			return chart->GetLayerSet().shownCount();
		};
		// Both halves of the cap meet at the pole; the third cell lies about Svalbard.
		EXPECT_GE(drawAround(0.0, 90.0, "pole"), 2u);
		EXPECT_GE(drawAround(90.0, 87.0, "east-half"), 1u);
		EXPECT_GE(drawAround(-90.0, 87.0, "west-half"), 1u);
		EXPECT_GE(drawAround(22.0, 80.0, "svalbard"), 1u);
		EXPECT_EQ(chart->GetLayerSet().openCount(), installed) << "every cell was opened, once";

		session.detach();
		SetMapProjection(MapProjection::Mercator);
	}
}

// The background map of the world (a shapefile) is drawn: land white with a black edge.
TEST(RenderSmoke, DrawsTheBackgroundMapOfTheWorld)
{
	const auto world = testpaths::repoRoot() / "ProgramData" / "World" / "World.shp";
	if (!std::filesystem::exists(world))
	{
		GTEST_SKIP() << "no world map";
	}
	CGISLibraryApp gis;
	const ScreenRect view{ 0, 0, kWidth, kHeight };
	gis.SetScreen(view);
	ASSERT_TRUE(gis.AddBackgroundLayer(world.wstring()));
	MBR eastAsia(100.0, 20.0, 150.0, 50.0);   // degrees
	projection(eastAsia);
	gis.SetMap(eastAsia);

	MemoryCanvas canvas(kWidth, kHeight);
	ASSERT_TRUE(canvas.valid());
	DrawOnDeviceContext(gis, canvas.dc());
	::GdiFlush();
	const auto png = OutputDirectory() / "background-world.png";
	EXPECT_TRUE(canvas.SavePng(png)) << png.string();
	std::size_t nonWhite = 0;
	std::size_t colours = 0;
	canvas.Measure(nonWhite, colours);
	std::cout << "[ background ] " << png.string() << "  non-white pixels: " << nonWhite << std::endl;
	EXPECT_GT(nonWhite, 1000u) << "the coastlines are not drawn";
}

// With the ENC catalogue the display where no chart is is not white: the area of no data
// (NODATA03 over NODTA) with the land of the background map in LANDA.
TEST(RenderSmoke, DrawsTheAreaOfNoDataUnderTheCharts)
{
	const auto world = testpaths::repoRoot() / "ProgramData" / "World" / "World.shp";
	if (!std::filesystem::exists(world))
	{
		GTEST_SKIP() << "no world map";
	}
	CGISLibraryApp gis;
	auto* pc = gis.GetCatalogManager()->addPC(
		(testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal" / "portrayal_catalogue.xml").wstring());
	ASSERT_NE(pc, nullptr);
	const ScreenRect view{ 0, 0, kWidth, kHeight };
	gis.SetScreen(view);
	ASSERT_TRUE(gis.AddBackgroundLayer(world.wstring()));
	MBR eastAsia(100.0, 20.0, 150.0, 50.0);   // degrees
	projection(eastAsia);
	gis.SetMap(eastAsia);

	MemoryCanvas canvas(kWidth, kHeight);
	ASSERT_TRUE(canvas.valid());
	DrawOnDeviceContext(gis, canvas.dc());
	::GdiFlush();
	const auto png = OutputDirectory() / "background-no-data.png";
	EXPECT_TRUE(canvas.SavePng(png)) << png.string();
	std::cout << "[ background ] " << png.string() << std::endl;

	const auto pixelOf = [&](const wchar_t* token) {
		const auto color = PortrayalRender::Color(pc, token);
		const auto byte = [](float part) { return static_cast<std::uint32_t>(std::lround(part * 255.0f)); };
		return byte(color.r) << 16 | byte(color.g) << 8 | byte(color.b);
	};
	// The middle of China is land; the Pacific south-east of Japan is sea.
	EXPECT_EQ(canvas.Pixel(300, 500), pixelOf(L"LANDA"));
	std::set<std::uint32_t> sea;
	int dashed = 0;   // rows of pixels a dash of the fill is on
	for (int y = 800; y < 900; ++y)
	{
		bool dash = false;
		for (int x = 1400; x < 1500; ++x)
		{
			sea.insert(canvas.Pixel(x, y));
			dash = dash || canvas.Pixel(x, y) != pixelOf(L"NODTA");
		}
		dashed += dash ? 1 : 0;
	}
	EXPECT_TRUE(sea.contains(pixelOf(L"NODTA"))) << "the sea is not in the colour of no data";
	EXPECT_FALSE(sea.contains(0x00FFFFFF)) << "the sea is left white";
	EXPECT_GT(sea.size(), 1u) << "the fill of no data is not drawn over it";
	// Every row of the lattice, 4.96 mm apart (about 25 pixels), and not only every other one:
	// four rows of dashes cross a hundred pixels, each some three pixels thick.
	EXPECT_GE(dashed, 10) << "the shifted rows of the fill are missing";
}

// A grid of water levels (S-104) is there to adjust the depths by; it is drawn by itself, the
// heights as numbers at the grid points, only when the display settings say so.
TEST(RenderSmoke, AWaterLevelGridIsDrawnOnlyWhenTheDisplaySettingsSaySo)
{
	const auto s104 = testpaths::tdsRoot() / L"KOR_TDS" / L"KOR_S-104" / L"S-104" / L"104KR00KR4_MOHID2K_G3B30_20260330_F36.h5";
	if (!std::filesystem::exists(s104))
	{
		GTEST_SKIP() << "KOR S-104 not available";
	}
	EXPECT_FALSE(CoverageDataset::DisplaySettings().waterLevels) << "not drawn unless asked for";
	const auto programData = testpaths::repoRoot() / "ProgramData";
	ASSERT_EQ(_putenv_s("S100_RENDER_FC", (programData / "FC" / "S-104_FC.xml").string().c_str()), 0);
	ASSERT_EQ(_putenv_s("S100_RENDER_PC", (programData / "PC" / "S104_Portrayal" / "portrayal_catalogue.xml").string().c_str()), 0);
	const CoverageDataset::DisplaySettings original = CoverageDataset::GetDisplaySettings();
	const auto coloursWhen = [&](bool waterLevels) {
		CoverageDataset::DisplaySettings settings = original;
		settings.waterLevels = waterLevels;
		CoverageDataset::SetDisplaySettings(settings);
		std::size_t nonWhite = 0;
		std::size_t colours = 0;
		RenderCell(s104, nonWhite, colours);
		return colours;
	};
	const std::size_t hidden = coloursWhen(false);
	const std::size_t shown = HasFatalFailure() ? 0 : coloursWhen(true);
	CoverageDataset::SetDisplaySettings(original);
	_putenv_s("S100_RENDER_FC", "");
	_putenv_s("S100_RENDER_PC", "");
	ASSERT_FALSE(HasFatalFailure());
	EXPECT_GT(shown, hidden + 20) << "the digits, with their smoothed edges, add many colours";
}

// Opt-in: render the cells named in S100_RENDER_CELLS (';'-separated paths) for visual review.
TEST(RenderSmoke, DrawsCellsFromEnvironment)
{
	char* value = nullptr;
	std::size_t length = 0;
	if (_dupenv_s(&value, &length, "S100_RENDER_CELLS") != 0 || !value)
	{
		GTEST_SKIP() << "S100_RENDER_CELLS is not set";
	}
	const std::string list(value);
	free(value);

	std::size_t start = 0;
	while (start <= list.size())
	{
		const auto end = list.find(';', start);
		const std::string item = list.substr(start, end == std::string::npos ? std::string::npos : end - start);
		start = end == std::string::npos ? list.size() + 1 : end + 1;
		if (item.empty())
		{
			continue;
		}
		const std::filesystem::path cell(item);
		ASSERT_TRUE(std::filesystem::exists(cell)) << item;
		std::size_t nonWhite = 0;
		std::size_t colours = 0;
		RenderCell(cell, nonWhite, colours);
		EXPECT_GT(nonWhite, 0u) << item;
	}
}

// Opt-in: how long the cells named in S100_BENCH_CELLS (';'-separated paths) take to open, to
// draw (fitted to the view, then zoomed in about its middle) and to close, and the memory they
// hold. A picture of every view goes to the output directory, to compare one build with another.
//   set S100_BENCH_FRAMES=<n>   frames a view (5 unless given); the median is reported
TEST(RenderSmoke, TimesCellsFromEnvironment)
{
	char* value = nullptr;
	std::size_t length = 0;
	if (_dupenv_s(&value, &length, "S100_BENCH_CELLS") != 0 || !value)
	{
		GTEST_SKIP() << "S100_BENCH_CELLS is not set";
	}
	const std::string list(value);
	free(value);

	int frames = 5;
	if (_dupenv_s(&value, &length, "S100_BENCH_FRAMES") == 0 && value)
	{
		frames = (std::max)(1, std::atoi(value));
		free(value);
	}

	// Windows slows a process with no window down after a couple of seconds (power throttling:
	// the efficiency cores, a lower clock), which would make the later cells look slower than
	// the first. The measurement asks for full speed throughout.
	PROCESS_POWER_THROTTLING_STATE fullSpeed{};
	fullSpeed.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
	fullSpeed.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
	fullSpeed.StateMask = 0;
	::SetProcessInformation(::GetCurrentProcess(), ProcessPowerThrottling, &fullSpeed, sizeof(fullSpeed));
	::SetPriorityClass(::GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);

	using Clock = std::chrono::steady_clock;
	const auto ms = [](Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
	const auto privateMegabytes = []() {
		PROCESS_MEMORY_COUNTERS_EX counters{};
		::GetProcessMemoryInfo(::GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof(counters));
		return static_cast<double>(counters.PrivateUsage) / (1024.0 * 1024.0);
	};

	CGISLibraryApp gis;
	auto cm = gis.GetCatalogManager();
	ASSERT_NE(cm->addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()), nullptr);
	ASSERT_NE(cm->addPC((testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal" / "portrayal_catalogue.xml").wstring()), nullptr);
	const ScreenRect view{ 0, 0, kWidth, kHeight };
	gis.SetScreen(view);

	std::size_t start = 0;
	while (start <= list.size())
	{
		const auto end = list.find(';', start);
		const std::string item = list.substr(start, end == std::string::npos ? std::string::npos : end - start);
		start = end == std::string::npos ? list.size() + 1 : end + 1;
		if (item.empty())
		{
			continue;
		}
		const std::filesystem::path cell(item);
		ASSERT_TRUE(std::filesystem::exists(cell)) << item;
		const std::string name = cell.stem().string();

		const double memoryBefore = privateMegabytes();
		const auto t0 = Clock::now();
		ASSERT_TRUE(gis.AddLayer(cell.wstring())) << item;
		const double opened = ms(t0, Clock::now());
		const double memoryOpen = privateMegabytes();

		gis.SetViewMBR(view);
		const MBR fitted = gis.GetScaler()->GetMap();
		const double cx = (fitted.xmin + fitted.xmax) / 2;
		const double cy = (fitted.ymin + fitted.ymax) / 2;
		const double hw = (fitted.xmax - fitted.xmin) / 2;
		const double hh = (fitted.ymax - fitted.ymin) / 2;

		std::string drawn;
		for (const int zoom : { 1, 4, 16, 64 })
		{
			gis.SetMap(MBR(cx - hw / zoom, cy - hh / zoom, cx + hw / zoom, cy + hh / zoom));
			MemoryCanvas canvas(kWidth, kHeight);
			ASSERT_TRUE(canvas.valid());
			std::vector<double> times;
			double first = 0;
			for (int i = 0; i <= frames; ++i)
			{
				canvas.Clear();
				const auto a = Clock::now();
				DrawOnDeviceContext(gis, canvas.dc());
				::GdiFlush();
				(i == 0 ? first : times.emplace_back()) = ms(a, Clock::now());
			}
			std::sort(times.begin(), times.end());
			drawn += std::format("  x{} 1:{} first {:.0f} median {:.1f} ms", zoom,
				static_cast<long long>(gis.GetScaler()->GetCurrentScale()), first, times[times.size() / 2]);
			EXPECT_TRUE(canvas.SavePng(OutputDirectory() / std::format("bench-{}-x{}.png", name, zoom)));
		}

		const auto t1 = Clock::now();
		gis.DeleteLayer(0);
		const double closed = ms(t1, Clock::now());

		std::cout << std::format("[ bench    ] {}  open {:.0f} ms (+{:.0f} MB), close {:.0f} ms (left {:+.0f} MB)\n[ bench    ]  draw{}",
			name, opened, memoryOpen - memoryBefore, closed, privateMegabytes() - memoryBefore, drawn) << std::endl;
	}
}

// System Database work item SDB-5: an exchange set opened without installing it loads only the
// cells S-98 E-1.3 selects for the view, through the same selector as the System Database.
TEST(RenderSmoke, ExchangeSetLoadsOnlyTheSelectedCells)
{
	const auto catalog = testpaths::korS101Catalog();
	if (!std::filesystem::exists(catalog))
	{
		GTEST_SKIP() << "reference exchange set not available: " << catalog.string();
	}

	CGISLibraryApp gis;
	auto cm = gis.GetCatalogManager();
	ASSERT_NE(cm->addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()), nullptr);
	auto pc = cm->addPC((testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal" / "portrayal_catalogue.xml").wstring());
	ASSERT_NE(pc, nullptr);

	const ScreenRect view{ 0, 0, kWidth, kHeight };
	gis.SetScreen(view);
	ASSERT_TRUE(gis.AddLayer(catalog.wstring()));

	S100ExchangeCatalogue* exchangeSet = nullptr;
	for (Layer* layer : gis.GetLayerManager()->layers)
	{
		if (auto* candidate = dynamic_cast<S100ExchangeCatalogue*>(layer->m_spatialObject))
		{
			exchangeSet = candidate;
		}
	}
	ASSERT_NE(exchangeSet, nullptr);
	EXPECT_EQ(exchangeSet->m_vecInventory.size(), 808u);

	// Busan harbour at about 1:50,000, then the whole south coast at about 1:1,500,000.
	const auto drawAt = [&](double west, double south, double east, double north, const char* name) {
		MBR area(west, south, east, north);
		projection(area);
		gis.SetMap(area);
		MemoryCanvas canvas(kWidth, kHeight);
		const auto start = std::chrono::steady_clock::now();
		DrawOnDeviceContext(gis, canvas.dc());
		const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
		std::size_t nonWhite = 0;
		std::size_t colours = 0;
		canvas.Measure(nonWhite, colours);
		const auto png = OutputDirectory() / (std::string("exchange-set-") + name + ".png");
		EXPECT_TRUE(canvas.SavePng(png));
		const std::size_t loaded = exchangeSet->m_pLayerManager->layers.size();
		std::cout << "[ selection ] " << name << " 1:" << gis.GetScaler()->GetCurrentScale() << " loaded " << loaded
			<< " of 808 cells, first draw " << ms << " ms, " << png.string() << std::endl;
		EXPECT_GT(loaded, 0u) << name;
		EXPECT_LT(loaded, 100u) << name;
		EXPECT_GT(nonWhite, static_cast<std::size_t>(kWidth) * kHeight / 50) << name << ": the chart is (almost) blank";
	};
	drawAt(128.95, 35.02, 129.15, 35.14, "busan");
	drawAt(125.5, 33.5, 130.5, 36.0, "south-coast");

	// SDB-6: the Busan cells left the selection for the cache; going back parses nothing again.
	const auto* layerSet = exchangeSet->GetLayerSet();
	ASSERT_NE(layerSet, nullptr);
	EXPECT_GT(layerSet->cachedCount(), 0u);
	const std::size_t opened = layerSet->openCount();
	drawAt(128.95, 35.02, 129.15, 35.14, "busan-again");
	EXPECT_EQ(layerSet->openCount(), opened);
}

// With background opening on, a view does not wait for its cells: the first frame comes back at
// once with none of them, the worker opens them, tells the application, and the next frame shows
// them. A view that moves on before they are all there keeps the cells it had, underneath.
TEST(RenderSmoke, ExchangeSetOpensItsCellsInTheBackground)
{
	const auto catalog = testpaths::korS101Catalog();
	if (!std::filesystem::exists(catalog))
	{
		GTEST_SKIP() << "reference exchange set not available: " << catalog.string();
	}

	using Clock = std::chrono::steady_clock;
	const auto ms = [](Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); };

	std::atomic<int> told{ 0 };
	GISLibrary::BackgroundOpening::Enable([&told]() { told++; });
	struct Off
	{
		~Off() { GISLibrary::BackgroundOpening::Disable(); }
	} off;

	{
		CGISLibraryApp gis;
		auto cm = gis.GetCatalogManager();
		ASSERT_NE(cm->addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()), nullptr);
		ASSERT_NE(cm->addPC((testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal" / "portrayal_catalogue.xml").wstring()), nullptr);
		const ScreenRect view{ 0, 0, kWidth, kHeight };
		gis.SetScreen(view);
		ASSERT_TRUE(gis.AddLayer(catalog.wstring()));

		S100ExchangeCatalogue* exchangeSet = nullptr;
		for (Layer* layer : gis.GetLayerManager()->layers)
		{
			if (auto* candidate = dynamic_cast<S100ExchangeCatalogue*>(layer->m_spatialObject))
			{
				exchangeSet = candidate;
			}
		}
		ASSERT_NE(exchangeSet, nullptr);
		const auto* layerSet = exchangeSet->GetLayerSet();
		ASSERT_NE(layerSet, nullptr);

		const auto lookAt = [&](double west, double south, double east, double north) {
			MBR area(west, south, east, north);
			projection(area);
			gis.SetMap(area);
		};
		const auto draw = [&](MemoryCanvas& canvas) {
			const auto start = Clock::now();
			DrawOnDeviceContext(gis, canvas.dc());
			::GdiFlush();
			return ms(start, Clock::now());
		};

		// Busan harbour: the frame does not wait for the cells.
		lookAt(128.95, 35.02, 129.15, 35.14);
		MemoryCanvas canvas(kWidth, kHeight);
		const double first = draw(canvas);
		EXPECT_EQ(layerSet->shownCount(), 0u) << "the cells are opened by the worker, not by the frame";
		EXPECT_GT(layerSet->pendingCount(), 0u);

		GISLibrary::BackgroundOpening::WaitUntilIdle();
		EXPECT_GT(told.load(), 0) << "the application is told when a cell is ready";
		EXPECT_EQ(layerSet->pendingCount(), 0u);

		// The next frame takes all that came and shows it.
		canvas.Clear();
		const double second = draw(canvas);
		const std::size_t busan = layerSet->shownCount();
		EXPECT_GT(busan, 0u);
		EXPECT_EQ(layerSet->openCount(), busan);
		std::size_t nonWhite = 0;
		std::size_t colours = 0;
		canvas.Measure(nonWhite, colours);
		EXPECT_GT(nonWhite, static_cast<std::size_t>(kWidth) * kHeight / 10);
		EXPECT_TRUE(canvas.SavePng(OutputDirectory() / "exchange-set-background.png"));

		// The whole south coast: until its cells are there, the ones of Busan stay.
		lookAt(126.0, 33.8, 130.0, 35.6);
		canvas.Clear();
		const double moved = draw(canvas);
		EXPECT_GT(layerSet->pendingCount(), 0u);
		EXPECT_EQ(layerSet->shownCount(), busan) << "the charts shown before stay until the new ones are ready";
		canvas.Measure(nonWhite, colours);
		EXPECT_GT(nonWhite, 0u);

		GISLibrary::BackgroundOpening::WaitUntilIdle();
		canvas.Clear();
		draw(canvas);
		EXPECT_EQ(layerSet->pendingCount(), 0u);
		EXPECT_GT(layerSet->shownCount(), 0u);
		EXPECT_GT(layerSet->cachedCount(), 0u) << "the cells of Busan left for the cache";

		std::cout << std::format("[ background ] first frame {:.0f} ms with no cell, {:.0f} ms with {} cells, {:.0f} ms after moving on; told {} times",
			first, second, busan, moved, told.load()) << std::endl;
	}   // the library goes while background opening is still on: nothing is left running for it
}

// System Database work item SDB-7: datasets installed once are drawn after a restart by S-98 E-1.3
// selection: nothing is opened at start-up, a view opens only the cells it needs.
TEST(RenderSmoke, SystemDatabaseChartLoadsBySelectionAfterRestart)
{
	const auto cells = testpaths::tdsRoot() / L"KOR_TDS" / L"S100_ROOT" / L"S-101" / L"DATASET_FILES";
	if (!std::filesystem::exists(cells))
	{
		GTEST_SKIP() << "reference exchange set not available: " << cells.string();
	}
	const auto root = testpaths::tempDir() / L"SystemDatabaseChart";
	std::filesystem::remove_all(root);

	// Every cell over Busan, from the overview to the harbour plans.
	const char* busan[] = { "101KR00659C81", "101KR00659C82", "101KR005G3B33", "101KR004G3B30", "101KR003G3B00", "101KR002G3000", "101KR001G0000" };
	{
		GISLibrary::SystemDatabaseSession session(root);
		ASSERT_EQ(session.importer().importFeatureCatalogue(testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").outcome,
			s100::sdb::ImportOutcome::Added);
		ASSERT_EQ(session.importer().importPortrayalCatalogue(testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal").outcome,
			s100::sdb::ImportOutcome::Added);
		for (const char* name : busan)
		{
			const auto file = cells / name / (std::string(name) + ".000");
			ASSERT_EQ(session.importer().importDataset(file).outcome, s100::sdb::ImportOutcome::Added) << name;
		}
	}

	// "Restart": a new library instance over the same System Database.
	CGISLibraryApp gis;
	auto* catalogues = gis.GetCatalogManager();
	const ScreenRect view{ 0, 0, kWidth, kHeight };
	gis.SetScreen(view);

	GISLibrary::SystemDatabaseSession session(root);
	session.attach(*gis.GetLayerManager(), *catalogues);
	auto* chart = session.chart();
	ASSERT_NE(chart, nullptr);
	EXPECT_GE(chart->GetSelector().coverages().size(), 7u);   // some cells have more than one
	EXPECT_EQ(chart->GetLayerSet().openCount(), 0u) << "nothing is opened at start-up";
	EXPECT_TRUE(catalogues->FCs.empty()) << "nor is a catalogue read";

	const auto drawOn = [&](MemoryCanvas& canvas, double west, double south, double east, double north, const char* name) {
		MBR area(west, south, east, north);
		projection(area);
		gis.SetMap(area);
		DrawOnDeviceContext(gis, canvas.dc());
		std::size_t nonWhite = 0;
		std::size_t colours = 0;
		canvas.Measure(nonWhite, colours);
		const auto png = OutputDirectory() / (std::string("sdb-chart-") + name + ".png");
		EXPECT_TRUE(canvas.SavePng(png));
		std::cout << "[ sdb chart ] " << name << " 1:" << gis.GetScaler()->GetCurrentScale() << " shown "
			<< chart->GetLayerSet().shownCount() << ", cached " << chart->GetLayerSet().cachedCount() << ", opened so far "
			<< chart->GetLayerSet().openCount() << ", " << png.string() << std::endl;
		EXPECT_GT(nonWhite, static_cast<std::size_t>(kWidth) * kHeight / 50) << name << ": the chart is (almost) blank";
	};
	const auto drawAt = [&](double west, double south, double east, double north, const char* name) {
		MemoryCanvas canvas(kWidth, kHeight);
		drawOn(canvas, west, south, east, north, name);
	};

	drawAt(129.00, 35.05, 129.10, 35.11, "busan-harbour");
	const std::size_t harbour = chart->GetLayerSet().shownCount();
	EXPECT_GT(harbour, 0u);
	EXPECT_LT(harbour, 7u);
	EXPECT_EQ(catalogues->FCs.size(), 1u);

	drawAt(126.0, 33.0, 131.0, 37.0, "south-coast");
	EXPECT_GT(chart->GetLayerSet().cachedCount(), 0u) << "the harbour cells left the view for the cache";

	const std::size_t opened = chart->GetLayerSet().openCount();
	drawAt(129.00, 35.05, 129.10, 35.11, "busan-harbour-again");
	EXPECT_EQ(chart->GetLayerSet().openCount(), opened) << "coming back parses nothing again";

	// Where the installed datasets are: their outlines are drawn when asked for, as long as the
	// view shows no dataset. A view that shows one is drawn the same with and without them.
	struct CoverageScope
	{
		~CoverageScope() { ENCCommon::SHOW_DATASET_COVERAGE = false; }
	} coverageScope;
	MemoryCanvas plain(kWidth, kHeight);
	drawOn(plain, 124.0, 32.0, 132.0, 39.0, "korea");
	ASSERT_GT(chart->GetLayerSet().shownCount(), 0u);
	ENCCommon::SHOW_DATASET_COVERAGE = true;
	MemoryCanvas outlined(kWidth, kHeight);
	drawOn(outlined, 124.0, 32.0, 132.0, 39.0, "korea-coverage");
	// No pixel of the display is white under the area of no data: the pictures are compared.
	EXPECT_EQ(outlined.DifferingPixels(plain), 0u) << "outlines over a chart that is drawn";

	// The land of the background map is seen where no chart is: the chart draws its datasets with
	// a layer manager of its own, and that one lays no second area of no data over the land.
	ENCCommon::SHOW_DATASET_COVERAGE = false;
	const auto world = testpaths::repoRoot() / "ProgramData" / "World" / "World.shp";
	if (std::filesystem::exists(world))
	{
		ASSERT_TRUE(gis.AddBackgroundLayer(world.wstring()));
		MemoryCanvas withLand(kWidth, kHeight);
		drawOn(withLand, 124.0, 32.0, 132.0, 39.0, "korea-land");
		const auto color = PortrayalRender::Color(catalogues->getPC("S-101"), L"LANDA");
		const auto byte = [](float part) { return static_cast<std::uint32_t>(std::lround(part * 255.0f)); };
		const std::uint32_t landColour = byte(color.r) << 16 | byte(color.g) << 8 | byte(color.b);
		// West of the charts of Korea is China.
		std::size_t land = 0;
		for (int y = 0; y < kHeight; ++y)
		{
			for (int x = 0; x < kWidth / 4; ++x)
			{
				land += withLand.Pixel(x, y) == landColour ? 1 : 0;
			}
		}
		EXPECT_GT(land, 10000u) << "the land of the background map is not seen beside the charts";
	}

	session.detach();
	EXPECT_TRUE(gis.GetLayerManager()->layers.empty());
}

// A gridded dataset (S-102) has no display scales: the System Database chart shows it whenever its
// bounding box meets the view, and draws the grid itself.
// Coverage backport CV-3 (Documents/TechDocs/2026-11-11-coverage-backport-plan.md): the S-102
// portrayal catalogue's rules colour the grid, drawn as one image.
TEST(RenderSmoke, SystemDatabaseChartDrawsS102Grid)
{
	const auto grid = testpaths::tdsRoot() / L"KOR_TDS" / L"KOR_S-102" / L"S-102" / L"102KR00T4G3B3000026.h5";
	if (!std::filesystem::exists(grid))
	{
		GTEST_SKIP() << "S-102 test grid not available: " << grid.string();
	}
	const auto root = testpaths::tempDir() / L"SystemDatabaseChartS102";
	std::filesystem::remove_all(root);
	{
		GISLibrary::SystemDatabaseSession session(root);
		ASSERT_EQ(session.importer().importFeatureCatalogue(testpaths::repoRoot() / "ProgramData" / "FC" / "S-102_FC.xml").outcome,
			s100::sdb::ImportOutcome::Added);
		// The portrayal catalogue as IHO delivers it.
		const auto pcZip = testpaths::tdsRoot() / L"FC_PC" / L"S-102" / L"unzipped" / L"S-102" / L"CATALOGUES" / L"102_Portrayal_Catalogue_3.0.0.zip";
		if (!std::filesystem::exists(pcZip))
		{
			GTEST_SKIP() << "S-102 portrayal catalogue not available: " << pcZip.string();
		}
		ASSERT_EQ(session.importer().importPortrayalCatalogue(pcZip).outcome, s100::sdb::ImportOutcome::Added);
		ASSERT_EQ(session.importer().importDataset(grid).outcome, s100::sdb::ImportOutcome::Added);
	}

	CGISLibraryApp gis;
	auto* catalogues = gis.GetCatalogManager();
	const ScreenRect view{ 0, 0, kWidth, kHeight };
	gis.SetScreen(view);

	GISLibrary::SystemDatabaseSession session(root);
	session.attach(*gis.GetLayerManager(), *catalogues);
	auto* chart = session.chart();
	ASSERT_NE(chart, nullptr);
	const auto record = session.database().datasets().find("S-102", "102KR00T4G3B3000026");
	ASSERT_TRUE(record && record->bounds);

	MBR area(record->bounds->minX, record->bounds->minY, record->bounds->maxX, record->bounds->maxY);
	projection(area);
	gis.SetMap(area);
	MemoryCanvas canvas(kWidth, kHeight);
	DrawOnDeviceContext(gis, canvas.dc());
	std::size_t nonWhite = 0;
	std::size_t colours = 0;
	canvas.Measure(nonWhite, colours);
	const auto png = OutputDirectory() / "sdb-chart-s102.png";
	EXPECT_TRUE(canvas.SavePng(png));
	std::cout << "[ sdb chart ] S-102 1:" << gis.GetScaler()->GetCurrentScale() << " shown " << chart->GetLayerSet().shownCount()
		<< ", opened " << chart->GetLayerSet().openCount() << ", non-white " << nonWhite << ", colours " << colours << ", "
		<< png.string() << std::endl;
	EXPECT_TRUE(chart->GetLayerSet().isShown(record->id)) << "the grid is in view";
	if (auto* inner = chart->GetInnerLayers(); inner && inner->LayerCount() == 1)
	{
		// Portrayed by the S-102 catalogue: one CoverageFill of depth with its lookup table.
		auto* coverage = dynamic_cast<GISLibrary::CoverageDataset*>(inner->GetLayer(0)->GetSpatialObject());
		ASSERT_NE(coverage, nullptr) << "S-102 opens as a coverage portrayed by its catalogue";
		ASSERT_EQ(coverage->GetInstructions().size(), 1u);
		EXPECT_EQ(coverage->GetInstructions()[0].attributeCode, "depth");
		EXPECT_GE(coverage->GetInstructions()[0].lookup.size(), 3u);
	}
	EXPECT_GE(colours, 4u) << "white and the three depth classes of the two-shade table (DEPIT, DEPVS, DEPDW)";
}

// The same S-102 grid opened directly as a layer (not through the System Database): the reference
// for what the grid renderer draws.
TEST(RenderSmoke, DrawsS102GridAsLayer)
{
	const auto grid = testpaths::tdsRoot() / L"KOR_TDS" / L"KOR_S-102" / L"S-102" / L"102KR00T4G3B3000026.h5";
	if (!std::filesystem::exists(grid))
	{
		GTEST_SKIP() << "S-102 test grid not available: " << grid.string();
	}
	CGISLibraryApp gis;
	auto* catalogues = gis.GetCatalogManager();
	ASSERT_NE(catalogues->addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-102_FC.xml").string()), nullptr);
	// The S-102 PC 3.0.0 opens100-web ships, as a folder.
	const auto pc = testpaths::webDataRoot().parent_path() / L"pc" / L"S102_Portrayal" / L"portrayal_catalogue.xml";
	if (!std::filesystem::exists(pc))
	{
		GTEST_SKIP() << "S-102 portrayal catalogue not available: " << pc.string();
	}
	ASSERT_NE(catalogues->addPC(pc.wstring()), nullptr);
	const ScreenRect view{ 0, 0, kWidth, kHeight };
	gis.SetScreen(view);
	ASSERT_TRUE(gis.AddLayer(grid.wstring()));
	gis.SetViewMBR(view);
	MemoryCanvas canvas(kWidth, kHeight);
	DrawOnDeviceContext(gis, canvas.dc());
	std::size_t nonWhite = 0;
	std::size_t colours = 0;
	canvas.Measure(nonWhite, colours);
	const auto png = OutputDirectory() / "s102-layer.png";
	EXPECT_TRUE(canvas.SavePng(png));
	std::cout << "[ s102 layer ] onIC " << gis.GetLayerManager()->onIC << ", non-white " << nonWhite << ", colours " << colours
		<< ", " << png.string() << std::endl;
	EXPECT_GE(colours, 4u) << "white and the three depth classes of the two-shade table";
}

// S-111 surface currents: the arrows of the S-111 portrayal catalogue (XSLT rules, SCAROW symbols)
// at the grid points of the record in force at the display time, thinned as the chart is zoomed
// out (S-111 Edition 2.0.0 clauses 9.3.2 and 9.4).
TEST(RenderSmoke, DrawsS111ArrowsThinnedByZoom)
{
	const auto s111 = testpaths::tdsRoot() / L"KOR_TDS" / L"KOR_S-111" / L"S-111" / L"111KR00KR4_MOHID2K_G3B30_20260330_F36.h5";
	if (!std::filesystem::exists(s111))
	{
		GTEST_SKIP() << "KOR S-111 not available: " << s111.string();
	}
	using GISLibrary::CoverageDataset;
	const CoverageDataset::DisplaySettings original = CoverageDataset::GetDisplaySettings();

	CGISLibraryApp gis;
	auto* catalogues = gis.GetCatalogManager();
	ASSERT_NE(catalogues->addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-111_FC.xml").string()), nullptr);
	ASSERT_NE(catalogues->addPC((testpaths::repoRoot() / "ProgramData" / "PC" / "S111_Portrayal" / "portrayal_catalogue.xml").wstring()), nullptr);
	const ScreenRect view{ 0, 0, kWidth, kHeight };
	gis.SetScreen(view);
	ASSERT_TRUE(gis.AddLayer(s111.wstring()));
	auto* layer = gis.GetLayerManager()->GetLayer(gis.GetLayerManager()->LayerCount() - 1);
	auto* dataset = dynamic_cast<CoverageDataset*>(layer->m_spatialObject);
	ASSERT_NE(dataset, nullptr) << "S-111 opens as a coverage dataset";
	ASSERT_FALSE(dataset->GetInstructions().empty()) << "the XSLT rules give a coverage instruction";
	const auto& instruction = dataset->GetInstructions().front();
	EXPECT_EQ(instruction.attributeCode, "surfaceCurrentSpeed");
	ASSERT_EQ(instruction.lookup.size(), 9u) << "nine speed bands";
	ASSERT_TRUE(instruction.lookup.front().symbol);
	EXPECT_EQ(instruction.lookup.front().symbol->reference, "SCAROW01");
	EXPECT_EQ(instruction.lookup.front().symbol->rotationAttribute, "surfaceCurrentDirection");
	EXPECT_DOUBLE_EQ(instruction.lookup.front().symbol->defaultScaleFactor, 0.4);
	ASSERT_TRUE(instruction.lookup[4].symbol);
	EXPECT_EQ(instruction.lookup[4].symbol->scaleAttribute, "surfaceCurrentSpeed");
	EXPECT_DOUBLE_EQ(instruction.lookup[4].symbol->scaleFactor, 0.2);

	const auto span = CoverageDataset::DisplayTimeSpan();
	ASSERT_TRUE(span) << "the S-111 records are known";

	struct Frame
	{
		CoverageDataset::SymbolStatus status;
		std::size_t nonWhite = 0;
		std::size_t colours = 0;
	};
	const auto render = [&](const char* name) {
		MemoryCanvas canvas(kWidth, kHeight);
		DrawOnDeviceContext(gis, canvas.dc());
		::GdiFlush();
		Frame frame{ .status = dataset->LastSymbolStatus() };
		canvas.Measure(frame.nonWhite, frame.colours);
		const auto png = OutputDirectory() / (std::string("s111-") + name + ".png");
		EXPECT_TRUE(canvas.SavePng(png));
		std::cout << "[ s111 ] " << name << ": 1:" << gis.GetScaler()->GetCurrentScale() << ", every " << frame.status.thinningFactor
			<< " node(s), " << frame.status.drawn << " arrows, non-white " << frame.nonWhite << ", colours " << frame.colours
			<< ", " << png.string() << std::endl;
		return frame;
	};

	gis.SetMap(layer->GetMBR());

	// No time set and no record at the system clock: the first record is drawn, and reported.
	CoverageDataset::SetDisplaySettings({});
	EXPECT_EQ(CoverageDataset::CurrentDisplayTimeStatus().atFirstRecord, 1u);
	EXPECT_EQ(CoverageDataset::CurrentDisplayTimeStatus().firstRecordShown, span->first);
	EXPECT_EQ(CoverageDataset::CurrentDisplayTimeStatus().withoutRecord, 0u);
	EXPECT_GT(render("system-clock").status.drawn, 0u);

	// Clause 9.4: nothing before the first record at a set time.
	CoverageDataset::SetDisplaySettings({ .time = span->first - std::chrono::hours(1) });
	EXPECT_EQ(CoverageDataset::CurrentDisplayTimeStatus().datasets, 1u);
	EXPECT_EQ(CoverageDataset::CurrentDisplayTimeStatus().withoutRecord, 1u) << "the viewer says why nothing is drawn";
	const Frame before = render("before");
	EXPECT_EQ(before.status.drawn, 0u);

	// At the first record, fitted to the screen. The Korean grid is coarse (about 2 km): its
	// arrows have room at this scale, and every grid point is drawn.
	CoverageDataset::SetDisplaySettings({ .time = span->first });
	EXPECT_EQ(CoverageDataset::CurrentDisplayTimeStatus().withoutRecord, 0u);
	const Frame fitted = render("fitted");
	EXPECT_GT(fitted.status.drawn, 0u);
	EXPECT_EQ(fitted.status.thinningFactor, 1);
	EXPECT_GT(fitted.nonWhite, before.nonWhite);
	EXPECT_GE(fitted.colours, 2u) << "white and at least one speed band";

	// Zooming out brings the grid points together: fewer and fewer rows and columns are drawn.
	int factor = 1;
	Frame thinned = fitted;
	for (int step = 0; step < 4; ++step)
	{
		gis.GetScaler()->ZoomOut(100);
		thinned = render(("out-" + std::to_string(step + 1)).c_str());
		EXPECT_GE(thinned.status.thinningFactor, factor) << "coarser as the chart is zoomed out";
		factor = thinned.status.thinningFactor;
	}
	EXPECT_GT(thinned.status.thinningFactor, 2) << "at a sixteenth of the size the arrows would run over each other";
	EXPECT_GT(thinned.status.drawn, 0u);

	// The same view without thinning: every grid point, which is far more arrows.
	CoverageDataset::SetDisplaySettings({ .time = span->first, .thinSymbols = false });
	const Frame dense = render("out-unthinned");
	EXPECT_EQ(dense.status.thinningFactor, 1);
	EXPECT_GT(dense.status.drawn, thinned.status.drawn * static_cast<std::size_t>(thinned.status.thinningFactor));
	EXPECT_GT(dense.nonWhite, thinned.nonWhite);

	// Zooming back in thins less, down to every grid point again.
	CoverageDataset::SetDisplaySettings({ .time = span->first });
	Frame zoomed = thinned;
	for (int step = 0; step < 12 && zoomed.status.thinningFactor > 1; ++step)
	{
		gis.GetScaler()->ZoomIn(50);
		zoomed = render(("in-" + std::to_string(step + 1)).c_str());
		EXPECT_LE(zoomed.status.thinningFactor, factor);
		factor = zoomed.status.thinningFactor;
	}
	EXPECT_EQ(zoomed.status.thinningFactor, 1) << "zoomed in far enough, nothing is left out";

	// The pick report gives the speed and direction under a point with data.
	const auto& feature = dataset->GetCoverage()->dataset().features.front();
	const auto speedIndex = feature.componentIndex("surfaceCurrentSpeed");
	ASSERT_TRUE(speedIndex);
	const auto speeds = dataset->GetCoverage()->readValues(feature.id, { .timeIndex = 0, .component = *speedIndex });
	ASSERT_TRUE(speeds);
	const double fill = feature.components[*speedIndex].fillValue;
	const auto valid = std::ranges::find_if(*speeds, [&](float value) { return !s100::coverage::isNoData(value, fill) && value > 0; });
	ASSERT_NE(valid, speeds->end());
	const auto index = static_cast<int>(valid - speeds->begin());
	const auto section = dataset->PickAt(s100::coverage::gridPosition(feature.grid, index % feature.grid.cols, index / feature.grid.cols));
	CoverageDataset::SetDisplaySettings(original);
	ASSERT_TRUE(section);
	EXPECT_EQ(section->product, "S-111");
	for (const auto& [name, value] : section->rows)
	{
		std::cout << "[ s111 pick ] " << name << ": " << value << std::endl;
	}
	EXPECT_GE(section->rows.size(), 3u) << "time, speed and direction";
}

// S-111 through the System Database, as the viewer shows it: installed with its catalogues, picked
// by the chart for the view and drawn as arrows, alone and over an S-101 cell with S-102 and S-104.
TEST(RenderSmoke, SystemDatabaseChartDrawsS111)
{
	const auto tds = testpaths::tdsRoot() / L"KOR_TDS";
	const auto s111 = tds / L"KOR_S-111" / L"S-111" / L"111KR00KR4_MOHID2K_G3B30_20260330_F36.h5";
	const auto s104 = tds / L"KOR_S-104" / L"S-104" / L"104KR00KR4_MOHID2K_G3B30_20260330_F36.h5";
	const auto s102 = tds / L"KOR_S-102" / L"S-102" / L"102KR00T4G3B3000026.h5";
	const auto cell = tds / L"S100_ROOT" / L"S-101" / L"DATASET_FILES" / L"101KR005G3B33" / L"101KR005G3B33.000";
	const auto s102pc = testpaths::webDataRoot().parent_path() / L"pc" / L"S102_Portrayal";
	for (const auto& path : { s111, s104, s102, cell, s102pc })
	{
		if (!std::filesystem::exists(path))
		{
			GTEST_SKIP() << "test data not available: " << path.string();
		}
	}
	using GISLibrary::CoverageDataset;
	const CoverageDataset::DisplaySettings original = CoverageDataset::GetDisplaySettings();
	CoverageDataset::SetDisplaySettings({});

	const auto install = [&](const std::filesystem::path& root, bool withCharts) {
		std::filesystem::remove_all(root);
		GISLibrary::SystemDatabaseSession session(root);
		auto& importer = session.importer();
		const auto fc = testpaths::repoRoot() / "ProgramData" / "FC";
		const auto pc = testpaths::repoRoot() / "ProgramData" / "PC";
		ASSERT_EQ(importer.importFeatureCatalogue(fc / "S-111_FC.xml").outcome, s100::sdb::ImportOutcome::Added);
		ASSERT_EQ(importer.importPortrayalCatalogue(pc / "S111_Portrayal").outcome, s100::sdb::ImportOutcome::Added);
		ASSERT_EQ(importer.importDataset(s111).outcome, s100::sdb::ImportOutcome::Added);
		if (withCharts)
		{
			ASSERT_EQ(importer.importFeatureCatalogue(fc / "S-101_FC.xml").outcome, s100::sdb::ImportOutcome::Added);
			ASSERT_EQ(importer.importPortrayalCatalogue(pc / "S101_Portrayal").outcome, s100::sdb::ImportOutcome::Added);
			ASSERT_EQ(importer.importFeatureCatalogue(fc / "S-102_FC.xml").outcome, s100::sdb::ImportOutcome::Added);
			ASSERT_EQ(importer.importPortrayalCatalogue(s102pc).outcome, s100::sdb::ImportOutcome::Added);
			ASSERT_EQ(importer.importFeatureCatalogue(fc / "S-104_FC.xml").outcome, s100::sdb::ImportOutcome::Added);
			ASSERT_EQ(importer.importDataset(cell).outcome, s100::sdb::ImportOutcome::Added);
			ASSERT_EQ(importer.importDataset(s102).outcome, s100::sdb::ImportOutcome::Added);
			ASSERT_EQ(importer.importDataset(s104).outcome, s100::sdb::ImportOutcome::Added);
		}
	};

	const auto draw = [&](const std::filesystem::path& root, const char* name) {
		CGISLibraryApp gis;
		auto* catalogues = gis.GetCatalogManager();
		const ScreenRect view{ 0, 0, kWidth, kHeight };
		gis.SetScreen(view);
		GISLibrary::SystemDatabaseSession session(root);
		session.attach(*gis.GetLayerManager(), *catalogues);
		// Off Busan, a few grid nodes across: the view of the report that S-111 was not drawn.
		MBR area(129.12, 35.11, 129.21, 35.17);
		projection(area);
		gis.SetMap(area);
		MemoryCanvas canvas(kWidth, kHeight);
		DrawOnDeviceContext(gis, canvas.dc());
		::GdiFlush();
		EXPECT_TRUE(canvas.SavePng(OutputDirectory() / (std::string("sdb-chart-s111-") + name + ".png")));
		std::size_t arrows = 0;
		std::size_t datasets = 0;
		if (auto* inner = session.chart()->GetInnerLayers())
		{
			for (int i = 0; i < inner->LayerCount(); ++i)
			{
				auto* coverage = dynamic_cast<CoverageDataset*>(inner->GetLayer(i)->GetSpatialObject());
				if (coverage && coverage->GetCoverage() && coverage->GetCoverage()->dataset().productId == "S-111")
				{
					++datasets;
					arrows += coverage->LastSymbolStatus().drawn;
					std::cout << "[ sdb chart ] S-111 " << name << ": instructions " << coverage->GetInstructions().size() << ", arrows "
						<< coverage->LastSymbolStatus().drawn << ", every " << coverage->LastSymbolStatus().thinningFactor << std::endl;
				}
			}
		}
		std::cout << "[ sdb chart ] S-111 " << name << ": 1:" << gis.GetScaler()->GetCurrentScale() << ", shown "
			<< session.chart()->GetLayerSet().shownCount() << ", S-111 layers " << datasets << ", arrows " << arrows << std::endl;
		EXPECT_EQ(datasets, 1u) << "the chart opens the S-111 in view";
		EXPECT_GT(arrows, 0u) << "its arrows are drawn";
		// What the arrows change on screen: the same view drawn again with the S-111 hidden by a
		// time before its records.
		CoverageDataset::SetDisplaySettings({ .time = s100::coverage::TimePoint{} });
		MemoryCanvas without(kWidth, kHeight);
		DrawOnDeviceContext(gis, without.dc());
		::GdiFlush();
		CoverageDataset::SetDisplaySettings({});
		const std::size_t changed = without.DifferingPixels(canvas);
		std::cout << "[ sdb chart ] S-111 " << name << ": pixels the arrows change " << changed << std::endl;
		EXPECT_GT(changed, 200u) << "the arrows show, over whatever else the chart draws";
	};
	const auto alone = testpaths::tempDir() / L"SystemDatabaseChartS111";
	const auto withCharts = testpaths::tempDir() / L"SystemDatabaseChartS111Charts";
	install(alone, false);
	draw(alone, "alone");
	install(withCharts, true);
	draw(withCharts, "charts");
	CoverageDataset::SetDisplaySettings(original);
}

// Coverage backport CV-6: water level adjustment in the viewer. KOR S-102 and the S-104 over it,
// opened as layers; with WLA at the first S-104 record (their datums differ, so only with the
// datum check overridden, as opens100-web's viewer offers for test data) the depths change.
TEST(RenderSmoke, AdjustsS102ByTheS104OnScreen)
{
	const auto s102 = testpaths::tdsRoot() / L"KOR_TDS" / L"KOR_S-102" / L"S-102" / L"102KR00T4G3B3000026.h5";
	const auto s104 = testpaths::tdsRoot() / L"KOR_TDS" / L"KOR_S-104" / L"S-104" / L"104KR00KR4_MOHID2K_G3B30_20260330_F36.h5";
	const auto pc = testpaths::webDataRoot().parent_path() / L"pc" / L"S102_Portrayal" / L"portrayal_catalogue.xml";
	if (!std::filesystem::exists(s102) || !std::filesystem::exists(s104) || !std::filesystem::exists(pc))
	{
		GTEST_SKIP() << "KOR S-102/S-104 or the S-102 PC not available";
	}
	using GISLibrary::CoverageDataset;
	const CoverageDataset::DepthSettings original = CoverageDataset::GetDepthSettings();

	CGISLibraryApp gis;
	auto* catalogues = gis.GetCatalogManager();
	ASSERT_NE(catalogues->addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-102_FC.xml").string()), nullptr);
	ASSERT_NE(catalogues->addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-104_FC.xml").string()), nullptr);
	ASSERT_NE(catalogues->addPC(pc.wstring()), nullptr);
	const ScreenRect view{ 0, 0, kWidth, kHeight };
	gis.SetScreen(view);
	ASSERT_TRUE(gis.AddLayer(s104.wstring()));
	ASSERT_TRUE(gis.AddLayer(s102.wstring()));
	ASSERT_TRUE(CoverageDataset::WaterLevelTimeSpan()) << "the S-104 records are known";

	const auto render = [&](const char* name, std::vector<std::uint32_t>& pixels) {
		// Fit the S-102 layer: the last one added.
		gis.SetMap(gis.GetLayerManager()->GetLayer(gis.GetLayerManager()->LayerCount() - 1)->GetMBR());
		MemoryCanvas canvas(kWidth, kHeight);
		DrawOnDeviceContext(gis, canvas.dc());
		::GdiFlush();
		const auto png = OutputDirectory() / (std::string("s102-wla-") + name + ".png");
		EXPECT_TRUE(canvas.SavePng(png));
		std::size_t nonWhite = 0, colours = 0;
		canvas.Measure(nonWhite, colours);
		std::cout << "[ wla ] " << name << ": non-white " << nonWhite << ", colours " << colours << ", " << png.string() << std::endl;
		pixels.assign(static_cast<std::size_t>(kWidth) * kHeight, 0);
		BITMAPINFO info{};
		info.bmiHeader = { sizeof(BITMAPINFOHEADER), kWidth, -kHeight, 1, 32, BI_RGB };
		HBITMAP bitmap = static_cast<HBITMAP>(::GetCurrentObject(canvas.dc(), OBJ_BITMAP));
		::GetDIBits(canvas.dc(), bitmap, 0, kHeight, pixels.data(), &info, DIB_RGB_COLORS);
	};

	std::vector<std::uint32_t> plain;
	render("off", plain);

	CoverageDataset::DepthSettings wla = original;
	wla.adjustment.wla = s100::coverage::WlaMethod::instant(CoverageDataset::WaterLevelTimeSpan()->first);
	wla.adjustment.ignoreIncompatibleDatums = true;
	CoverageDataset::SetDepthSettings(wla);
	std::vector<std::uint32_t> adjusted;
	render("instant", adjusted);
	const auto status = CoverageDataset::CurrentWlaStatus();

	// The pick report at a cell WLA adjusted: the file's depth, the water level and the adjusted
	// depth (S-98 D-2 item 3b), and the portrayal entry.
	auto* dataset = dynamic_cast<CoverageDataset*>(gis.GetLayerManager()->GetLayer(gis.GetLayerManager()->LayerCount() - 1)->m_spatialObject);
	ASSERT_NE(dataset, nullptr);
	const auto* source = dynamic_cast<const s100::coverage::WaterLevelAdjustedCoverage*>(dataset->GetCoverage());
	ASSERT_NE(source, nullptr);
	const auto& feature = source->dataset().features.front();
	const auto* adjustment = source->adjustment(feature.id);
	ASSERT_NE(adjustment, nullptr);
	const auto applied = std::ranges::find(adjustment->applied, std::uint8_t{ 1 });
	ASSERT_NE(applied, adjustment->applied.end());
	const auto index = static_cast<int>(applied - adjustment->applied.begin());
	const auto position = s100::coverage::gridPosition(feature.grid, index % feature.grid.cols, index / feature.grid.cols);
	const auto sections = CoverageDataset::PickAllAt(position);
	CoverageDataset::SetDepthSettings(original);
	ASSERT_EQ(sections.size(), 1u);
	const auto& section = sections.front();
	EXPECT_EQ(section.product, "S-102");
	std::map<std::string, std::string> rows(section.rows.begin(), section.rows.end());
	for (const auto& [name, value] : section.rows)
	{
		std::cout << "[ wla pick ] " << name << ": " << value << std::endl;
	}
	EXPECT_TRUE(rows.contains("Water level"));
	EXPECT_TRUE(rows.contains("Portrayal"));
	ASSERT_TRUE(rows.contains("Depth (adjusted)"));
	EXPECT_NE(rows["Depth (adjusted)"].find("[WLA "), std::string::npos);
	const double raw = (*source->base().readValues(feature.id, {}))[index];
	const double level = adjustment->waterLevel[index];
	EXPECT_EQ(rows["Depth (adjusted)"].substr(0, rows["Depth (adjusted)"].find(' ')), std::format("{:.2f}", (*adjustment->depth)[index]));
	std::cout << "[ wla pick ] raw " << raw << ", water level " << level << std::endl;
	EXPECT_TRUE(CoverageDataset::PickAllAt({ .lon = 0, .lat = 0 }).empty()) << "nothing outside the data";

	EXPECT_GT(status.applied, 0u);
	EXPECT_TRUE(status.issues.contains(s100::coverage::WlaIssue::IncompatibleDatums));
	const auto changed = std::inner_product(plain.begin(), plain.end(), adjusted.begin(), std::size_t{ 0 }, std::plus<>(),
		[](std::uint32_t a, std::uint32_t b) { return a != b ? std::size_t{ 1 } : std::size_t{ 0 }; });
	std::cout << "[ wla ] pixels changed by WLA: " << changed << std::endl;
	EXPECT_GT(changed, 0u) << "adjusted depths draw differently (shading, contour, WLA boundary)";
}

// Coverage backport CV-4: with the enhanced safety contour on, the S-101 depth features
// (DepthArea, DredgedArea, DepthContour) are not drawn where S-102 data covers the water (S-98 D-1).
TEST(RenderSmoke, SuppressesS101DepthFeaturesUnderS102)
{
	const auto cell = testpaths::tdsRoot() / L"KOR_TDS" / L"S100_ROOT" / L"S-101" / L"DATASET_FILES" / L"101KR004G3B30" / L"101KR004G3B30.000";
	const auto s102 = testpaths::tdsRoot() / L"KOR_TDS" / L"KOR_S-102" / L"S-102" / L"102KR00T4G3B3000026.h5";
	if (!std::filesystem::exists(cell) || !std::filesystem::exists(s102))
	{
		GTEST_SKIP() << "KOR S-101/S-102 not available";
	}
	using GISLibrary::CoverageDataset;
	const CoverageDataset::DepthSettings original = CoverageDataset::GetDepthSettings();

	CGISLibraryApp gis;
	auto* catalogues = gis.GetCatalogManager();
	ASSERT_NE(catalogues->addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()), nullptr);
	auto* s101pc = catalogues->addPC((testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal" / "portrayal_catalogue.xml").wstring());
	ASSERT_NE(s101pc, nullptr);
	// The S-102 without its portrayal catalogue: open, with its data outline, but not drawn, so what
	// changes with ESC on is the S-101 depth portrayal alone.
	ASSERT_NE(catalogues->addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-102_FC.xml").string()), nullptr);
	const ScreenRect view{ 0, 0, kWidth, kHeight };
	gis.SetScreen(view);
	ASSERT_TRUE(gis.AddLayer(cell.wstring()));
	ASSERT_TRUE(gis.AddLayer(s102.wstring()));
	gis.SetMap(gis.GetLayerManager()->GetLayer(0)->GetMBR());

	const auto render = [&](bool esc, const char* name) {
		CoverageDataset::DepthSettings settings = original;
		settings.enhancedSafetyContour = esc;
		CoverageDataset::SetDepthSettings(settings);
		MemoryCanvas canvas(kWidth, kHeight);
		DrawOnDeviceContext(gis, canvas.dc());
		::GdiFlush();
		const auto png = OutputDirectory() / (std::string("s101-under-s102-") + name + ".png");
		EXPECT_TRUE(canvas.SavePng(png));
		std::cout << "[ suppression ] " << name << ": " << png.string() << std::endl;
		std::vector<std::uint32_t> pixels(static_cast<std::size_t>(kWidth) * kHeight, 0);
		BITMAPINFO info{};
		info.bmiHeader = { sizeof(BITMAPINFOHEADER), kWidth, -kHeight, 1, 32, BI_RGB };
		::GetDIBits(canvas.dc(), static_cast<HBITMAP>(::GetCurrentObject(canvas.dc(), OBJ_BITMAP)), 0, kHeight, pixels.data(), &info, DIB_RGB_COLORS);
		return pixels;
	};
	const auto off = render(false, "esc-off");
	const auto on = render(true, "esc-on");
	// The S-102 data outlines on the screen, as a bounding box: nothing outside it may change.
	const auto rings = CoverageDataset::SuppressionRings();
	long left = kWidth, top = kHeight, right = 0, bottom = 0;
	for (const auto& ring : rings)
	{
		for (const auto& position : ring)
		{
			double x = position.lon;
			double y = position.lat;
			projection(x, y);
			long sx = 0, sy = 0;
			gis.WorldToDevice(x, y, &sx, &sy);
			left = (std::min)(left, sx);
			right = (std::max)(right, sx);
			top = (std::min)(top, sy);
			bottom = (std::max)(bottom, sy);
		}
	}
	CoverageDataset::SetDepthSettings(original);

	EXPECT_FALSE(CoverageDataset::SuppressionVersion() == 0);
	// A clear difference, not the rounding of drawing through a layer.
	const auto differs = [](std::uint32_t a, std::uint32_t b) {
		for (int shift : { 0, 8, 16 })
		{
			if (std::abs(static_cast<int>((a >> shift) & 0xFF) - static_cast<int>((b >> shift) & 0xFF)) > 8) return true;
		}
		return false;
	};
	const auto changed = std::inner_product(off.begin(), off.end(), on.begin(), std::size_t{ 0 }, std::plus<>(),
		[&](std::uint32_t a, std::uint32_t b) { return differs(a, b) ? std::size_t{ 1 } : std::size_t{ 0 }; });
	std::cout << "[ suppression ] pixels that differ clearly with ESC on: " << changed << std::endl;
	EXPECT_GT(changed, 100000u) << "the S-101 depth areas under the S-102 data are not drawn";
	EXPECT_FALSE(rings.empty());
	// Outside the data (a few pixels of margin for antialiasing) the S-101 depth features stay.
	std::size_t outside = 0;
	for (int y = 0; y < kHeight; ++y)
	{
		for (int x = 0; x < kWidth; ++x)
		{
			const bool beyond = x < left - 3 || x > right + 3 || y < top - 3 || y > bottom + 3;
			const auto i = static_cast<std::size_t>(y) * kWidth + x;
			if (beyond && differs(off[i], on[i])) ++outside;
		}
	}
	std::cout << "[ suppression ] S-102 data on screen: " << left << "," << top << " - " << right << "," << bottom
		<< "; differing pixels outside it: " << outside << std::endl;
	EXPECT_EQ(outside, 0u) << "S-101 depth features outside the S-102 data are suppressed too";

	// Where they differ, in red over the ESC-on picture, for a person to look at.
	std::vector<std::uint32_t> diff(on.size());
	for (std::size_t i = 0; i < on.size(); ++i)
	{
		diff[i] = differs(on[i], off[i]) ? 0x00FF0000u : ((on[i] >> 1) & 0x007F7F7Fu) | 0x00808080u;
	}
	MemoryCanvas canvas(kWidth, kHeight);
	BITMAPINFO info{};
	info.bmiHeader = { sizeof(BITMAPINFOHEADER), kWidth, -kHeight, 1, 32, BI_RGB };
	::SetDIBitsToDevice(canvas.dc(), 0, 0, kWidth, kHeight, 0, 0, 0, kHeight, diff.data(), &info, DIB_RGB_COLORS);
	const auto png = OutputDirectory() / "s101-under-s102-diff.png";
	EXPECT_TRUE(canvas.SavePng(png));
	std::cout << "[ suppression ] differences: " << png.string() << std::endl;
}


// Coverage backport CV-7: KOR S-102 and S-104 with the Busan S-101 cells through the System
// Database chart, drawn at several scales with the enhanced safety contour and with WLA, each view
// timed on its first frame (datasets opened, portrayed, adjusted) and on the next one. The System
// Database is left in place for a run of the viewer (OPENS100_SDB_ROOT=<temp>\OpenS100Tests\CoverageChart).
TEST(RenderSmoke, CoverageChartAtScales)
{
	const auto cells = testpaths::tdsRoot() / L"KOR_TDS" / L"S100_ROOT" / L"S-101" / L"DATASET_FILES";
	const auto s102 = testpaths::tdsRoot() / L"KOR_TDS" / L"KOR_S-102" / L"S-102" / L"102KR00T4G3B3000026.h5";
	const auto s104 = testpaths::tdsRoot() / L"KOR_TDS" / L"KOR_S-104" / L"S-104" / L"104KR00KR4_MOHID2K_G3B30_20260330_F36.h5";
	const auto pcZip = testpaths::tdsRoot() / L"FC_PC" / L"S-102" / L"unzipped" / L"S-102" / L"CATALOGUES" / L"102_Portrayal_Catalogue_3.0.0.zip";
	for (const auto& path : { cells, s102, s104, pcZip })
	{
		if (!std::filesystem::exists(path))
		{
			GTEST_SKIP() << "not available: " << path.string();
		}
	}
	using GISLibrary::CoverageDataset;
	using Clock = std::chrono::steady_clock;
	const auto root = testpaths::tempDir() / L"CoverageChart";
	std::filesystem::remove_all(root);
	const char* busan[] = { "101KR00659C81", "101KR00659C82", "101KR005G3B33", "101KR004G3B30", "101KR003G3B00", "101KR002G3000", "101KR001G0000" };
	{
		GISLibrary::SystemDatabaseSession session(root);
		auto& importer = session.importer();
		const auto fc = testpaths::repoRoot() / "ProgramData" / "FC";
		ASSERT_EQ(importer.importFeatureCatalogue(fc / "S-101_FC.xml").outcome, s100::sdb::ImportOutcome::Added);
		ASSERT_EQ(importer.importPortrayalCatalogue(testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal").outcome, s100::sdb::ImportOutcome::Added);
		ASSERT_EQ(importer.importFeatureCatalogue(fc / "S-102_FC.xml").outcome, s100::sdb::ImportOutcome::Added);
		ASSERT_EQ(importer.importPortrayalCatalogue(pcZip).outcome, s100::sdb::ImportOutcome::Added);
		ASSERT_EQ(importer.importFeatureCatalogue(fc / "S-104_FC.xml").outcome, s100::sdb::ImportOutcome::Added);
		for (const char* name : busan)
		{
			ASSERT_EQ(importer.importDataset(cells / name / (std::string(name) + ".000")).outcome, s100::sdb::ImportOutcome::Added) << name;
		}
		ASSERT_EQ(importer.importDataset(s102).outcome, s100::sdb::ImportOutcome::Added);
		ASSERT_EQ(importer.importDataset(s104).outcome, s100::sdb::ImportOutcome::Added);
	}

	CGISLibraryApp gis;
	auto* catalogues = gis.GetCatalogManager();
	const ScreenRect view{ 0, 0, kWidth, kHeight };
	gis.SetScreen(view);
	GISLibrary::SystemDatabaseSession session(root);
	session.attach(*gis.GetLayerManager(), *catalogues);
	const auto record = session.database().datasets().find("S-102", "102KR00T4G3B3000026");
	ASSERT_TRUE(record && record->bounds);
	const double cx = (record->bounds->minX + record->bounds->maxX) / 2;
	const double cy = (record->bounds->minY + record->bounds->maxY) / 2;
	const double hw = (record->bounds->maxX - record->bounds->minX) / 2;
	const double hh = (record->bounds->maxY - record->bounds->minY) / 2;

	const CoverageDataset::DepthSettings original = CoverageDataset::GetDepthSettings();
	const auto ms = [](Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
	// The S-102 extent zoomed by `zoom` (1 fits it), drawn twice.
	const auto frame = [&](double zoom, const CoverageDataset::DepthSettings& settings, const std::string& name) {
		CoverageDataset::SetDepthSettings(settings);
		MBR area(cx - hw / zoom, cy - hh / zoom, cx + hw / zoom, cy + hh / zoom);
		projection(area);
		gis.SetMap(area);
		double times[2] = {};
		std::size_t nonWhite = 0;
		std::size_t colours = 0;
		for (double& time : times)
		{
			MemoryCanvas canvas(kWidth, kHeight);
			const auto start = Clock::now();
			DrawOnDeviceContext(gis, canvas.dc());
			::GdiFlush();
			time = ms(start, Clock::now());
			if (&time == &times[1])
			{
				canvas.Measure(nonWhite, colours);
				EXPECT_TRUE(canvas.SavePng(OutputDirectory() / ("cv7-" + name + ".png")));
			}
		}
		std::cout << "[ cv-7 ] " << name << " 1:" << static_cast<long long>(gis.GetScaler()->GetCurrentScale()) << "  first "
			<< std::format("{:.0f}", times[0]) << " ms, next " << std::format("{:.0f}", times[1]) << " ms, colours " << colours << std::endl;
		EXPECT_GT(nonWhite, static_cast<std::size_t>(kWidth) * kHeight / 50) << name;
	};

	CoverageDataset::DepthSettings esc = original;
	esc.enhancedSafetyContour = true;
	esc.adjustment = {};
	CoverageDataset::DepthSettings plain = esc;
	plain.enhancedSafetyContour = false;
	frame(1, plain, "fit-esc-off");
	frame(1, esc, "fit-esc-on");
	frame(0.25, esc, "out4-esc-on");
	frame(4, esc, "in4-esc-on");
	frame(16, esc, "in16-esc-on");
	const auto span = CoverageDataset::WaterLevelTimeSpan();
	ASSERT_TRUE(span) << "the S-104 is opened with the S-102";
	CoverageDataset::DepthSettings wla = esc;
	wla.adjustment.wla = s100::coverage::WlaMethod::instant(span->first);
	wla.adjustment.ignoreIncompatibleDatums = true;
	frame(1, wla, "fit-wla-instant");
	frame(4, wla, "in4-wla-instant");
	wla.adjustment.wla = s100::coverage::WlaMethod::period(span->first, span->first + std::chrono::hours(6));
	wla.adjustment.uncertainty = true;
	frame(1, wla, "fit-wla-period-uncertainty");
	EXPECT_GT(CoverageDataset::CurrentWlaStatus().applied, 0u);
	CoverageDataset::SetDepthSettings(original);
	session.detach();
}

// S-124 and S-128 GML datasets installed in the System Database are drawn by the chart where they
// lie: the KOR S-124 warning area off Busan North Port, the KOR S-128 product outlines.
namespace
{
	void DrawGmlFromSystemDatabase(const char* product, const wchar_t* pcFolder, const std::filesystem::path& file)
	{
		if (!std::filesystem::exists(file))
		{
			GTEST_SKIP() << product << " test data not available: " << file.string();
		}
		const auto root = testpaths::tempDir() / (L"SystemDatabaseChartGml-" + file.stem().wstring());
		std::filesystem::remove_all(root);
		{
			GISLibrary::SystemDatabaseSession session(root);
			const auto fc = std::string(product) + "_FC.xml";
			ASSERT_EQ(session.importer().importFeatureCatalogue(testpaths::repoRoot() / "ProgramData" / "FC" / fc).outcome,
				s100::sdb::ImportOutcome::Added);
			ASSERT_EQ(session.importer().importPortrayalCatalogue(testpaths::repoRoot() / "ProgramData" / "PC" / pcFolder).outcome,
				s100::sdb::ImportOutcome::Added);
			const auto imported = session.importer().importDataset(file);
			ASSERT_EQ(imported.outcome, s100::sdb::ImportOutcome::Added) << imported.message;
		}

		CGISLibraryApp gis;
		auto* catalogues = gis.GetCatalogManager();
		const ScreenRect view{ 0, 0, kWidth, kHeight };
		gis.SetScreen(view);

		GISLibrary::SystemDatabaseSession session(root);
		session.attach(*gis.GetLayerManager(), *catalogues);
		auto* chart = session.chart();
		ASSERT_NE(chart, nullptr);
		const auto record = session.database().datasets().find(product, file.stem().string());
		ASSERT_TRUE(record && record->bounds);

		// The dataset with a margin of its own size each side.
		const double width = record->bounds->maxX - record->bounds->minX;
		const double height = record->bounds->maxY - record->bounds->minY;
		MBR area(record->bounds->minX - width, record->bounds->minY - height, record->bounds->maxX + width, record->bounds->maxY + height);
		projection(area);
		gis.SetMap(area);
		MemoryCanvas canvas(kWidth, kHeight);
		DrawOnDeviceContext(gis, canvas.dc());
		std::size_t nonWhite = 0;
		std::size_t colours = 0;
		canvas.Measure(nonWhite, colours);
		const auto png = OutputDirectory() / ("sdb-chart-" + file.stem().string() + ".png");
		EXPECT_TRUE(canvas.SavePng(png));
		std::cout << "[ sdb chart ] " << product << " 1:" << gis.GetScaler()->GetCurrentScale() << " opened "
			<< chart->GetLayerSet().openCount() << ", non-white " << nonWhite << ", colours " << colours << ", " << png.string() << std::endl;
		// The viewer reads the geometry where the importer found it: the layer lies within the
		// dataset's bounds (in the view's middle third).
		auto* inner = chart->GetInnerLayers();
		ASSERT_TRUE(inner && inner->LayerCount() == 1);
		auto* gml = dynamic_cast<S10XGML*>(inner->GetLayer(0)->GetSpatialObject());
		ASSERT_NE(gml, nullptr);
		EXPECT_GT(gml->geometries.size(), 0u);
		MBR bounds(record->bounds->minX, record->bounds->minY, record->bounds->maxX, record->bounds->maxY);
		projection(bounds);
		const MBR drawn = inner->GetLayer(0)->GetMBR();
		const double tolerance = 1e-6 + (bounds.xmax - bounds.xmin) * 0.01;
		EXPECT_GE(drawn.xmin, bounds.xmin - tolerance);
		EXPECT_LE(drawn.xmax, bounds.xmax + tolerance);
		EXPECT_GE(drawn.ymin, bounds.ymin - tolerance);
		EXPECT_LE(drawn.ymax, bounds.ymax + tolerance);
		EXPECT_TRUE(chart->GetLayerSet().isShown(record->id)) << "the dataset is in view";
		EXPECT_EQ(chart->GetLayerSet().openCount(), 1u) << "opened with its catalogues";
		EXPECT_GT(nonWhite, 500u) << "something is drawn";
	}
}

TEST(RenderSmoke, SystemDatabaseChartDrawsS124Gml)
{
	DrawGmlFromSystemDatabase("S-124", L"S124_Portrayal", testpaths::korS124Gml());
}

// TEST2 is a circle of 185.2 m (gml:CircleByCenterPoint) off Busan.
TEST(RenderSmoke, SystemDatabaseChartDrawsS124Circle)
{
	DrawGmlFromSystemDatabase("S-124", L"S124_Portrayal",
		testpaths::tdsRoot() / L"KOR_TDS" / L"KOR_S-124" / L"S-124" / L"124KR.KCG.XI.S100.TEST2.gml");
}

TEST(RenderSmoke, SystemDatabaseChartDrawsS128Gml)
{
	DrawGmlFromSystemDatabase("S-128", L"S128_Portrayal",
		testpaths::tdsRoot() / L"KOR_TDS" / L"KOR_S-128" / L"S-128" / L"128AA0020260522150149.gml");
}

// Two adjacent cells of one scale (101KR005G3A44 and 101KR005G3B33 meet at 129 E): drawn one after
// the other, the second's area fills cover the symbols and text the first draws across the common
// edge, so the picture depends on which comes first. Drawn as one group, priority by priority
// across both, it does not (but for objects of one priority overlapping at the edge).
TEST(RenderSmoke, AdjacentCellsOfOneGroupDoNotCoverEachOther)
{
	const auto cells = testpaths::tdsRoot() / L"KOR_TDS" / L"S100_ROOT" / L"S-101" / L"DATASET_FILES";
	const auto west = cells / L"101KR005G3A44" / L"101KR005G3A44.000";
	const auto east = cells / L"101KR005G3B33" / L"101KR005G3B33.000";
	if (!std::filesystem::exists(west) || !std::filesystem::exists(east))
	{
		GTEST_SKIP() << "reference cells not available under " << cells.string();
	}

	CGISLibraryApp gis;
	auto* catalogues = gis.GetCatalogManager();
	ASSERT_NE(catalogues->addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()), nullptr);
	auto* pc = catalogues->addPC((testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal" / "portrayal_catalogue.xml").wstring());
	ASSERT_NE(pc, nullptr);
	const ScreenRect view{ 0, 0, kWidth, kHeight };
	gis.SetScreen(view);
	ASSERT_TRUE(gis.AddLayer(west.wstring()));
	ASSERT_TRUE(gis.AddLayer(east.wstring()));

	auto* layers = gis.GetLayerManager();
	layers->onIC = false;   // as the System Database chart draws
	layers->m_isScreenFitEnabled = false;
	ASSERT_EQ(layers->layers.size(), 2u);
	MBR area(128.96, 35.06, 129.04, 35.11);
	projection(area);
	gis.SetMap(area);

	const auto draw = [&](MemoryCanvas& canvas, bool reversed, bool grouped) {
		layers->layers.reverse();
		if (!reversed) layers->layers.reverse();
		layers->drawGroups.clear();
		if (grouped)
		{
			for (const Layer* layer : layers->layers) layers->drawGroups[layer] = 1;
		}
		DrawOnDeviceContext(gis, canvas.dc());
		::GdiFlush();
	};

	MemoryCanvas first(kWidth, kHeight);
	MemoryCanvas second(kWidth, kHeight);
	draw(first, false, false);
	draw(second, true, false);
	const std::size_t apart = first.DifferingPixels(second);
	EXPECT_TRUE(first.SavePng(OutputDirectory() / "adjacent-apart.png"));
	EXPECT_TRUE(second.SavePng(OutputDirectory() / "adjacent-apart-reversed.png"));

	MemoryCanvas groupedFirst(kWidth, kHeight);
	MemoryCanvas groupedSecond(kWidth, kHeight);
	draw(groupedFirst, false, true);
	draw(groupedSecond, true, true);
	const std::size_t together = groupedFirst.DifferingPixels(groupedSecond);
	EXPECT_TRUE(groupedFirst.SavePng(OutputDirectory() / "adjacent-grouped.png"));
	EXPECT_TRUE(groupedSecond.SavePng(OutputDirectory() / "adjacent-grouped-reversed.png"));

	std::cout << "[ adjacent ] 1:" << gis.GetScaler()->GetCurrentScale() << " pixels that depend on the order: one at a time "
		<< apart << ", as one group " << together << std::endl;
	EXPECT_GT(apart, 200u) << "drawn one at a time, the second cell covers the first's symbols at the edge";
	// What is left are features both cells hold at the edge (texts, a building), one over the other.
	EXPECT_LT(together * 3, apart) << "drawn as one group, the order hardly matters";
}

// A navigational warning over the chart it concerns: the vector overlays of the System Database
// (S-124, S-128, ...) are drawn over the S-101 cells, the grids under them.
TEST(RenderSmoke, SystemDatabaseChartDrawsS124OverTheS101)
{
	const auto cell = testpaths::tdsRoot() / L"KOR_TDS" / L"S100_ROOT" / L"S-101" / L"DATASET_FILES" / L"101KR00659C72" / L"101KR00659C72.000";
	const auto warning = testpaths::korS124Gml();
	if (!std::filesystem::exists(cell) || !std::filesystem::exists(warning))
	{
		GTEST_SKIP() << "KOR S-101/S-124 test data not available under " << testpaths::tdsRoot().string();
	}
	// The same chart with and without the warning.
	const auto install = [&](const std::filesystem::path& root, bool withWarning) {
		std::filesystem::remove_all(root);
		GISLibrary::SystemDatabaseSession session(root);
		auto& importer = session.importer();
		ASSERT_EQ(importer.importFeatureCatalogue(testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").outcome, s100::sdb::ImportOutcome::Added);
		ASSERT_EQ(importer.importPortrayalCatalogue(testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal").outcome, s100::sdb::ImportOutcome::Added);
		ASSERT_EQ(importer.importDataset(cell).outcome, s100::sdb::ImportOutcome::Added);
		if (withWarning)
		{
			ASSERT_EQ(importer.importFeatureCatalogue(testpaths::repoRoot() / "ProgramData" / "FC" / "S-124_FC.xml").outcome, s100::sdb::ImportOutcome::Added);
			ASSERT_EQ(importer.importPortrayalCatalogue(testpaths::repoRoot() / "ProgramData" / "PC" / "S124_Portrayal").outcome, s100::sdb::ImportOutcome::Added);
			ASSERT_EQ(importer.importDataset(warning).outcome, s100::sdb::ImportOutcome::Added);
		}
	};
	const auto chartOnly = testpaths::tempDir() / L"SystemDatabaseChartS101Only";
	const auto withWarning = testpaths::tempDir() / L"SystemDatabaseChartS101S124";
	install(chartOnly, false);
	install(withWarning, true);

	const auto draw = [&](const std::filesystem::path& root, MemoryCanvas& canvas) {
		CGISLibraryApp gis;
		auto* catalogues = gis.GetCatalogManager();
		const ScreenRect view{ 0, 0, kWidth, kHeight };
		gis.SetScreen(view);
		GISLibrary::SystemDatabaseSession session(root);
		session.attach(*gis.GetLayerManager(), *catalogues);
		// Around the warning area off Busan North Port, at the cell's scale.
		MBR area(129.045, 35.105, 129.063, 35.119);
		projection(area);
		gis.SetMap(area);
		DrawOnDeviceContext(gis, canvas.dc());
		::GdiFlush();
	};
	MemoryCanvas chart(kWidth, kHeight);
	MemoryCanvas both(kWidth, kHeight);
	draw(chartOnly, chart);
	draw(withWarning, both);
	EXPECT_TRUE(both.SavePng(OutputDirectory() / "sdb-chart-s101-s124.png"));
	std::size_t nonWhite = 0;
	std::size_t colours = 0;
	chart.Measure(nonWhite, colours);
	const std::size_t changed = chart.DifferingPixels(both);
	std::cout << "[ sdb chart ] S-101 non-white " << nonWhite << ", pixels the S-124 changes " << changed << std::endl;
	EXPECT_GT(nonWhite, 100000u) << "the chart is drawn";
	EXPECT_GT(changed, 1000u) << "the warning shows over the chart";
}

// With the enhanced safety contour on, the S-101 depth areas are not drawn where the S-102 has
// data, so the S-102 picture must lie exactly on its data: a picture off by part of a cell leaves
// the chart blank along the edges of the data. Busan harbour, zoomed in, on Mercator, where the
// rows of the grid are not evenly spaced.
TEST(RenderSmoke, S102PictureCoversItsDataOnMercator)
{
	const auto root = testpaths::tdsRoot() / L"KOR_TDS";
	const auto s102 = root / L"KOR_S-102" / L"S-102" / L"102KR00T4G3B3000026.h5";
	const auto pc = testpaths::webDataRoot().parent_path() / L"pc" / L"S102_Portrayal" / L"portrayal_catalogue.xml";
	const auto cellPath = [&](const wchar_t* name) {
		return root / L"S100_ROOT" / L"S-101" / L"DATASET_FILES" / name / (std::wstring(name) + L".000");
	};
	if (!std::filesystem::exists(s102) || !std::filesystem::exists(pc) || !std::filesystem::exists(cellPath(L"101KR00659C71")))
	{
		GTEST_SKIP() << "KOR S-101/S-102 or the S-102 PC not available";
	}
	using GISLibrary::CoverageDataset;
	const CoverageDataset::DepthSettings original = CoverageDataset::GetDepthSettings();

	CGISLibraryApp gis;
	auto* catalogues = gis.GetCatalogManager();
	ASSERT_NE(catalogues->addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()), nullptr);
	auto* s101pc = catalogues->addPC((testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal" / "portrayal_catalogue.xml").wstring());
	ASSERT_NE(s101pc, nullptr);
	ASSERT_NE(catalogues->addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-102_FC.xml").string()), nullptr);
	ASSERT_NE(catalogues->addPC(pc.wstring()), nullptr);
	const ScreenRect view{ 0, 0, kWidth, kHeight };
	gis.SetScreen(view);
	ASSERT_TRUE(gis.AddLayer(cellPath(L"101KR00659C71").wstring()));
	ASSERT_TRUE(gis.AddLayer(cellPath(L"101KR00659C72").wstring()));
	ASSERT_TRUE(gis.AddLayer(s102.wstring()));
	double x = 129.04607;
	double y = 35.10813;
	projection(x, y);
	gis.SetMap(x - 1e-6, y - 1e-6, x + 1e-6, y + 1e-6);
	gis.SetScale(2500);

	const auto white = [&](bool esc, const char* name) {
		CoverageDataset::DepthSettings settings = original;
		settings.enhancedSafetyContour = esc;
		CoverageDataset::SetDepthSettings(settings);
		MemoryCanvas canvas(kWidth, kHeight);
		DrawOnDeviceContext(gis, canvas.dc());
		::GdiFlush();
		EXPECT_TRUE(canvas.SavePng(OutputDirectory() / (std::string("s102-covers-data-") + name + ".png")));
		std::size_t nonWhite = 0;
		std::size_t colours = 0;
		canvas.Measure(nonWhite, colours);
		return static_cast<std::size_t>(kWidth) * kHeight - nonWhite;
	};
	const std::size_t off = white(false, "esc-off");
	const std::size_t on = white(true, "esc-on");
	CoverageDataset::SetDepthSettings(original);
	std::cout << "[ s102 covers ] blank pixels with ESC off " << off << ", on " << on << std::endl;
	// The chart is covered either way: a few pixels of antialiasing along the edges at most.
	EXPECT_LT(on, off + 500u) << "the chart is blank where the S-101 depth areas are not drawn";
}

// Changing the projection reads the layers again: what was read before is given back, so that
// going to a projection about a pole and back does not grow the process (reading a cell about a
// pole once held on to a copy of every point of its curves).
TEST(RenderSmoke, ChangingProjectionDoesNotGrowMemory)
{
	const auto cell = testpaths::tdsRoot() / L"KOR_TDS" / L"S100_ROOT" / L"S-101" / L"DATASET_FILES" / L"101KR00659C71" / L"101KR00659C71.000";
	if (!std::filesystem::exists(cell))
	{
		GTEST_SKIP() << "KOR S-101 cell not available: " << cell.string();
	}
	struct Restore
	{
		~Restore() { SetMapProjection(MapProjection::Mercator); }
	} restore;

	CGISLibraryApp gis;
	auto* catalogues = gis.GetCatalogManager();
	ASSERT_NE(catalogues->addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()), nullptr);
	auto* pc = catalogues->addPC((testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal" / "portrayal_catalogue.xml").wstring());
	ASSERT_NE(pc, nullptr);
	const ScreenRect view{ 0, 0, kWidth, kHeight };
	gis.SetScreen(view);
	ASSERT_TRUE(gis.AddLayer(cell.wstring()));

	const auto megabytes = [] {
		PROCESS_MEMORY_COUNTERS_EX counters{};
		::GetProcessMemoryInfo(::GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof(counters));
		return counters.PrivateUsage / (1024 * 1024);
	};
	// The first change settles what is allocated once.
	gis.SetMapProjection(MapProjection::PolarStereographicNorth);
	gis.SetMapProjection(MapProjection::Mercator);
	const auto before = megabytes();
	for (int i = 0; i < 3; i++)
	{
		gis.SetMapProjection(MapProjection::PolarStereographicNorth);
		gis.SetMapProjection(MapProjection::Mercator);
	}
	const auto after = megabytes();
	std::cout << "[ projection memory ] " << before << " MB, after three changes to polar and back " << after << " MB" << std::endl;
	EXPECT_LT(after, before + 100) << "the layers read before a change of projection are not given back";
}

// A cell of an edition of S-101 no catalogue was made for (here 1.0, with the 2.0.0 catalogues)
// is read and drawn with the catalogues there are, not opened as an empty layer.
TEST(RenderSmoke, DrawsCellOfAnotherEditionWithTheCataloguesThereAre)
{
	// <data>/Staging/S-101/v2.0.0/polar to <data>/ExchangeSets/S-100/PolarData.
	const auto cell = testpaths::polarCells().parent_path().parent_path().parent_path().parent_path()
		/ L"ExchangeSets" / L"S-100" / L"PolarData" / L"S-101" / L"DATASET_FILES" / L"101AA00AA1NPOLA.000";
	if (!std::filesystem::exists(cell))
	{
		GTEST_SKIP() << "S-101 1.0 polar cell not available: " << cell.string();
	}
	std::size_t nonWhite = 0;
	std::size_t colours = 0;
	RenderCell(cell, nonWhite, colours);
	// On Mercator a cell about the pole is a strip along its northern limit.
	EXPECT_GT(nonWhite, 5000u) << "the cell is not drawn";
}

// The frame keeps what it has read of a catalogue (the pictures of its symbols, its line styles
// and area fills). A catalogue unloaded and another made where it was in memory is another
// catalogue: its symbols are its own, not those kept for the one before.
TEST(RenderSmoke, ACatalogueMadeWhereAnotherWasIsDrawnWithItsOwnSymbols)
{
	const auto catalogues = testpaths::repoRoot() / "ProgramData" / "PC";
	const auto s101 = (catalogues / "S101_Portrayal" / "portrayal_catalogue.xml").wstring();
	const auto s124 = (catalogues / "S124_Portrayal" / "portrayal_catalogue.xml").wstring();

	constexpr int side = 200;
	CGISLibraryApp gis;
	gis.SetScreen(ScreenRect{ 0, 0, side, side });

	// A buoy of the S-101 catalogue, which the S-124 catalogue does not have.
	const auto drawBuoy = [&](GISLibrary::SkiaViewFrame& frame, PortrayalCatalogue& catalogue, MemoryCanvas& canvas) {
		ASSERT_TRUE(frame.Begin(*gis.GetScaler()));
		s100::render::IRenderer* renderer = frame.Renderer(&catalogue);
		ASSERT_NE(renderer, nullptr);
		renderer->DrawSymbol("BOYLAT13", { side / 2.0f, side / 2.0f }, 0.0f, 8.0f);
		DeviceContextTarget target(canvas.dc());
		frame.End(&target);
		::GdiFlush();
	};

	// One place in memory for two catalogues, one after the other.
	std::optional<PortrayalCatalogue> place;
	GISLibrary::SkiaViewFrame frame;

	place.emplace(GISLibrary::PortrayalRender::NewResourceStore());
	ASSERT_TRUE(place->Open(s124));
	MemoryCanvas unknown(side, side);
	drawBuoy(frame, *place, unknown);

	place.reset();
	place.emplace(GISLibrary::PortrayalRender::NewResourceStore());
	ASSERT_TRUE(place->Open(s101));
	MemoryCanvas after(side, side);
	drawBuoy(frame, *place, after);

	// The same catalogue on a frame that has seen no other.
	GISLibrary::SkiaViewFrame fresh;
	MemoryCanvas alone(side, side);
	drawBuoy(fresh, *place, alone);

	std::size_t nonWhite = 0;
	std::size_t colours = 0;
	alone.Measure(nonWhite, colours);
	EXPECT_GT(nonWhite, 50u) << "the buoy is drawn";
	EXPECT_GT(alone.DifferingPixels(unknown), 50u) << "the S-124 catalogue draws its question mark for the buoy";
	EXPECT_EQ(after.DifferingPixels(alone), 0u) << "the symbols kept for the catalogue before were used";
}

// With no window and no type of an operating system: a frame hands out its pixels, and a target
// is shown the same pixels once for the whole scene.
TEST(RenderSmoke, AFrameHandsOutItsPixelsAndShowsATargetOnceAScene)
{
	const auto cell = testpaths::korS101Cell();
	if (!std::filesystem::exists(cell))
	{
		GTEST_SKIP() << "reference cell not available: " << cell.string();
	}

	CGISLibraryApp gis;
	auto cm = gis.GetCatalogManager();
	ASSERT_NE(cm->addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()), nullptr);
	ASSERT_NE(cm->addPC((testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal" / "portrayal_catalogue.xml").wstring()), nullptr);
	const ScreenRect view{ 0, 0, kWidth, kHeight };
	gis.SetScreen(view);
	ASSERT_TRUE(gis.AddLayer(cell.wstring()));
	gis.SetViewMBR(view);

	struct Counting final : GISLibrary::FrameTarget
	{
		void Show(const GISLibrary::FramePixels& pixels) override
		{
			++shown;
			last = pixels;
		}
		int shown = 0;
		GISLibrary::FramePixels last;
	};

	GISLibrary::SkiaViewFrame frame;
	EXPECT_EQ(frame.Pixels().data, nullptr) << "no frame yet";

	Counting target;
	{
		const GISLibrary::SkiaViewFrame::Scene scene(frame, &target);
		gis.Draw(frame);
		EXPECT_EQ(target.shown, 0) << "the layers are shown together, when the scene closes";
	}
	EXPECT_EQ(target.shown, 1);

	const GISLibrary::FramePixels pixels = frame.Pixels();
	ASSERT_NE(pixels.data, nullptr);
	EXPECT_EQ(pixels.data, target.last.data);
	// The frame is of the size of the scaler's screen rectangle, and at its place.
	const ScreenRect screen = gis.GetScaler()->GetScreenRect();
	EXPECT_EQ(pixels.width, screen.right - screen.left);
	EXPECT_EQ(pixels.height, screen.bottom - screen.top);
	EXPECT_EQ(pixels.rowBytes, static_cast<std::size_t>(pixels.width) * 4);
	EXPECT_EQ(pixels.left, screen.left);
	EXPECT_EQ(pixels.top, screen.top);

	// Premultiplied: no colour above its alpha; and the chart covers a good part of the view.
	std::size_t covered = 0;
	bool premultiplied = true;
	for (int y = 0; y < pixels.height; ++y)
	{
		const std::uint8_t* row = pixels.data + pixels.rowBytes * y;
		for (int x = 0; x < pixels.width; ++x)
		{
			const std::uint8_t* p = row + x * 4;
			covered += p[3] != 0;
			premultiplied = premultiplied && p[0] <= p[3] && p[1] <= p[3] && p[2] <= p[3];
		}
	}
	EXPECT_TRUE(premultiplied);
	EXPECT_GT(covered, static_cast<std::size_t>(kWidth) * kHeight / 20);

	// What the device context of the viewer gets is these pixels over white.
	MemoryCanvas canvas(kWidth, kHeight);
	DeviceContextTarget onCanvas(canvas.dc());
	onCanvas.Show(pixels);
	MemoryCanvas viewer(kWidth, kHeight);
	DrawOnDeviceContext(gis, viewer.dc());
	EXPECT_EQ(canvas.DifferingPixels(viewer), 0u);
}

// A turned view: the chart is turned about the centre of the screen, all of it by the same
// angle. (Before, the surfaces kept in the coordinates of the dataset were not turned while the
// points were, so soundings stood on the land.)
TEST(RenderSmoke, ATurnedViewTurnsTheWholeChart)
{
	const auto cell = testpaths::korS101Cell().parent_path().parent_path() / "101KR00659C71" / "101KR00659C71.000";
	if (!std::filesystem::exists(cell))
	{
		GTEST_SKIP() << "reference cell not available: " << cell.string();
	}

	constexpr int side = 900;
	CGISLibraryApp gis;
	auto cm = gis.GetCatalogManager();
	ASSERT_NE(cm->addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()), nullptr);
	ASSERT_NE(cm->addPC((testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal" / "portrayal_catalogue.xml").wstring()), nullptr);
	const ScreenRect view{ 0, 0, side, side };
	gis.SetScreen(view);
	ASSERT_TRUE(gis.AddLayer(cell.wstring()));
	gis.SetViewMBR(view);

	const auto draw = [&](int degrees, MemoryCanvas& canvas) {
		gis.GetScaler()->SetRotationDegree(degrees);
		DrawOnDeviceContext(gis, canvas.dc());
		::GdiFlush();
	};
	// Zoomed out (the surfaces are drawn from what is kept in the coordinates of the dataset)
	// and zoomed far in (they are drawn in device pixels): both must turn.
	for (const int scale : { 0, 4000 })
	{
		if (scale)
		{
			gis.SetScale(scale);
		}
		const std::string name = scale ? "rotation_in" : "rotation_out";

		MemoryCanvas north(side + 1, side + 1);
		MemoryCanvas quarter(side + 1, side + 1);
		MemoryCanvas turned(side + 1, side + 1);
		MemoryCanvas round(side + 1, side + 1);
		draw(0, north);
		draw(90, quarter);
		draw(30, turned);
		draw(360, round);
		EXPECT_TRUE(north.SavePng(OutputDirectory() / (name + "_000.png")));
		EXPECT_TRUE(quarter.SavePng(OutputDirectory() / (name + "_090.png")));
		EXPECT_TRUE(turned.SavePng(OutputDirectory() / (name + "_030.png")));

		EXPECT_EQ(round.DifferingPixels(north), 0u) << name << ": a whole turn is no turn";

		// The picture turned 90 degrees clockwise is the unturned one with every pixel moved a
		// quarter of a turn about the centre, but for what stays upright (texts, symbols,
		// patterns) and the edges of lines.
		const int centre = side / 2;
		std::size_t compared = 0;
		std::size_t different = 0;
		for (int dy = -centre; dy <= centre; ++dy)
		{
			for (int dx = -centre; dx <= centre; ++dx)
			{
				++compared;
				different += north.Pixel(centre + dx, centre + dy) != quarter.Pixel(centre - dy, centre + dx);
			}
		}
		const double share = static_cast<double>(different) / static_cast<double>(compared);
		std::cout << "[ rotation ] " << name << ": " << share * 100 << "% of the pixels differ from the unturned picture turned" << std::endl;
		EXPECT_LT(share, 0.25) << name;
		EXPECT_GT(turned.DifferingPixels(north), static_cast<std::size_t>(side) * side / 100) << name << ": 30 degrees changed (almost) nothing";
	}
}

// A route laid across a harbour cell, checked against what the cell flags, as a picture: the
// chart, the corridor of each leg and, inside it, what the check found. The overlay is drawn
// with the layers the viewer uses (RouteCheckLayer, RouteLayer).
TEST(RenderSmoke, DrawsWhatARouteCheckFindsOverTheChart)
{
	const auto cellPath = testpaths::tdsRoot() / L"KOR_TDS" / L"S100_ROOT" / L"S-101" / L"DATASET_FILES" / L"101KR005G3B33" / L"101KR005G3B33.000";
	if (!std::filesystem::exists(cellPath))
	{
		GTEST_SKIP() << "reference cell not available: " << cellPath.string();
	}
	const auto portrayal = testpaths::repoRoot() / "ProgramData" / "PC" / "S101_Portrayal";

	CGISLibraryApp gis;
	auto cm = gis.GetCatalogManager();
	ASSERT_NE(cm->addFC((testpaths::repoRoot() / "ProgramData" / "FC" / "S-101_FC.xml").string()), nullptr);
	ASSERT_NE(cm->addPC((portrayal / "portrayal_catalogue.xml").wstring()), nullptr);
	const ScreenRect view{ 0, 0, kWidth, kHeight };
	gis.SetScreen(view);
	ASSERT_TRUE(gis.AddLayer(cellPath.wstring()));
	gis.SetViewMBR(view);

	auto* layer = dynamic_cast<S100Layer*>(gis.GetLayerManager()->layers.front());
	ASSERT_NE(layer, nullptr);
	auto* dataset = dynamic_cast<S100SpatialObject*>(layer->m_spatialObject);
	ASSERT_NE(dataset, nullptr);
	ASSERT_TRUE(dataset->pcManager && dataset->pcManager->displayListSENC);
	const auto catalogue = s100::alert::ReadAlertCatalogueOfPortrayal(portrayal);
	ASSERT_TRUE(catalogue.has_value());
	const std::vector<s100::alert::AlertSource> sources{ s100::alert::AlertSourceOf(
		*dataset->pcManager->displayListSENC, "cell", "101KR005G3B33", &*catalogue) };

	// The route, by where it lies in what the cell flags (west to east, south to north).
	double west = 180, east = -180, south = 90, north = -90;
	for (const auto& candidate : sources[0].candidates)
	{
		for (const auto& part : candidate.parts)
		{
			west = (std::min)(west, part.box.minLon);
			east = (std::max)(east, part.box.maxLon);
			south = (std::min)(south, part.box.minLat);
			north = (std::max)(north, part.box.maxLat);
		}
	}
	const auto at = [&](double x, double y) {
		s100::route::Position position;
		position.lon = west + (east - west) * x;
		position.lat = south + (north - south) * y;
		return position;
	};
	double routeAt[3][2] = { { 0.30, 0.30 }, { 0.55, 0.45 }, { 0.75, 0.72 } };
	double limit = 0.05;
	{
		// S100_ROUTE_CHECK: "x1,y1,x2,y2,x3,y3,limit" to lay the route elsewhere.
		char* value = nullptr;
		size_t length = 0;
		if (_dupenv_s(&value, &length, "S100_ROUTE_CHECK") == 0 && value)
		{
			double v[7]{};
			if (sscanf_s(value, "%lf,%lf,%lf,%lf,%lf,%lf,%lf", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6]) == 7)
			{
				for (int i = 0; i < 3; ++i) { routeAt[i][0] = v[i * 2]; routeAt[i][1] = v[i * 2 + 1]; }
				limit = v[6];
			}
			free(value);
		}
	}
	const s100::route::Route route{
		s100::route::NewStartWaypoint(at(routeAt[0][0], routeAt[0][1])),
		s100::route::NewIntermediateWaypoint(at(routeAt[1][0], routeAt[1][1]), 10.0, limit, limit, limit),
		s100::route::NewEndWaypoint(at(routeAt[2][0], routeAt[2][1]), 10.0, limit, limit) };
	const auto result = s100::route::CheckRoute(route, sources);
	EXPECT_EQ(result.legs.size(), 2u);

	// The view: the route with room about it.
	{
		double w = 180, e = -180, s = 90, n = -90;
		for (const auto& waypoint : route)
		{
			w = (std::min)(w, waypoint.position.lon); e = (std::max)(e, waypoint.position.lon);
			s = (std::min)(s, waypoint.position.lat); n = (std::max)(n, waypoint.position.lat);
		}
		const double roomX = (e - w) * 0.15, roomY = (n - s) * 0.15;
		MBR area(w - roomX, s - roomY, e + roomX, n + roomY);
		projection(area);
		gis.SetMap(area);
	}

	MemoryCanvas canvas(kWidth, kHeight);
	ASSERT_TRUE(canvas.valid());
	DrawOnDeviceContext(gis, canvas.dc());
	::GdiFlush();

	// What the check found under the route, as the viewer draws them.
	{
		auto& frame = GISLibrary::SkiaViewFrame::Shared();
		ASSERT_TRUE(frame.Begin(*gis.GetScaler()));
		auto* renderer = frame.Renderer(nullptr);
		ASSERT_NE(renderer, nullptr);
		GISLibrary::DrawRouteCheck(*renderer, *gis.GetScaler(), result);
		const auto scene = s100::route::BuildRouteScene(route);
		GISLibrary::DrawRoute(*renderer, *gis.GetScaler(), scene);
		frame.End(&SharedDeviceContextTarget(canvas.dc()));
	}
	for (const auto& leg : result.legs)
	{
		std::cout << "[ route check ] leg " << leg.legIndex << ": " << s100::route::LegIssueSummary(leg).value_or("clear") << std::endl;
	}

	::GdiFlush();
	const auto png = OutputDirectory() / "route-check.png";
	EXPECT_TRUE(canvas.SavePng(png)) << png.string();
	std::cout << "[ route check ] " << png.string() << " 1:" << gis.GetScaler()->GetCurrentScale() << ", alerts " << result.alerts.size() << std::endl;
	EXPECT_FALSE(result.alerts.empty());
}

// FontWeight:Bold of a text instruction reaches the backend as a bold font: the same words take
// more ink than in the regular weight. The picture shows the four styles under each other.
TEST(RenderSmoke, ABoldTextTakesMoreInkThanARegularOne)
{
	s100::render::SkiaFonts fonts;
	if (!fonts.AddSystem("Arial"))
	{
		GTEST_SKIP() << "the system has no Arial";
	}

	const int width = 420;
	const int rowHeight = 40;
	SkBitmap bitmap;
	ASSERT_TRUE(bitmap.tryAllocPixels(SkImageInfo::Make(width, rowHeight * 4, kBGRA_8888_SkColorType, kOpaque_SkAlphaType)));
	SkCanvas canvas(bitmap);
	canvas.clear(SK_ColorWHITE);

	s100::render::SkiaResources resources;
	resources.fonts = &fonts;
	s100::render::SkiaRenderer renderer(canvas, resources);

	const auto inkOfRow = [&](int row) {
		long long ink = 0;
		for (int y = row * rowHeight; y < (row + 1) * rowHeight; y++)
		{
			for (int x = 0; x < width; x++)
			{
				ink += 255 - static_cast<int>(SkColorGetG(bitmap.getColor(x, y)));
			}
		}
		return ink;
	};

	const std::string words = "Dredged area 5.5m";
	int row = 0;
	for (const bool bold : { false, true })
	{
		for (const bool italic : { false, true })
		{
			s100::render::TextFont font;
			font.size = 24.0f;
			font.bold = bold;
			font.italic = italic;
			renderer.FillText(words + (bold ? " Bold" : " Medium") + (italic ? " Italics" : ""),
				{ 8.0f, static_cast<float>(row * rowHeight + 6) }, font, { 0.0f, 0.0f, 0.0f, 1.0f });
			row++;
		}
	}

	// The same words in both weights, measured: bold is wider too.
	s100::render::TextFont regular;
	regular.size = 24.0f;
	s100::render::TextFont bold = regular;
	bold.bold = true;
	EXPECT_GT(renderer.MeasureText(words, bold).width, 0.0f);

	SkBitmap pair;
	ASSERT_TRUE(pair.tryAllocPixels(SkImageInfo::Make(width, rowHeight * 2, kBGRA_8888_SkColorType, kOpaque_SkAlphaType)));
	SkCanvas pairCanvas(pair);
	pairCanvas.clear(SK_ColorWHITE);
	s100::render::SkiaRenderer pairRenderer(pairCanvas, resources);
	pairRenderer.FillText(words, { 8.0f, 6.0f }, regular, { 0.0f, 0.0f, 0.0f, 1.0f });
	pairRenderer.FillText(words, { 8.0f, static_cast<float>(rowHeight + 6) }, bold, { 0.0f, 0.0f, 0.0f, 1.0f });
	long long regularInk = 0;
	long long boldInk = 0;
	for (int y = 0; y < rowHeight * 2; y++)
	{
		for (int x = 0; x < width; x++)
		{
			(y < rowHeight ? regularInk : boldInk) += 255 - static_cast<int>(SkColorGetG(pair.getColor(x, y)));
		}
	}
	EXPECT_GT(regularInk, 0);
	EXPECT_GT(boldInk, regularInk + regularInk / 10);
	EXPECT_GT(inkOfRow(2), 0);

	SkDynamicMemoryWStream encoded;
	ASSERT_TRUE(SkPngEncoder::Encode(&encoded, bitmap.pixmap(), SkPngEncoder::Options()));
	std::vector<char> bytes(encoded.bytesWritten());
	encoded.copyTo(bytes.data());
	const auto png = OutputDirectory() / "text-font-weight.png";
	std::ofstream(png, std::ios::binary | std::ios::trunc).write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
	std::cout << "[ font weight ] " << png.string() << " ink regular " << regularInk << ", bold " << boldInk << std::endl;
}
