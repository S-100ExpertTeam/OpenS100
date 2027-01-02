// The System Database of the C API, and datasets opened from memory.
#include "opens100.h"

#include "Detail/View.h"

#include "../SystemDatabase/ProtectedImport.h"

#include <atomic>
#include <fstream>

using namespace opens100_detail;

namespace
{
	const char* NoDatabase(const opens100_view* view)
	{
		Fail(view, "no database is open", OPENS100_ERROR_NO_DATABASE);
		return nullptr;
	}

	s100::sdb::Importer::Progress ProgressOf(const opens100_view* view)
	{
		if (view->progress == nullptr)
		{
			return {};
		}
		return [view](std::size_t done, std::size_t total) {
			if (view->progress(done, total, view->progressUser) == 0)
			{
				throw Cancelled{};
			}
		};
	}

	// The members "results" and "problems" of a report.
	std::string ReportJson(const s100::sdb::ImportReport& report)
	{
		std::string results = "[", problems = "[";
		for (const auto& result : report.results)
		{
			Append(results, "{\"file\":" + Quoted(Utf8(result.source)) + ",\"outcome\":" + Quoted(s100::sdb::toString(result.outcome))
				+ ",\"message\":" + Quoted(result.message) + "}");
		}
		for (const auto& problem : report.installProblems)
		{
			Append(problems, Quoted(problem));
		}
		return "\"results\":" + results + "],\"problems\":" + problems + "]";
	}

	// The view takes up what an import or a removal changed.
	void Refresh(opens100_view* view)
	{
		view->database->refreshCatalogues();
		view->database->refreshDatasets();
	}

	std::string MatchJson(const s100::sdb::CatalogueResolution& resolution)
	{
		using Match = s100::sdb::CatalogueMatch;
		const char* match = resolution.match == Match::Ready ? "exact" : resolution.match == Match::Fallback ? "other version" : "none";
		return std::string("{\"match\":\"") + match + "\",\"version\":"
			+ (resolution.catalogue ? Quoted(resolution.catalogue->version) : std::string("null")) + "}";
	}

	// A folder of this view alone among the temporary files.
	const std::filesystem::path& Scratch(opens100_view* view)
	{
		if (view->scratch.empty())
		{
			static std::atomic<unsigned> next = 0;
			const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
			const std::filesystem::path folder = std::filesystem::temp_directory_path()
				/ ("opens100-view-" + std::to_string(now) + "-" + std::to_string(next++));
			if (!std::filesystem::create_directory(folder))
			{
				throw std::runtime_error("cannot make a temporary folder");
			}
			view->scratch = folder;
		}
		return view->scratch;
	}
}

int opens100_view_add_layer_from_memory(opens100_view* view, const char* name, const void* data, size_t size)
{
	return Guarded(view, [&] {
		if (name == nullptr || (data == nullptr && size > 0))
		{
			return Fail(view, "no dataset");
		}
		// The name only: a path in it does not say where the file goes.
		const std::filesystem::path file = Path(name).filename();
		if (file.empty() || file == "." || file == "..")
		{
			return Fail(view, "the name of a dataset is a file name");
		}
		// Two of the same name do not meet.
		static std::atomic<unsigned> next = 0;
		const std::filesystem::path folder = Scratch(view) / std::to_string(next++);
		std::filesystem::create_directory(folder);
		const std::filesystem::path path = folder / file;
		{
			std::ofstream out(path, std::ios::binary);
			out.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
			if (!out.flush())
			{
				return Fail(view, "cannot write a temporary file");
			}
		}
		return opens100_view_add_layer(view, Utf8(path).c_str());
	});
}

int opens100_view_set_progress(opens100_view* view, opens100_progress callback, void* user)
{
	return Guarded(view, [&] {
		view->progress = callback;
		view->progressUser = user;
		return 1;
	});
}

int opens100_view_open_database(opens100_view* view, const char* folder)
{
	return Guarded(view, [&] {
		if (folder == nullptr || *folder == '\0')
		{
			return Fail(view, "no folder");
		}
		view->database.reset();
		auto database = std::make_unique<GISLibrary::SystemDatabaseSession>(Path(folder));
		database->attach(*view->app.GetLayerManager(), *view->app.GetCatalogManager());
		view->database = std::move(database);
		return 1;
	});
}

int opens100_view_close_database(opens100_view* view)
{
	return Guarded(view, [&] {
		view->database.reset();
		return 1;
	});
}

const char* opens100_view_import(opens100_view* view, const char* path)
{
	return Text(view, [&]() -> const char* {
		if (!view->database)
		{
			return NoDatabase(view);
		}
		std::error_code ignored;
		const std::filesystem::path source = path != nullptr ? Path(path) : std::filesystem::path();
		if (source.empty() || !std::filesystem::exists(source, ignored))
		{
			Fail(view, std::string("no such file: ") + (path != nullptr ? path : ""), OPENS100_ERROR_NOT_FOUND);
			return nullptr;
		}
		auto& importer = view->database->importer();
		const auto lower = [](std::string text) {
			std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(c < 0x80 ? std::tolower(c) : c); });
			return text;
		};
		const std::string name = lower(Utf8(source.filename())), extension = lower(Utf8(source.extension()));
		s100::sdb::ImportReport report;
		if (std::filesystem::is_directory(source, ignored))
		{
			if (std::filesystem::exists(source / "portrayal_catalogue.xml", ignored))
			{
				report.results.push_back(importer.importPortrayalCatalogue(source));
			}
			else
			{
				report = importer.importFolder(source, ProgressOf(view));
			}
		}
		else if (name == "catalog.xml")
		{
			report = importer.importExchangeSet(source, ProgressOf(view));
		}
		else if (name == "portrayal_catalogue.xml" || extension == ".zip")
		{
			report.results.push_back(importer.importPortrayalCatalogue(source));
		}
		else if (extension == ".xml")
		{
			report.results.push_back(importer.importFeatureCatalogue(source));
		}
		else
		{
			report.results.push_back(importer.importDataset(source));
		}
		Refresh(view);
		return Keep(view, "{" + ReportJson(report) + "}");
	});
}

const char* opens100_view_import_protected(opens100_view* view, const char* source, const char* permit_file,
	const char* hardware_id, const char* user_permit, const char* manufacturer_key)
{
	return Text(view, [&]() -> const char* {
		if (!view->database)
		{
			return NoDatabase(view);
		}
		if (source == nullptr)
		{
			return NoText(view, "no source");
		}
		const auto text = [](const char* given) { return given != nullptr ? std::string(given) : std::string(); };
		s100::sdb::ProtectedImportRequest request;
		request.hwId = text(hardware_id);
		request.userPermit = text(user_permit);
		request.manufacturerKey = text(manufacturer_key);
		request.source = Path(source);
		if (permit_file != nullptr)
		{
			request.permitFile = Path(permit_file);
		}
		s100::sdb::ProtectedImportOptions options;
		options.progress = ProgressOf(view);
		try
		{
			const auto report = s100::sdb::importProtected(view->database->importer(), request, options);
			std::string files = "[", expired = "[", warnings = "[";
			for (const auto& file : report.files)
			{
				Append(files, "{\"file\":" + Quoted(file.file) + ",\"decrypted\":" + (file.decrypted ? "true" : "false")
					+ ",\"message\":" + Quoted(file.message) + "}");
			}
			for (const auto& permit : report.expiredPermits)
			{
				Append(expired, "{\"file\":" + Quoted(permit.fileName) + ",\"date\":" + Quoted(permit.expiry) + "}");
			}
			for (const auto& warning : report.warnings)
			{
				Append(warnings, Quoted(warning));
			}
			Refresh(view);
			return Keep(view, "{" + ReportJson(report.import) + ",\"files\":" + files + "],\"expired\":" + expired + "],\"warnings\":" + warnings + "]}");
		}
		catch (const s100::sdb::ProtectionError& error)
		{
			Fail(view, error.what(), OPENS100_ERROR_PROTECTED);
			return nullptr;
		}
	});
}

const char* opens100_view_installed(const opens100_view* view)
{
	return Text(view, [&]() -> const char* {
		if (!view->database)
		{
			return NoDatabase(view);
		}
		auto& database = view->database->database();
		std::string catalogues = "[", datasets = "[";
		const auto add = [&catalogues](const char* kind, const std::vector<s100::sdb::CatalogueRecord>& records) {
			for (const auto& record : records)
			{
				Append(catalogues, "{\"id\":" + std::to_string(record.id) + ",\"kind\":\"" + kind + "\",\"product\":" + Quoted(record.product)
					+ ",\"version\":" + Quoted(record.version) + ",\"issued\":" + Quoted(record.issueDate) + "}");
			}
		};
		add("feature", database.featureCatalogues().all());
		add("portrayal", database.portrayalCatalogues().all());
		for (const auto& record : database.datasets().all())
		{
			const auto side = [&record](double s100::sdb::BoundingBox::*member) { return record.bounds ? Number((*record.bounds).*member) : std::string("null"); };
			Append(datasets, "{\"id\":" + std::to_string(record.id) + ",\"name\":" + Quoted(record.name) + ",\"product\":" + Quoted(record.product)
				+ ",\"edition\":" + (record.edition ? std::to_string(*record.edition) : std::string("null"))
				+ ",\"update\":" + std::to_string(record.updateNumber) + ",\"issued\":" + Quoted(record.issueDate)
				+ ",\"status\":" + Quoted(s100::sdb::toString(record.status))
				+ ",\"west\":" + side(&s100::sdb::BoundingBox::minX) + ",\"south\":" + side(&s100::sdb::BoundingBox::minY)
				+ ",\"east\":" + side(&s100::sdb::BoundingBox::maxX) + ",\"north\":" + side(&s100::sdb::BoundingBox::maxY) + "}");
		}
		return Keep(view, "{\"catalogues\":" + catalogues + "],\"datasets\":" + datasets + "]}");
	});
}

int opens100_view_uninstall(opens100_view* view, int kind, long long id)
{
	return Guarded(view, [&] {
		if (!view->database)
		{
			return Fail(view, "no database is open", OPENS100_ERROR_NO_DATABASE);
		}
		auto& importer = view->database->importer();
		bool removed = false;
		switch (kind)
		{
		case OPENS100_INSTALLED_DATASET: removed = importer.removeDataset(id); break;
		case OPENS100_INSTALLED_FEATURE_CATALOGUE: removed = importer.removeFeatureCatalogue(id); break;
		case OPENS100_INSTALLED_PORTRAYAL_CATALOGUE: removed = importer.removePortrayalCatalogue(id); break;
		default: return Fail(view, "a kind is one of OPENS100_INSTALLED_*");
		}
		if (!removed)
		{
			return Fail(view, "nothing is installed with the identifier " + std::to_string(id));
		}
		Refresh(view);
		return 1;
	});
}

const char* opens100_view_catalogue_match(const opens100_view* view, const char* product, const char* version)
{
	return Text(view, [&]() -> const char* {
		if (!view->database)
		{
			return NoDatabase(view);
		}
		if (product == nullptr)
		{
			return NoText(view, "no product");
		}
		auto& database = view->database->database();
		const std::string edition = version != nullptr ? version : "";
		return Keep(view, "{\"feature\":" + MatchJson(s100::sdb::resolveCatalogue(product, edition, database.featureCatalogues().all()))
			+ ",\"portrayal\":" + MatchJson(s100::sdb::resolveCatalogue(product, edition, database.portrayalCatalogues().all())) + "}");
	});
}
