#include "stdafx.h" 

#include "CatalogManager.h" 

#include "GISLibrary.h" 

 

#include "../LibMFCUtil/LibMFCUtil.h" 

 

#include <algorithm> 

 

CatalogManager::CatalogManager(D2D1Resources* d2d1) 

{ 

D2 = d2d1; 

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

return addFC(LibMFCUtil::StringToWString(path)); 

} 

 

FeatureCatalogue* CatalogManager::addFC(std::wstring path) 

{ 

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

if (fc)  

{ 

FCs.push_back(fc); 

} 

} 

 

PortrayalCatalogue* CatalogManager::addPC(std::string path) 

{ 

return addPC(LibMFCUtil::StringToWString(path)); 

} 

 

PortrayalCatalogue* CatalogManager::addPC(std::wstring path) 

{ 

auto pc = new PortrayalCatalogue(); 

 

if (pc->Open(path))  

{ 

if (pc && D2)  

{ 

pc->CreateSVGD2Geometry(D2->pD2Factory); 

pc->CreatePatternImages(D2->pD2Factory, D2->pImagingFactory, D2->D2D1StrokeStyleGroup.at(0)); 

pc->CreateLineImages(D2->pD2Factory, D2->pImagingFactory, D2->D2D1StrokeStyleGroup.at(0)); 

} 

 

PCs.push_back(pc); 

return pc; 

} 

 

delete pc; 

return nullptr; 

} 

 

void CatalogManager::addPC(PortrayalCatalogue* pc) 

{ 

if (pc)  

{ 

PCs.push_back(pc); 

} 

} 

 

FeatureCatalogue* CatalogManager::getFC(std::string productId) const 

{ 

std::vector<FeatureCatalogue*> fc; 

 

for (auto i = FCs.begin(); i != FCs.end(); i++) 

{ 

if (productId.compare((*i)->getProductId()) == 0) 

{ 

fc.push_back((*i)); 

} 

} 

 

std::sort(fc.begin(), fc.end(), [](FeatureCatalogue* a, FeatureCatalogue* b)  

{ 

return a->getVersion() < b->getVersion(); 

}); 

 

if (fc.size() > 0) 

{ 

return fc.back(); 

} 

 

return nullptr; 

} 

 

// S-98 19.2 (S-98 Annex A 9.1): 데이터셋과 카탈로그, FC 와 PC 는 Edition 과 Revision 이 같으면 호환된다. Clarification 은 달라도 된다. 

static bool IsCompatibleVersion(const Version& dataset, const Version& catalogue) 

{ 

return dataset.getMajorAsInt() == catalogue.getMajorAsInt() 

&& dataset.getMinorAsInt() == catalogue.getMinorAsInt(); 

} 

 

// 데이터셋 version (DSID PRED) 과 호환되는 FC. 여럿이면 Clarification 이 가장 높은 것 (S-98 19.2). 없으면 nullptr (S-98 SSE 131, 133) 

FeatureCatalogue* CatalogManager::getFC(std::string productId, Version version) const 

{ 

FeatureCatalogue* best = nullptr; 

for (auto* fc : FCs) 

{ 

if (fc == nullptr || productId.compare(fc->getProductId()) != 0 || !IsCompatibleVersion(version, fc->getVersion())) 

{ 

continue; 

} 

if (best == nullptr || best->getVersion() < fc->getVersion()) 

{ 

best = fc; 

} 

} 

return best; 

} 

 

// 데이터셋 version (DSID PRED) 과 호환되는 PC. 여럿이면 Clarification 이 가장 높은 것 (S-98 19.2). 없으면 nullptr (S-98 SSE 131, 133) 

PortrayalCatalogue* CatalogManager::getPC(std::string productId, Version version) const 

{ 

PortrayalCatalogue* best = nullptr; 

for (auto* pc : PCs) 

{ 

if (pc == nullptr || productId.compare(pc->getProduct()) != 0 || !IsCompatibleVersion(version, pc->getVersion())) 

{ 

continue; 

} 

if (best == nullptr || best->getVersion() < pc->getVersion()) 

{ 

best = pc; 

} 

} 

return best; 

} 

 

PortrayalCatalogue* CatalogManager::getPC(std::string productId) const 

{ 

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

 

FeatureCatalogue* CatalogManager::getFC(int productId) const 

{ 

auto product = "S-" + std::to_string(productId); 

return getFC(product); 

} 

 

FeatureCatalogue* CatalogManager::getFC(int productId, Version version) const 

{ 

auto product = "S-" + std::to_string(productId); 

return getFC(product, version); 

} 

 

PortrayalCatalogue* CatalogManager::getPC(int productId) const 

{ 

auto product = "S-" + std::to_string(productId); 

return getPC(product); 

} 

 

PortrayalCatalogue* CatalogManager::getPC(int productId, Version version) const 

{ 

auto product = "S-" + std::to_string(productId); 

return getPC(product, version); 

} 

 

void CatalogManager::ChangeColorPallete(std::string paletteName, ID2D1Factory1* d2Factory, IWICImagingFactory* imageFactory, ID2D1StrokeStyle1* stroke) 

{ 

for (auto i = PCs.begin(); i != PCs.end(); i++) 

{ 

(*i)->ChangePalette(paletteName, d2Factory, imageFactory, stroke); 

} 

} 

 

void CatalogManager::ChangeColorPallete(std::wstring paletteName, ID2D1Factory1* d2Factory, IWICImagingFactory* imageFactory, ID2D1StrokeStyle1* stroke) 

{ 

ChangeColorPallete(pugi::as_utf8(paletteName), d2Factory, imageFactory, stroke); 

} 

 

const std::set<std::string> CatalogManager::getFcProductList() 

{ 

std::set<std::string> result; 

 

for (auto i = FCs.begin(); i != FCs.end(); i++) { 

auto productId = (*i)->getProductId(); 

result.insert(productId); 

} 

 

return result; 

} 

 

const std::set<std::string> CatalogManager::getPcProductList() 

{ 

std::set<std::string> result; 

 

for (auto i = PCs.begin(); i != PCs.end(); i++) { 

auto productId = (*i)->getProduct(); 

result.insert(productId); 

} 

 

return result; 

} 
