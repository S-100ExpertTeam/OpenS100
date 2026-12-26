#include <gtest/gtest.h>
#include <windows.h>
#include "DatasetLayerSet.h"
#include "Layer.h"
#include "LayerManager.h"
#include "SystemDatabase/LruCache.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

// System Database work item SDB-6: datasets that leave the selection stay open in an LRU cache.
using s100::sdb::LruCache;

TEST(LruCache, EvictsTheLeastRecentlyUsed)
{
	LruCache<int, std::string> cache(2);
	cache.put(1, "one");
	cache.put(2, "two");
	ASSERT_NE(cache.find(1), nullptr);   // 1 is now the most recent
	cache.put(3, "three");

	EXPECT_TRUE(cache.contains(1));
	EXPECT_FALSE(cache.contains(2));
	EXPECT_TRUE(cache.contains(3));
	EXPECT_EQ(cache.size(), 2u);
}

TEST(LruCache, BoundsTheTotalCostAndDropsWhatCannotFit)
{
	LruCache<int, std::string> cache(100);
	cache.put(1, "a", 60);
	cache.put(2, "b", 30);
	EXPECT_EQ(cache.cost(), 90u);
	cache.put(3, "c", 30);   // 120 > 100: 1 goes
	EXPECT_FALSE(cache.contains(1));
	EXPECT_EQ(cache.cost(), 60u);

	cache.put(4, "too big", 150);
	EXPECT_FALSE(cache.contains(4));
	EXPECT_EQ(cache.cost(), 0u);
}

TEST(LruCache, TakeHandsTheValueBackAndReplacingKeepsOneEntry)
{
	LruCache<int, std::unique_ptr<int>> cache(4);
	cache.put(7, std::make_unique<int>(70));
	cache.put(7, std::make_unique<int>(71));
	EXPECT_EQ(cache.size(), 1u);

	auto taken = cache.take(7);
	ASSERT_TRUE(taken);
	EXPECT_EQ(**taken, 71);
	EXPECT_TRUE(cache.empty());
	EXPECT_FALSE(cache.take(7));

	cache.put(1, std::make_unique<int>(1));
	cache.put(2, std::make_unique<int>(2));
	cache.setCapacity(1);
	EXPECT_EQ(cache.size(), 1u);
	EXPECT_TRUE(cache.contains(2));
}

// --- DatasetLayerSet over a LayerManager ----------------------------------------------------------

namespace
{
	// Counts the layers alive, to see that nothing leaks or is deleted twice.
	int liveLayers = 0;

	class CountedLayer final : public Layer
	{
	public:
		explicit CountedLayer(int dataset) : dataset(dataset) { ++liveLayers; }
		~CountedLayer() override { --liveLayers; }
		int dataset;
	};

	class DatasetLayerSetTest : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			liveLayers = 0;
			drawer.m_isScreenFitEnabled = false;
		}

		std::vector<int> drawOrder() const
		{
			std::vector<int> order;
			for (const Layer* layer : drawer.layers)
			{
				order.push_back(static_cast<const CountedLayer*>(layer)->dataset);
			}
			return order;
		}

		LayerManager drawer;
		std::map<GISLibrary::DatasetLayerSet::DatasetId, int> opens;
		GISLibrary::DatasetLayerSet::Opener opener = [this](GISLibrary::DatasetLayerSet::DatasetId dataset) -> std::unique_ptr<Layer> {
			++opens[dataset];
			if (dataset == 99)
			{
				return nullptr;   // a dataset that cannot be opened
			}
			return std::make_unique<CountedLayer>(static_cast<int>(dataset));
		};
	};
}

TEST_F(DatasetLayerSetTest, ShowsTheSelectionDrawingTheLargerScaleOnTop)
{
	GISLibrary::DatasetLayerSet set(drawer, opener);
	const std::vector<GISLibrary::DatasetLayerSet::DatasetId> selection = { 1, 2, 3 };   // larger scale first

	set.show(selection);

	EXPECT_EQ(drawOrder(), (std::vector<int>{ 3, 2, 1 }));
	EXPECT_EQ(set.shownCount(), 3u);
	EXPECT_EQ(set.openCount(), 3u);
}

TEST_F(DatasetLayerSetTest, KeepsDeselectedDatasetsOpenAndReusesThem)
{
	GISLibrary::DatasetLayerSet set(drawer, opener, { .capacity = 2 });
	set.show(std::vector<GISLibrary::DatasetLayerSet::DatasetId>{ 1, 2 });
	set.show(std::vector<GISLibrary::DatasetLayerSet::DatasetId>{ 3 });

	EXPECT_EQ(drawOrder(), (std::vector<int>{ 3 }));
	EXPECT_TRUE(set.isCached(1));
	EXPECT_TRUE(set.isCached(2));
	EXPECT_EQ(liveLayers, 3);

	// Back to the first view: nothing is parsed again.
	set.show(std::vector<GISLibrary::DatasetLayerSet::DatasetId>{ 2, 1 });
	EXPECT_EQ(opens[1], 1);
	EXPECT_EQ(opens[2], 1);
	EXPECT_EQ(drawOrder(), (std::vector<int>{ 1, 2 }));
	EXPECT_TRUE(set.isCached(3));

	// Beyond the capacity the least recently used layers are deleted.
	set.show(std::vector<GISLibrary::DatasetLayerSet::DatasetId>{ 4, 5, 6 });
	EXPECT_EQ(set.cachedCount(), 2u);
	EXPECT_EQ(liveLayers, 5);   // 4, 5, 6 shown and two of 1, 2, 3 cached
}

TEST_F(DatasetLayerSetTest, DoesNotRetryADatasetThatFailedToOpenUntilAsked)
{
	GISLibrary::DatasetLayerSet set(drawer, opener);
	const std::vector<GISLibrary::DatasetLayerSet::DatasetId> selection = { 99, 1 };
	set.show(selection);
	set.show(selection);
	EXPECT_EQ(opens[99], 1);
	EXPECT_EQ(set.shownCount(), 1u);

	set.forgetFailures();
	set.show(selection);
	EXPECT_EQ(opens[99], 2);
}

TEST_F(DatasetLayerSetTest, HoldsDatasetsThatAreNotShownWithoutDrawingThem)
{
	GISLibrary::DatasetLayerSet set(drawer, opener);
	set.show(std::vector<GISLibrary::DatasetLayerSet::DatasetId>{ 1 });

	// 1 is shown, 2 and 3 are opened for the asking, 99 cannot be.
	const auto layers = set.hold(std::vector<GISLibrary::DatasetLayerSet::DatasetId>{ 1, 2, 99, 3 });
	ASSERT_EQ(layers.size(), 3u);
	EXPECT_EQ(static_cast<const CountedLayer*>(layers[0])->dataset, 1);
	EXPECT_EQ(static_cast<const CountedLayer*>(layers[1])->dataset, 2);
	EXPECT_EQ(static_cast<const CountedLayer*>(layers[2])->dataset, 3);
	EXPECT_EQ(layers[0], set.layerOf(1));
	EXPECT_EQ(drawOrder(), (std::vector<int>{ 1 }));
	EXPECT_EQ(set.heldCount(), 2u);
	EXPECT_EQ(opens[1], 1);

	// Asked again: nothing is opened anew, the same layers are given.
	const auto again = set.hold(std::vector<GISLibrary::DatasetLayerSet::DatasetId>{ 1, 2, 99, 3 });
	EXPECT_EQ(again, layers);
	EXPECT_EQ(opens[2], 1);
	EXPECT_EQ(opens[99], 1);

	// What is no longer asked for goes.
	(void)set.hold(std::vector<GISLibrary::DatasetLayerSet::DatasetId>{ 3 });
	EXPECT_EQ(set.heldCount(), 1u);
	EXPECT_EQ(liveLayers, 2);
	(void)set.hold({});
	EXPECT_EQ(liveLayers, 1);
}

TEST_F(DatasetLayerSetTest, HoldingGivesTheCachedLayerRatherThanOpeningAnother)
{
	GISLibrary::DatasetLayerSet set(drawer, opener);
	set.show(std::vector<GISLibrary::DatasetLayerSet::DatasetId>{ 1 });
	const Layer* shown = set.layerOf(1);
	set.show(std::vector<GISLibrary::DatasetLayerSet::DatasetId>{ 2 });   // 1 leaves the view for the cache

	const auto layers = set.hold(std::vector<GISLibrary::DatasetLayerSet::DatasetId>{ 1 });
	ASSERT_EQ(layers.size(), 1u);
	EXPECT_EQ(layers[0], shown);
	EXPECT_EQ(opens[1], 1);
	EXPECT_EQ(set.heldCount(), 0u);

	// Settings that change the portrayal drop what is held with what is cached.
	(void)set.hold(std::vector<GISLibrary::DatasetLayerSet::DatasetId>{ 3 });
	set.dropCache();
	EXPECT_EQ(set.heldCount(), 0u);
	EXPECT_EQ(liveLayers, 1);
}

TEST(DatasetsWithin, TakesTheDatasetsThatMeetTheGroundTheLargerScaleFirst)
{
	const auto coverage = [](s100::sdb::RecordId dataset, int scale, double west, double south, double east, double north) {
		s100::sdb::SelectableCoverage made;
		made.dataset = dataset;
		made.optimumDisplayScale = scale;
		made.bounds = { west, south, east, north };
		return made;
	};
	const std::vector<s100::sdb::SelectableCoverage> coverages = {
		coverage(1, 350000, 120.0, 30.0, 130.0, 40.0),   // overview
		coverage(2, 22000, 126.0, 34.0, 126.5, 34.5),    // harbour on the route
		coverage(3, 22000, 128.0, 38.0, 128.5, 38.5),    // harbour away from it
		coverage(4, 90000, 125.0, 33.0, 127.0, 35.0),    // coastal, two coverages
		coverage(4, 45000, 126.0, 34.0, 127.0, 35.0),
	};
	const std::vector<s100::sdb::BoundingBox> ground = { { 126.1, 34.1, 126.2, 34.2 }, { 126.2, 34.2, 126.9, 34.3 } };

	std::size_t leftOut = 0;
	EXPECT_EQ(GISLibrary::DatasetsWithin(coverages, ground, 10, leftOut), (std::vector<s100::sdb::RecordId>{ 2, 4, 1 }));
	EXPECT_EQ(leftOut, 0u);

	EXPECT_EQ(GISLibrary::DatasetsWithin(coverages, ground, 2, leftOut), (std::vector<s100::sdb::RecordId>{ 2, 4 }));
	EXPECT_EQ(leftOut, 1u);

	EXPECT_TRUE(GISLibrary::DatasetsWithin(coverages, {}, 10, leftOut).empty());
}

TEST_F(DatasetLayerSetTest, ClearingAndDestroyingDeleteEveryLayer)
{
	{
		GISLibrary::DatasetLayerSet set(drawer, opener);
		set.show(std::vector<GISLibrary::DatasetLayerSet::DatasetId>{ 1, 2 });
		set.show(std::vector<GISLibrary::DatasetLayerSet::DatasetId>{ 3 });
		set.clear();
		EXPECT_EQ(liveLayers, 0);
		EXPECT_TRUE(drawer.layers.empty());

		set.show(std::vector<GISLibrary::DatasetLayerSet::DatasetId>{ 4 });
	}
	EXPECT_EQ(liveLayers, 0);
	EXPECT_TRUE(drawer.layers.empty());
}
