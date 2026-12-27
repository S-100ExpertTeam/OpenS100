#include "stdafx.h"
#include "S128Catalogue.h"

#include "../SystemDatabase/ResourceStore.h"
#include "../SystemDatabase/SystemDatabase.h"

#include <pugixml.hpp>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <exception>
#include <string>
#include <vector>

namespace
{
	// The name of an element without its namespace prefix.
	std::string_view LocalName(const pugi::xml_node& node)
	{
		const std::string_view name = node.name();
		const auto colon = name.rfind(':');
		return colon == std::string_view::npos ? name : name.substr(colon + 1);
	}

	pugi::xml_node ChildOf(const pugi::xml_node& node, std::string_view name)
	{
		for (const pugi::xml_node& child : node.children())
		{
			if (LocalName(child) == name)
			{
				return child;
			}
		}
		return {};
	}

	std::string Trimmed(std::string_view text)
	{
		while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())))
		{
			text.remove_prefix(1);
		}
		while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())))
		{
			text.remove_suffix(1);
		}
		return std::string(text);
	}

	std::string TextOf(const pugi::xml_node& node, std::string_view name)
	{
		return Trimmed(ChildOf(node, name).text().get());
	}

	int NumberOf(const pugi::xml_node& node, std::string_view name)
	{
		const std::string text = TextOf(node, name);
		int value = 0;
		for (const char c : text)
		{
			if (!std::isdigit(static_cast<unsigned char>(c)))
			{
				break;
			}
			value = value * 10 + (c - '0');
		}
		return value;
	}

	// "101KR004G3A40.000" names the dataset "101KR004G3A40".
	std::string DatasetNameOf(std::string name)
	{
		if (const auto slash = name.find_last_of("/\\"); slash != std::string::npos)
		{
			name.erase(0, slash + 1);
		}
		if (const auto dot = name.rfind('.'); dot != std::string::npos)
		{
			name.erase(dot);
		}
		return name;
	}

	// The product of an electronic product: the name of its product specification ("S-101"),
	// or else what the name of the dataset starts with ("101...").
	std::string ProductOf(const pugi::xml_node& product, const std::string& datasetName)
	{
		const std::string named = TextOf(ChildOf(product, "productSpecification"), "name");
		std::string digits;
		for (const char c : named)
		{
			if (std::isdigit(static_cast<unsigned char>(c)))
			{
				digits += c;
			}
			else if (!digits.empty())
			{
				break;
			}
		}
		if (digits.empty() && datasetName.size() >= 3
			&& std::all_of(datasetName.begin(), datasetName.begin() + 3, [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }))
		{
			digits = datasetName.substr(0, 3);
		}
		return digits.empty() ? named : "S-" + digits;
	}

	// distributionStatus: 1 Production, 2 Withdrawn; written as the code or as the label.
	bool Withdrawn(const pugi::xml_node& product)
	{
		std::string status = TextOf(product, "distributionStatus");
		std::transform(status.begin(), status.end(), status.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return status == "2" || status == "withdrawn";
	}

	void Collect(const pugi::xml_node& node, const std::string& issueDate, std::vector<s100::sdb::ServiceDataset>& out)
	{
		for (const pugi::xml_node& child : node.children())
		{
			if (child.type() != pugi::node_element)
			{
				continue;
			}
			if (LocalName(child) != "ElectronicProduct")
			{
				Collect(child, issueDate, out);
				continue;
			}
			s100::sdb::ServiceDataset dataset;
			dataset.name = DatasetNameOf(TextOf(child, "datasetName"));
			if (dataset.name.empty())
			{
				continue;
			}
			dataset.product = ProductOf(child, dataset.name);
			dataset.edition = NumberOf(child, "editionNumber");
			dataset.updateNumber = NumberOf(child, "updateNumber");
			dataset.withdrawn = Withdrawn(child);
			dataset.referenceDate = issueDate;
			out.push_back(std::move(dataset));
		}
	}

	std::optional<s100::sdb::UpdateReference> ReferenceOf(const pugi::xml_document& document, std::string_view issueDate)
	{
		const pugi::xml_node root = document.document_element();
		const std::string_view rootName = LocalName(root);
		if (rootName != "Dataset" && rootName != "DataSet")
		{
			return std::nullopt;
		}
		// An S-128 dataset says so in its namespace or in its product identifier.
		bool s128 = false;
		for (const pugi::xml_attribute& attribute : root.attributes())
		{
			s128 = s128 || std::strstr(attribute.value(), "S-128") || std::strstr(attribute.value(), "S128") || std::strstr(attribute.value(), "s128");
		}
		const pugi::xml_node identification = ChildOf(root, "DatasetIdentificationInformation");
		s128 = s128 || TextOf(identification, "productIdentifier").find("128") != std::string::npos;
		if (!s128)
		{
			return std::nullopt;
		}

		s100::sdb::UpdateReference reference;
		reference.issueDate = issueDate.empty() ? TextOf(identification, "datasetReferenceDate") : std::string(issueDate);
		Collect(root, reference.issueDate, reference.datasets);
		return reference;
	}
}

namespace GISLibrary
{
	std::optional<s100::sdb::UpdateReference> ReadS128Reference(std::string_view gml, std::string_view issueDate)
	{
		pugi::xml_document document;
		if (!document.load_buffer(gml.data(), gml.size()))
		{
			return std::nullopt;
		}
		return ReferenceOf(document, issueDate);
	}

	std::optional<s100::sdb::UpdateReference> ReadS128Reference(const std::filesystem::path& file, std::string_view issueDate)
	{
		pugi::xml_document document;
		if (!document.load_file(file.c_str()))
		{
			return std::nullopt;
		}
		return ReferenceOf(document, issueDate);
	}

	std::optional<s100::sdb::UpdateReference> InstalledUpdateReference(const s100::sdb::SystemDatabase& database,
		const s100::sdb::ResourceStore& store)
	{
		std::vector<s100::sdb::UpdateReference> references;
		for (const s100::sdb::DatasetRecord& dataset : database.datasets().all())
		{
			if (dataset.product != "S-128" || dataset.status == s100::sdb::DatasetStatus::Cancelled || dataset.path.empty())
			{
				continue;
			}
			try
			{
				if (auto reference = ReadS128Reference(store.absolute(dataset.path), dataset.issueDate))
				{
					references.push_back(std::move(*reference));
				}
			}
			catch (const std::exception&)
			{
				// A location that is not in the store: nothing to read.
			}
		}
		if (references.empty())
		{
			return std::nullopt;
		}
		return s100::sdb::CombineUpdateReferences(references);
	}
}
