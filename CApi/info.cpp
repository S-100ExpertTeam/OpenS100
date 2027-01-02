// What the datasets open say of themselves, files read for the application, manual updates, the
// log, and pictures of another size.
#include "opens100.h"

#include "Detail/View.h"

#include "../GISLibrary/Chart1.h"
#include "../GISLibrary/DebugOutput.h"
#include "../GISLibrary/S101Cell.h"
#include "../GISLibrary/S128Catalogue.h"
#include "../GISLibrary/XyzReader.h"

#include <fstream>
#include <iterator>

using namespace opens100_detail;

namespace
{
	std::string TypeCountsJson(const std::vector<GISLibrary::TypeCount>& types)
	{
		std::string list = "[";
		for (const auto& type : types)
		{
			Append(list, "{\"code\":" + Quoted(type.code) + ",\"name\":" + Quoted(type.name) + ",\"count\":" + std::to_string(type.count)
				+ ",\"points\":" + std::to_string(type.points) + ",\"curves\":" + std::to_string(type.curves)
				+ ",\"surfaces\":" + std::to_string(type.surfaces) + ",\"noGeometry\":" + std::to_string(type.noGeometry) + "}");
		}
		return list + "]";
	}

	// The cell of a layer that is one dataset, or null.
	S101Cell* CellAt(const opens100_view* view, int index)
	{
		Layer* layer = LayerAt(view, index);
		return layer != nullptr && layer->IsS100Layer() ? dynamic_cast<S101Cell*>(static_cast<S100Layer*>(layer)->m_spatialObject) : nullptr;
	}

	// The file of a name in a folder or below it. A folder that cannot be read has none.
	std::filesystem::path FindBelow(const std::filesystem::path& folder, const std::filesystem::path& name)
	{
		std::error_code error;
		for (std::filesystem::recursive_directory_iterator it(folder, std::filesystem::directory_options::skip_permission_denied, error), end; !error && it != end; it.increment(error))
		{
			std::error_code ignored;
			if (it->path().filename() == name && it->is_regular_file(ignored))
			{
				return it->path();
			}
		}
		return {};
	}

	std::filesystem::path SupportFileOf(const opens100_view* view, const std::filesystem::path& dataset, const std::filesystem::path& name)
	{
		std::error_code ignored;
		std::filesystem::path folder = dataset.parent_path();
		if (!folder.empty() && std::filesystem::is_regular_file(folder / name, ignored))
		{
			return folder / name;
		}
		// S100_ROOT/S-101/DATASET_FILES/KR/101KR...: the support files are beside DATASET_FILES, or
		// beside the folder of the product.
		for (int up = 0; up < 5 && !folder.empty(); up++)
		{
			for (const char* support : { "SUPPORT_FILES", "SupportFiles" })
			{
				if (std::filesystem::is_directory(folder / support, ignored))
				{
					if (auto found = FindBelow(folder / support, name); !found.empty())
					{
						return found;
					}
				}
			}
			if (folder == folder.parent_path())
			{
				break;
			}
			folder = folder.parent_path();
		}
		if (view->database)
		{
			for (const auto& record : view->database->database().supportFiles().all())
			{
				if (Path(record.name.c_str()).filename() == name)
				{
					return view->database->store().absolute(record.path);
				}
			}
		}
		return {};
	}

	// The layer of the manual updates is made again from the list, and the list is kept.
	void ShowManualUpdates(opens100_view* view)
	{
		auto& layers = *view->app.GetLayerManager();
		for (int index = layers.LayerCount() - 1; index >= 0; index--)
		{
			if (LayerAt(view, index)->GetLayerName() == GISLibrary::ManualUpdateLayerName())
			{
				opens100_view_remove_layer(view, index);
			}
		}
		if (view->manualUpdates.DisplayedCount() > 0)
		{
			std::unique_ptr<S100Layer> layer(GISLibrary::NewManualUpdateLayer(view->manualUpdates, view->manualCatalogues));
			if (layer && layers.AddLayer(layer.get()) >= 0)
			{
				layers.BuildPortrayalCatalogue(layer.release());
			}
		}
		if (!view->manualUpdates.Save(view->manualFile))
		{
			throw std::runtime_error("the manual updates cannot be written to their file");
		}
	}

	bool ManualReady(const opens100_view* view)
	{
		return view->manualCatalogues.Ready() && !view->manualFile.empty();
	}

	std::string LowerCase(std::string text)
	{
		std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(c < 0x80 ? std::tolower(c) : c); });
		return text;
	}
}

int opens100_view_draw_into(opens100_view* view, void* pixels, int width, int height, size_t row_bytes)
{
	return Guarded(view, [&] {
		if (!Sized(view) || pixels == nullptr || width != view->width || height != view->height
			|| row_bytes < static_cast<size_t>(width) * 4 || row_bytes % 4 != 0)
		{
			return Fail(view, "the pixels are as large as the view, four bytes each");
		}
		// What is not drawn is clear, whether anything is drawn or not.
		for (int y = 0; y < height; y++)
		{
			std::fill_n(static_cast<unsigned char*>(pixels) + static_cast<size_t>(y) * row_bytes, static_cast<size_t>(width) * 4, static_cast<unsigned char>(0));
		}
		struct Given
		{
			GISLibrary::SkiaViewFrame& frame;
			~Given() { frame.SetPixels(nullptr, 0, 0, 0); }
		};
		view->frame.SetPixels(pixels, width, height, row_bytes);
		const Given given{ view->frame };
		return DrawNow(view);
	});
}

int opens100_view_export_png(opens100_view* view, const char* file, int width, int height, double pixels_per_cm)
{
	return Guarded(view, [&] {
		if (!Sized(view))
		{
			return Fail(view, "the view has no size");
		}
		if (file == nullptr || width < 2 || height < 2 || width > 16384 || height > 16384 || !(pixels_per_cm > 0.0) || !std::isfinite(pixels_per_cm))
		{
			return Fail(view, "a picture has a file, 2 to 16384 pixels a side, and pixels to a centimetre");
		}
		// The screen of the view, put back whatever happens.
		struct Screen
		{
			opens100_view* view;
			Scaler scaler;
			int width, height;
			double density;
			explicit Screen(opens100_view* v) : view(v), scaler(*v->app.GetScaler()), width(v->width), height(v->height), density(GetDotsPerCM()) {}
			~Screen()
			{
				SetDotsPerCM(density);
				view->width = width;
				view->height = height;
				*view->app.GetScaler() = scaler;
			}
		};
		double longitude = 0.0, latitude = 0.0;
		const int scale = opens100_view_scale(view);
		if (!opens100_view_pixel_to_position(view, view->width / 2, view->height / 2, &longitude, &latitude))
		{
			return 0;
		}
		const Screen screen(view);
		if (!opens100_view_set_pixels_per_cm(view, pixels_per_cm) || !opens100_view_set_size(view, width, height)
			|| !opens100_view_set_center(view, longitude, latitude) || !opens100_view_set_scale(view, scale))
		{
			return 0;
		}
		GISLibrary::SkiaViewFrame frame;
		frame.SetFontFiles(view->fonts);
		if (!frame.Draw(view->app, [view](GISLibrary::SkiaViewFrame& over) { DrawOver(view, over); }))
		{
			return Fail(view, "the draw was cancelled", OPENS100_ERROR_CANCELLED);
		}
		return frame.WritePng(Path(file), GISLibrary::ColorF{ 1.0f, 1.0f, 1.0f, 1.0f }) ? 1 : Fail(view, std::string("cannot write ") + file);
	});
}

const char* opens100_view_dataset_summary(const opens100_view* view, int layer)
{
	return Text(view, [&]() -> const char* {
		Layer* shown = LayerAt(view, layer);
		if (shown == nullptr)
		{
			return NoText(view, "no such layer");
		}
		std::string list = "[";
		for (S100SpatialObject* dataset : DatasetsOf(shown))
		{
			const auto summary = GISLibrary::SummaryOf(*dataset);
			Append(list, "{\"file\":" + Quoted(FileOf(*dataset)) + ",\"edition\":" + Quoted(summary.edition) + ",\"update\":" + Quoted(summary.updateNumber)
				+ ",\"issued\":" + Quoted(summary.issueDate) + ",\"features\":" + std::to_string(summary.features)
				+ ",\"informations\":" + std::to_string(summary.informations) + ",\"points\":" + std::to_string(summary.points)
				+ ",\"curves\":" + std::to_string(summary.curves) + ",\"surfaces\":" + std::to_string(summary.surfaces)
				+ ",\"noGeometry\":" + std::to_string(summary.noGeometry) + ",\"featureTypes\":" + TypeCountsJson(summary.featureTypes)
				+ ",\"informationTypes\":" + TypeCountsJson(summary.informationTypes) + "}");
		}
		return Keep(view, list + "]");
	});
}

const void* opens100_view_support_file(const opens100_view* view, int layer, const char* dataset, const char* name, size_t* size)
{
	const void* data = nullptr;
	Guarded(const_cast<opens100_view*>(view), [&] {
		S100SpatialObject* object = DatasetAt(LayerAt(view, layer), dataset);
		if (object == nullptr)
		{
			return Fail(view, "no such dataset in the layer");
		}
		// The name only: the data does not say where in the computer to look.
		const std::filesystem::path file = name != nullptr ? Path(name).filename() : std::filesystem::path();
		const std::filesystem::path path = file.empty() ? file : SupportFileOf(view, Path(FileOf(*object).c_str()), file);
		std::ifstream in(path, std::ios::binary);
		if (path.empty() || !in)
		{
			return Fail(view, std::string("no support file ") + (name != nullptr ? name : ""), OPENS100_ERROR_NOT_FOUND);
		}
		auto& bytes = const_cast<opens100_view*>(view)->support;
		bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
		if (size != nullptr)
		{
			*size = bytes.size();
		}
		data = bytes.data();
		return 1;
	});
	return data;
}

const char* opens100_view_scale_state(const opens100_view* view)
{
	return Text(view, [&] {
		const int scale = opens100_view_scale(view);
		std::string list = "[";
		for (int index = 0; index < App(view).GetLayerManager()->LayerCount(); index++)
		{
			Layer* layer = LayerAt(view, index);
			if (!layer->IsOn())
			{
				continue;
			}
			for (S100SpatialObject* dataset : DatasetsOf(layer))
			{
				if (dataset->GetProductNumber() != 101)
				{
					continue;
				}
				// The largest scale of any of its coverages, and the smallest minimum.
				std::optional<double> minimum, optimum, maximum;
				for (int i = 0; i < dataset->GetFeatureCount(); i++)
				{
					GF::FeatureType* feature = dataset->GetFeatureTypeByIndex(i);
					if (feature == nullptr || feature->GetCode() != "DataCoverage")
					{
						continue;
					}
					for (GF::ThematicAttributeType* attribute : feature->attributes)
					{
						const std::string code = attribute->GetCode(), text = ValueOf(attribute);
						double value = 0.0;
						if (text.empty() || std::from_chars(text.data(), text.data() + text.size(), value).ec != std::errc())
						{
							continue;
						}
						if (code == "minimumDisplayScale")
						{
							minimum = (std::max)(minimum.value_or(value), value);
						}
						else if (code == "optimumDisplayScale")
						{
							optimum = (std::min)(optimum.value_or(value), value);
						}
						else if (code == "maximumDisplayScale")
						{
							maximum = (std::min)(maximum.value_or(value), value);
						}
					}
				}
				const auto number = [](const std::optional<double>& value) { return value ? Number(*value) : std::string("null"); };
				const auto made = optimum ? optimum : maximum;
				Append(list, "{\"layer\":" + std::to_string(index) + ",\"dataset\":" + Quoted(FileOf(*dataset)) + ",\"minimum\":" + number(minimum)
					+ ",\"optimum\":" + number(optimum) + ",\"maximum\":" + number(maximum) + ",\"overscale\":"
					+ (made && scale > 0 && *made > scale ? Number(*made / static_cast<double>(scale)) : std::string("null")) + "}");
			}
		}
		return Keep(view, list + "]");
	});
}

const char* opens100_view_update_files(const opens100_view* view, int layer)
{
	return Text(view, [&]() -> const char* {
		S101Cell* cell = CellAt(view, layer);
		if (cell == nullptr)
		{
			return NoText(view, "the layer is not an S-101 cell");
		}
		const std::string now = cell->GetUpdateNumber();
		int number = 0;
		(void)std::from_chars(now.data(), now.data() + now.size(), number);
		std::string files = "[";
		const auto found = S101Cell::FindUpdateFiles(Path(FileOf(*cell).c_str()).wstring());
		for (std::size_t i = static_cast<std::size_t>((std::max)(number, 0)); i < found.size(); i++)
		{
			Append(files, Quoted(Utf8(std::filesystem::path(found[i]))));
		}
		return Keep(view, "{\"update\":" + Quoted(now) + ",\"files\":" + files + "]}");
	});
}

int opens100_view_apply_update(opens100_view* view, int layer, const char* file)
{
	return Guarded(view, [&] {
		S101Cell* cell = CellAt(view, layer);
		if (cell == nullptr)
		{
			return Fail(view, "the layer is not an S-101 cell");
		}
		std::error_code ignored;
		if (file == nullptr || !std::filesystem::exists(Path(file), ignored))
		{
			return Fail(view, "no such update file", OPENS100_ERROR_NOT_FOUND);
		}
		if (const auto edit = view->histories.find(cell); edit != view->histories.end() && edit->second->IsOpen())
		{
			return Fail(view, "an edit of the dataset is open");
		}
		const auto report = cell->ApplyUpdateFile(Path(file).wstring());
		if (!report.applied)
		{
			return Fail(view, Utf8(std::wstring(report.message.begin(), report.message.end())), OPENS100_ERROR_FORMAT);
		}
		view->histories.erase(cell);
		view->app.GetLayerManager()->BuildPortrayalCatalogue(LayerAt(view, layer));
		view->app.ReMBR();
		return 1;
	});
}

const char* opens100_view_read_s128(const opens100_view* view, const char* file)
{
	return Text(view, [&]() -> const char* {
		if (file == nullptr && !view->database)
		{
			Fail(view, "no database is open", OPENS100_ERROR_NO_DATABASE);
			return nullptr;
		}
		const auto reference = file != nullptr ? GISLibrary::ReadS128Reference(Path(file))
			: GISLibrary::InstalledUpdateReference(view->database->database(), view->database->store());
		if (!reference)
		{
			Fail(view, "no S-128 dataset that can be read", OPENS100_ERROR_FORMAT);
			return nullptr;
		}
		std::string list = "[";
		for (const auto& dataset : reference->datasets)
		{
			Append(list, "{\"product\":" + Quoted(dataset.product) + ",\"name\":" + Quoted(dataset.name) + ",\"edition\":" + std::to_string(dataset.edition)
				+ ",\"update\":" + std::to_string(dataset.updateNumber) + ",\"withdrawn\":" + (dataset.withdrawn ? "true" : "false") + "}");
		}
		return Keep(view, "{\"date\":" + Quoted(reference->issueDate) + ",\"datasets\":" + list + "]}");
	});
}

const char* opens100_view_read_xyz(const opens100_view* view, const char* file, int latitude_first)
{
	return Text(view, [&]() -> const char* {
		std::error_code ignored;
		if (file == nullptr || !std::filesystem::is_regular_file(Path(file), ignored))
		{
			Fail(view, "no such file", OPENS100_ERROR_NOT_FOUND);
			return nullptr;
		}
		const auto read = GISLibrary::ReadXyzFile(Path(file), latitude_first != 0 ? GISLibrary::XyzOrder::LatLonDepth : GISLibrary::XyzOrder::LonLatDepth);
		std::string list = "[";
		for (const auto& point : read.points)
		{
			Append(list, "[" + Number(point.lon) + "," + Number(point.lat) + "," + Number(point.depth) + "]");
		}
		return Keep(view, "{\"points\":" + list + "],\"skipped\":" + std::to_string(read.skipped) + "}");
	});
}

const char* opens100_view_chart1_pages(const opens100_view* view, const char* folder)
{
	return Text(view, [&] {
		std::string list = "[";
		for (const auto& page : GISLibrary::Chart1PagesIn(Path(folder != nullptr ? folder : "")))
		{
			Append(list, "{\"path\":" + Quoted(Utf8(page.path)) + ",\"name\":" + Quoted(page.name) + ",\"title\":" + Quoted(page.title)
				+ ",\"colourTest\":" + (page.colourTest ? "true" : "false") + "}");
		}
		return Keep(view, list + "]");
	});
}

void opens100_set_log(opens100_log callback, void* user)
{
	if (callback == nullptr)
	{
		GISLibrary::SetDebugListener(nullptr);
		return;
	}
	GISLibrary::SetDebugListener([callback, user](std::string_view text) { callback(std::string(text).c_str(), user); });
}

int opens100_view_open_manual_updates(opens100_view* view, const char* catalogue_folder, const char* file)
{
	return Guarded(view, [&] {
		if (catalogue_folder == nullptr || file == nullptr || *file == '\0')
		{
			return Fail(view, "no catalogue folder, or no file");
		}
		if (!view->manualCatalogues.Ready())
		{
			view->manualCatalogues = GISLibrary::OpenManualUpdateCatalogues(*view->app.GetCatalogManager(), Path(catalogue_folder));
		}
		if (!view->manualCatalogues.Ready())
		{
			return Fail(view, "no catalogues of the manual updates in the folder", OPENS100_ERROR_NO_CATALOGUE);
		}
		GISLibrary::ManualUpdates updates;
		if (!updates.Load(Path(file)))
		{
			return Fail(view, "the file of the manual updates cannot be read", OPENS100_ERROR_FORMAT);
		}
		view->manualUpdates = std::move(updates);
		view->manualFile = Path(file);
		ShowManualUpdates(view);
		return 1;
	});
}

const char* opens100_view_manual_updates(const opens100_view* view)
{
	return Text(view, [&]() -> const char* {
		if (!ManualReady(view))
		{
			return NoText(view, "opens100_view_open_manual_updates comes first");
		}
		std::string symbols = "[", updates = "[";
		for (const auto& symbol : GISLibrary::ManualUpdateSymbols())
		{
			Append(symbols, "{\"name\":" + Quoted(std::wstring(symbol.name)) + ",\"feature\":" + Quoted(symbol.feature)
				+ ",\"geometry\":" + std::to_string(static_cast<int>(symbol.primitive)) + "}");
		}
		for (const auto& update : view->manualUpdates.All())
		{
			std::string positions = "[";
			for (const auto& [longitude, latitude] : update.positions)
			{
				Append(positions, "[" + Number(longitude) + "," + Number(latitude) + "]");
			}
			Append(updates, "{\"id\":" + std::to_string(update.id) + ",\"feature\":" + Quoted(update.feature) + ",\"name\":" + Quoted(update.name)
				+ ",\"text\":" + Quoted(update.text) + ",\"entered\":" + Quoted(update.entered)
				+ ",\"removed\":" + (update.Displayed() ? std::string("null") : Quoted(update.removed)) + ",\"positions\":" + positions + "]}");
		}
		return Keep(view, "{\"symbols\":" + symbols + "],\"updates\":" + updates + "]}");
	});
}

int opens100_view_add_manual_update(opens100_view* view, const char* feature, int geometry, const double* positions, int count, const char* name, const char* text)
{
	int id = 0;
	Guarded(view, [&] {
		if (!ManualReady(view))
		{
			return Fail(view, "opens100_view_open_manual_updates comes first");
		}
		const auto& symbols = GISLibrary::ManualUpdateSymbols();
		if (feature == nullptr || positions == nullptr || std::none_of(symbols.begin(), symbols.end(), [&](const auto& symbol) {
			return std::string_view(symbol.feature) == feature && static_cast<int>(symbol.primitive) == geometry; }))
		{
			return Fail(view, "no such feature with such a geometry among the symbols of the manual updates");
		}
		GISLibrary::ManualUpdate update;
		update.feature = feature;
		update.primitive = static_cast<GISLibrary::ManualUpdatePrimitive>(geometry);
		for (int i = 0; i < count; i++)
		{
			if (!(std::fabs(positions[2 * i]) <= 180.0) || !(std::fabs(positions[2 * i + 1]) <= 90.0))
			{
				return Fail(view, "a position that is not on the Earth");
			}
			update.positions.emplace_back(positions[2 * i], positions[2 * i + 1]);
		}
		update.name = pugi::as_wide(name != nullptr ? name : "");
		update.text = pugi::as_wide(text != nullptr ? text : "");
		id = view->manualUpdates.Add(std::move(update), GISLibrary::ManualUpdateTimeNow());
		if (id == 0)
		{
			return Fail(view, "too few positions for the geometry");
		}
		ShowManualUpdates(view);
		return 1;
	});
	return id;
}

int opens100_view_remove_manual_update(opens100_view* view, int id, int restore)
{
	return Guarded(view, [&] {
		if (!ManualReady(view) || !(restore != 0 ? view->manualUpdates.Restore(id) : view->manualUpdates.Remove(id, GISLibrary::ManualUpdateTimeNow())))
		{
			return Fail(view, "no such manual update");
		}
		ShowManualUpdates(view);
		return 1;
	});
}

int opens100_view_start_voyage(opens100_view* view)
{
	return Guarded(view, [&] {
		if (!ManualReady(view))
		{
			return Fail(view, "opens100_view_open_manual_updates comes first");
		}
		view->manualUpdates.StartNewVoyage();
		ShowManualUpdates(view);
		return 1;
	});
}
