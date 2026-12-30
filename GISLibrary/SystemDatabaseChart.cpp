#include "stdafx.h"
#include "SystemDatabaseChart.h"

#include "CatalogManager.h"
#include "DatasetOpening.h"
#include "IRenderer.h"
#include "Layer.h"
#include "LayerManager.h"
#include "ViewFrame.h"
#include "ViewSelection.h"

#include "../GeoMetryLibrary/ENCCommon.h"
#include "../GeoMetryLibrary/GeoCommonFuc.h"
#include "../GeoMetryLibrary/ChartProjection.h"
#include "../GeoMetryLibrary/Scaler.h"
#include "../SystemDatabase/CatalogueResolution.h"
#include "../SystemDatabase/ResourceStore.h"
#include "../SystemDatabase/SystemDatabase.h"

#include <algorithm>
#include <charconv>
#include <unordered_set>

namespace GISLibrary
{
	namespace
	{
		// "S-101" -> 101; 0 when there is no number.
		int productNumber(const std::string& product)
		{
			const std::string code = s100::sdb::productFromIdentifier(product);
			int number = 0;
			if (code.size() == 5)
			{
				(void)std::from_chars(code.data() + 2, code.data() + code.size(), number);
			}
			return number;
		}
	}

	SystemDatabaseChart::SystemDatabaseChart(LayerManager& parent, s100::sdb::SystemDatabase& database,
		const s100::sdb::ResourceStore& store, DatasetLayerSet::CacheLimit cache)
		: database_(&database), store_(&store),
		  drawer_(std::make_unique<LayerManager>(parent.GetScaler(), parent.catalogManager))
	{
		m_FileType = S100_FileType::FILE_ETC;
		SetFilePath(store.root().wstring());
		SetFileName(L"System Database");

		// Drawn one dataset after the other, smallest scale first, so a larger scale chart covers
		// what lies under it; and the view is never refitted to what happens to be open.
		drawer_->onIC = false;
		drawer_->m_isScreenFitEnabled = false;
		drawer_->m_drawsBackground = false;

		layers_ = std::make_unique<DatasetLayerSet>(*drawer_,
			[this](s100::sdb::RecordId dataset) { return OpenDataset(dataset); }, std::move(cache));
		layers_->setPlanner([this](s100::sdb::RecordId dataset) { return PlanDataset(dataset); });
		LoadSelection();
	}

	void SystemDatabaseChart::LoadSelection()
	{
		selector_ = s100::sdb::DatasetSelector::fromDatabase(*database_);

		std::unordered_set<s100::sdb::RecordId> scaled;
		for (const auto& coverage : selector_.coverages())
		{
			scaled.insert(coverage.dataset);
		}
		unscaled_.clear();
		names_.clear();
		for (const auto& dataset : database_->datasets().all())
		{
			if (dataset.status == s100::sdb::DatasetStatus::Active)
			{
				names_.emplace(dataset.id, dataset.name);
			}
			if (dataset.status == s100::sdb::DatasetStatus::Active && dataset.bounds && !scaled.contains(dataset.id))
			{
				// Grids fill areas and go under the charts (S-102 shows where the S-101 depth features
				// are suppressed). S-111 is a grid of symbols, the current arrows, and goes over them.
				const bool overlay = dataset.format != s100::sdb::DatasetFormat::Hdf5 || dataset.product == "S-111";
				unscaled_.push_back({ dataset.id, *dataset.bounds, overlay });
			}
		}
	}

	SystemDatabaseChart::~SystemDatabaseChart()
	{
		layers_.reset();   // its layers live in drawer_
	}

	std::unique_ptr<Layer> SystemDatabaseChart::CreateLayer(LayerManager& parent, s100::sdb::SystemDatabase& database,
		const s100::sdb::ResourceStore& store, DatasetLayerSet::CacheLimit cache)
	{
		auto layer = std::make_unique<Layer>();
		auto chart = std::make_unique<SystemDatabaseChart>(parent, database, store, std::move(cache));
		chart->m_pLayer = layer.get();
		layer->m_spatialObject = chart.release();
		static_cast<SystemDatabaseChart*>(layer->m_spatialObject)->UpdateExtent();
		return layer;
	}

	void SystemDatabaseChart::UpdateExtent()
	{
		if (!m_pLayer)
		{
			return;
		}
		MBR extent;
		std::vector<s100::sdb::BoundingBox> bounds;
		for (const auto& coverage : selector_.coverages())
		{
			bounds.push_back(coverage.bounds);
		}
		for (const auto& dataset : unscaled_)
		{
			bounds.push_back(dataset.bounds);
		}
		for (const auto& bound : bounds)
		{
			MBR box(bound.minX, bound.minY, bound.maxX, bound.maxY);
			projection(box);
			extent.CalcMBR(box);
		}
		if (bounds.empty())
		{
			// Nothing installed yet: the same world view a layer manager without layers shows.
			const bool goesRound = CurrentProjection().WrapPeriod() != 0;
			extent = goesRound ? MBR(-170.0, -30.0, 170.0, 30.0) : ProjectionLimits();
			if (goesRound)
			{
				projection(extent);
			}
		}
		m_pLayer->SetMBR(extent);
	}

	void SystemDatabaseChart::Draw(ViewFrame& frame, Scaler* scaler, double offset)
	{
		if (!scaler)
		{
			return;
		}
		const auto view = selectionView(*scaler);
		if (!view)
		{
			return;
		}
		const auto selection = selector_.select(*view);
		const auto selected = s100::sdb::DatasetSelector::datasetsOf(selection);

		// Selection order is the larger scale first, and the first is drawn last, on top: the
		// overlays (warnings, catalogues of products, current arrows) before the charts, the grids
		// after.
		std::vector<s100::sdb::RecordId> datasets;
		std::vector<s100::sdb::RecordId> grids;
		for (const auto& dataset : unscaled_)
		{
			const bool inView = !view->ground
				|| (dataset.bounds.minX <= view->ground->maxX && dataset.bounds.maxX >= view->ground->minX
					&& dataset.bounds.minY <= view->ground->maxY && dataset.bounds.maxY >= view->ground->minY);
			if (inView)
			{
				(dataset.overlay ? datasets : grids).push_back(dataset.id);
			}
		}
		datasets.insert(datasets.end(), selected.begin(), selected.end());
		datasets.insert(datasets.end(), grids.begin(), grids.end());
		layers_->show(datasets);

		// The charts of one scale band are drawn as one: adjacent cells do not cover each
		// other's symbols where they spill over the common edge.
		drawer_->drawGroups.clear();
		for (const auto& coverage : selection)
		{
			if (const Layer* layer = layers_->layerOf(coverage.coverage->dataset))
			{
				drawer_->drawGroups.try_emplace(layer, coverage.scaleBand);
			}
		}
		drawer_->Draw(frame, static_cast<int>(offset));

		// Where the installed datasets are, as long as the view shows none of them: a dataset
		// that is drawn says so itself, and the outlines would only lie over the chart.
		if (ENCCommon::SHOW_DATASET_COVERAGE && layers_->shownCount() == 0 && frame.Begin(*scaler))
		{
			if (auto* renderer = frame.Renderer(nullptr))
			{
				DrawCoverage(*renderer, *scaler, view->ground);
			}
			frame.End();
		}
	}

	void SystemDatabaseChart::DrawCoverage(s100::render::IRenderer& renderer, Scaler& scaler,
		const std::optional<s100::sdb::BoundingBox>& ground)
	{
		// Magenta, as chart boundaries are, dimmed with the palette.
		s100::render::ColorF colour{ 0.77f, 0.27f, 0.76f, 1.0f };
		if (ENCCommon::m_eColorTable == GeoMetryLibrary::ColorTable::Dusk)
		{
			colour = { 0.58f, 0.20f, 0.57f, 1.0f };
		}
		else if (ENCCommon::m_eColorTable == GeoMetryLibrary::ColorTable::Night)
		{
			colour = { 0.36f, 0.12f, 0.35f, 1.0f };
		}
		s100::render::Stroke stroke;
		stroke.width = 1.0f;
		stroke.dashes = { 6.0f, 4.0f };
		s100::render::Stroke solid;
		solid.width = 1.0f;
		s100::render::TextFont font;
		font.size = 11.0f;
		renderer.SetTransform({});

		const auto onScreen = [&scaler](double lon, double lat) {
			projection(lon, lat);
			s100::render::PointF point;
			scaler.WorldToDevice_F(lon, lat, &point.x, &point.y);
			return point;
		};
		const float screenWidth = static_cast<float>(scaler.GetScreenWidth());
		const float screenHeight = static_cast<float>(scaler.GetScreenHeight());

		// One dataset: its rings (its box when it has none), or a mark when it is too small to be
		// seen as an outline.
		const auto outline = [&](s100::sdb::RecordId dataset, const s100::sdb::BoundingBox& bounds, const s100::sdb::PolygonRings* rings) {
			if (ground && (bounds.minX > ground->maxX || bounds.maxX < ground->minX || bounds.minY > ground->maxY || bounds.maxY < ground->minY))
			{
				return;
			}
			const s100::render::PointF corners[] = { onScreen(bounds.minX, bounds.minY), onScreen(bounds.maxX, bounds.minY),
				onScreen(bounds.maxX, bounds.maxY), onScreen(bounds.minX, bounds.maxY) };
			float left = corners[0].x, right = corners[0].x, top = corners[0].y, bottom = corners[0].y;
			for (const auto& corner : corners)
			{
				left = (std::min)(left, corner.x);
				right = (std::max)(right, corner.x);
				top = (std::min)(top, corner.y);
				bottom = (std::max)(bottom, corner.y);
			}
			if (right < 0.0f || bottom < 0.0f || left > screenWidth || top > screenHeight)
			{
				return;
			}

			s100::render::Path path;
			if (right - left < 5.0f && bottom - top < 5.0f)
			{
				// A square of five pixels about the middle.
				const float x = (left + right) / 2.0f;
				const float y = (top + bottom) / 2.0f;
				s100::render::PathFigure mark;
				mark.start = { x - 2.5f, y - 2.5f };
				mark.lines = { { x + 2.5f, y - 2.5f }, { x + 2.5f, y + 2.5f }, { x - 2.5f, y + 2.5f } };
				mark.closed = true;
				path.figures.push_back(std::move(mark));
				renderer.StrokePath(path, colour, solid);
				return;
			}
			if (rings && !rings->empty())
			{
				for (const auto& ring : *rings)
				{
					if (ring.size() < 2)
					{
						continue;
					}
					s100::render::PathFigure figure;
					figure.start = onScreen(ring.front().lon, ring.front().lat);
					figure.lines.reserve(ring.size() - 1);
					for (std::size_t i = 1; i < ring.size(); i++)
					{
						figure.lines.push_back(onScreen(ring[i].lon, ring[i].lat));
					}
					figure.closed = true;
					path.figures.push_back(std::move(figure));
				}
			}
			else
			{
				s100::render::PathFigure box;
				box.start = corners[0];
				box.lines = { corners[1], corners[2], corners[3] };
				box.closed = true;
				path.figures.push_back(std::move(box));
			}
			renderer.StrokePath(path, colour, stroke);

			// The name inside the top left corner, when the outline is wide and high enough for it.
			const auto name = names_.find(dataset);
			if (name == names_.end() || bottom - top < font.size + 6.0f || right - left < 40.0f)
			{
				return;
			}
			const s100::render::SizeF size = renderer.MeasureText(name->second, font);
			if (size.width + 6.0f <= right - left)
			{
				renderer.FillText(name->second, { (std::max)(left, 0.0f) + 3.0f, (std::max)(top, 0.0f) + 3.0f }, font, colour);
			}
		};

		for (const auto& coverage : selector_.coverages())
		{
			outline(coverage.dataset, coverage.bounds, &coverage.rings);
		}
		for (const auto& dataset : unscaled_)
		{
			outline(dataset.id, dataset.bounds, nullptr);
		}
	}

	LayerContainer::LayersBeyondView SystemDatabaseChart::LayersWithin(std::span<const s100::sdb::BoundingBox> ground, std::size_t most)
	{
		LayersBeyondView result;
		const auto datasets = DatasetsWithin(selector_.coverages(), ground, most, result.leftOut);
		result.layers = layers_->hold(datasets);
		return result;
	}

	void SystemDatabaseChart::Reload()
	{
		layers_->clear();
		LoadSelection();
		UpdateExtent();
	}

	void SystemDatabaseChart::CataloguesChanged()
	{
		layers_->forgetFailures();
	}

	DatasetLayerSet::Job SystemDatabaseChart::PlanDataset(s100::sdb::RecordId dataset)
	{
		const auto record = database_->datasets().find(dataset);
		if (!record || record->status != s100::sdb::DatasetStatus::Active || !drawer_->catalogManager)
		{
			return {};
		}
		std::wstring path = store_->absolute(record->path).wstring();
		if (!OpensInBackground(path))
		{
			return {};
		}
		// The catalogues as OpenDataset finds them, loaded here if they are not yet.
		auto catalogues = drawer_->catalogManager->resolve(record->product, record->productEdition);
		if (!catalogues.fc)
		{
			catalogues = drawer_->catalogManager->resolve(record->product, {});
		}
		if (!catalogues.fc)
		{
			return {};
		}
		return [drawer = drawer_.get(), path = std::move(path), number = productNumber(record->product), fc = catalogues.fc,
			pc = catalogues.pc]() { return drawer->CreateS100Layer(path, number, fc, pc); };
	}

	std::unique_ptr<Layer> SystemDatabaseChart::OpenDataset(s100::sdb::RecordId dataset)
	{
		const auto record = database_->datasets().find(dataset);
		if (!record || record->status != s100::sdb::DatasetStatus::Active || !drawer_->catalogManager)
		{
			return nullptr;
		}
		auto catalogues = drawer_->catalogManager->resolve(record->product, record->productEdition);
		if (!catalogues.fc)
		{
			// A dataset of an edition no catalogue was installed for is drawn with the newest there
			// is of its product, as one opened from a file is.
			catalogues = drawer_->catalogManager->resolve(record->product, {});
		}
		if (!catalogues.fc)
		{
			return nullptr;   // no feature catalogue for the product: kept until one is installed
		}
		return drawer_->CreateS100Layer(store_->absolute(record->path).wstring(), productNumber(record->product),
			catalogues.fc, catalogues.pc);
	}
}
