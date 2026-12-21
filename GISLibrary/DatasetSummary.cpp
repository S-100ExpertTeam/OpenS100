#include "stdafx.h"
#include "DatasetSummary.h"

#include "GF_FeatureType.h"
#include "GF_InformationType.h"
#include "Layer.h"
#include "LayerContainer.h"
#include "LayerManager.h"
#include "S100Layer.h"
#include "S100SpatialObject.h"
#include "S101Cell.h"
#include "SGeometry.h"

#include "../FeatureCatalog/FeatureCatalogue.h"
#include "../FeatureCatalog/FeatureType.h"
#include "../FeatureCatalog/InformationType.h"

#include <pugixml.hpp>

#include <algorithm>
#include <map>

namespace
{
	using GISLibrary::TypeCount;

	std::wstring typeName(S100SpatialObject& dataset, const std::wstring& code, bool information)
	{
		if (auto catalogue = dataset.GetFC())
		{
			if (information)
			{
				if (auto type = catalogue->GetInformationType(code))
				{
					return type->GetNameW();
				}
			}
			else if (auto type = catalogue->GetFeatureType(code))
			{
				return type->GetNameW();
			}
		}
		return code;
	}

	std::vector<TypeCount> sorted(std::map<std::wstring, TypeCount>& byCode)
	{
		std::vector<TypeCount> types;
		types.reserve(byCode.size());
		for (auto& [code, type] : byCode)
		{
			types.push_back(std::move(type));
		}
		std::sort(types.begin(), types.end(), [](const TypeCount& a, const TypeCount& b)
			{
				return a.name != b.name ? a.name < b.name : a.code < b.code;
			});
		return types;
	}

	void add(TypeCount& sum, const TypeCount& type)
	{
		if (sum.count == 0)
		{
			sum.code = type.code;
			sum.name = type.name;
		}
		sum.count += type.count;
		sum.points += type.points;
		sum.curves += type.curves;
		sum.surfaces += type.surfaces;
		sum.noGeometry += type.noGeometry;
	}
}

namespace GISLibrary
{
	DatasetSummary SummaryOf(S100SpatialObject& dataset)
	{
		DatasetSummary summary;
		summary.fileName = dataset.GetFileName();
		if (auto cell = dynamic_cast<S101Cell*>(&dataset))
		{
			summary.edition = pugi::as_wide(cell->GetEditionNumber());
			summary.updateNumber = cell->GetUpdateNumberW();
			summary.issueDate = cell->GetIssueDateW();
		}

		std::map<std::wstring, TypeCount> features;
		const int featureCount = dataset.GetFeatureCount();
		for (int i = 0; i < featureCount; i++)
		{
			auto feature = dataset.GetFeatureTypeByIndex(i);
			if (!feature)
			{
				continue;
			}
			const std::wstring code = dataset.GetFeatureTypeCodeByID(feature->GetID());
			TypeCount& type = features[code];
			if (type.count == 0)
			{
				type.code = code;
				type.name = typeName(dataset, code, false);
			}
			type.count++;
			summary.features++;
			switch (feature->geometry ? feature->geometry->GetType() : SGeometryType::none)
			{
			case SGeometryType::Point:
			case SGeometryType::MultiPoint:
				type.points++;
				summary.points++;
				break;
			case SGeometryType::Curve:
			case SGeometryType::CompositeCurve:
				type.curves++;
				summary.curves++;
				break;
			case SGeometryType::Surface:
				type.surfaces++;
				summary.surfaces++;
				break;
			default:
				type.noGeometry++;
				summary.noGeometry++;
				break;
			}
		}
		summary.featureTypes = sorted(features);

		std::map<std::wstring, TypeCount> informations;
		const int informationCount = dataset.GetInformationCount();
		for (int i = 0; i < informationCount; i++)
		{
			auto information = dataset.GetInformationTypeByIndex(i);
			if (!information)
			{
				continue;
			}
			const std::wstring code = dataset.GetInformationTypeCodeByID(information->GetID());
			TypeCount& type = informations[code];
			if (type.count == 0)
			{
				type.code = code;
				type.name = typeName(dataset, code, true);
			}
			type.count++;
			summary.informations++;
		}
		summary.informationTypes = sorted(informations);
		return summary;
	}

	std::vector<DatasetSummary> SummariesOf(Layer* layer)
	{
		std::vector<DatasetSummary> summaries;
		const auto add = [&](Layer* from)
		{
			if (!from || !from->IsS100Layer() || from->GetFileType() != S100_FileType::FILE_S_100_VECTOR)
			{
				return;
			}
			if (auto dataset = static_cast<S100Layer*>(from)->GetS100SpatialObject())
			{
				summaries.push_back(SummaryOf(*dataset));
			}
		};

		auto container = layer && !layer->IsS100Layer() ? dynamic_cast<LayerContainer*>(layer->m_spatialObject) : nullptr;
		if (!container)
		{
			add(layer);
			return summaries;
		}
		if (auto inner = container->GetInnerLayers())
		{
			for (Layer* each : inner->layers)
			{
				add(each);
			}
		}
		return summaries;
	}

	DatasetSummary CombinedSummary(const std::vector<DatasetSummary>& summaries, const std::wstring& name)
	{
		if (summaries.size() == 1)
		{
			DatasetSummary one = summaries.front();
			one.fileName = name;
			return one;
		}

		DatasetSummary all;
		all.fileName = name;
		std::map<std::wstring, TypeCount> features;
		std::map<std::wstring, TypeCount> informations;
		for (const DatasetSummary& each : summaries)
		{
			all.features += each.features;
			all.informations += each.informations;
			all.points += each.points;
			all.curves += each.curves;
			all.surfaces += each.surfaces;
			all.noGeometry += each.noGeometry;
			for (const TypeCount& type : each.featureTypes)
			{
				add(features[type.code], type);
			}
			for (const TypeCount& type : each.informationTypes)
			{
				add(informations[type.code], type);
			}
		}
		all.featureTypes = sorted(features);
		all.informationTypes = sorted(informations);
		return all;
	}

	std::wstring SummaryText(const DatasetSummary& summary)
	{
		std::wstring text;
		const auto line = [&text](const std::wstring& name, const std::wstring& value)
		{
			text += name + L" : " + value + L"\n";
		};
		line(L"Dataset", summary.fileName);
		if (!summary.edition.empty())
		{
			line(L"Edition", summary.edition);
		}
		if (!summary.updateNumber.empty())
		{
			line(L"Update", summary.updateNumber);
		}
		if (!summary.issueDate.empty())
		{
			line(L"Issue date", summary.issueDate);
		}
		line(L"Features", std::to_wstring(summary.features) + L" (point " + std::to_wstring(summary.points) + L", curve " + std::to_wstring(summary.curves)
			+ L", surface " + std::to_wstring(summary.surfaces) + L", no geometry " + std::to_wstring(summary.noGeometry) + L")");
		line(L"Information types", std::to_wstring(summary.informations));

		text += L"\n[Feature types]\n";
		for (const TypeCount& type : summary.featureTypes)
		{
			line(type.name, std::to_wstring(type.count));
		}
		if (!summary.informationTypes.empty())
		{
			text += L"\n[Information types]\n";
			for (const TypeCount& type : summary.informationTypes)
			{
				line(type.name, std::to_wstring(type.count));
			}
		}
		return text;
	}
}
