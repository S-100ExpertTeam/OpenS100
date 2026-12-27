#pragma once
// What the S-128 datasets (Catalogue of Nautical Products) say the data servers have issued:
// the reference of the ECDIS Update Status Report (S-98 Appendix C).
//
// Of an S-128 dataset only its electronic products are read: the name of each dataset, its
// edition and update number, and whether it is withdrawn. The date of the reference is the
// issue date of the S-128 dataset.
#include "../SystemDatabase/UpdateStatusReport.h"

#include <filesystem>
#include <optional>
#include <string_view>

namespace s100::sdb
{
	class ResourceStore;
	class SystemDatabase;
}

namespace GISLibrary
{
	// The reference of S-128 GML text. `issueDate` is the issue date of the dataset when it is
	// known from elsewhere (the exchange catalogue); when empty it is the dataset reference
	// date of the GML. Nothing when the text is no S-128 dataset.
	[[nodiscard]] std::optional<s100::sdb::UpdateReference> ReadS128Reference(std::string_view gml, std::string_view issueDate = {});
	[[nodiscard]] std::optional<s100::sdb::UpdateReference> ReadS128Reference(const std::filesystem::path& file, std::string_view issueDate = {});

	// The S-128 datasets installed in the System Database, put together. Nothing when none is
	// installed or none can be read.
	[[nodiscard]] std::optional<s100::sdb::UpdateReference> InstalledUpdateReference(const s100::sdb::SystemDatabase& database,
		const s100::sdb::ResourceStore& store);
}
