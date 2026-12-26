#pragma once

#include "../SystemDatabase/Records.h"

#include <cstddef>
#include <span>
#include <vector>

class Layer;
class LayerManager;

namespace GISLibrary
{
	// A spatial object that draws layers of its own: an exchange set viewed without installing it,
	// the System Database chart. Settings that change how S-100 layers are portrayed (palette,
	// safety contour, ...) reach these layers through it.
	class LayerContainer
	{
	public:
		virtual ~LayerContainer() = default;

		// The layers drawn now; null when there are none yet.
		[[nodiscard]] virtual LayerManager* GetInnerLayers() = 0;
		// Forgets layers kept for later (not drawn now), which would come back with the old settings.
		virtual void DropCachedLayers() = 0;
		// Closes every layer, to be read again when next drawn, and takes the extent again: after
		// the chart projection changed (layers hold world coordinates). False when the container
		// cannot, and has to be opened again from its file.
		virtual bool ReloadLayers() = 0;

		// What LayersWithin gives.
		struct LayersBeyondView
		{
			std::vector<Layer*> layers;   // the container's; good until it is drawn or asked again
			std::size_t leftOut = 0;      // datasets over the limit, not looked at
		};
		// The layers of the datasets that have data within one of these extents (longitude and
		// latitude), wherever the view is and whatever its scale: a route is checked along all of
		// its length, against the data of the largest scale there is (S-98 11.9). The larger scale
		// comes first, and no more than `limit` datasets are given. One that is neither drawn nor
		// kept from before is opened here and held until a later call leaves it out. No extents:
		// nothing is held any more. A container that has all its layers open has none to add.
		[[nodiscard]] virtual LayersBeyondView LayersWithin(std::span<const s100::sdb::BoundingBox> /*ground*/, std::size_t /*limit*/)
		{
			return {};
		}
	};
}
