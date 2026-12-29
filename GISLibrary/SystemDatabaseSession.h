#pragma once

#include "SdbReaders.h"
#include "SystemDatabaseChart.h"

#include "../SystemDatabase/Importer.h"
#include "../SystemDatabase/ResourceStore.h"
#include "../SystemDatabase/SystemDatabase.h"

#include <filesystem>
#include <memory>
#include <vector>

class CatalogManager;
class Layer;
class LayerManager;

namespace GISLibrary
{
	// A System Database opened for a viewer: the database and its managed store, an importer with
	// the readers this library has, and the chart layer that draws the installed datasets. Keeps
	// the catalogue manager and the chart in step with every import and removal made through it.
	class SystemDatabaseSession final
	{
	public:
		// Opens the database under `root` (creating both when missing). Throws
		// s100::sdb::DatabaseError when the database cannot be opened.
		explicit SystemDatabaseSession(std::filesystem::path root);
		SystemDatabaseSession(const SystemDatabaseSession&) = delete;
		SystemDatabaseSession& operator=(const SystemDatabaseSession&) = delete;
		~SystemDatabaseSession();

		// %LOCALAPPDATA%\OpenS100\SDB on Windows, $XDG_DATA_HOME/opens100/sdb (or
		// ~/.local/share/opens100/sdb) elsewhere: the default the viewer uses. The environment
		// variable OPENS100_SDB_ROOT overrides it (another store for testing or a shared one).
		[[nodiscard]] static std::filesystem::path defaultRoot();

		[[nodiscard]] s100::sdb::SystemDatabase& database() noexcept { return database_; }
		[[nodiscard]] const s100::sdb::ResourceStore& store() const noexcept { return store_; }
		[[nodiscard]] s100::sdb::Importer& importer() noexcept { return importer_; }

		// A database with no catalogue at all gets the ones supplied with the program: every
		// feature catalogue (*.xml) of `folder`/FC and every portrayal catalogue folder of
		// `folder`/PC. Does nothing, and returns nothing, when a catalogue is installed already
		// or the folders are missing. Call it before attach(), or refreshCatalogues() after it.
		std::vector<s100::sdb::ImportResult> installSuppliedCatalogues(const std::filesystem::path& folder);

		// A database that never had a dataset (none installed, no exchange set recorded) gets the
		// charts supplied with the program: everything under `folder`, as Importer::importFolder
		// reads it. Does nothing when the folder is missing. Call it before attach(), or
		// refreshDatasets() after it.
		s100::sdb::ImportReport installSuppliedDatasets(const std::filesystem::path& folder);

		// Registers the installed catalogues with `catalogues` (reading none) and adds the chart
		// layer to `layers`. The session must outlive both, or detach() first.
		void attach(LayerManager& layers, CatalogManager& catalogues, DatasetLayerSet::CacheLimit cache = {});
		// Removes the chart layer.
		void detach();
		// The chart, or null when it is not attached or its layer was deleted from the layer
		// manager.
		[[nodiscard]] SystemDatabaseChart* chart() const;

		// After catalogues were installed or removed through importer(): registers them again,
		// and lets the chart try the datasets it could not portray before.
		void refreshCatalogues();
		// After datasets were installed or removed through importer(): reloads the chart, which
		// closes every open dataset (and adds it again if its layer was deleted).
		void refreshDatasets();

	private:
		void addChart();

		s100::sdb::ResourceStore store_;
		s100::sdb::SystemDatabase database_;
		S101DatasetInspector datasetInspector_;
		Hdf5DatasetInspector gridInspector_;
		GmlDatasetInspector gmlInspector_;
		XmlCatalogueInspector catalogueInspector_;
		ExchangeCatalogueReader exchangeSetReader_;
		s100::sdb::Importer importer_;

		LayerManager* layers_ = nullptr;
		DatasetLayerSet::CacheLimit cache_;
		CatalogManager* catalogues_ = nullptr;
		SystemDatabaseChart* chart_ = nullptr;   // owned by chartLayer_
		Layer* chartLayer_ = nullptr;            // owned by layers_ while it lists it
	};
}
