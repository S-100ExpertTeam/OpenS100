#include "stdafx.h"
#include "PortrayalRenderCache.h"
#include "CoverageDataset.h"

#include "DisplayListPainter.h"
#include "ViewFrame.h"
#include "SymbolPicture.h"
#include "GF_FeatureType.h"
#include "Layer.h"
#include "PathUtil.h"
#include "ProcessS101.h"
#include "host_functions.h"
#include "S101LuaScriptingReference.h"

#include "../Coverage/Hdf5Coverage.h"
#include "../FeatureCatalog/FeatureCatalogue.h"
#include "../FeatureCatalog/FeatureType.h"
#include "../FeatureCatalog/SimpleAttribute.h"
#include "../GeoMetryLibrary/ENCCommon.h"
#include "../GeoMetryLibrary/GeoCommonFuc.h"
#include "../GeoMetryLibrary/ChartProjection.h"
#include "../GeoMetryLibrary/Scaler.h"
#include "../PortrayalCatalogue/PortrayalCatalogue.h"
#include "../PortrayalCatalogue/S100_ColorProfile.h"
#include "../PortrayalCatalogue/S100_Item.h"
#include "../PortrayalCatalogue/S100_Palette.h"

#include <pugixml.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <format>

namespace GISLibrary
{
	namespace
	{
		std::string utf8(const std::wstring& text)
		{
			const std::u8string converted = std::filesystem::path(text).u8string();
			return std::string(converted.begin(), converted.end());
		}

		std::string paletteName()
		{
			switch (ENCCommon::m_eColorTable)
			{
			case GeoMetryLibrary::ColorTable::Dusk: return "Dusk";
			case GeoMetryLibrary::ColorTable::Night: return "Night";
			default: return "Day";
			}
		}

		// The depth settings S-102 shares with S-101, by context parameter name.
		std::vector<std::pair<std::string, std::string>> depthSettings()
		{
			const auto text = [](double value) { return std::format("{}", value); };
			return {
				{ "SafetyContour", text(ENCCommon::SAFETY_CONTOUR) },
				{ "ShallowContour", text(ENCCommon::SHALLOW_CONTOUR) },
				{ "DeepContour", text(ENCCommon::DEEP_CONTOUR) },
			};
		}

		// Straight RGBA bytes to the premultiplied BGRA the renderer takes for an image.
		std::vector<std::uint32_t> toPremultipliedBgra(std::span<const std::uint32_t> pixels)
		{
			std::vector<std::uint32_t> out(pixels.size());
			for (std::size_t i = 0; i < pixels.size(); ++i)
			{
				const std::uint32_t p = pixels[i];
				const std::uint32_t a = p >> 24;
				const std::uint32_t r = (p & 0xFF) * a / 255;
				const std::uint32_t g = ((p >> 8) & 0xFF) * a / 255;
				const std::uint32_t b = ((p >> 16) & 0xFF) * a / 255;
				out[i] = b | (g << 8) | (r << 16) | (a << 24);
			}
			return out;
		}

		// A raster laid out in longitude and latitude resampled into the box of the world that
		// holds it, for a projection where the meridians are not the chart's columns (about a pole):
		// about as many pixels as the grid has cells, each taking the cell it lies in.
		std::vector<std::uint32_t> warpToWorld(const s100::coverage::CoverageRaster& raster, std::span<const std::uint32_t> source,
			MBR& world, std::uint32_t& width, std::uint32_t& height)
		{
			const auto& extent = raster.extent();
			const double north = raster.latitude(extent.north);
			const double south = raster.latitude(extent.south);
			world = MBR(extent.west, south, extent.east, north);
			projection(world);

			const double worldWidth = world.xmax - world.xmin;
			const double worldHeight = world.ymax - world.ymin;
			const int columns = raster.width();
			const int rows = raster.height();
			width = 0;
			height = 0;
			if (!(worldWidth > 0) || !(worldHeight > 0) || !(extent.east > extent.west) || !(north > south))
			{
				return {};
			}
			const double longest = std::clamp(1.5 * (std::max)(columns, rows), 16.0, 4096.0);
			width = static_cast<std::uint32_t>((std::max)(1.0, std::round(worldWidth >= worldHeight ? longest : longest * worldWidth / worldHeight)));
			height = static_cast<std::uint32_t>((std::max)(1.0, std::round(worldHeight >= worldWidth ? longest : longest * worldHeight / worldWidth)));

			std::vector<std::uint32_t> pixels(static_cast<std::size_t>(width) * height, 0);
			for (std::uint32_t y = 0; y < height; ++y)
			{
				for (std::uint32_t x = 0; x < width; ++x)
				{
					double longitude = world.xmin + (x + 0.5) / width * worldWidth;
					double latitude = world.ymax - (y + 0.5) / height * worldHeight;
					inverseProjection(longitude, latitude);
					double east = longitude - extent.west;
					east -= 360.0 * std::floor(east / 360.0);
					if (east > extent.east - extent.west || latitude > north || latitude < south)
					{
						continue;
					}
					const int column = (std::min)(columns - 1, static_cast<int>(east / (extent.east - extent.west) * columns));
					const int row = (std::min)(rows - 1, static_cast<int>((north - latitude) / (north - south) * rows));
					pixels[static_cast<std::size_t>(y) * width + x] = source[static_cast<std::size_t>(row) * columns + column];
				}
			}
			return pixels;
		}

		// A raster with rows evenly spaced in latitude drawn on Mercator, where the rows get taller
		// with latitude: in bands of rows, each short enough that its rows, drawn evenly spaced
		// between its ends, are within a quarter of a pixel of their place. Drawn as one picture the
		// rows in the middle of a large grid would be off by a good part of a cell.
		// The positions are those of the view with north up: the caller sets the transform that
		// turns a turned view.
		void drawRowBands(s100::render::IRenderer& renderer, Scaler* scaler, const s100::coverage::CoverageRaster& raster,
			const s100::render::RetainedImage& bitmap)
		{
			const bool turned = scaler->GetRotationDegree() != 0;
			const auto& extent = raster.extent();
			const int rows = raster.height();
			if (rows < 1 || !(extent.north > extent.south))
			{
				return;
			}
			const float screenHeight = static_cast<float>(scaler->GetScreenHeight());
			// The screen position of the northern edge of a row (of the southern edge of the last).
			const auto edge = [&](int row, float* x, double longitude) {
				double worldX = longitude;
				double worldY = extent.north - (extent.north - extent.south) * row / rows;
				projection(worldX, worldY);
				float y = 0;
				scaler->WorldToDevice_F(worldX, worldY, x, &y, false);
				return y;
			};
			float left = 0, right = 0;
			const float top = edge(0, &left, extent.west);
			const float bottom = edge(rows, &right, extent.east);

			struct Band { int first; int end; float top; float bottom; };
			std::vector<Band> pending{ Band{ 0, rows, top, bottom } };
			while (!pending.empty())
			{
				const Band band = pending.back();
				pending.pop_back();
				// What is above or below the screen with north up may be on it when the view is turned.
				if (!turned && (band.bottom < 0 || band.top > screenHeight))
				{
					continue;
				}
				const int middle = band.first + (band.end - band.first) / 2;
				if (band.end - band.first > 1)
				{
					float unused = 0;
					const float at = edge(middle, &unused, extent.west);
					const float even = band.top + (band.bottom - band.top) * (middle - band.first) / (band.end - band.first);
					if (std::fabs(at - even) > 0.25f)
					{
						// Bands meet on a whole pixel, so that no seam shows between them.
						const float seam = std::round(at);
						pending.push_back(Band{ band.first, middle, band.top, seam });
						pending.push_back(Band{ middle, band.end, seam, band.bottom });
						continue;
					}
				}
				renderer.DrawImage(bitmap, { 0.0f, static_cast<float>(band.first), static_cast<float>(raster.width()), static_cast<float>(band.end) },
					{ left, band.top, right, band.bottom });
			}
		}
	}

	namespace
	{
		// The coverage datasets alive now (shown or kept in a cache): where an S-102 dataset finds
		// its water levels. Datasets are created, drawn and deleted on the drawing thread.
		std::set<CoverageDataset*>& registry()
		{
			static std::set<CoverageDataset*> datasets;
			return datasets;
		}

		CoverageDataset::DepthSettings& settings()
		{
			static CoverageDataset::DepthSettings value;
			return value;
		}

		std::uint64_t& settingsVersion()
		{
			static std::uint64_t version = 1;
			return version;
		}

		std::uint64_t& suppressionVersion()
		{
			static std::uint64_t version = 1;
			return version;
		}

		bool isProduct(const s100::coverage::CoverageSource* source, std::string_view product)
		{
			return source && source->dataset().productId == product;
		}

		CoverageDataset::DisplaySettings& displaySettings()
		{
			static CoverageDataset::DisplaySettings value;
			return value;
		}

		s100::coverage::TimePoint systemClock()
		{
			return std::chrono::time_point_cast<std::chrono::milliseconds>(std::chrono::system_clock::now());
		}

		// An element name without its namespace prefix: catalogues differ in the prefixes they use.
		std::string_view localName(const pugi::xml_node& node)
		{
			const std::string_view name = node.name();
			const auto colon = name.rfind(':');
			return colon == std::string_view::npos ? name : name.substr(colon + 1);
		}

		pugi::xml_node childNamed(const pugi::xml_node& parent, std::string_view name)
		{
			for (const pugi::xml_node& child : parent.children())
			{
				if (localName(child) == name) return child;
			}
			return {};
		}

		std::optional<double> numberOf(const char* text)
		{
			if (!text || !*text)
			{
				return std::nullopt;
			}
			char* end = nullptr;
			const double value = std::strtod(text, &end);
			return end != text ? std::optional<double>(value) : std::nullopt;
		}

		// <symbol reference rotationCRS defaultScaleFactor rotation><rotationAttribute/><rotationFactor/>
		// <scaleAttribute/><scaleFactor/></symbol> of a coverage lookup (S-100 Part 9, 9-12.x).
		s100::coverage::CoverageSymbol symbolOf(const pugi::xml_node& node)
		{
			s100::coverage::CoverageSymbol symbol;
			symbol.reference = node.attribute("reference").as_string();
			symbol.rotationCRS = node.attribute("rotationCRS").as_string();
			symbol.rotation = node.attribute("rotation").as_double(node.attribute("defaultRotation").as_double(0));
			symbol.defaultScaleFactor = node.attribute("defaultScaleFactor").as_double(1);
			if (const auto attribute = childNamed(node, "rotationAttribute"))
			{
				symbol.rotationAttribute = attribute.text().as_string();
				symbol.rotationFactor = numberOf(childNamed(node, "rotationFactor").text().as_string()).value_or(1);
			}
			if (const auto attribute = childNamed(node, "scaleAttribute"))
			{
				symbol.scaleAttribute = attribute.text().as_string();
				symbol.scaleFactor = numberOf(childNamed(node, "scaleFactor").text().as_string()).value_or(1);
			}
			return symbol;
		}

		// <color><startColor transparency>token</startColor><endColor/></color> of a coverage lookup,
		// or the colour itself: <color token transparency/>, <color transparency>token</color>.
		s100::coverage::CoverageColor colorOf(const pugi::xml_node& node)
		{
			const auto one = [](const pugi::xml_node& color) {
				return std::pair<std::string, double>{ color.attribute("token").as_string(color.text().as_string()),
					color.attribute("transparency").as_double(0) };
			};
			const auto start = childNamed(node, "startColor");
			const auto [token, transparency] = one(start ? start : node);
			s100::coverage::CoverageColor color{ .startToken = token, .startTransparency = transparency };
			if (const auto end = childNamed(node, "endColor"))
			{
				const auto [endToken, endTransparency] = one(end);
				color.endToken = endToken;
				color.endTransparency = endTransparency;
			}
			return color;
		}

		// <digits decimals bodySize buffer champion><fontCharacteristics><slant/></fontCharacteristics>
		// <color/></digits> of a coverage lookup (S100SymbolDefinition.xsd, NumericAnnotation).
		s100::coverage::CoverageDigits digitsOf(const pugi::xml_node& node)
		{
			s100::coverage::CoverageDigits digits;
			digits.decimals = node.attribute("decimals").as_int(1);
			digits.champion = std::string_view(node.attribute("champion").as_string("Smallest")) == "Largest"
				? s100::coverage::ChampionChoice::Largest : s100::coverage::ChampionChoice::Smallest;
			digits.buffer = node.attribute("buffer").as_double(0);
			digits.bodySize = node.attribute("bodySize").as_double(10);
			digits.decimalPoint = node.attribute("decimalPoint").as_bool(false);
			digits.italic = std::string_view(childNamed(childNamed(node, "fontCharacteristics"), "slant").text().as_string()) == "Italics";
			if (const auto color = childNamed(node, "color"))
			{
				digits.color = colorOf(color);
			}
			return digits;
		}

		// The coverage instructions of a display list (the output of a catalogue's XSLT rules), with
		// the feature each refers to.
		std::vector<std::pair<std::string, s100::coverage::CoverageInstruction>> coverageInstructionsOf(const std::string& displayList)
		{
			std::vector<std::pair<std::string, s100::coverage::CoverageInstruction>> result;
			pugi::xml_document document;
			if (!document.load_buffer(displayList.data(), displayList.size()))
			{
				return result;
			}
			for (const pugi::xml_node& node : document.document_element().children())
			{
				if (localName(node) != "coverageInstruction")
				{
					continue;
				}
				s100::coverage::CoverageInstruction base;
				for (const pugi::xml_node& child : node.children())
				{
					if (localName(child) == "viewingGroup") base.viewingGroups.push_back(child.text().as_int());
				}
				base.drawingPriority = childNamed(node, "drawingPriority").text().as_int();
				if (const auto plane = childNamed(node, "displayPlane")) base.displayPlane = plane.text().as_string();
				const std::string featureId = childNamed(node, "featureReference").text().as_string();
				for (const pugi::xml_node& fill : node.children())
				{
					if (localName(fill) != "coverageFill")
					{
						continue;
					}
					s100::coverage::CoverageInstruction instruction = base;
					instruction.attributeCode = childNamed(fill, "attributeCode").text().as_string();
					if (const auto uom = childNamed(fill, "uom")) instruction.uom = uom.text().as_string();
					for (const pugi::xml_node& lookup : fill.children())
					{
						if (localName(lookup) != "lookup")
						{
							continue;
						}
						const auto range = childNamed(lookup, "range");
						const auto closure = s100::coverage::intervalClosureFromString(range.attribute("closure").as_string());
						if (!closure)
						{
							continue;
						}
						s100::coverage::LookupEntry entry{ .label = childNamed(lookup, "label").text().as_string(),
							.lower = numberOf(range.attribute("lower").as_string()), .upper = numberOf(range.attribute("upper").as_string()),
							.closure = *closure };
						if (const auto color = childNamed(lookup, "color"))
						{
							entry.color = colorOf(color);
						}
						if (const auto digits = childNamed(lookup, "digits"))
						{
							entry.digits = digitsOf(digits);
						}
						if (const auto symbol = childNamed(lookup, "symbol"))
						{
							entry.symbol = symbolOf(symbol);
						}
						instruction.lookup.push_back(std::move(entry));
					}
					if (!instruction.attributeCode.empty())
					{
						result.emplace_back(featureId, std::move(instruction));
					}
				}
			}
			return result;
		}

		std::string xmlEscaped(std::string_view text)
		{
			std::string out;
			for (const char c : text)
			{
				switch (c)
				{
				case '&': out += "&amp;"; break;
				case '<': out += "&lt;"; break;
				case '"': out += "&quot;"; break;
				default: out.push_back(c);
				}
			}
			return out;
		}

		bool hasSymbols(const s100::coverage::CoverageInstruction& instruction)
		{
			return std::ranges::any_of(instruction.lookup, [](const auto& entry) { return entry.symbol.has_value(); });
		}

		bool hasDigits(const s100::coverage::CoverageInstruction& instruction)
		{
			return std::ranges::any_of(instruction.lookup, [](const auto& entry) { return entry.digits.has_value(); });
		}

		bool hasColors(const s100::coverage::CoverageInstruction& instruction)
		{
			return std::ranges::any_of(instruction.lookup, [](const auto& entry) { return entry.color.has_value(); });
		}
	}

	const CoverageDataset::DisplaySettings& CoverageDataset::GetDisplaySettings() noexcept
	{
		return displaySettings();
	}

	void CoverageDataset::SetDisplaySettings(const DisplaySettings& value)
	{
		displaySettings() = value;
	}

	bool CoverageDataset::IsDrawn() const
	{
		return raw_ && !fillsByFeature_.empty() && (displaySettings().waterLevels || !isProduct(raw_.get(), "S-104"));
	}

	std::optional<std::pair<s100::coverage::TimePoint, s100::coverage::TimePoint>> CoverageDataset::DisplayTimeSpan()
	{
		const auto times = DisplayRecordTimes();
		return times.empty() ? std::nullopt : std::optional(std::pair{ times.front(), times.back() });
	}

	std::vector<s100::coverage::TimePoint> CoverageDataset::DisplayRecordTimes()
	{
		std::set<s100::coverage::TimePoint> times;
		for (CoverageDataset* dataset : registry())
		{
			if (!dataset->IsDrawn())
			{
				continue;
			}
			for (const auto& feature : dataset->raw_->dataset().features)
			{
				for (const auto& group : feature.timeGroups)
				{
					if (group.time) times.insert(*group.time);
				}
			}
		}
		return { times.begin(), times.end() };
	}

	std::optional<s100::coverage::TimePoint> CoverageDataset::FirstRecordInsteadOfNow() const
	{
		if (displaySettings().time || !raw_)
		{
			return std::nullopt;
		}
		const auto now = systemClock();
		std::optional<s100::coverage::TimePoint> first;
		for (const auto& feature : raw_->dataset().features)
		{
			if (feature.timeGroups.empty() || !feature.timeGroups.front().time)
			{
				continue;
			}
			if (s100::coverage::displayTimeIndex(feature.timeGroups, now))
			{
				return std::nullopt;
			}
			first = first ? (std::min)(*first, *feature.timeGroups.front().time) : *feature.timeGroups.front().time;
		}
		return first;
	}

	s100::coverage::TimePoint CoverageDataset::DisplayTime() const
	{
		if (const auto& set = displaySettings().time)
		{
			return *set;
		}
		return FirstRecordInsteadOfNow().value_or(systemClock());
	}

	CoverageDataset::DisplayTimeStatus CoverageDataset::CurrentDisplayTimeStatus()
	{
		DisplayTimeStatus status;
		for (CoverageDataset* dataset : registry())
		{
			if (!dataset->IsDrawn())
			{
				continue;
			}
			const auto time = dataset->DisplayTime();
			bool varies = false;
			bool hasRecord = false;
			for (const auto& feature : dataset->raw_->dataset().features)
			{
				if (feature.timeGroups.empty() || !feature.timeGroups.front().time)
				{
					continue;
				}
				varies = true;
				hasRecord = hasRecord || s100::coverage::displayTimeIndex(feature.timeGroups, time).has_value();
			}
			if (!varies)
			{
				continue;
			}
			++status.datasets;
			status.withoutRecord += hasRecord ? 0 : 1;
			if (const auto first = dataset->FirstRecordInsteadOfNow())
			{
				++status.atFirstRecord;
				status.firstRecordShown = status.firstRecordShown ? (std::min)(*status.firstRecordShown, *first) : *first;
			}
		}
		return status;
	}

	const CoverageDataset::DepthSettings& CoverageDataset::GetDepthSettings() noexcept
	{
		return settings();
	}

	bool CoverageDataset::SunIlluminationActive() noexcept
	{
		return settings().sunIllumination && ENCCommon::DISPLAY_MODE == GeoMetryLibrary::DisplayModeTable::all;
	}

	void CoverageDataset::SetDepthSettings(const DepthSettings& value)
	{
		if (settings() == value)
		{
			return;
		}
		if (settings().enhancedSafetyContour != value.enhancedSafetyContour)
		{
			++suppressionVersion();
		}
		settings() = value;
		++settingsVersion();
	}

	std::uint64_t CoverageDataset::SuppressionVersion() noexcept
	{
		return suppressionVersion();
	}

	std::vector<std::vector<s100::coverage::GeoPosition>> CoverageDataset::SuppressionRings()
	{
		std::vector<std::vector<s100::coverage::GeoPosition>> rings;
		if (!settings().enhancedSafetyContour)
		{
			return rings;
		}
		for (CoverageDataset* dataset : registry())
		{
			if (!dataset->adjusted_)
			{
				continue;
			}
			if (!dataset->validRings_)
			{
				// Of the file's depths: adjustment never makes a cell valid or empty.
				std::vector<s100::coverage::GridRing> outline;
				for (const auto& feature : dataset->raw_->dataset().features)
				{
					const auto depth = feature.componentIndex("depth");
					if (!depth) continue;
					const auto values = dataset->raw_->readValues(feature.id, { .timeIndex = 0, .component = *depth });
					if (!values) continue;
					auto featureRings = s100::coverage::validGridRings(feature.grid, *values, feature.components[*depth].fillValue);
					std::ranges::move(featureRings, std::back_inserter(outline));
				}
				dataset->validRings_ = std::move(outline);
			}
			for (const auto& ring : *dataset->validRings_)
			{
				rings.push_back(ring.exterior);
			}
		}
		return rings;
	}

	CoverageDataset::WlaStatus CoverageDataset::CurrentWlaStatus()
	{
		WlaStatus status;
		for (CoverageDataset* dataset : registry())
		{
			if (!dataset->adjusted_)
			{
				continue;
			}
			status.applied += dataset->report_.applied;
			status.issues.insert(dataset->report_.issues.begin(), dataset->report_.issues.end());
			if (!status.s102Datum) status.s102Datum = s100::coverage::verticalDatumOf(dataset->raw_->dataset());
		}
		for (CoverageDataset* dataset : registry())
		{
			if (isProduct(dataset->raw_.get(), "S-104") && !status.s104Datum)
			{
				status.s104Datum = s100::coverage::verticalDatumOf(dataset->raw_->dataset());
			}
		}
		return status;
	}

	std::optional<std::pair<s100::coverage::TimePoint, s100::coverage::TimePoint>> CoverageDataset::WaterLevelTimeSpan()
	{
		std::optional<std::pair<s100::coverage::TimePoint, s100::coverage::TimePoint>> span;
		for (CoverageDataset* dataset : registry())
		{
			if (!isProduct(dataset->raw_.get(), "S-104"))
			{
				continue;
			}
			for (const auto& feature : dataset->raw_->dataset().features)
			{
				for (const auto& group : feature.timeGroups)
				{
					if (!group.time) continue;
					if (!span) span = std::pair{ *group.time, *group.time };
					span->first = (std::min)(span->first, *group.time);
					span->second = (std::max)(span->second, *group.time);
				}
			}
		}
		return span;
	}

	CoverageDataset::CoverageDataset()
	{
		type = S100SpatialObjectType::Coverage;
		m_FileType = S100_FileType::FILE_S_100_GRID_H5;
		m_ObejctType = SpatialObjectType::S100H5;
		registry().insert(this);
		++suppressionVersion();
	}

	CoverageDataset::~CoverageDataset()
	{
		registry().erase(this);
		++suppressionVersion();
		ReleaseImages();
	}

	const s100::coverage::CoverageSource* CoverageDataset::Source() const noexcept
	{
		return adjusted_ ? static_cast<const s100::coverage::CoverageSource*>(adjusted_.get()) : raw_.get();
	}

	void CoverageDataset::PrepareAdjustment()
	{
		if (!adjusted_)
		{
			return;
		}
		std::vector<const s100::coverage::CoverageSource*> sources;
		for (CoverageDataset* dataset : registry())
		{
			if (dataset != this && isProduct(dataset->raw_.get(), "S-104"))
			{
				sources.push_back(dataset->raw_.get());
			}
		}
		std::ranges::sort(sources);
		if (adjustedFor_ == settingsVersion() && sources == adjustedSources_)
		{
			return;
		}
		report_ = adjusted_->update(settings().adjustment, sources);
		adjustedFor_ = settingsVersion();
		adjustedSources_ = std::move(sources);
	}

	bool CoverageDataset::Open(const std::wstring& path)
	{
		SetFilePath(path);
		SetFileName(s100::path::Stem(path));
		try
		{
			raw_ = s100::coverage::Hdf5Coverage::open(path);
		}
		catch (const std::exception&)
		{
			return false;
		}
		adjusted_ = isProduct(raw_.get(), "S-102") ? std::make_shared<s100::coverage::WaterLevelAdjustedCoverage>(raw_) : nullptr;
		adjustedFor_ = 0;
		adjustedSources_.clear();
		validRings_.reset();
		++suppressionVersion();

		features_.clear();
		for (const auto& feature : raw_->dataset().features)
		{
			auto featureType = std::make_unique<GF::FeatureType>();
			featureType->id = feature.id;
			featureType->code = feature.code;
			features_.push_back(std::move(featureType));
		}

		const auto& bounds = raw_->dataset().bounds;
		MBR mbr(bounds.minLon, bounds.minLat, bounds.maxLon, bounds.maxLat);
		projection(mbr);
		if (auto* layer = GetLayer())
		{
			layer->SetMBR(mbr);
		}
		return true;
	}

	GF::FeatureType* CoverageDataset::GetFeatureTypeByIndex(int index)
	{
		return index >= 0 && index < static_cast<int>(features_.size()) ? features_[static_cast<std::size_t>(index)].get() : nullptr;
	}

	GF::FeatureType* CoverageDataset::GetFeatureType(std::string id)
	{
		for (const auto& feature : features_)
		{
			if (feature->id == id) return feature.get();
		}
		return nullptr;
	}

	bool CoverageDataset::Portray(FeatureCatalogue* fc, PortrayalCatalogue* pc)
	{
		ReleaseImages();
		fillsByFeature_.clear();
		fills_.clear();
		symbolScales_.clear();
		pc_ = pc;
		const bool xslt = pc && pc->GetRuleFileFormat() == Portrayal::FileFormat::XSLT;
		if (!raw_ || !fc || !pc || (pc->GetRuleFileFormat() != Portrayal::FileFormat::LUA && !xslt) || !pc->GetMainRuleFile())
		{
			return false;
		}
		// The catalogue's names of the features and their values, for the pick report.
		featureNames_.clear();
		attributeNames_.clear();
		for (const auto& feature : raw_->dataset().features)
		{
			if (auto* featureType = fc->GetFeatureType(feature.code))
			{
				featureNames_[feature.code] = featureType->GetName();
			}
			for (const auto& component : feature.components)
			{
				if (auto* attribute = fc->GetSimpleAttribute(component.name))
				{
					attributeNames_[component.name] = attribute->GetName();
				}
			}
		}

		// The colour profile: palettes of token -> sRGB.
		palettes_.clear();
		if (auto* profiles = pc->GetColorProfiles(); profiles && profiles->GetColorProfilesVector() && !profiles->GetColorProfilesVector()->empty())
		{
			S100_ColorProfile profile;
			const std::wstring file = pc->GetRootPathW() + L"ColorProfiles\\" + profiles->GetColorProfilesVector()->front()->GetFileNameW();
			if (profile.ReadFile(file))
			{
				for (const auto& [name, palette] : profile.Getpalettes())
				{
					auto& colors = palettes_[name];
					for (const auto& [token, item] : palette->GetItem())
					{
						if (item && item->GetSRGB())
						{
							colors[token] = s100::coverage::Rgb{ static_cast<std::uint8_t>(item->GetSRGB()->GetRed()),
								static_cast<std::uint8_t>(item->GetSRGB()->GetGreen()), static_cast<std::uint8_t>(item->GetSRGB()->GetBlue()) };
						}
					}
				}
			}
		}

		const std::wstring mainRule = pc->GetRootPathW() + L"Rules/" + pc->GetMainRuleFile()->GetFileNameW();
		if (xslt)
		{
			PortrayXslt(fc, pc, utf8(mainRule));
			return !fills_.empty();
		}
		try
		{
			resultDrawingInstructions.clear();
			ProcessS101::InitPortrayal(utf8(mainRule).c_str(), this, fc, pc);
			if (auto* context = pc->GetContext())
			{
				for (const auto& [name, value] : depthSettings())
				{
					if (context->GetContextParameter(name))
					{
						ProcessS101::PortrayalSetContextParameter(name.c_str(), value.c_str());
					}
				}
			}
			for (const auto& result : *KRS_LUA_SCRIPT_REFERENCE::GetResultDrawingInstructions())
			{
				for (auto& instruction : s100::coverage::parseCoverageInstructions(result.drawingInstructions))
				{
					fills_.push_back(instruction);
					fillsByFeature_.push_back({ result.featureID, std::move(instruction) });
				}
			}
			resultDrawingInstructions.clear();
		}
		catch (const std::exception&)
		{
			resultDrawingInstructions.clear();
			fills_.clear();
			fillsByFeature_.clear();
			return false;
		}
		return !fills_.empty();
	}

	void CoverageDataset::PortrayXslt(FeatureCatalogue* /*fc*/, PortrayalCatalogue* pc, const std::string& mainRule)
	{
		// The rules see each coverage instance as one feature of primitive Coverage (S-100 Part 9,
		// 9-7.2): <Dataset><Features><SurfaceCurrent id="..." primitive="Coverage"/></Features></Dataset>.
		std::string input = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<Dataset><Features>";
		for (const auto& feature : raw_->dataset().features)
		{
			if (feature.code.empty() || !(std::isalpha(static_cast<unsigned char>(feature.code.front())) || feature.code.front() == '_'))
			{
				continue;
			}
			input += std::format("<{} id=\"{}\" primitive=\"Coverage\"/>", feature.code, xmlEscaped(feature.id));
		}
		input += "</Features></Dataset>";
		for (auto& [featureId, instruction] : coverageInstructionsOf(ProcessS101::ProcessS100_XSLT(input, mainRule, pc)))
		{
			if (!raw_->dataset().feature(featureId))
			{
				continue;
			}
			fills_.push_back(instruction);
			fillsByFeature_.push_back({ featureId, std::move(instruction) });
		}
	}

	s100::coverage::Rgb CoverageDataset::ResolveColor(std::string_view token) const
	{
		const auto palette = palettes_.find(paletteName());
		const auto& colors = palette != palettes_.end() ? palette->second : (palettes_.empty() ? decltype(palette->second){} : palettes_.begin()->second);
		const auto found = colors.find(std::string(token));
		return found != colors.end() ? found->second : s100::coverage::Rgb{};
	}

	void CoverageDataset::ReleaseImages()
	{
		images_.clear();
		lines_.clear();
	}

	void CoverageDataset::DrawLines(s100::render::IRenderer& renderer, Scaler* scaler, const s100::coverage::CoverageFeature& feature,
		const s100::coverage::Values& depth, double fillValue)
	{
		const DepthSettings& depthSettings = settings();
		const bool wlaActive = depthSettings.adjustment.wla.kind != s100::coverage::WlaMethod::Kind::Off;
		if ((!depthSettings.enhancedSafetyContour && !wlaActive) || !depth)
		{
			return;
		}
		const std::string key = std::format("{}|{}|{}|{}", ENCCommon::SAFETY_CONTOUR, Source()->revision(),
			depthSettings.enhancedSafetyContour, wlaActive);
		Lines& lines = lines_[feature.id];
		if (lines.key != key)
		{
			const auto* adjustment = adjusted_ ? adjusted_->adjustment(feature.id) : nullptr;
			lines.lines = s100::coverage::depthLines({ .grid = &feature.grid, .depth = *depth, .fillValue = fillValue,
				.applied = adjustment ? std::span<const std::uint8_t>(adjustment->applied) : std::span<const std::uint8_t>(),
				.appliedCount = adjustment ? adjustment->appliedCount : 0,
				.esc = depthSettings.enhancedSafetyContour, .safetyContour = ENCCommon::SAFETY_CONTOUR, .wlaActive = wlaActive });
			lines.key = key;
		}

		// Millimetres at 96 device pixels per inch; the dashes of a stroke are in stroke widths.
		constexpr float pixelsPerMillimetre = 96.0f / 25.4f;
		const auto screen = scaler->GetScreenRect();
		const auto draw = [&](const s100::coverage::GridEdges& edges, const s100::coverage::S98LineStyle& style, const s100::coverage::Rgb& color,
			bool dashed) {
			s100::render::Path path;
			for (std::size_t i = 0; i + 3 < edges.size(); i += 4)
			{
				double x1 = edges[i], y1 = edges[i + 1], x2 = edges[i + 2], y2 = edges[i + 3];
				projection(x1, y1);
				projection(x2, y2);
				// To the fraction of a pixel, as the image under the lines is placed.
				float sx1 = 0, sy1 = 0, sx2 = 0, sy2 = 0;
				scaler->WorldToDevice_F(x1, y1, &sx1, &sy1);
				scaler->WorldToDevice_F(x2, y2, &sx2, &sy2);
				if ((sx1 < screen.left && sx2 < screen.left) || (sx1 > screen.right && sx2 > screen.right)
					|| (sy1 < screen.top && sy2 < screen.top) || (sy1 > screen.bottom && sy2 > screen.bottom))
				{
					continue;
				}
				s100::render::PathFigure edge;
				edge.start = { sx1, sy1 };
				edge.lines.push_back({ sx2, sy2 });
				path.figures.push_back(std::move(edge));
			}
			if (path.figures.empty())
			{
				return;
			}
			s100::render::Stroke stroke;
			stroke.width = static_cast<float>(style.width) * pixelsPerMillimetre;
			stroke.flatCaps = true;
			if (dashed)
			{
				for (const double length : style.dash) stroke.dashes.push_back(static_cast<float>(length / style.width));
			}
			renderer.SetTransform({});
			renderer.StrokePath(path, { color.r / 255.0f, color.g / 255.0f, color.b / 255.0f, 1.0f }, stroke);
		};
		const std::string palette = paletteName();
		if (lines.lines.s102Boundary)
		{
			draw(*lines.lines.s102Boundary, s100::coverage::s102BoundaryStyle(), s100::coverage::depwlColor(palette), true);
		}
		if (lines.lines.wlaBoundary)
		{
			draw(*lines.lines.wlaBoundary, s100::coverage::wlaBoundaryStyle(), s100::coverage::depwlColor(palette), true);
		}
		if (lines.lines.safetyContour)
		{
			draw(*lines.lines.safetyContour, s100::coverage::safetyContourStyle(), ResolveColor(s100::coverage::safetyContourStyle().token), false);
		}
	}

	void CoverageDataset::DrawCoverage(ViewFrame& frame, Scaler* scaler)
	{
		if (!scaler || !IsDrawn())
		{
			return;
		}
		if (frame.Begin(*scaler))
		{
			if (auto* renderer = frame.Renderer(pc_))
			{
				DrawCoverage(*renderer, *scaler);
			}
			frame.End();
		}
	}

	void CoverageDataset::DrawCoverage(s100::render::IRenderer& renderer, Scaler& view)
	{
		if (!IsDrawn())
		{
			return;
		}
		Scaler* scaler = &view;
		PrepareAdjustment();
		const s100::coverage::CoverageSource* source = Source();
		renderer.SetTransform({});

		const auto& dataset = source->dataset();
		const auto now = DisplayTime();
		symbolStatus_ = {};
		for (const Fill& fill : fillsByFeature_)
		{
			const auto* feature = dataset.feature(fill.featureId);
			if (!feature)
			{
				continue;
			}
			const auto component = feature->componentIndex(fill.instruction.attributeCode);
			const auto timeIndex = s100::coverage::displayTimeIndex(feature->timeGroups, now);
			if (!component || !timeIndex)
			{
				continue;
			}
			if (hasSymbols(fill.instruction))
			{
				DrawSymbols(renderer, scaler, *feature, fill.instruction, *component, *timeIndex);
				continue;
			}
			if (hasDigits(fill.instruction) && !hasColors(fill.instruction))
			{
				continue;   // digits alone, written below over the fills
			}
			// The sun lights depths: the grids of S-102.
			const bool sunlit = SunIlluminationActive() && isProduct(source, "S-102");
			const auto& sun = settings().sun;
			// A colour ramp of the mariner's replaces the lookup table of the depths (S-102).
			const auto& ramp = settings().colorRamp;
			const bool ramped = ramp && !ramp->stops.empty() && isProduct(source, "S-102");
			const std::string key = std::format("{}|{}|{}|{}|{}|{}|{}|{}", paletteName(), *timeIndex, source->revision(),
				static_cast<int>(GetMapProjection()), sunlit, sun.azimuth, sun.elevation, ramped ? settingsVersion() : 0);
			Image& image = images_[fill.featureId];
			if (image.key != key || !image.raster)
			{
				image.bitmap.reset();
				const auto values = source->readValues(feature->id, { .timeIndex = *timeIndex, .component = *component });
				if (!values)
				{
					continue;
				}
				const double rampFill = feature->components[*component].fillValue;
				const std::optional<s100::coverage::ValueRange> rampRange = !ramped ? std::nullopt
					: ramp->range ? ramp->range : s100::coverage::valueRange(*values, rampFill);
				const auto colorOf = rampRange
					? s100::coverage::rampCellColor(*ramp, rampRange->min, rampRange->max)
					: s100::coverage::lookupCellColor(fill.instruction.lookup, [this](std::string_view token) { return ResolveColor(token); });
				// Rows evenly spaced in latitude, one for each row of a geographic grid, so that no
				// cell moves off its place: on Mercator the image is drawn in bands of rows
				// (drawRowBands), and about a pole it is resampled when its bitmap is made.
				const double fillValue = feature->components[*component].fillValue;
				const std::vector<float> shade = sunlit ? s100::coverage::sunShade(feature->grid, *values, fillValue, sun) : std::vector<float>();
				image.raster = std::make_unique<s100::coverage::CoverageRaster>(feature->grid, *values,
					fillValue, colorOf, s100::coverage::RasterProjection::Geographic, shade);
				image.key = key;
			}
			const auto& raster = *image.raster;
			if (raster.width() <= 0 || raster.height() <= 0)
			{
				continue;
			}
			// A bitmap belongs to the backend that made it.
			if (image.backend != renderer.Backend())
			{
				image.bitmap.reset();
			}
			if (!image.bitmap)
			{
				auto bgra = toPremultipliedBgra(raster.pixels());
				std::uint32_t width = static_cast<std::uint32_t>(raster.width());
				std::uint32_t height = static_cast<std::uint32_t>(raster.height());
				if (!CurrentProjection().HasStraightGraticule())
				{
					MBR world;
					bgra = warpToWorld(raster, bgra, world, width, height);
					image.worldWest = world.xmin;
					image.worldSouth = world.ymin;
					image.worldEast = world.xmax;
					image.worldNorth = world.ymax;
					if (bgra.empty())
					{
						continue;
					}
				}
				image.bitmap = renderer.RetainImage(reinterpret_cast<const std::uint8_t*>(bgra.data()), static_cast<int>(width), static_cast<int>(height));
				image.backend = renderer.Backend();
				image.bitmapWidth = static_cast<float>(width);
				image.bitmapHeight = static_cast<float>(height);
				if (!image.bitmap)
				{
					continue;
				}
			}

			// The image is placed as in the view with north up and turned with the view, about the
			// centre of the screen as Scaler::WorldToDevice turns a point.
			if (scaler->GetRotationDegree() != 0)
			{
				const auto screen = scaler->GetScreenRect();
				renderer.SetTransform({ s100::render::TransformStep::RotateAbout(static_cast<float>(scaler->GetRotationDegree()),
					static_cast<float>((screen.left + screen.right) / 2), static_cast<float>((screen.top + screen.bottom) / 2)) });
			}
			if (!CurrentProjection().HasStraightGraticule())
			{
				// The image's corners on the screen, to the fraction of a pixel: it was resampled
				// into this box of the world.
				float left = 0, top = 0, right = 0, bottom = 0;
				scaler->WorldToDevice_F(image.worldWest, image.worldNorth, &left, &top, false);
				scaler->WorldToDevice_F(image.worldEast, image.worldSouth, &right, &bottom, false);
				renderer.DrawImage(*image.bitmap, { 0.0f, 0.0f, image.bitmapWidth, image.bitmapHeight }, { left, top, right, bottom });
			}
			else
			{
				drawRowBands(renderer, scaler, raster, *image.bitmap);
			}
			renderer.SetTransform({});

			if (fill.instruction.attributeCode == "depth")
			{
				DrawLines(renderer, scaler, *feature, source->readValues(feature->id, { .timeIndex = *timeIndex, .component = *component }),
					feature->components[*component].fillValue);
			}
		}
		// The digits, over the fills and the symbols of the dataset.
		for (const Fill& fill : fillsByFeature_)
		{
			if (!hasDigits(fill.instruction))
			{
				continue;
			}
			const auto* feature = dataset.feature(fill.featureId);
			if (!feature)
			{
				continue;
			}
			const auto component = feature->componentIndex(fill.instruction.attributeCode);
			const auto timeIndex = s100::coverage::displayTimeIndex(feature->timeGroups, now);
			if (component && timeIndex)
			{
				DrawDigits(renderer, scaler, *feature, fill.instruction, *component, *timeIndex);
			}
		}
		renderer.SetTransform({});
	}

	void CoverageDataset::DrawSymbols(s100::render::IRenderer& renderer, Scaler* scaler, const s100::coverage::CoverageFeature& feature,
		const s100::coverage::CoverageInstruction& instruction, std::size_t component, std::size_t timeIndex)
	{
		namespace cov = s100::coverage;
		if (!pc_)
		{
			return;
		}
		if (!symbols_ || symbolsOf_ != pc_)
		{
			symbols_ = std::make_unique<s100::render::SymbolLibrary>(*pc_);
			symbolsOf_ = pc_;
		}
		const s100::render::ColorLookup color = [catalogue = pc_](const std::wstring& token) {
			return GISLibrary::PortrayalRender::Color(catalogue, token);
		};
		const cov::CoverageSource* source = Source();
		const auto values = source->readValues(feature.id, { .timeIndex = timeIndex, .component = component });
		if (!values || values->size() < feature.grid.nodeCount())
		{
			return;
		}
		const double fillValue = feature.components[component].fillValue;

		// The symbols of the entries, with the values they are turned and scaled by.
		struct Drawn
		{
			const cov::CoverageSymbol* symbol = nullptr;
			const s100::render::SymbolPicture* picture = nullptr;
			cov::Values rotation;
			double rotationFill = 0;
			cov::Values scale;
			double scaleFill = 0;
		};
		const auto valuesOf = [&](const std::optional<std::string>& attribute, cov::Values& out, double& fill) {
			if (!attribute)
			{
				return true;
			}
			const auto index = feature.componentIndex(*attribute);
			if (!index)
			{
				return false;
			}
			out = *index == component ? values : source->readValues(feature.id, { .timeIndex = timeIndex, .component = *index });
			fill = feature.components[*index].fillValue;
			return out && out->size() >= feature.grid.nodeCount();
		};
		std::vector<Drawn> drawn(instruction.lookup.size());
		float symbolLength = 0;   // in the symbols' own unit, millimetres
		for (std::size_t i = 0; i < instruction.lookup.size(); ++i)
		{
			const auto& entry = instruction.lookup[i];
			if (!entry.symbol)
			{
				continue;
			}
			const s100::render::SymbolPicture* picture = symbols_->Find(entry.symbol->reference);
			if (!picture)
			{
				continue;
			}
			Drawn item{ .symbol = &*entry.symbol, .picture = picture };
			if (!valuesOf(entry.symbol->rotationAttribute, item.rotation, item.rotationFill)
				|| !valuesOf(entry.symbol->scaleAttribute, item.scale, item.scaleFill))
			{
				continue;
			}
			symbolLength = (std::max)(symbolLength, (std::max)(picture->width, picture->height));
			drawn[i] = std::move(item);
		}
		if (!(symbolLength > 0))
		{
			symbolLength = static_cast<float>(cov::ArrowScale{}.symbolLength);
		}

		// The largest scale over the field at this time: the longest symbol (L_smax of S-111 9.3.2).
		const std::string key = std::format("{}|{}", timeIndex, source->revision());
		auto& maxScale = symbolScales_[feature.id + "|" + instruction.attributeCode];
		if (maxScale.first != key)
		{
			double largest = 0;
			const std::size_t nodes = feature.grid.nodeCount();
			for (std::size_t n = 0; n < nodes; ++n)
			{
				const float value = (*values)[n];
				if (cov::isNoData(value, fillValue))
				{
					continue;
				}
				const auto match = cov::lookupCoverageEntry(instruction.lookup, value);
				if (!match || !drawn[match->index].symbol)
				{
					continue;
				}
				const Drawn& item = drawn[match->index];
				const std::optional<double> scaleValue = item.scale && !cov::isNoData((*item.scale)[n], item.scaleFill)
					? std::optional<double>((*item.scale)[n]) : std::nullopt;
				largest = (std::max)(largest, cov::symbolScale(*item.symbol, scaleValue));
			}
			maxScale = { key, largest };
		}
		if (!(maxScale.second > 0))
		{
			return;   // no value at this time has a symbol
		}

		// Millimetres at 96 device pixels per inch, as the lines over S-102 are drawn.
		constexpr float pixelsPerMillimetre = 96.0f / 25.4f;
		const cov::ToScreen toScreen = [scaler](const cov::GeoPosition& position) {
			double x = position.lon;
			double y = position.lat;
			projection(x, y);
			float sx = 0;
			float sy = 0;
			scaler->WorldToDevice_F(x, y, &sx, &sy);
			return cov::ScreenPoint{ sx, sy };
		};
		MBR map = scaler->GetMap();
		inverseProjection(map);
		const cov::GeoBounds view{ .minLon = map.GetXMin(), .minLat = map.GetYMin(), .maxLon = map.GetXMax(), .maxLat = map.GetYMax() };
		const double longest = static_cast<double>(symbolLength) * maxScale.second * pixelsPerMillimetre;
		const cov::ThinnedNodes nodes = displaySettings().thinSymbols
			? cov::thinArrows(feature.grid, toScreen, longest, view)
			: cov::thinnedNodes(feature.grid, 1, view);
		symbolStatus_.thinningFactor = nodes.factor;

		const auto screen = scaler->GetScreenRect();
		const float margin = static_cast<float>(longest);
		for (int j = 0; j < nodes.rows; ++j)
		{
			for (int i = 0; i < nodes.cols; ++i)
			{
				const int col = nodes.col(i);
				const int row = nodes.row(j);
				const std::size_t n = static_cast<std::size_t>(row) * static_cast<std::size_t>(feature.grid.cols) + static_cast<std::size_t>(col);
				const float value = (*values)[n];
				if (cov::isNoData(value, fillValue))
				{
					continue;
				}
				const auto match = cov::lookupCoverageEntry(instruction.lookup, value);
				if (!match || !drawn[match->index].symbol)
				{
					continue;
				}
				const Drawn& item = drawn[match->index];
				// A point without a direction has no arrow.
				if (item.rotation && cov::isNoData((*item.rotation)[n], item.rotationFill))
				{
					continue;
				}
				const std::optional<double> rotationValue = item.rotation ? std::optional<double>((*item.rotation)[n]) : std::nullopt;
				const std::optional<double> scaleValue = item.scale && !cov::isNoData((*item.scale)[n], item.scaleFill)
					? std::optional<double>((*item.scale)[n]) : std::nullopt;
				const cov::ScreenPoint at = toScreen(cov::gridPosition(feature.grid, col, row));
				if (at.x < screen.left - margin || at.x > screen.right + margin || at.y < screen.top - margin || at.y > screen.bottom + margin)
				{
					continue;
				}
				const float scale = static_cast<float>(cov::symbolScale(*item.symbol, scaleValue)) * pixelsPerMillimetre;
				float rotation = static_cast<float>(cov::symbolRotation(*item.symbol, rotationValue));
				if (item.symbol->rotationCRS != "PortrayalCRS")
				{
					// From north, which is not up in every projection or in a turned view; where
					// the projection is not conformal the chart shows the bearing at another angle.
					const cov::GeoPosition position = cov::gridPosition(feature.grid, col, row);
					double x = position.lon;
					double y = position.lat;
					projection(x, y);
					if (CurrentProjection().IsConformal())
					{
						rotation += static_cast<float>(scaler->NorthOnScreen(x, y));
					}
					else
					{
						rotation = static_cast<float>(scaler->BearingOnScreen(x, y, rotation));
					}
				}
				// The symbol's millimetres to pixels, turned clockwise from north (up), at the point.
				// The lines of an arrow scale with it, as they always have here.
				s100::render::DrawSymbolPicture(renderer, *item.picture, { static_cast<float>(at.x), static_cast<float>(at.y) }, rotation, scale, color,
					scale / pixelsPerMillimetre);
				++symbolStatus_.drawn;
			}
		}
		renderer.SetTransform({});
	}

	void CoverageDataset::DrawDigits(s100::render::IRenderer& renderer, Scaler* scaler, const s100::coverage::CoverageFeature& feature,
		const s100::coverage::CoverageInstruction& instruction, std::size_t component, std::size_t timeIndex)
	{
		namespace cov = s100::coverage;
		const cov::CoverageSource* source = Source();
		const auto values = source->readValues(feature.id, { .timeIndex = timeIndex, .component = component });
		if (!values || values->size() < feature.grid.nodeCount())
		{
			return;
		}
		const double fillValue = feature.components[component].fillValue;

		const cov::ToScreen toScreen = [scaler](const cov::GeoPosition& position) {
			double x = position.lon;
			double y = position.lat;
			projection(x, y);
			float sx = 0;
			float sy = 0;
			scaler->WorldToDevice_F(x, y, &sx, &sy);
			return cov::ScreenPoint{ sx, sy };
		};
		MBR map = scaler->GetMap();
		inverseProjection(map);
		const cov::GeoBounds view{ .minLon = map.GetXMin(), .minLat = map.GetYMin(), .maxLon = map.GetXMax(), .maxLat = map.GetYMax() };
		const cov::ThinnedNodes nodes = cov::thinnedNodes(feature.grid, 1, view);
		if (nodes.empty())
		{
			return;
		}

		// A body size as the painter sizes a text; the decimals are a subscript.
		const auto fontOf = [](const cov::CoverageDigits& digits) {
			s100::render::TextFont font;
			font.size = std::floor(static_cast<float>(digits.bodySize) * 1.358f);
			font.italic = digits.italic;
			return font;
		};
		const auto subscriptOf = [](s100::render::TextFont font) {
			font.size = std::floor(font.size * 0.75f);
			return font;
		};

		// The room kept for one value: four characters, the decimals and the buffer around them.
		constexpr float pixelsPerMillimetre = 96.0f / 25.4f;
		int decimals = 0;
		double buffer = 0;
		bool onOneLine = false;   // a value with its decimals after a point
		const cov::CoverageDigits* largest = nullptr;
		for (const auto& entry : instruction.lookup)
		{
			if (entry.digits)
			{
				decimals = (std::max)(decimals, std::clamp(entry.digits->decimals, 0, 6));
				buffer = (std::max)(buffer, entry.digits->buffer);
				onOneLine = onOneLine || entry.digits->decimalPoint;
				if (!largest || entry.digits->bodySize > largest->bodySize)
				{
					largest = &*entry.digits;
				}
			}
		}
		if (!largest)
		{
			return;
		}
		const s100::render::TextFont font = fontOf(*largest);
		const s100::render::TextFont subscript = subscriptOf(font);
		// The decimals of a value written on one line take the room of whole digits, and a point.
		const std::string eights(static_cast<std::size_t>(decimals), '8');
		const s100::render::SizeF wholeRoom = renderer.MeasureText(onOneLine && decimals > 0 ? "-888." + eights : std::string("-888"), font);
		const s100::render::SizeF fractionRoom = decimals > 0 && !onOneLine ? renderer.MeasureText(eights, subscript)
			: s100::render::SizeF{};
		const double margin = 2.0 * buffer * pixelsPerMillimetre + 4.0;
		const double roomWidth = wholeRoom.width + fractionRoom.width + margin;
		const double roomHeight = wholeRoom.height + margin;

		// Values closer together on the screen than that would run over each other: of each
		// block of nodes that share the room of one value, only the champion is written. The
		// blocks are counted from the grid origin, so they stay as the chart is panned.
		const int midCol = (std::min)(nodes.firstCol + nodes.cols / 2, (std::max)(feature.grid.cols - 2, 0));
		const int midRow = (std::min)(nodes.firstRow + nodes.rows / 2, (std::max)(feature.grid.rows - 2, 0));
		const cov::ScreenPoint here = toScreen(cov::gridPosition(feature.grid, midCol, midRow));
		const cov::ScreenPoint east = toScreen(cov::gridPosition(feature.grid, midCol + 1, midRow));
		const cov::ScreenPoint north = toScreen(cov::gridPosition(feature.grid, midCol, midRow + 1));
		const auto step = [](double room, double spacing, int count) {
			if (!(spacing > 0) || room / spacing >= count)
			{
				return (std::max)(count, 1);
			}
			return (std::max)(static_cast<int>(std::ceil(room / spacing)), 1);
		};
		const int stepCol = step(roomWidth, std::hypot(east.x - here.x, east.y - here.y), feature.grid.cols);
		const int stepRow = step(roomHeight, std::hypot(north.x - here.x, north.y - here.y), feature.grid.rows);

		// The champion of each block, with the box its digits take on the screen.
		struct Champion
		{
			int blockCol = 0;
			int blockRow = 0;
			float value = 0;
			const cov::LookupEntry* entry = nullptr;
			cov::DigitsText text;
			s100::render::TextFont font;
			s100::render::TextFont subscript;
			s100::render::SizeF whole;
			s100::render::SizeF fraction;
			float left = 0;
			float top = 0;
			float right = 0;
			float bottom = 0;
		};
		const auto screen = scaler->GetScreenRect();
		const int firstBlockCol = nodes.firstCol / stepCol;
		const int firstBlockRow = nodes.firstRow / stepRow;
		const int blockCols = (nodes.firstCol + nodes.cols - 1) / stepCol - firstBlockCol + 1;
		const int blockRows = (nodes.firstRow + nodes.rows - 1) / stepRow - firstBlockRow + 1;
		const float clear = static_cast<float>(margin) / 2.0f;
		std::vector<Champion> champions;
		for (int blockRow = 0; blockRow < blockRows; ++blockRow)
		{
			for (int blockCol = 0; blockCol < blockCols; ++blockCol)
			{
				Champion champion{ .blockCol = blockCol, .blockRow = blockRow };
				int championCol = 0;
				int championRow = 0;
				const int rowBegin = (firstBlockRow + blockRow) * stepRow;
				const int colBegin = (firstBlockCol + blockCol) * stepCol;
				const int rowEnd = (std::min)(rowBegin + stepRow, feature.grid.rows);
				const int colEnd = (std::min)(colBegin + stepCol, feature.grid.cols);
				for (int row = rowBegin; row < rowEnd; ++row)
				{
					const std::size_t rowStart = static_cast<std::size_t>(row) * static_cast<std::size_t>(feature.grid.cols);
					for (int col = colBegin; col < colEnd; ++col)
					{
						const float value = (*values)[rowStart + static_cast<std::size_t>(col)];
						if (cov::isNoData(value, fillValue))
						{
							continue;
						}
						const auto match = cov::lookupCoverageEntry(instruction.lookup, value);
						if (!match || !instruction.lookup[match->index].digits)
						{
							continue;
						}
						const cov::LookupEntry& entry = instruction.lookup[match->index];
						if (!champion.entry
							|| (entry.digits->champion == cov::ChampionChoice::Largest ? value > champion.value : value < champion.value))
						{
							champion.value = value;
							champion.entry = &entry;
							championCol = col;
							championRow = row;
						}
					}
				}
				if (!champion.entry)
				{
					continue;
				}
				const cov::ScreenPoint at = toScreen(cov::gridPosition(feature.grid, championCol, championRow));
				if (at.x < screen.left - roomWidth || at.x > screen.right + roomWidth || at.y < screen.top - roomHeight || at.y > screen.bottom + roomHeight)
				{
					continue;
				}
				champion.text = cov::digitsText(champion.value, champion.entry->digits->decimals);
				if (champion.entry->digits->decimalPoint && !champion.text.fraction.empty())
				{
					champion.text = { champion.text.whole + "." + champion.text.fraction, {} };
				}
				champion.font = fontOf(*champion.entry->digits);
				champion.subscript = subscriptOf(champion.font);
				champion.whole = renderer.MeasureText(champion.text.whole, champion.font);
				champion.fraction = champion.text.fraction.empty() ? s100::render::SizeF{}
					: renderer.MeasureText(champion.text.fraction, champion.subscript);
				// Centred on the point.
				champion.left = static_cast<float>(at.x) - (champion.whole.width + champion.fraction.width) / 2.0f;
				champion.top = static_cast<float>(at.y) - champion.whole.height / 2.0f;
				champion.right = champion.left + champion.whole.width + champion.fraction.width;
				champion.bottom = champion.top + champion.whole.height;
				champions.push_back(std::move(champion));
			}
		}

		// A champion stands anywhere in its block, so two of neighbouring blocks can still meet:
		// the better one is written first and the other gives way.
		std::ranges::sort(champions, [](const Champion& a, const Champion& b) {
			const bool largest = a.entry->digits->champion == cov::ChampionChoice::Largest;
			return largest ? a.value > b.value : a.value < b.value;
		});
		std::vector<const Champion*> written(static_cast<std::size_t>(blockCols) * static_cast<std::size_t>(blockRows), nullptr);
		const auto meets = [&](const Champion& champion) {
			for (int row = (std::max)(champion.blockRow - 1, 0); row <= (std::min)(champion.blockRow + 1, blockRows - 1); ++row)
			{
				for (int col = (std::max)(champion.blockCol - 1, 0); col <= (std::min)(champion.blockCol + 1, blockCols - 1); ++col)
				{
					const Champion* other = written[static_cast<std::size_t>(row) * static_cast<std::size_t>(blockCols) + static_cast<std::size_t>(col)];
					if (other && champion.left - clear < other->right + clear && other->left - clear < champion.right + clear
						&& champion.top - clear < other->bottom + clear && other->top - clear < champion.bottom + clear)
					{
						return true;
					}
				}
			}
			return false;
		};
		renderer.SetTransform({});
		for (const Champion& champion : champions)
		{
			if (meets(champion))
			{
				continue;
			}
			written[static_cast<std::size_t>(champion.blockRow) * static_cast<std::size_t>(blockCols) + static_cast<std::size_t>(champion.blockCol)] = &champion;
			s100::render::ColorF color{ 0.0f, 0.0f, 0.0f, 1.0f };
			if (const auto& digitsColor = champion.entry->digits->color)
			{
				const cov::Rgb rgb = ResolveColor(digitsColor->startToken);
				color = { rgb.r / 255.0f, rgb.g / 255.0f, rgb.b / 255.0f,
					static_cast<float>(std::clamp(1.0 - digitsColor->startTransparency, 0.0, 1.0)) };
			}
			renderer.FillText(champion.text.whole, { champion.left, champion.top }, champion.font, color);
			if (!champion.text.fraction.empty())
			{
				// The subscript sits lower, on the foot of the whole digits.
				renderer.FillText(champion.text.fraction,
					{ champion.left + champion.whole.width, champion.bottom - champion.fraction.height * 0.75f }, champion.subscript, color);
			}
		}
		renderer.SetTransform({});
	}

	namespace
	{
		// "12.30 m", as opens100-web writes a value: two decimals, the unit after it.
		std::string formatValue(double value, const std::string& uom)
		{
			return uom.empty() ? std::format("{:.2f}", value) : std::format("{:.2f} {}", value, uom);
		}

		// A feature code spaced into words, "BathymetryCoverage" -> "Bathymetry Coverage".
		std::string spacedCode(const std::string& code)
		{
			std::string out;
			for (std::size_t i = 0; i < code.size(); ++i)
			{
				const unsigned char c = static_cast<unsigned char>(code[i]);
				const unsigned char previous = i > 0 ? static_cast<unsigned char>(code[i - 1]) : 0;
				if (i > 0 && std::isupper(c) && (std::islower(previous) || std::isdigit(previous)))
				{
					out.push_back(' ');
				}
				out.push_back(code[i]);
			}
			return out;
		}
	}

	std::optional<CoverageDataset::PickSection> CoverageDataset::PickAt(const s100::coverage::GeoPosition& position)
	{
		if (!IsDrawn())
		{
			return std::nullopt;
		}
		PrepareAdjustment();
		const auto& dataset = raw_->dataset();
		const auto now = DisplayTime();
		PickSection section{ .dataset = dataset.name, .product = dataset.productId };
		std::set<std::string, std::less<>> picked;
		for (const Fill& drawn : fillsByFeature_)
		{
			const auto* feature = dataset.feature(drawn.featureId);
			if (!feature || !picked.insert(drawn.featureId).second)
			{
				continue;
			}
			// The record drawn now, as DrawCoverage chooses it.
			const auto timeIndex = s100::coverage::displayTimeIndex(feature->timeGroups, now);
			const auto cell = s100::coverage::gridCellAt(feature->grid, position);
			if (!timeIndex || !cell)
			{
				continue;
			}
			const std::size_t index = static_cast<std::size_t>(cell->row) * static_cast<std::size_t>(feature->grid.cols)
				+ static_cast<std::size_t>(cell->col);
			std::vector<std::pair<std::string, std::string>> rows;
			for (std::size_t c = 0; c < feature->components.size(); ++c)
			{
				const auto& component = feature->components[c];
				const auto values = raw_->readValues(feature->id, { .timeIndex = *timeIndex, .component = c });
				if (!values || index >= values->size() || s100::coverage::isNoData((*values)[index], component.fillValue))
				{
					continue;
				}
				const double value = (*values)[index];
				// The catalogue's name; failing that, the file's (Group_F); failing that, the code.
				const auto named = attributeNames_.find(component.name);
				rows.emplace_back(named != attributeNames_.end() && !named->second.empty() ? named->second
					: component.label.empty() ? component.name : component.label, formatValue(value, component.uom));

				double portrayed = value;
				const auto* adjustment = component.name == "depth" && adjusted_ ? adjusted_->adjustment(feature->id) : nullptr;
				if (adjustment && adjustment->depth && index < adjustment->depth->size())
				{
					portrayed = (*adjustment->depth)[index];
					// S-98 D-2 item 3b: both the unadjusted and the adjusted depth where WLA applies.
					if (index < adjustment->applied.size() && adjustment->applied[index] == 1)
					{
						rows.emplace_back("Water level", formatValue(adjustment->waterLevel[index], "m"));
						rows.emplace_back("Depth (adjusted)", formatValue(portrayed, component.uom) + " ["
							+ s100::coverage::wlaIndication(settings().adjustment.wla).value_or("WLA") + "]");
					}
					else if (portrayed != value)
					{
						rows.emplace_back("Depth (uncertainty)", formatValue(portrayed, component.uom));
					}
				}
				// The lookup entry the portrayed value falls in, "Deep water".
				for (const Fill& fill : fillsByFeature_)
				{
					if (fill.featureId != feature->id || fill.instruction.attributeCode != component.name)
					{
						continue;
					}
					if (const auto match = s100::coverage::lookupCoverageEntry(fill.instruction.lookup, portrayed);
						match && !fill.instruction.lookup[match->index].label.empty())
					{
						rows.emplace_back("Portrayal", fill.instruction.lookup[match->index].label);
					}
					break;
				}
			}
			if (rows.empty())
			{
				continue;
			}
			if (section.title.empty())
			{
				const auto named = featureNames_.find(feature->code);
				section.title = named != featureNames_.end() && !named->second.empty() ? named->second
					: !feature->label.empty() && feature->label != feature->code ? feature->label : spacedCode(feature->code);
			}
			if (const auto& time = feature->timeGroups[*timeIndex].time)
			{
				rows.insert(rows.begin(), { "Time", s100::coverage::formatWlaDateTime(*time) });
			}
			std::ranges::move(rows, std::back_inserter(section.rows));
		}
		if (section.rows.empty())
		{
			return std::nullopt;
		}
		return section;
	}

	std::vector<CoverageDataset::PickSection> CoverageDataset::PickAllAt(const s100::coverage::GeoPosition& position)
	{
		std::vector<PickSection> sections;
		for (CoverageDataset* dataset : registry())
		{
			if (dataset->m_pLayer && !dataset->m_pLayer->IsOn())
			{
				continue;
			}
			if (auto section = dataset->PickAt(position))
			{
				sections.push_back(std::move(*section));
			}
		}
		std::ranges::sort(sections, {}, &PickSection::dataset);
		return sections;
	}
}
