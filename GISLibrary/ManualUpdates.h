#pragma once

// Manual updates (S-98 11.11.1 and Appendix A): what the mariner enters by hand to add, delete or
// modify a feature of the chart. An update is a feature of the Manual Updates feature catalogue
// that comes with S-98, drawn by the portrayal catalogue that comes with it. A feature of the
// chart is not taken out of the chart: it is marked (Caution (Object Missing) where it is gone).
//
// The list is what is kept; the layer that shows it is made again from the list after a change.
// An update the mariner removes is no longer drawn and stays in the list for review until the
// next voyage begins (11.11.1 d).

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

class CatalogManager;
class FeatureCatalogue;
class PortrayalCatalogue;
class S100Layer;

namespace GISLibrary
{
	enum class ManualUpdatePrimitive
	{
		Point = 1,
		Curve = 2,
		Surface = 3,
	};

	// A row of the tables 7 to 9 of Appendix A: the name the mariner picks, and the feature of
	// the catalogue it is.
	struct ManualUpdateSymbol
	{
		const wchar_t* name;
		const char* feature;
		ManualUpdatePrimitive primitive;
	};

	[[nodiscard]] const std::vector<ManualUpdateSymbol>& ManualUpdateSymbols();

	struct ManualUpdate
	{
		int id = 0;
		std::string feature;                                        // the code in the catalogue
		ManualUpdatePrimitive primitive = ManualUpdatePrimitive::Point;
		std::vector<std::pair<double, double>> positions;           // longitude, latitude (degrees)
		std::wstring name;                                          // featureName
		std::wstring text;                                          // what the mariner wrote about it
		std::vector<std::pair<std::string, std::wstring>> attributes; // simple attributes of the feature
		std::string entered;                                        // UTC, 2026-12-28T06:20:00Z
		std::string removed;                                        // UTC; empty while it is displayed

		[[nodiscard]] bool Displayed() const { return removed.empty(); }
	};

	class ManualUpdates
	{
	public:
		// The update is given the next identifier and the time it was entered. 0, and nothing
		// added, when it has no feature or too few positions for its primitive.
		int Add(ManualUpdate update, const std::string& utc);
		// The attribution of an update is changed; its identifier and entry time are kept.
		bool Modify(const ManualUpdate& update);
		// Taken from the display and kept for review.
		bool Remove(int id, const std::string& utc);
		bool Restore(int id);
		// The next voyage begins: the removed updates are no longer kept. How many were dropped.
		int StartNewVoyage();

		[[nodiscard]] const ManualUpdate* Find(int id) const;
		[[nodiscard]] const std::vector<ManualUpdate>& All() const { return updates; }
		[[nodiscard]] int DisplayedCount() const;
		// Goes up with every change.
		[[nodiscard]] unsigned Revision() const { return revision; }

		bool Save(const std::filesystem::path& file) const;
		// A file that is not there is an empty list (true); false when it cannot be read.
		bool Load(const std::filesystem::path& file);

	private:
		std::vector<ManualUpdate> updates;
		int nextId = 1;
		unsigned revision = 0;
	};

	struct ManualUpdateCatalogues
	{
		FeatureCatalogue* fc = nullptr;
		PortrayalCatalogue* pc = nullptr;

		[[nodiscard]] bool Ready() const { return fc != nullptr && pc != nullptr; }
	};

	// The catalogues as S-98 supplies them: S-98-Manual-Updates-FC-*.xml and S-98_Portrayal in
	// the folder. They are added to the manager, which owns them.
	[[nodiscard]] ManualUpdateCatalogues OpenManualUpdateCatalogues(CatalogManager& manager, const std::filesystem::path& folder);

	// The name of the layer, which is how it is found among the layers.
	[[nodiscard]] const std::wstring& ManualUpdateLayerName();

	// A layer with the displayed updates as features; the caller owns it until it is given to a
	// layer manager. `ids`, when given, gets the identifier of the update of every feature, in
	// the order the features are in the layer. Null without catalogues.
	[[nodiscard]] S100Layer* NewManualUpdateLayer(const ManualUpdates& updates, const ManualUpdateCatalogues& catalogues,
		std::vector<int>* ids = nullptr);

	// The safety contour of the mariner is told to the rules, which alert on a depth against it.
	void SetManualUpdateSafetyContour(PortrayalCatalogue* pc, double metres);

	// The time now, 2026-12-28T06:20:00Z.
	[[nodiscard]] std::string ManualUpdateTimeNow();
}
