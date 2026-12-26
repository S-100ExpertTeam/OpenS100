#include "stdafx.h"
#include "AlertDisplayList.h"

#include "GF_FeatureType.h"
#include "S100SpatialObject.h"
#include "SCompositeCurve.h"
#include "SCurve.h"
#include "SENC_DisplayList.h"
#include "SENC_Instruction.h"
#include "SENC_SpatialReference.h"
#include "SMultiPoint.h"
#include "SPoint.h"
#include "SSurface.h"
#include "ViewingDate.h"

#include "../GeoMetryLibrary/GeoCommonFuc.h"

#include <algorithm>
#include <cstdlib>
#include <list>
#include <map>
#include <set>
#include <tuple>

namespace s100::alert
{
	namespace
	{
		// A position of the dataset model (world coordinates) in degrees.
		Position Degrees(double x, double y)
		{
			inverseProjection(x, y);
			Position position;
			position.lon = x;
			position.lat = y;
			return position;
		}

		Path PathOf(SCurve& curve)
		{
			Path path;
			const int count = curve.GetNumPoints();
			path.reserve(count > 0 ? count : 0);
			for (int i = 0; i < count; i++)
			{
				path.push_back(Degrees(curve.GetX(i), curve.GetY(i)));
			}
			return path;
		}

		Path PathOf(SAbstractCurve& ring)
		{
			Path path;
			const int count = ring.getNumPoint();
			path.reserve(count > 0 ? count : 0);
			for (int i = 0; i < count; i++)
			{
				path.push_back(Degrees(ring.GetX(i), ring.GetY(i)));
			}
			return path;
		}

		void Close(Path& ring)
		{
			if (ring.size() > 1 && !(ring.front() == ring.back()))
			{
				ring.push_back(ring.front());
			}
		}

		Geometry SurfaceOf(SSurface& surface)
		{
			// One patch: the first ring is the outside, the others are holes in it.
			std::vector<Path> rings;
			if (surface.m_numPoints > 0 && surface.m_pPoints && surface.m_numParts > 0 && surface.m_pParts)
			{
				for (int part = 0; part < surface.m_numParts; part++)
				{
					const int first = surface.m_pParts[part];
					const int end = part + 1 < surface.m_numParts ? surface.m_pParts[part + 1] : surface.m_numPoints;
					Path ring;
					for (int i = first; i < end && i < surface.m_numPoints; i++)
					{
						ring.push_back(Degrees(surface.m_pPoints[i].x, surface.m_pPoints[i].y));
					}
					rings.push_back(std::move(ring));
				}
			}
			else
			{
				for (int i = 0; i < surface.GetRingCount(); i++)
				{
					if (auto* ring = surface.GetRing(i))
					{
						rings.push_back(PathOf(*ring));
					}
				}
			}

			Patch patch;
			for (Path& ring : rings)
			{
				if (ring.size() < 3)
				{
					continue;
				}
				Close(ring);
				if (patch.exterior.empty())
				{
					patch.exterior = std::move(ring);
				}
				else
				{
					patch.interiors.push_back(std::move(ring));
				}
			}
			std::vector<Patch> patches;
			if (!patch.exterior.empty())
			{
				patches.push_back(std::move(patch));
			}
			return SurfaceGeometry(std::move(patches));
		}

		std::list<SCurve*> CurvesOf(SGeometry* geometry)
		{
			std::list<SCurve*> curves;
			if (!geometry)
			{
				return curves;
			}
			if (geometry->GetType() == SGeometryType::Surface)
			{
				static_cast<SSurface*>(geometry)->GetCurveList(curves);
			}
			else if (geometry->GetType() == SGeometryType::CompositeCurve)
			{
				static_cast<SCompositeCurve*>(geometry)->GetCurveList(curves);
			}
			else if (geometry->GetType() == SGeometryType::Curve)
			{
				curves.push_back(static_cast<SCurve*>(geometry));
			}
			return curves;
		}

		std::optional<int> NumberOf(const std::optional<std::string>& text)
		{
			if (!text || text->empty())
			{
				return std::nullopt;
			}
			char* end = nullptr;
			const long value = std::strtol(text->c_str(), &end, 10);
			if (end == text->c_str())
			{
				return std::nullopt;
			}
			return static_cast<int>(value);
		}

		std::string Narrow(const std::wstring& text)
		{
			// Feature codes are ASCII.
			std::string narrow;
			narrow.reserve(text.size());
			for (const wchar_t character : text)
			{
				narrow.push_back(character < 128 ? static_cast<char>(character) : '?');
			}
			return narrow;
		}
	}

	std::optional<Geometry> GeometryOf(SGeometry* geometry)
	{
		if (!geometry)
		{
			return std::nullopt;
		}
		switch (geometry->GetType())
		{
		case SGeometryType::Point:
		{
			auto* point = static_cast<SPoint*>(geometry);
			return PointGeometry(Degrees(point->x, point->y));
		}
		case SGeometryType::MultiPoint:
		{
			auto* points = static_cast<SMultiPoint*>(geometry);
			std::vector<Position> positions;
			for (int i = 0; i < points->GetNumPoints(); i++)
			{
				positions.push_back(Degrees(points->GetX(i), points->GetY(i)));
			}
			return MultiPointGeometry(std::move(positions));
		}
		case SGeometryType::Curve:
		case SGeometryType::CompositeCurve:
		{
			std::vector<Path> segments;
			for (SCurve* curve : CurvesOf(geometry))
			{
				if (curve && curve->GetNumPoints() > 0)
				{
					segments.push_back(PathOf(*curve));
				}
			}
			return CurveGeometry(std::move(segments));
		}
		case SGeometryType::Surface:
			return SurfaceOf(*static_cast<SSurface*>(geometry));
		default:
			return std::nullopt;
		}
	}

	AlertSource AlertSourceOf(SENC_DisplayList& displayList, std::string id, std::string name, const AlertCatalogue* catalogue)
	{
		AlertSource source;
		source.id = std::move(id);
		source.name = std::move(name);
		source.catalogue = catalogue;

		// A symbol, its label and its light sector all draw the one geometry: what has been
		// taken once is not made again. The last field is the curves a line instruction names,
		// empty for the geometry of the feature.
		std::set<std::tuple<std::string, std::string, std::string>> taken;
		// The candidate of a feature and an alert, by its place in the source.
		std::map<std::pair<std::string, std::string>, std::size_t> candidates;
		// What is not in force on the dates the view looks at is not on the chart, and is no
		// danger to a route planned for those dates (S-98 11.7.1).
		const GISLibrary::ViewingDates dates = GISLibrary::CurrentViewingDates();

		for (const auto& entry : displayList.displayInstructions)
		{
			SENC_Instruction* instruction = entry.second;
			if (!instruction || !instruction->alertReference || !instruction->fr)
			{
				continue;
			}
			if (!instruction->timeValid.empty() && !GISLibrary::ValidWithin(instruction->timeValid, dates))
			{
				continue;
			}
			const SENC_AlertReference& flagged = *instruction->alertReference;
			if (flagged.reference.empty())
			{
				continue;
			}
			SGeometry* featureGeometry = instruction->fr->GetGeometry();
			if (!featureGeometry)
			{
				continue;
			}

			std::optional<Geometry> geometry;
			std::string named;
			// An instruction that names curves of the feature flags those curves, whatever it
			// draws: between the line of a safety contour and the end of its alert the rule
			// also places the labels of the contour, and those are not the depth area.
			if (instruction->HasSpatialReference())
			{
				std::vector<unsigned int> references;
				for (const SENC_SpatialReference* reference : instruction->spatialReference)
				{
					if (reference)
					{
						references.push_back(reference->reference);
					}
				}
				std::sort(references.begin(), references.end());
				references.erase(std::unique(references.begin(), references.end()), references.end());
				for (const unsigned int reference : references)
				{
					named += std::to_string(reference) + ",";
				}
				if (taken.contains({ instruction->featureReference, flagged.reference, named }))
				{
					continue;
				}
				std::vector<Path> segments;
				for (SCurve* curve : CurvesOf(featureGeometry))
				{
					if (curve && curve->GetNumPoints() > 0
						&& std::binary_search(references.begin(), references.end(), static_cast<unsigned int>(curve->GetRCID())))
					{
						segments.push_back(PathOf(*curve));
					}
				}
				if (!segments.empty())
				{
					geometry = CurveGeometry(std::move(segments));
				}
			}
			else
			{
				if (taken.contains({ instruction->featureReference, flagged.reference, named }))
				{
					continue;
				}
				geometry = GeometryOf(featureGeometry);
			}
			taken.insert({ instruction->featureReference, flagged.reference, named });
			if (!geometry)
			{
				continue;
			}
			// `taken` has seen to it that the same geometry does not come twice.
			const auto [found, made] = candidates.try_emplace({ instruction->featureReference, flagged.reference }, source.candidates.size());
			if (made)
			{
				AlertCandidate candidate;
				candidate.featureId = instruction->featureReference;
				candidate.featureCode = Narrow(instruction->code);
				candidate.reference = flagged.reference;
				candidate.plan = NumberOf(flagged.plan);
				candidate.monitor = NumberOf(flagged.monitoring);
				source.candidates.push_back(std::move(candidate));
			}
			source.candidates[found->second].parts.push_back(MakeAlertPart(std::move(*geometry)));
		}
		return source;
	}
}

namespace s100::alert
{
	std::vector<AlertCoverage> AlertCoverageOf(S100SpatialObject& dataset)
	{
		std::vector<AlertCoverage> coverages;
		const int count = dataset.GetFeatureCount();
		for (int i = 0; i < count; ++i)
		{
			GF::FeatureType* feature = dataset.GetFeatureTypeByIndex(i);
			if (!feature || dataset.GetFeatureTypeCodeByID(feature->GetID()) != L"DataCoverage")
			{
				continue;
			}
			int optimum = 0;
			int maximum = 0;
			const int attributes = feature->GetAttributeCount();
			for (int a = 0; a < attributes; ++a)
			{
				const std::string code = dataset.GetFeatureAttributeCode(feature->GetID(), a);
				if (code == "optimumDisplayScale")
				{
					optimum = std::atoi(feature->GetAttributeValue(a).c_str());
				}
				else if (code == "maximumDisplayScale")
				{
					maximum = std::atoi(feature->GetAttributeValue(a).c_str());
				}
			}
			const int scale = optimum > 0 ? optimum : maximum;
			const auto geometry = GeometryOf(feature->GetGeometry());
			if (scale <= 0 || !geometry || geometry->type != GeometryType::Surface)
			{
				continue;
			}
			for (const Patch& patch : geometry->patches)
			{
				coverages.push_back({ scale, patch });
			}
		}
		return coverages;
	}
}

namespace s100::alert
{
	std::vector<UncertaintyArea> UncertaintyAreasOf(S100SpatialObject& dataset)
	{
		// Unassessed, as the category U.
		const double unassessed = ZoneOfConfidenceUncertainty(6).value_or(500.0);
		const auto number = [](const std::vector<std::string>& values) -> std::optional<double>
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
		};

		std::vector<UncertaintyArea> areas;
		const int count = dataset.GetFeatureCount();
		for (int i = 0; i < count; ++i)
		{
			GF::FeatureType* feature = dataset.GetFeatureTypeByIndex(i);
			if (!feature || dataset.GetFeatureTypeCodeByID(feature->GetID()) != L"QualityOfBathymetricData")
			{
				continue;
			}
			std::optional<double> metres;
			const int zones = feature->getAttributeCount("zoneOfConfidence");
			for (int zone = 1; zone <= zones; ++zone)
			{
				const std::string path = "zoneOfConfidence:" + std::to_string(zone);
				std::optional<double> one;
				if (feature->getComplexAttributeCount(path, "horizontalPositionUncertainty") > 0)
				{
					one = number(feature->getSimpleAttributeValues(path + ";horizontalPositionUncertainty:1", "uncertaintyFixed"));
				}
				if (!one || !(*one >= 0.0))
				{
					one.reset();
					for (const char* code : { "categoryOfZoneOfConfidenceInData", "categoryOfZoneOfConfidence" })
					{
						if (const auto category = number(feature->getSimpleAttributeValues(path, code)))
						{
							one = ZoneOfConfidenceUncertainty(static_cast<int>(*category));
							break;
						}
					}
				}
				const double value = one.value_or(unassessed);
				metres = metres ? (std::max)(*metres, value) : value;
			}
			const auto geometry = GeometryOf(feature->GetGeometry());
			if (!geometry || geometry->type != GeometryType::Surface)
			{
				continue;
			}
			for (const Patch& patch : geometry->patches)
			{
				areas.push_back({ metres.value_or(unassessed), patch });
			}
		}
		return areas;
	}
}
