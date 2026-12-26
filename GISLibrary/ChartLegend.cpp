#include "stdafx.h"
#include "ChartLegend.h"

#include "AlertDisplayList.h"
#include "GF_FeatureType.h"
#include "S100SpatialObject.h"
#include "S101Cell.h"

#include "../FeatureCatalog/FeatureCatalogue.h"
#include "../GeoMetryLibrary/GeoCommonFuc.h"
#include "../GeoMetryLibrary/Scaler.h"
#include "../LatLonUtility/Planar.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace
{
	using GISLibrary::LegendItem;
	using s100::alert::Geometry;
	using s100::alert::GeometryType;
	using s100::alert::Patch;
	using s100::render::PointF;

	std::optional<double> Number(const std::vector<std::string>& values)
	{
		for (const std::string& value : values)
		{
			char* end = nullptr;
			const double read = std::strtod(value.c_str(), &end);
			if (end != value.c_str())
			{
				return read;
			}
		}
		return std::nullopt;
	}

	// A number without the zeros it does not need: 30, 12.5.
	std::string Plain(double value, int decimals = 2)
	{
		char text[40];
		std::snprintf(text, sizeof(text), "%.*f", decimals, value);
		std::string plain = text;
		if (plain.find('.') != std::string::npos)
		{
			plain.erase(plain.find_last_not_of('0') + 1);
			if (plain.back() == '.')
			{
				plain.pop_back();
			}
		}
		return plain;
	}

	// Degrees and minutes of an angle that has no sign of its own.
	std::string DegreesMinutes(double degrees, int minuteDecimals)
	{
		double whole = std::floor(degrees);
		double minutes = (degrees - whole) * 60.0;
		const double step = std::pow(10.0, -minuteDecimals);
		if (minutes > 60.0 - step / 2.0)
		{
			whole += 1.0;
			minutes = 0.0;
		}
		char text[48];
		std::snprintf(text, sizeof(text), "%.0f\xC2\xB0%0*.*f'", whole, minuteDecimals > 0 ? minuteDecimals + 3 : 2, minuteDecimals, minutes);
		return text;
	}

	bool Holds(const Patch& patch, s100::planar::Point point)
	{
		const auto ring = [](const s100::alert::Path& path) {
			std::vector<s100::planar::Point> points;
			points.reserve(path.size());
			for (const auto& position : path)
			{
				points.push_back({ position.lon, position.lat });
			}
			return points;
		};
		if (!s100::planar::InRing(point, ring(patch.exterior)))
		{
			return false;
		}
		return std::none_of(patch.interiors.begin(), patch.interiors.end(),
			[&](const s100::alert::Path& hole) { return s100::planar::InRing(point, ring(hole)); });
	}

	// The label of a listed value of an attribute in the catalogue; the code as it stands where
	// the catalogue does not have it.
	std::string LabelOf(S100SpatialObject& chart, const std::string& attribute, const std::string& code)
	{
		char* end = nullptr;
		const long number = std::strtol(code.c_str(), &end, 10);
		if (end != code.c_str())
		{
			if (auto* catalogue = chart.GetFC())
			{
				if (auto* simple = catalogue->GetSimpleAttribute(attribute))
				{
					if (auto* listed = simple->GetListedValue(static_cast<int>(number)))
					{
						return listed->GetLabel();
					}
				}
			}
		}
		return code;
	}

	// What the meta features of a chart say at a position.
	struct Found
	{
		// QualityOfBathymetricData features that hold the position: the worst category of each
		// (the listed values grow worse as they grow: A1 = 1 ... U = 6) and its depths.
		struct Quality
		{
			int category = 0;
			std::optional<double> shoalest;
			std::optional<double> deepest;
		};
		std::vector<Quality> quality;
		std::optional<double> positionUncertainty;   // QualityOfNonBathymetricData
		std::string soundingDatum;
		std::string verticalDatum;
		struct Variation
		{
			double value = 0.0;
			std::optional<int> year;
			std::optional<double> annualChange;
			double away = 0.0;   // 0 inside its area
		};
		std::optional<Variation> variation;
		std::optional<double> safetyContourDisplayed;
		bool depthAreas = false;
	};

	Found Read(S100SpatialObject& chart, double lon, double lat, double safetyContour)
	{
		Found found;
		const s100::planar::Point point{ lon, lat };
		const int count = chart.GetFeatureCount();
		for (int i = 0; i < count; ++i)
		{
			GF::FeatureType* feature = chart.GetFeatureTypeByIndex(i);
			if (!feature)
			{
				continue;
			}
			const std::wstring code = chart.GetFeatureTypeCodeByID(feature->GetID());
			if (code == L"DepthArea" || code == L"DredgedArea")
			{
				// The contour displayed is that of the dataset, wherever in it the position is.
				found.depthAreas = true;
				const char* attribute = code == L"DepthArea" ? "depthRangeMinimumValue" : "dredgedDepth";
				std::optional<double> depth = Number(feature->getSimpleAttributeValues(attribute));
				if (!depth && code == L"DredgedArea")
				{
					depth = Number(feature->getSimpleAttributeValues("depthRangeMinimumValue"));
				}
				if (depth && *depth >= safetyContour && (!found.safetyContourDisplayed || *depth < *found.safetyContourDisplayed))
				{
					found.safetyContourDisplayed = depth;
				}
				continue;
			}
			const bool quality = code == L"QualityOfBathymetricData";
			const bool accuracy = code == L"QualityOfNonBathymetricData";
			const bool sounding = code == L"SoundingDatum";
			const bool vertical = code == L"VerticalDatumOfData";
			const bool variation = code == L"MagneticVariation";
			if (!quality && !accuracy && !sounding && !vertical && !variation)
			{
				continue;
			}
			const auto geometry = s100::alert::GeometryOf(feature->GetGeometry());
			if (!geometry)
			{
				continue;
			}
			const bool inside = geometry->type == GeometryType::Surface
				&& std::any_of(geometry->patches.begin(), geometry->patches.end(), [&](const Patch& patch) { return Holds(patch, point); });
			if (variation)
			{
				// A variation is given for an area, along a line or at a point: the one whose
				// area holds the position, else the nearest position of any of them.
				double away = 0.0;
				if (!inside)
				{
					away = (std::numeric_limits<double>::max)();
					const auto take = [&](const s100::alert::Position& position) {
						const double east = (position.lon - lon) * std::cos(lat * 3.14159265358979323846 / 180.0);
						away = (std::min)(away, std::hypot(east, position.lat - lat));
					};
					std::for_each(geometry->positions.begin(), geometry->positions.end(), take);
					for (const auto& segment : geometry->segments)
					{
						std::for_each(segment.begin(), segment.end(), take);
					}
					for (const Patch& patch : geometry->patches)
					{
						std::for_each(patch.exterior.begin(), patch.exterior.end(), take);
					}
				}
				const auto value = Number(feature->getSimpleAttributeValues("valueOfMagneticVariation"));
				if (value && (!found.variation || away < found.variation->away))
				{
					Found::Variation one;
					one.value = *value;
					if (const auto year = Number(feature->getSimpleAttributeValues("referenceYearForMagneticVariation")))
					{
						one.year = static_cast<int>(*year);
					}
					one.annualChange = Number(feature->getSimpleAttributeValues("valueOfAnnualChangeInMagneticVariation"));
					one.away = away;
					found.variation = one;
				}
				continue;
			}
			if (!inside)
			{
				continue;
			}
			if (quality)
			{
				Found::Quality one;
				const int zones = feature->getAttributeCount("zoneOfConfidence");
				for (int zone = 1; zone <= zones; ++zone)
				{
					const std::string path = "zoneOfConfidence:" + std::to_string(zone);
					for (const char* attribute : { "categoryOfZoneOfConfidenceInData", "categoryOfZoneOfConfidence" })
					{
						if (const auto category = Number(feature->getSimpleAttributeValues(path, attribute)))
						{
							one.category = (std::max)(one.category, static_cast<int>(*category));
							break;
						}
					}
				}
				one.shoalest = Number(feature->getSimpleAttributeValues("depthRangeMinimumValue"));
				one.deepest = Number(feature->getSimpleAttributeValues("depthRangeMaximumValue"));
				found.quality.push_back(one);
			}
			else if (accuracy)
			{
				if (feature->getAttributeCount("horizontalPositionUncertainty") > 0)
				{
					if (const auto metres = Number(feature->getSimpleAttributeValues("horizontalPositionUncertainty:1", "uncertaintyFixed")))
					{
						found.positionUncertainty = found.positionUncertainty ? (std::max)(*found.positionUncertainty, *metres) : *metres;
					}
				}
			}
			else
			{
				const auto datum = feature->getSimpleAttributeValues("verticalDatum");
				if (!datum.empty())
				{
					(sounding ? found.soundingDatum : found.verticalDatum) = LabelOf(chart, "verticalDatum", datum.front());
				}
			}
		}
		return found;
	}
}

namespace GISLibrary
{
	std::string MagneticVariationText(double variation, std::optional<int> year, std::optional<double> annualChange)
	{
		std::string text = DegreesMinutes(std::abs(variation), 0) + (variation < 0.0 ? "W" : "E");
		if (year)
		{
			text += " " + std::to_string(*year);
		}
		if (annualChange)
		{
			text += " (" + Plain(std::abs(*annualChange), 1) + "'" + (*annualChange < 0.0 ? "W" : "E") + ")";
		}
		return text;
	}

	std::string LegendPositionText(double lon, double lat)
	{
		return DegreesMinutes(std::abs(lat), 3) + (lat < 0.0 ? "S " : "N ") + DegreesMinutes(std::abs(lon), 3) + (lon < 0.0 ? "W" : "E");
	}

	std::string ProjectionNameOf(MapProjection projection)
	{
		switch (projection)
		{
		case MapProjection::Mercator: return "Mercator";
		case MapProjection::PolarStereographicNorth: return "Polar stereographic (North Pole)";
		case MapProjection::PolarStereographicSouth: return "Polar stereographic (South Pole)";
		case MapProjection::Equirectangular: return "Equirectangular (plate carree)";
		case MapProjection::TransverseMercator: return "Transverse Mercator";
		}
		return {};
	}

	std::vector<LegendItem> ChartLegendOf(S100SpatialObject* chart, double lon, double lat, const LegendDisplay& display)
	{
		std::vector<LegendItem> legend;
		legend.push_back({ "Position", LegendPositionText(lon, lat) });
		const Found found = chart ? Read(*chart, lon, lat, display.safetyContour) : Found{};
		if (chart)
		{
			legend.push_back({ "Chart", pugi::as_utf8(chart->GetFileName()) });
		}
		else
		{
			legend.push_back({ "Chart", "no ENC at this position" });
		}
		// S-101 allows metres only; stated for the mariner all the same (S-98 Table 4).
		legend.push_back({ "Units for depth", "metres" });
		legend.push_back({ "Units for height", "metres" });
		if (display.scale > 0.0)
		{
			legend.push_back({ "Scale of display", "1:" + Plain(display.scale, 0) });
		}

		if (chart)
		{
			// Of several QualityOfBathymetricData the one whose depths hold the safety contour;
			// where none does, or none says, the worst of them.
			const Found::Quality* chosen = nullptr;
			for (const auto& quality : found.quality)
			{
				if (quality.shoalest && quality.deepest && *quality.shoalest <= display.safetyContour && display.safetyContour <= *quality.deepest)
				{
					chosen = &quality;
					break;
				}
			}
			if (!chosen)
			{
				for (const auto& quality : found.quality)
				{
					if (!chosen || quality.category > chosen->category)
					{
						chosen = &quality;
					}
				}
			}
			std::string quality = "not given";
			if (chosen)
			{
				quality = chosen->category > 0
					? LabelOf(*chart, "categoryOfZoneOfConfidenceInData", std::to_string(chosen->category))
					: "zone of confidence not given";
			}
			if (found.positionUncertainty)
			{
				quality += "; position uncertainty " + Plain(*found.positionUncertainty) + " m";
			}
			legend.push_back({ "Data quality", quality });
			legend.push_back({ "Sounding datum", found.soundingDatum.empty() ? "not given" : found.soundingDatum });
			legend.push_back({ "Vertical datum", found.verticalDatum.empty() ? "not given" : found.verticalDatum });
		}
		legend.push_back({ "Horizontal datum", "WGS 84" });

		legend.push_back({ "Safety depth", display.safetyDepth ? Plain(*display.safetyDepth) + " m"
			: "30 m (default of the portrayal catalogue)" });
		std::string contour = Plain(display.safetyContour) + " m selected";
		if (chart && found.depthAreas)
		{
			contour += found.safetyContourDisplayed ? ", " + Plain(*found.safetyContourDisplayed) + " m displayed"
				: ", none as deep in this chart";
		}
		legend.push_back({ "Safety contour", contour });

		if (chart)
		{
			legend.push_back({ "Magnetic variation", found.variation
				? MagneticVariationText(found.variation->value, found.variation->year, found.variation->annualChange) : "not given" });
			if (auto* cell = dynamic_cast<S101Cell*>(chart))
			{
				const std::string edition = cell->GetEditionNumber();
				const std::string update = pugi::as_utf8(cell->GetUpdateNumberW());
				const std::string issued = pugi::as_utf8(cell->GetIssueDateW());
				legend.push_back({ "Edition", (edition.empty() ? std::string("not given") : edition)
					+ (issued.empty() ? std::string() : ", issued " + issued) });
				legend.push_back({ "Last update", update.empty() ? "not given" : (update == "0" ? "none (update 0)" : "number " + update) });
			}
		}
		if (!display.projection.empty())
		{
			legend.push_back({ "Display projection", display.projection });
		}
		return legend;
	}

	void DrawChartLegend(s100::render::IRenderer& renderer, Scaler& scaler, const std::vector<LegendItem>& legend, double lon, double lat)
	{
		renderer.SetTransform({});
		const s100::render::ColorF ink{ 0.12f, 0.12f, 0.12f, 1.0f };
		const s100::render::ColorF faint{ 0.38f, 0.38f, 0.38f, 1.0f };

		// The position: a cross in a ring.
		double x = lon;
		double y = lat;
		projection(x, y);
		PointF at;
		scaler.WorldToDevice_F(x, y, &at.x, &at.y);
		s100::render::Path mark;
		const auto line = [&mark](PointF from, PointF to) {
			s100::render::PathFigure figure;
			figure.start = from;
			figure.lines = { to };
			mark.figures.push_back(std::move(figure));
		};
		line({ at.x - 12.0f, at.y }, { at.x - 4.0f, at.y });
		line({ at.x + 4.0f, at.y }, { at.x + 12.0f, at.y });
		line({ at.x, at.y - 12.0f }, { at.x, at.y - 4.0f });
		line({ at.x, at.y + 4.0f }, { at.x, at.y + 12.0f });
		s100::render::Stroke halo;
		halo.width = 4.0f;
		renderer.StrokePath(mark, { 1.0f, 1.0f, 1.0f, 0.85f }, halo);
		s100::render::Stroke pen;
		pen.width = 2.0f;
		renderer.StrokePath(mark, ink, pen);

		if (legend.empty())
		{
			return;
		}
		s100::render::TextFont font;
		font.size = 14.0f;
		const float rowHeight = 20.0f;
		float names = 0.0f;
		float values = 0.0f;
		for (const LegendItem& item : legend)
		{
			names = (std::max)(names, renderer.MeasureText(item.name, font).width);
			values = (std::max)(values, renderer.MeasureText(item.value, font).width);
		}
		const float viewWidth = static_cast<float>(scaler.GetScreenWidth());
		const float width = (std::min)(names + values + 34.0f, viewWidth - 24.0f);
		if (width < 120.0f)
		{
			return;
		}
		const float left = viewWidth - 12.0f - width;
		const float top = 12.0f;
		const float height = 30.0f + rowHeight * static_cast<float>(legend.size());

		s100::render::Path box;
		s100::render::PathFigure outline;
		outline.start = { left, top };
		outline.lines = { { left + width, top }, { left + width, top + height }, { left, top + height } };
		outline.closed = true;
		box.figures.push_back(std::move(outline));
		s100::render::Fill paper;
		paper.color = { 1.0f, 1.0f, 1.0f, 0.94f };
		renderer.FillPath(box, paper);
		renderer.StrokePath(box, { 0.5f, 0.5f, 0.5f, 1.0f }, s100::render::Stroke{});

		s100::render::TextFont heading;
		heading.size = 15.0f;
		renderer.FillText("Legend", { left + 10.0f, top + 6.0f }, heading, ink);
		float rowTop = top + 28.0f;
		for (const LegendItem& item : legend)
		{
			renderer.FillText(item.name, { left + 10.0f, rowTop }, font, faint);
			renderer.FillText(item.value, { left + 24.0f + names, rowTop }, font, ink);
			rowTop += rowHeight;
		}
	}
}
