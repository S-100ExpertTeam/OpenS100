#include "stdafx.h"
#include "ManualUpdates.h"

#include "ATTR.h"
#include "CatalogManager.h"
#include "R_FeatureRecord.h"
#include "S100Layer.h"
#include "S101Cell.h"
#include "S101Creator.h"

#include "../FeatureCatalog/FeatureCatalogue.h"
#include "../PortrayalCatalogue/Context.h"
#include "../PortrayalCatalogue/ContextParameter.h"
#include "../PortrayalCatalogue/PortrayalCatalogue.h"

#include <pugixml.hpp>

#include <algorithm>
#include <chrono>
#include <format>

namespace GISLibrary
{
	const std::vector<ManualUpdateSymbol>& ManualUpdateSymbols()
	{
		static const std::vector<ManualUpdateSymbol> symbols = {
			// Table 7
			{ L"Beacon", "Beacon", ManualUpdatePrimitive::Point },
			{ L"Buoy", "Buoy", ManualUpdatePrimitive::Point },
			{ L"Caution (Object Missing)", "CautionObjectMissing", ManualUpdatePrimitive::Point },
			{ L"Caution (Vicinity)", "CautionVicinity", ManualUpdatePrimitive::Point },
			{ L"Depth", "Depth", ManualUpdatePrimitive::Point },
			{ L"Obstruction", "Obstruction", ManualUpdatePrimitive::Point },
			{ L"Other", "Other", ManualUpdatePrimitive::Point },
			{ L"Underwater", "Underwater", ManualUpdatePrimitive::Point },
			{ L"Wreck", "Wreck", ManualUpdatePrimitive::Point },
			// Table 8
			{ L"Cable", "Cable", ManualUpdatePrimitive::Curve },
			{ L"Danger", "Danger", ManualUpdatePrimitive::Curve },
			{ L"Other", "Other", ManualUpdatePrimitive::Curve },
			// Table 9
			{ L"Caution Area", "Caution", ManualUpdatePrimitive::Surface },
			{ L"Other", "Other", ManualUpdatePrimitive::Surface },
			{ L"Restricted Area", "Restricted", ManualUpdatePrimitive::Surface },
		};
		return symbols;
	}

	namespace
	{
		std::size_t PositionsNeeded(ManualUpdatePrimitive primitive)
		{
			switch (primitive)
			{
			case ManualUpdatePrimitive::Curve:
				return 2;
			case ManualUpdatePrimitive::Surface:
				return 3;
			default:
				return 1;
			}
		}

		auto FindIn(std::vector<ManualUpdate>& updates, int id)
		{
			return std::find_if(updates.begin(), updates.end(), [id](const ManualUpdate& update) { return update.id == id; });
		}
	}

	int ManualUpdates::Add(ManualUpdate update, const std::string& utc)
	{
		if (update.feature.empty() || update.positions.size() < PositionsNeeded(update.primitive))
		{
			return 0;
		}
		update.id = nextId++;
		update.entered = utc;
		update.removed.clear();
		updates.push_back(std::move(update));
		revision++;
		return updates.back().id;
	}

	bool ManualUpdates::Modify(const ManualUpdate& update)
	{
		auto found = FindIn(updates, update.id);
		if (found == updates.end())
		{
			return false;
		}
		found->name = update.name;
		found->text = update.text;
		found->attributes = update.attributes;
		revision++;
		return true;
	}

	bool ManualUpdates::Remove(int id, const std::string& utc)
	{
		auto found = FindIn(updates, id);
		if (found == updates.end() || !found->removed.empty())
		{
			return false;
		}
		found->removed = utc.empty() ? std::string("unknown") : utc;
		revision++;
		return true;
	}

	bool ManualUpdates::Restore(int id)
	{
		auto found = FindIn(updates, id);
		if (found == updates.end() || found->removed.empty())
		{
			return false;
		}
		found->removed.clear();
		revision++;
		return true;
	}

	int ManualUpdates::StartNewVoyage()
	{
		const auto dropped = std::erase_if(updates, [](const ManualUpdate& update) { return !update.Displayed(); });
		if (dropped > 0)
		{
			revision++;
		}
		return static_cast<int>(dropped);
	}

	const ManualUpdate* ManualUpdates::Find(int id) const
	{
		const auto found = std::find_if(updates.begin(), updates.end(), [id](const ManualUpdate& update) { return update.id == id; });
		return found == updates.end() ? nullptr : &*found;
	}

	int ManualUpdates::DisplayedCount() const
	{
		return static_cast<int>(std::count_if(updates.begin(), updates.end(), [](const ManualUpdate& update) { return update.Displayed(); }));
	}

	bool ManualUpdates::Save(const std::filesystem::path& file) const
	{
		pugi::xml_document document;
		auto root = document.append_child("manualUpdates");
		root.append_attribute("nextId") = nextId;
		for (const auto& update : updates)
		{
			auto node = root.append_child("update");
			node.append_attribute("id") = update.id;
			node.append_attribute("feature") = update.feature.c_str();
			node.append_attribute("primitive") = static_cast<int>(update.primitive);
			node.append_attribute("entered") = update.entered.c_str();
			if (!update.removed.empty())
			{
				node.append_attribute("removed") = update.removed.c_str();
			}
			node.append_child("name").text().set(pugi::as_utf8(update.name).c_str());
			node.append_child("text").text().set(pugi::as_utf8(update.text).c_str());
			for (const auto& [code, value] : update.attributes)
			{
				auto attribute = node.append_child("attribute");
				attribute.append_attribute("code") = code.c_str();
				attribute.append_attribute("value") = pugi::as_utf8(value).c_str();
			}
			for (const auto& [lon, lat] : update.positions)
			{
				auto position = node.append_child("position");
				position.append_attribute("lon") = std::format("{:.7f}", lon).c_str();
				position.append_attribute("lat") = std::format("{:.7f}", lat).c_str();
			}
		}
		std::error_code ignored;
		if (file.has_parent_path())
		{
			std::filesystem::create_directories(file.parent_path(), ignored);
		}
		return document.save_file(file.c_str(), "  ", pugi::format_default, pugi::encoding_utf8);
	}

	bool ManualUpdates::Load(const std::filesystem::path& file)
	{
		std::error_code ignored;
		if (!std::filesystem::exists(file, ignored))
		{
			updates.clear();
			nextId = 1;
			revision++;
			return true;
		}
		pugi::xml_document document;
		if (!document.load_file(file.c_str()))
		{
			return false;
		}
		const auto root = document.child("manualUpdates");
		if (!root)
		{
			return false;
		}
		std::vector<ManualUpdate> read;
		int highest = 0;
		for (const auto node : root.children("update"))
		{
			ManualUpdate update;
			update.id = node.attribute("id").as_int();
			update.feature = node.attribute("feature").as_string();
			const int primitive = node.attribute("primitive").as_int(1);
			update.primitive = primitive == 2 ? ManualUpdatePrimitive::Curve
				: primitive == 3 ? ManualUpdatePrimitive::Surface : ManualUpdatePrimitive::Point;
			update.entered = node.attribute("entered").as_string();
			update.removed = node.attribute("removed").as_string();
			update.name = pugi::as_wide(node.child("name").text().as_string());
			update.text = pugi::as_wide(node.child("text").text().as_string());
			for (const auto attribute : node.children("attribute"))
			{
				update.attributes.emplace_back(attribute.attribute("code").as_string(), pugi::as_wide(attribute.attribute("value").as_string()));
			}
			for (const auto position : node.children("position"))
			{
				update.positions.emplace_back(position.attribute("lon").as_double(), position.attribute("lat").as_double());
			}
			if (update.id <= 0 || update.feature.empty() || update.positions.size() < PositionsNeeded(update.primitive))
			{
				continue;
			}
			highest = std::max(highest, update.id);
			read.push_back(std::move(update));
		}
		updates = std::move(read);
		nextId = std::max(root.attribute("nextId").as_int(1), highest + 1);
		revision++;
		return true;
	}

	ManualUpdateCatalogues OpenManualUpdateCatalogues(CatalogManager& manager, const std::filesystem::path& folder)
	{
		ManualUpdateCatalogues catalogues;
		std::error_code ignored;
		std::filesystem::path fcFile;
		for (const auto& entry : std::filesystem::directory_iterator(folder, ignored))
		{
			const auto name = entry.path().filename().string();
			if (name.rfind("S-98-Manual-Updates-FC", 0) == 0 && entry.path().extension() == ".xml")
			{
				fcFile = entry.path();
			}
		}
		const auto pcFile = folder / "S-98_Portrayal" / "portrayal_catalogue.xml";
		if (fcFile.empty() || !std::filesystem::exists(pcFile, ignored))
		{
			return catalogues;
		}
		catalogues.fc = manager.addFC(fcFile.wstring());
		catalogues.pc = manager.addPC(pcFile.wstring());
		return catalogues;
	}

	const std::wstring& ManualUpdateLayerName()
	{
		static const std::wstring name = L"Manual updates";
		return name;
	}

	S100Layer* NewManualUpdateLayer(const ManualUpdates& updates, const ManualUpdateCatalogues& catalogues, std::vector<int>* ids)
	{
		if (ids)
		{
			ids->clear();
		}
		if (!catalogues.Ready())
		{
			return nullptr;
		}
		S101Creator creator;
		auto* layer = creator.CreateLayer(ManualUpdateLayerName(), catalogues.fc, catalogues.pc);
		if (layer == nullptr)
		{
			return nullptr;
		}
		for (const auto& update : updates.All())
		{
			if (!update.Displayed())
			{
				continue;
			}
			auto* feature = creator.AddFeature(update.feature);
			if (feature == nullptr)
			{
				continue;
			}
			// A new feature has the attributes its type must have, without values: the rules
			// would compare an unknown depth. Only what the mariner entered is given.
			for (auto* attribute : feature->GetAllAttributes())
			{
				if (attribute && attribute->m_paix == 0)
				{
					creator.DeleteAttribute(feature, attribute);
				}
			}

			std::vector<S101Creator::Position> positions;
			for (const auto& [lon, lat] : update.positions)
			{
				positions.push_back({ lon, lat, 0 });
			}
			bool placed = false;
			switch (update.primitive)
			{
			case ManualUpdatePrimitive::Curve:
				placed = creator.SetCurveGeometry(feature, positions);
				break;
			case ManualUpdatePrimitive::Surface:
				placed = creator.SetSurfaceGeometry(feature, positions);
				break;
			default:
				placed = creator.SetPointGeometry(feature, positions.front());
				break;
			}
			if (!placed)
			{
				creator.DeleteFeature(feature->GetRCID());
				continue;
			}

			if (!update.name.empty())
			{
				if (auto* name = creator.AddComplexAttribute(feature, std::wstring(L"featureName")))
				{
					creator.AddSimpleAttribute(feature, name, std::wstring(L"name"), update.name);
				}
			}
			// The source and the time of the update, and what the mariner wrote, are attributes
			// of the feature: the pick report shows them with the others.
			if (auto* information = creator.AddComplexAttribute(feature, std::wstring(L"information")))
			{
				creator.AddSimpleAttribute(feature, information, std::wstring(L"headline"),
					L"Manual update, entered " + pugi::as_wide(update.entered));
				if (!update.text.empty())
				{
					creator.AddSimpleAttribute(feature, information, std::wstring(L"text"), update.text);
				}
			}
			for (const auto& [code, value] : update.attributes)
			{
				if (!value.empty())
				{
					creator.AddSimpleAttribute(feature, pugi::as_wide(code), value);
				}
			}
			creator.Refresh(feature);
			if (ids)
			{
				ids->push_back(update.id);
			}
		}
		if (auto* cell = dynamic_cast<S101Cell*>(layer->GetSpatialObject()))
		{
			MBR mbr = cell->ReMBR();
			layer->SetMBR(mbr);
		}
		return layer;
	}

	void SetManualUpdateSafetyContour(PortrayalCatalogue* pc, double metres)
	{
		if (pc == nullptr || pc->GetContext() == nullptr)
		{
			return;
		}
		if (auto* parameter = pc->GetContext()->GetContextParameter(std::string("SafetyContour")))
		{
			parameter->setValue(std::format("{}", metres));
		}
	}

	std::string ManualUpdateTimeNow()
	{
		const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
		return std::format("{:%Y-%m-%dT%H:%M:%S}Z", now);
	}
}
