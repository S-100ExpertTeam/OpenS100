#pragma once
// The Alert Catalogue of a portrayal catalogue (S-100 Part 9, clause 9-14).
//
// The portrayal rules only say *that* a piece of geometry is dangerous, by naming an alert
// (`AlertReference:NavHazard`). What that means on the bridge - how urgent it is, what to tell
// the mariner, how to pick the feature out on the chart, and whether the mariner may turn any
// of that down - is written here, once per product, and differently for a route being planned
// and a route being sailed.
//
// Ported from opens100-web packages/core/src/alert-catalogue.ts. The classes of
// PortrayalCatalogue/AlertCatalog.h read the same file into the shape of its schema; this is
// the catalogue as the detection of alerts asks it.
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace pugi
{
	class xml_document;
}

namespace s100::alert
{
	// IMO alert priorities (MSC.302(87)), most urgent first, and the plain indication below them.
	enum class AlertPriority { Alarm, Warning, Caution, Indication };

	// "Alarm", "Warning", "Caution" or "Indication".
	[[nodiscard]] const char* AlertPriorityName(AlertPriority priority);
	[[nodiscard]] std::optional<AlertPriority> AlertPriorityOf(const std::string& name);

	// The two situations an alert is defined for.
	enum class AlertMode { RouteMonitor, RoutePlan };

	struct AlertMessage
	{
		std::string id;
		// What the mariner reads.
		std::string text;
		std::optional<std::string> name;
		std::optional<std::string> description;
	};

	// The two highlight styles Part 9 defines; a catalogue naming another is kept as written.
	inline constexpr const char* kAlarmHighlight = "AlarmHighlight";
	inline constexpr const char* kCautionHighlight = "CautionHighlight";

	struct AlertHighlight
	{
		std::string id;
		std::string style = kCautionHighlight;
		// Whether the mariner may switch this highlight off, by its viewing groups.
		bool optional = false;
		// Message id shown while the highlight is switched off.
		std::optional<std::string> offMessage;
		std::optional<std::string> name;
		std::vector<int> viewingGroups;
	};

	// What an alert does in one mode.
	struct AlertInfo
	{
		// Message id.
		std::optional<std::string> message;
		// Highlight id.
		std::optional<std::string> highlight;
		// The priorities on offer; one entry when the catalogue fixes it.
		std::vector<AlertPriority> priorities;
		AlertPriority defaultPriority = AlertPriority::Caution;
		// Message id labelling the mariner's choice of priority, when there is one.
		std::optional<std::string> label;
	};

	struct AlertItem
	{
		std::string id;
		std::optional<std::string> name;
		std::optional<std::string> description;
		std::optional<AlertInfo> routeMonitor;
		std::optional<AlertInfo> routePlan;

		[[nodiscard]] const std::optional<AlertInfo>& In(AlertMode mode) const
		{
			return mode == AlertMode::RouteMonitor ? routeMonitor : routePlan;
		}
	};

	struct AlertCatalogue
	{
		std::string version;
		std::map<std::string, AlertMessage> messages;
		std::map<std::string, AlertHighlight> highlights;
		std::map<std::string, AlertItem> alerts;
	};

	// Reads an `alertCatalog` document. Elements are matched by local name: only the root is
	// namespaced.
	[[nodiscard]] AlertCatalogue ParseAlertCatalogue(const pugi::xml_document& document);

	// The catalogue in a file; nothing when the file cannot be read as XML.
	[[nodiscard]] std::optional<AlertCatalogue> ReadAlertCatalogue(const std::filesystem::path& file);

	// The alert catalogue a portrayal catalogue names (`alertCatalog/fileName` of its
	// portrayal_catalogue.xml), given the folder of the portrayal catalogue; nothing when it
	// names none or the file is not there.
	[[nodiscard]] std::optional<AlertCatalogue> ReadAlertCatalogueOfPortrayal(const std::filesystem::path& portrayalFolder);
}
