#pragma once
// An interoperability catalogue (S-100 Part 16, S-98) put to work on what is drawn.
//
// A catalogue is opened, a level is chosen, and the display lists of the datasets are changed:
//   level 0   nothing: every dataset is drawn as its portrayal catalogue says
//   level 1   a feature type a display plane of the catalogue names is drawn at the order of
//             that plane and in the viewing group the catalogue gives it
//   level 2   and the feature types a predefined combination suppresses are not drawn, when
//             every product of the combination is among the products shown
//   level 3, 4  as level 2: features are not derived or made into hybrid ones
// What the portrayal gave is kept in the instruction, so a level is taken back by another.
//
// The catalogue that is made the active one is also applied to every display list that is
// built from then on (PCOutputSchemaManager), so a dataset opened or portrayed again later
// follows it without being asked.
#include "IC_InteroperabilityCatalogue.h"

#include <set>
#include <string>
#include <vector>

class LayerManager;
class SENC_DisplayList;

namespace S100
{
	// What applying a catalogue changed.
	struct S98ApplyReport
	{
		// Instructions given the order of a display plane.
		int adjusted = 0;
		// Instructions that are not drawn any more.
		int suppressed = 0;
		// The predefined combinations whose products are all shown, by name.
		std::vector<std::string> combinations;
	};

	class S98Interoperability
	{
	public:
		// False, and the catalogue that was open stays, when the file is not a catalogue.
		bool Open(const std::wstring& path);
		void Close();
		bool IsOpen() const;
		const IC_InteroperabilityCatalogue& Catalogue() const;

		// 0 to 4; a level outside is brought to the nearest one.
		void SetLevel(int level);
		int Level() const;

		// The products that are shown ("S-101"), for the predefined combinations.
		void SetProducts(const std::set<std::string>& products);
		const std::set<std::string>& Products() const;

		// The display plane and the feature of it for a feature type of a product; false when
		// no plane has it. The first plane in the order of the catalogue file wins.
		bool FindFeature(const std::string& product, const std::string& featureCode,
			const IC_DisplayPlane*& plane, const IC_Feature*& feature) const;

		// Whether a predefined combination that holds for the products shown, and for the
		// level, suppresses the feature type.
		bool IsSuppressed(const std::string& product, const std::string& featureCode) const;

		// The predefined combinations that hold for the products shown and the level.
		std::vector<const IC_PredefinedCombination*> Combinations() const;

		// Changes the display list of a dataset of the product for the level. What an earlier
		// call changed is taken back first.
		S98ApplyReport Apply(SENC_DisplayList& displayList, const std::string& product) const;

		// Takes the products shown from the S-100 layers that are on, and applies to the
		// display list of each.
		S98ApplyReport ApplyToLayers(LayerManager& layers);

		// Gives back to a display list what its portrayal said.
		static void Restore(SENC_DisplayList& displayList);

		// "S-101" for 101; empty for no product.
		static std::string ProductName(int productNumber);

		// The catalogue new display lists follow; nullptr for none. Not owned.
		static void SetActive(S98Interoperability* interoperability);
		static S98Interoperability* Active();

	private:
		IC_InteroperabilityCatalogue catalogue;
		bool open = false;
		int level = 0;
		std::set<std::string> products;
	};
}
