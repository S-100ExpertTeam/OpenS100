#include "stdafx.h"
#include "PortrayalRenderCache.h"
#include "../GeoMetryLibrary/TextCodec.h"
#include "CatalogManager.h"

#include "../SystemDatabase/ResourceStore.h"
#include "../SystemDatabase/SystemDatabase.h"

#include <algorithm>
#include <memory>

CatalogManager::CatalogManager()
{
}

CatalogManager::~CatalogManager()
{
	for (auto i = FCs.begin(); i != FCs.end(); i++)
	{
		delete (*i);
	}

	for (auto i = PCs.begin(); i != PCs.end(); i++)
	{
		delete (*i);
	}
}

FeatureCatalogue* CatalogManager::addFC(std::string path)
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	return addFC(s100::text::ToWide(path));
}

FeatureCatalogue* CatalogManager::addFC(std::wstring path)
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	auto fc = new FeatureCatalogue();

	if (fc->Read(path))
	{
		FCs.push_back(fc);
		return fc;
	}
	
	delete fc;
	return nullptr;
}

void CatalogManager::addFC(FeatureCatalogue* fc)
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	if (fc) {
		FCs.push_back(fc);
	}
}

PortrayalCatalogue* CatalogManager::addPC(std::string path)
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	return addPC(s100::text::ToWide(path));
}

PortrayalCatalogue* CatalogManager::addPC(std::wstring path)
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	auto pc = new PortrayalCatalogue(GISLibrary::PortrayalRender::NewResourceStore());

	if (pc->Open(path)) {
		// Render caches (SVG geometry, pattern bitmaps) are built by the renderer:
		// GISLibrary::PortrayalRender::Prepare(pc, d2).
		PCs.push_back(pc);
		return pc;
	}

	delete pc;
	return nullptr;
}

void CatalogManager::addPC(PortrayalCatalogue* pc)
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	if (pc) {
		PCs.push_back(pc);
	}
}

FeatureCatalogue* CatalogManager::getFC(std::string productId)
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	loadNewestRegisteredFC(productId);

	std::vector<FeatureCatalogue*> fc;

	for (auto i = FCs.begin(); i != FCs.end(); i++)
	{
		if (productId.compare((*i)->getProductId()) == 0)
		{
			fc.push_back((*i));
		}
	}

	std::sort(fc.begin(), fc.end(), [](FeatureCatalogue* a, FeatureCatalogue* b) {
		return a->getVersion() < b->getVersion();
		});

	if (fc.size() > 0)
	{
		return fc.back();
	}

	return nullptr;
}

FeatureCatalogue* CatalogManager::getFC(std::string productId, Version version) const
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	for (auto i = FCs.begin(); i != FCs.end(); i++)
	{
		if (productId.compare((*i)->getProductId()) == 0 && version == (*i)->getVersion())
		{
			return *i;
		}
	}

	return nullptr;
}

PortrayalCatalogue* CatalogManager::getPC(std::string productId, Version version) const
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	for (auto i = PCs.begin(); i != PCs.end(); i++)
	{
		if (productId.compare((*i)->getProduct()) == 0 && version == (*i)->getVersion())
		{
			return *i;
		}
	}

	//
	return nullptr;
}

PortrayalCatalogue* CatalogManager::getPC(std::string productId)
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	loadNewestRegisteredPC(productId);

	PortrayalCatalogue* bpc = nullptr;
	std::vector<PortrayalCatalogue*> pc;

	for (auto i = PCs.begin(); i != PCs.end(); i++)
	{
		if (productId.compare((*i)->getProduct()) == 0)
		{
			pc.push_back((*i));
		}
		else if ((*i)->getProduct().compare("S-100") == 0)
		{
			bpc = (*i);
		}
	}

	std::sort(pc.begin(), pc.end(), [](PortrayalCatalogue* a, PortrayalCatalogue* b) {
		return a->getVersion() < b->getVersion();
		});

	if (pc.size() > 0)
	{
		return pc.back();
	}

	if (bpc)
	{
		return bpc;
	}

	return nullptr;
}

FeatureCatalogue* CatalogManager::getFC(int productId)
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	auto product = "S-" + std::to_string(productId);
	return getFC(product);
}

FeatureCatalogue* CatalogManager::getFC(int productId, Version version) const
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	auto product = "S-" + std::to_string(productId);
	return getFC(product, version);
}

PortrayalCatalogue* CatalogManager::getPC(int productId)
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	auto product = "S-" + std::to_string(productId);
	return getPC(product);
}

PortrayalCatalogue* CatalogManager::getPC(int productId, Version version) const
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	auto product = "S-" + std::to_string(productId);
	return getPC(product, version);
}

const std::set<std::string> CatalogManager::getFcProductList()
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	std::set<std::string> result;

	for (auto i = FCs.begin(); i != FCs.end(); i++) {
		auto productId = (*i)->getProductId();
		result.insert(productId);
	}

	return result;
}

const std::set<std::string> CatalogManager::getPcProductList()
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	std::set<std::string> result;

	for (auto i = PCs.begin(); i != PCs.end(); i++) {
		auto productId = (*i)->getProduct();
		result.insert(productId);
	}

	return result;
}

// --- installed catalogues, read on first use -----------------------------------------------

std::size_t CatalogManager::indexOf(const std::vector<s100::sdb::CatalogueRecord>& records, const s100::sdb::CatalogueRecord& record)
{
	const auto found = std::find_if(records.begin(), records.end(), [&](const s100::sdb::CatalogueRecord& known) {
		return s100::sdb::productFromIdentifier(known.product) == s100::sdb::productFromIdentifier(record.product)
			&& s100::sdb::compareVersions(known.version, record.version) == 0;
	});
	return static_cast<std::size_t>(found - records.begin());
}

void CatalogManager::registerFeatureCatalogue(const s100::sdb::CatalogueRecord& record, const std::filesystem::path& file)
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	const std::size_t index = indexOf(registeredFCRecords, record);
	if (index < registeredFCRecords.size())
	{
		// The same file as before keeps what was loaded from it.
		if (registeredFCs[index].file != file || registeredFCRecords[index].sha256 != record.sha256)
		{
			registeredFCs[index] = Registration{ file };
		}
		registeredFCRecords[index] = record;
		return;
	}
	registeredFCRecords.push_back(record);
	registeredFCs.push_back(Registration{ file });
}

void CatalogManager::registerPortrayalCatalogue(const s100::sdb::CatalogueRecord& record, const std::filesystem::path& file)
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	const std::size_t index = indexOf(registeredPCRecords, record);
	if (index < registeredPCRecords.size())
	{
		// The same folder as before keeps what was loaded from it.
		if (registeredPCs[index].file != file || registeredPCRecords[index].sha256 != record.sha256)
		{
			registeredPCs[index] = Registration{ file };
		}
		registeredPCRecords[index] = record;
		return;
	}
	registeredPCRecords.push_back(record);
	registeredPCs.push_back(Registration{ file });
}

void CatalogManager::keepShipped(std::vector<Shipped>& shipped, const s100::sdb::CatalogueRecord& record, const std::filesystem::path& file)
{
	const auto found = std::find_if(shipped.begin(), shipped.end(), [&](const Shipped& known) {
		return s100::sdb::productFromIdentifier(known.record.product) == s100::sdb::productFromIdentifier(record.product)
			&& s100::sdb::compareVersions(known.record.version, record.version) == 0;
	});
	if (found != shipped.end())
	{
		*found = Shipped{ record, file };
	}
	else
	{
		shipped.push_back(Shipped{ record, file });
	}
}

void CatalogManager::registerShippedFeatureCatalogue(const s100::sdb::CatalogueRecord& record, const std::filesystem::path& file)
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	keepShipped(shippedFCs, record, file);
	// A catalogue of this product and version that is registered already (an installed one)
	// stays the one in use.
	if (indexOf(registeredFCRecords, record) == registeredFCRecords.size())
	{
		registerFeatureCatalogue(record, file);
	}
}

void CatalogManager::registerShippedPortrayalCatalogue(const s100::sdb::CatalogueRecord& record, const std::filesystem::path& file)
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	keepShipped(shippedPCs, record, file);
	if (indexOf(registeredPCRecords, record) == registeredPCRecords.size())
	{
		registerPortrayalCatalogue(record, file);
	}
}

void CatalogManager::registerInstalled(const s100::sdb::SystemDatabase& database, const s100::sdb::ResourceStore& store)
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	const auto featureCatalogues = database.featureCatalogues().all();
	const auto portrayalCatalogues = database.portrayalCatalogues().all();

	// Registrations of catalogues no longer installed go (what was loaded from them stays loaded
	// for the layers that use it).
	const auto installed = [](const std::vector<s100::sdb::CatalogueRecord>& records, const s100::sdb::CatalogueRecord& record) {
		return indexOf(records, record) < records.size();
	};
	const auto isShipped = [](const std::vector<Shipped>& shipped, const s100::sdb::CatalogueRecord& record) {
		return std::any_of(shipped.begin(), shipped.end(), [&](const Shipped& known) {
			return s100::sdb::productFromIdentifier(known.record.product) == s100::sdb::productFromIdentifier(record.product)
				&& s100::sdb::compareVersions(known.record.version, record.version) == 0;
		});
	};
	for (std::size_t i = registeredFCRecords.size(); i-- > 0;)
	{
		if (!installed(featureCatalogues, registeredFCRecords[i]) && !isShipped(shippedFCs, registeredFCRecords[i]))
		{
			registeredFCRecords.erase(registeredFCRecords.begin() + static_cast<std::ptrdiff_t>(i));
			registeredFCs.erase(registeredFCs.begin() + static_cast<std::ptrdiff_t>(i));
		}
	}
	for (std::size_t i = registeredPCRecords.size(); i-- > 0;)
	{
		if (!installed(portrayalCatalogues, registeredPCRecords[i]) && !isShipped(shippedPCs, registeredPCRecords[i]))
		{
			registeredPCRecords.erase(registeredPCRecords.begin() + static_cast<std::ptrdiff_t>(i));
			registeredPCs.erase(registeredPCs.begin() + static_cast<std::ptrdiff_t>(i));
		}
	}

	for (const auto& record : featureCatalogues)
	{
		registerFeatureCatalogue(record, store.absolute(record.path));
	}
	for (const auto& record : portrayalCatalogues)
	{
		registerPortrayalCatalogue(record, store.absolute(record.path));
	}

	// A shipped catalogue whose installed twin is gone is the one in use again.
	for (const auto& shipped : shippedFCs)
	{
		if (!installed(featureCatalogues, shipped.record))
		{
			registerFeatureCatalogue(shipped.record, shipped.file);
		}
	}
	for (const auto& shipped : shippedPCs)
	{
		if (!installed(portrayalCatalogues, shipped.record))
		{
			registerPortrayalCatalogue(shipped.record, shipped.file);
		}
	}
}

void CatalogManager::clearRegistrations()
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	registeredFCRecords.clear();
	registeredFCs.clear();
	registeredPCRecords.clear();
	registeredPCs.clear();
	shippedFCs.clear();
	shippedPCs.clear();
}

FeatureCatalogue* CatalogManager::loadRegisteredFC(std::size_t index)
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	Registration& registration = registeredFCs[index];
	if (!registration.loaded && !registration.failed)
	{
		auto fc = std::make_unique<FeatureCatalogue>();
		if (fc->Read(registration.file.wstring()))
		{
			registration.loaded = fc.get();
			FCs.push_back(fc.release());
		}
		else
		{
			registration.failed = true;
		}
	}
	return static_cast<FeatureCatalogue*>(registration.loaded);
}

PortrayalCatalogue* CatalogManager::loadRegisteredPC(std::size_t index)
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	Registration& registration = registeredPCs[index];
	if (!registration.loaded && !registration.failed)
	{
		auto pc = std::make_unique<PortrayalCatalogue>(GISLibrary::PortrayalRender::NewResourceStore());
		if (pc->Open(registration.file.wstring()))
		{
			registration.loaded = pc.get();
			PCs.push_back(pc.release());
			if (onPortrayalLoaded)
			{
				onPortrayalLoaded(static_cast<PortrayalCatalogue*>(registration.loaded));
			}
		}
		else
		{
			registration.failed = true;
		}
	}
	return static_cast<PortrayalCatalogue*>(registration.loaded);
}

void CatalogManager::loadNewestRegisteredFC(std::string_view product)
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	const auto resolution = s100::sdb::resolveCatalogue(product, "", registeredFCRecords);
	if (resolution.catalogue)
	{
		(void)loadRegisteredFC(indexOf(registeredFCRecords, *resolution.catalogue));
	}
}

void CatalogManager::loadNewestRegisteredPC(std::string_view product)
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	const auto resolution = s100::sdb::resolveCatalogue(product, "", registeredPCRecords);
	if (resolution.catalogue)
	{
		(void)loadRegisteredPC(indexOf(registeredPCRecords, *resolution.catalogue));
	}
}

CatalogManager::Resolution CatalogManager::resolve(std::string_view product, std::string_view version)
{
	const std::lock_guard<std::recursive_mutex> lock(mutex_);
	Resolution resolution;
	resolution.feature = s100::sdb::resolveCatalogue(product, version, registeredFCRecords);
	if (resolution.feature.catalogue)
	{
		resolution.fc = loadRegisteredFC(indexOf(registeredFCRecords, *resolution.feature.catalogue));
		if (!resolution.fc)
		{
			resolution.feature.match = s100::sdb::CatalogueMatch::Unresolved;
		}
	}
	resolution.portrayal = s100::sdb::resolveCatalogue(product, version, registeredPCRecords);
	if (resolution.portrayal.catalogue)
	{
		resolution.pc = loadRegisteredPC(indexOf(registeredPCRecords, *resolution.portrayal.catalogue));
		if (!resolution.pc)
		{
			resolution.portrayal.match = s100::sdb::CatalogueMatch::Unresolved;
		}
	}
	return resolution;
}
