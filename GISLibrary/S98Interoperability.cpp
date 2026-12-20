#include "stdafx.h"
#include "S98Interoperability.h"

#include "Layer.h"
#include "LayerManager.h"
#include "PCOutputSchemaManager.h"
#include "S100Layer.h"
#include "S100SpatialObject.h"
#include "SENC_DisplayList.h"
#include "SENC_Instruction.h"

#include <algorithm>
#include <map>

namespace
{
	S100::S98Interoperability* active = nullptr;

	// The drawing priorities a display list has a place for.
	const int lowestPriority = 0;
	const int highestPriority = 99;

	// Gives an instruction back what its portrayal said; the display list is not put in order.
	void RestoreInstruction(SENC_Instruction& instruction)
	{
		if (instruction.portrayedDrawingPriority)
		{
			instruction.drawingPriority = *instruction.portrayedDrawingPriority;
			instruction.portrayedDrawingPriority.reset();
		}
		if (instruction.portrayedViewingGroup)
		{
			instruction.viewingGroup = *instruction.portrayedViewingGroup;
			instruction.portrayedViewingGroup.reset();
		}
		instruction.suppressed = false;
	}
}

namespace S100
{
	bool S98Interoperability::Open(const std::wstring& path)
	{
		IC_InteroperabilityCatalogue read;
		if (!read.Open(path))
		{
			return false;
		}
		catalogue = read;
		open = true;
		return true;
	}

	void S98Interoperability::Close()
	{
		catalogue = IC_InteroperabilityCatalogue();
		open = false;
	}

	bool S98Interoperability::IsOpen() const
	{
		return open;
	}

	const IC_InteroperabilityCatalogue& S98Interoperability::Catalogue() const
	{
		return catalogue;
	}

	void S98Interoperability::SetLevel(int value)
	{
		level = std::clamp(value, 0, 4);
	}

	int S98Interoperability::Level() const
	{
		return level;
	}

	void S98Interoperability::SetProducts(const std::set<std::string>& value)
	{
		products = value;
	}

	const std::set<std::string>& S98Interoperability::Products() const
	{
		return products;
	}

	bool S98Interoperability::FindFeature(const std::string& product, const std::string& featureCode,
		const IC_DisplayPlane*& plane, const IC_Feature*& feature) const
	{
		for (const IC_DisplayPlane& displayPlane : catalogue.DisplayPlanes)
		{
			for (const IC_Feature& item : displayPlane.Features)
			{
				if (item.FeatureCode == featureCode && item.Product == product)
				{
					plane = &displayPlane;
					feature = &item;
					return true;
				}
			}
		}
		return false;
	}

	std::vector<const IC_PredefinedCombination*> S98Interoperability::Combinations() const
	{
		std::vector<const IC_PredefinedCombination*> found;
		if (!open)
		{
			return found;
		}
		for (const IC_PredefinedCombination& combination : catalogue.PredefinedProductCombinations)
		{
			// A combination is of the level it says, and of the levels above it.
			if (combination.InteroperabilityLevel && *combination.InteroperabilityLevel > level)
			{
				continue;
			}
			if (combination.IncludedProduct.empty())
			{
				continue;
			}
			const bool all = std::all_of(combination.IncludedProduct.begin(), combination.IncludedProduct.end(),
				[this](const dataProduct& product) { return products.contains(product); });
			if (all)
			{
				found.push_back(&combination);
			}
		}
		return found;
	}

	bool S98Interoperability::IsSuppressed(const std::string& product, const std::string& featureCode) const
	{
		if (level < 2)
		{
			return false;
		}
		for (const IC_PredefinedCombination* combination : Combinations())
		{
			for (const IC_SuppressedFeatureLayer& layer : combination->SuppressedFeatureLayers)
			{
				if (layer.FeatureCode == featureCode && layer.Product == product)
				{
					return true;
				}
			}
		}
		return false;
	}

	S98ApplyReport S98Interoperability::Apply(SENC_DisplayList& displayList, const std::string& product) const
	{
		S98ApplyReport report;

		for (auto& [key, instruction] : displayList.displayInstructions)
		{
			RestoreInstruction(*instruction);
		}

		if (!open || level < 1)
		{
			displayList.Reorder();
			return report;
		}

		const auto combinations = Combinations();
		if (level >= 2)
		{
			for (const IC_PredefinedCombination* combination : combinations)
			{
				report.combinations.push_back(combination->Name);
			}
		}

		// What the catalogue says of a feature type, found once for the instructions of it.
		struct Found
		{
			const IC_DisplayPlane* plane = nullptr;
			const IC_Feature* feature = nullptr;
			bool suppressed = false;
		};
		std::map<std::wstring, Found> byCode;

		for (auto& [key, instruction] : displayList.displayInstructions)
		{
			auto found = byCode.find(instruction->code);
			if (found == byCode.end())
			{
				Found entry;
				const std::string code = pugi::as_utf8(instruction->code);
				FindFeature(product, code, entry.plane, entry.feature);
				entry.suppressed = IsSuppressed(product, code);
				found = byCode.emplace(instruction->code, entry).first;
			}

			const Found& entry = found->second;
			if (entry.plane)
			{
				// The order of the display plane is the drawing priority of its features.
				instruction->portrayedDrawingPriority = instruction->drawingPriority;
				instruction->drawingPriority = std::clamp(entry.plane->Order, lowestPriority, highestPriority);
				if (entry.feature->ViewingGroup > 0)
				{
					instruction->portrayedViewingGroup = instruction->viewingGroup;
					instruction->viewingGroup.assign(1, entry.feature->ViewingGroup);
				}
				report.adjusted++;
			}
			if (entry.suppressed)
			{
				instruction->suppressed = true;
				report.suppressed++;
			}
		}

		displayList.Reorder();
		return report;
	}

	S98ApplyReport S98Interoperability::ApplyToLayers(LayerManager& layers)
	{
		// The S-100 layers that are on, with a display list or without (a coverage has none,
		// and still is a product that is shown).
		std::vector<S100Layer*> shown;
		std::set<std::string> names;
		for (int i = 0; i < layers.LayerCount(); i++)
		{
			Layer* layer = layers.GetLayer(i);
			if (layer == nullptr || !layer->IsS100Layer() || !layer->IsOn())
			{
				continue;
			}
			auto s100Layer = static_cast<S100Layer*>(layer);
			const std::string name = ProductName(s100Layer->GetProductNumber());
			if (!name.empty())
			{
				names.insert(name);
			}
			shown.push_back(s100Layer);
		}
		SetProducts(names);

		S98ApplyReport report;
		report.combinations.clear();
		for (S100Layer* layer : shown)
		{
			auto dataset = static_cast<S100SpatialObject*>(layer->GetSpatialObject());
			if (dataset == nullptr || dataset->pcManager == nullptr || dataset->pcManager->displayListSENC == nullptr)
			{
				continue;
			}
			const S98ApplyReport one = Apply(*dataset->pcManager->displayListSENC, ProductName(layer->GetProductNumber()));
			report.adjusted += one.adjusted;
			report.suppressed += one.suppressed;
			report.combinations = one.combinations;
		}
		return report;
	}

	void S98Interoperability::Restore(SENC_DisplayList& displayList)
	{
		for (auto& [key, instruction] : displayList.displayInstructions)
		{
			RestoreInstruction(*instruction);
		}
		displayList.Reorder();
	}

	std::string S98Interoperability::ProductName(int productNumber)
	{
		if (productNumber <= 0)
		{
			return std::string();
		}
		return "S-" + std::to_string(productNumber);
	}

	void S98Interoperability::SetActive(S98Interoperability* interoperability)
	{
		active = interoperability;
	}

	S98Interoperability* S98Interoperability::Active()
	{
		return active;
	}
}
