//S101App.cpp
#include "pch.h"
#include "OpenS101.h"

namespace fs = std::filesystem;

S101App::S101App(const std::wstring& settingsFilePath)
    : m_SettingsFilePath(settingsFilePath)
{
    //  GDI+ 초기화
    Gdiplus::GdiplusStartupInput gdiplusStartupInput;
    Gdiplus::GdiplusStartup(&m_gdiplusToken, &gdiplusStartupInput, NULL);

    bool isInit = true;

    if (!InitializeS101Catalogues()) //(S-98 19.1: 여러 버전의 FC, PC)
    {
        isInit = false;
    }

    if (!LoadSettings())
    {
        isInit = false;
    }

    if (!ApplySettings()) 
    {
        isInit = false;
    }

    if (!LoadExchangeCatalogue()) 
    {
        isInit = false;
    }

    if (!SetFeatureTypesOnOff())
    {
        isInit = false;
    }

    m_IsInitS101App = isInit;
}

S101App::~S101App()
{
    if (m_pExchangeCatalogue)      
    {
        delete m_pExchangeCatalogue;
        m_pExchangeCatalogue = nullptr;
    }

    if (gisLib)
    {
        delete gisLib;
        gisLib = nullptr;
    }
    Gdiplus::GdiplusShutdown(m_gdiplusToken);
}

//=================================================================
//  Initialize
//=================================================================

std::wstring S101App::ResolveCataloguePath(const std::wstring& configured) const
{
    if (configured.empty())
    {
        return L"";
    }

    fs::path p(configured);
    if (p.is_absolute())
    {
        return p.wstring();
    }
    return L"";
}

bool S101App::InitializeS101Catalogues() 
{
    if (!gisLib)
    {
        return false; 
    }
    
    CatalogManager* pCatalogManager = gisLib->GetCatalogManager();
    if (pCatalogManager == nullptr)
    {
        return false; 
    }

    //(10.01)
    // 레이어를 추가하면 화면을 그 레이어에 맞춰주는 플래그. 그런데 타일만들땐 자동 화면 맞춤이 절대 필요 없음. 
    // 타일 렌더러는 맵 경계를 RunS101MarineDriver가 직접 정한다.
    // LayerManager.cpp 에서 LayerCount()==0 일 때, 
    // 이 플래그가 켜져있으면 첫 AddLayer가 scaler->SetMap()으로 타일 경계를 덮어쓴다.
    // 나중에 MarineMapS101 프로젝트만 남길 때는 m_isScreenFitEnabled 를 아예 제거해도 될것같다. 
    if (auto* pLayerManager = gisLib->GetLayerManager())
    {
        pLayerManager->m_isScreenFitEnabled = false;
    }

    if (!ENCCommon::LoadPcFcSettings(m_SettingsFilePath))
    {
        return false;
    }

    auto versionText = [](const Version& v) 
    { 
        return std::to_wstring(v.getMajorAsInt()) + L"." + std::to_wstring(v.getMinorAsInt()) + L"." + std::to_wstring(v.getPatchAsInt()); 
    };

    // S-98 19.1: 여러 버전의 FC 와 PC 를 함께 설치한다. 하나가 실패해도 나머지는 설치한다 (실패는 S-98 SSE 128).
    // 설치된 카탈로그 목록과 버전은 사용자가 볼 수 있어야 한다 (S-98 19.1) -> 로그로 남긴다.
    for (const auto& configuredFC : ENCCommon::getFCPathsW())
    {
        const std::wstring fcPath = ResolveCataloguePath(configuredFC);
        FeatureCatalogue* pFc = fcPath.empty() ? nullptr : pCatalogManager->addFC(fcPath);

        OutputDebugStringW((pFc ? L"[S101] Feature Catalogue installed: " + pFc->getProductIdW() + L" " + versionText(pFc->getVersion()) + L" (" + configuredFC + L")\n"
            : L"[S101] SSE 128: Feature Catalogue could not be installed: " + configuredFC + L"\n").c_str());
    }
    for (const auto& configuredPC : ENCCommon::getPCPathsW())
    {
        const std::wstring pcPath = ResolveCataloguePath(configuredPC);
        PortrayalCatalogue* pPc = pcPath.empty() ? nullptr : pCatalogManager->addPC(pcPath);

        OutputDebugStringW((pPc ? L"[S101] Portrayal Catalogue installed: " + pPc->GetProductW() + L" " + versionText(pPc->getVersion()) + L" (" + configuredPC + L")\n"
            : L"[S101] SSE 128: Portrayal Catalogue could not be installed: " + configuredPC + L"\n").c_str());
    }

    return !pCatalogManager->FCs.empty() && !pCatalogManager->PCs.empty();
}

bool S101App::LoadSettings()
{
    std::vector<std::pair<std::string, Portrayal::Context*>> contexts;   
    for (auto* pc : gisLib->GetCatalogManager()->PCs)
    {
        if (pc)
        {
            contexts.emplace_back(pc->GetProduct() + " " + pc->GetVersion(), pc->GetContext()); // "S-101 2.0.0" -> 해당 PC 의 <context>
        }
    }

    if (!ENCCommon::LoadSettings(m_SettingsFilePath, contexts))
    {
        return false;   // 9-10.1: 검사에 실패하면 portrayal 을 하지 않는다
    }

    return true;
}

bool S101App::ApplySettings()
{
    gisLib->ChangeDisplayFont();
    gisLib->GetLayerManager()->ChangeS100ColorPalette((GeoMetryLibrary::ColorTable)ENCCommon::PALETTE);
    return true;
}

bool S101App::LoadExchangeCatalogue()
{
    auto* pLM = gisLib->GetLayerManager();
    auto* pD2 = gisLib->GetD2D1Resources();   // LayerManager::D2는 protected라 엔진 getter를 쓴다

    if (pLM == nullptr || pLM->scaler == nullptr || pD2 == nullptr)
    {
        return false;
    }

    const std::wstring catalogPath = ResolveCataloguePath(ENCCommon::getCatalogPathW());
    if (catalogPath.empty())
    {
        return false;
    }

    // 원본 OpenS100과 동일한 전처리(라디안 투영, 커버리지별 폴리곤/ScaleBand)를 얻으려고 엔진 클래스를 그대로 쓴다.
    // 생성자에 넘긴 parent LayerManager로 비 S-101 제품이 자동 등록된다.
    m_pExchangeCatalogue = new S100ExchangeCatalogue(pLM->scaler, pLM->catalogManager, pD2, pLM);

    if (!m_pExchangeCatalogue->Open(CString(catalogPath.c_str())))
    {
        delete m_pExchangeCatalogue;
        m_pExchangeCatalogue = nullptr;
        return false;
    }

    return !m_pExchangeCatalogue->m_vecInventory.empty();
}

/*===============================================================================
* Set Symbol
===============================================================================*/
bool S101App::SetFeatureTypesOnOff()
{
    return gisLib->GetLayerManager()->SetFeatureTypesOnOff(m_SettingsFilePath);
}

void S101App::OffAllSymbols()
{
    //gisLib->GetLayerManager()->InitFeatureOnOffMap(); 
    gisLib->GetLayerManager()->OffAllSymbols();
}


/*===============================================================================
* 현재 축척에 맞는.000 파일들을 CATALOG.xml의 정보를 사용하여 찾는다. 
===============================================================================*/

// 원본 S100ExchangeCatalogue::DrawFiles와 동일한 선택 로직.
// searchAreaRad는 Scaler 맵 좌표계(라디안)여야 한다.
//GISLibrary / S100Utilities.cpp#L157 - SelectDataCoverages() / algorithm_ScaleBand()
std::vector<std::wstring> S101App::SelectDatasetsForTile(const MBR& searchAreaRad)
{
    std::vector<std::wstring> result;

    if (m_pExchangeCatalogue == nullptr) return result;

    auto* pLM = gisLib->GetLayerManager();
    if (pLM == nullptr || pLM->scaler == nullptr) return result;

    auto items = S100Utilities::SelectDataCoverages( m_pExchangeCatalogue->m_vecInventory, pLM->scaler, searchAreaRad);

    // 한 데이터셋의 여러 커버리지가 동시에 걸리면 같은 파일이 중복으로 나온다.
    std::set<std::wstring> added;
    for (const auto& item : items)
    {
        if (!item) continue;

        std::wstring path((LPCTSTR)item->strFilePath);
        if (added.insert(path).second)
        {
            result.push_back(path);
        }
    }

    return result;
}


/*===============================================================================
*  CATALOG.xml로 찾은 .000 파일을 로드한다. 
===============================================================================*/
bool S101App::Load100File(const std::wstring& filePath)
{
    CString strPath(filePath.c_str());

    if (!gisLib->AddLayer(strPath)) //xml 파일 하나만 로드하는 방법에서는 S101Files.push_back(filePath); 은 필요 없음. 
    {
        return false;
    }
    return true;
}

/*
이번 타일에 필요한 셀만 보이게 하고 나머지는 숨긴다.
S100ExchangeCatalogue::DrawFiles의 레이어 동기화와 같은 역할이나, 재로딩 비용을 피하려고 삭제 대신 On 플래그만 토글한다
*/
bool S101App::SyncVisibleLayers(const std::vector<std::wstring>& filePathsToLoad)
{
    auto* pLM = gisLib->GetLayerManager();
    if (pLM == nullptr) return false;

    ++m_TileTick;   // 타일당 한 번만 올린다

    // 1. 이미 올라온 셀은 사용 시각만 갱신하고, 새 셀만 모은다.
    std::vector<std::wstring> newCells;
    std::unordered_set<std::wstring> queuedNames;
    for (const auto& path : filePathsToLoad)
    {
        if (pLM->IsContainFilePathToLayer(path))
        {
            m_LastUsedTick[path] = m_TileTick;
        }
        else if (queuedNames.insert(std::filesystem::path(path).filename().wstring()).second)
        {
            newCells.push_back(path);   
        }
    }

    // 2. 새 셀 로드 (실패한 셀은 건너뛰고 틱도 기록하지 않는다)
    if (newCells.size() >= LAYER_MULTITHREAD)
    {
        LoadCellsParallel(newCells);
    }
    else if (!newCells.empty())
    {
        LoadCellsSequential(newCells);
    }

    // 3. 레이어 토글
    std::set<std::wstring> wanted(filePathsToLoad.begin(), filePathsToLoad.end());
    bool anyOn = false;
    for (auto* layer : pLM->layers)
    {
        if (layer == nullptr) continue;
        layer->On = (wanted.find(std::wstring(layer->GetLayerPath())) != wanted.end());
        anyOn = anyOn || layer->On;
    }

    // 4. 레이어 정렬 (기존과 동일)
    pLM->layers.sort([](Layer* a, Layer* b)
        {
            return S100Utilities::GetLevel(std::wstring(a->GetLayerPath())) < S100Utilities::GetLevel(std::wstring(b->GetLayerPath()));
        });

    return anyOn;   // 그릴 셀이 하나도 없을 때만 false (흰 타일을 유지하려면 return true)
}

void S101App::LoadCellsSequential(const std::vector<std::wstring>& paths)
{
    for (const auto& path : paths)
    {
        if (Load100File(path))
        {
            m_LastUsedTick[path] = m_TileTick;
        }
        else
        {
            //OutputDebugStringW((L"[S101] load failed: " + path + L"\n").c_str());
        }
    }
}

void S101App::LoadCellsParallel(const std::vector<std::wstring>& paths)
{
    auto* pLM = gisLib->GetLayerManager();

    // 워커 수 = min(셀 수, 코어 수, 상한)
    const size_t numOfCores = (std::max<size_t>)(1, std::thread::hardware_concurrency());
    const size_t workerCount = (std::min)({ paths.size(), numOfCores, MAX_LOAD_WORKERS });


    //std::vector<size_t> order(paths.size());
    //std::iota(order.begin(), order.end(), size_t(0));
    //std::vector<std::uintmax_t> sizes(paths.size(), 0);
    //for (size_t i = 0; i < paths.size(); ++i)
    //{
    //    std::error_code ec;
    //    sizes[i] = std::filesystem::file_size(paths[i], ec);
    //}
    //std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return sizes[a] > sizes[b]; });

    // i는 한 워커만 쓰므로 락이 필요 없고, 소유권은 unique_ptr로 들고 있어서 누수가 없다.
    std::vector<std::unique_ptr<Layer>> created(paths.size());
    std::atomic<size_t> next{ 0 };

    auto work = [&]()
    {
        for (size_t i = next.fetch_add(1); i < paths.size(); i = next.fetch_add(1))
        {
            //const size_t i = order[k];
            try
            {
                created[i].reset(pLM->CreateLayer(CString(paths[i].c_str())));
            }
            catch (...)
            {
                created[i].reset();   // 예외가 스레드 밖으로 나가면 프로세스가 종료된다
            }
        }
    };

    std::vector<std::thread> workers;
    for (size_t t = 0; t < workerCount; ++t)
    {
        try 
        { 
            workers.emplace_back(work); 
        }
        catch (const std::system_error&) { break; }
    }
    if (workers.empty())
    {
        work();   // 스레드를 하나도 못 만들면 메인에서 직접 처리
    }

    for (auto& w : workers) w.join();   // 이 join이 끝나기 전에는 created를 읽지 않는다

    // 등록은 메인 스레드에서 요청 순서대로 (레이어 ID와 순서가 순차 로드와 같아진다)
    for (size_t i = 0; i < paths.size(); ++i)
    {
        if (created[i])
        {
            pLM->AddLayer(created[i].release());
            m_LastUsedTick[paths[i]] = m_TileTick;
        }
        else
        {
            OutputDebugStringW((L"[S101] load failed: " + paths[i] + L"\n").c_str());
        }
    }
}

// LRU 축출
void S101App::LimitLoadedCells(size_t maxLayers)
{
    auto* pLM = gisLib->GetLayerManager();
    if (pLM == nullptr) return;

    while (pLM->layers.size() > maxLayers)
    {
        int victimIndex = -1;
        unsigned long long oldest = ULLONG_MAX;

        int idx = 0;
        for (auto* layer : pLM->layers)
        {
            if (layer != nullptr && layer->On == false)
            {
                auto it = m_LastUsedTick.find(std::wstring(layer->GetLayerPath()));
                const unsigned long long tick = (it == m_LastUsedTick.end()) ? 0ull : it->second;

                if (tick < oldest)
                {
                    oldest = tick;
                    victimIndex = idx;
                }
            }
            ++idx;
        }

        if (victimIndex < 0) break;   // 전부 이번 타일에 쓰이는 중이면 더 줄일 수 없다

        Layer* victim = pLM->GetLayer(victimIndex);
        if (victim == nullptr) break;

        const std::wstring victimPath(victim->GetLayerPath());

        // existLayer 해시맵까지 정리하는 건 index 오버로드뿐이다.
        // DeleteLayer(CString)은 existLayer를 남겨 IsContainFilePathToLayer가 영원히 true가 된다.
        pLM->DeleteLayer(victimIndex);
        m_LastUsedTick.erase(victimPath);
    }
}

/*===============================================================================
*  Generate Tile DIB
*
Layer Manager 업데이트 누락 여부 (스케일과 관련있을 수 있음)
어플리케이션 초기화와 관련된 gisLib의 레이어 데이터들이 MBR을 인식하려면 로딩 후에 ReMBR() 처리가 필요할 수 있다.
위에서 theApp.Load100File로 레이어를 2장 올린 직후에 gisLib->GetLayerManager()->ReMBR(); 등을 한 번씩 하면
좀 더 확실하게 스케일이 풀릴 수 있다. (만약 이미 Load 과정에 있다면 무시해도 되는데 아직 알지 못함)

GenerateTileDIB 는 그림을 그릴 때는 오프셋이 더해진 범위가 아니라 
제일 처음에서 세팅했던 순수 타일 크기(radX, radY)를 그대로 넘겨서 정확한 캔버스 사이즈에 그린다.
===============================================================================*/
bool S101App::GenerateTileDIB(double radXMin, double radYMin, double radXMax, double radYMax, unsigned char* outBsqBuffer)
{
    if (outBsqBuffer == nullptr || gisLib == nullptr)
    {
        return false;
    }

    const int NUM_PIXELS = TILE_SIZE * TILE_SIZE;
    const int BAND_SIZE = NUM_PIXELS;

    int renderHeight = TILE_SIZE;
    int renderWidth = TILE_SIZE;
    if (gisLib->GetLayerManager() && gisLib->GetLayerManager()->scaler)
    {
        Scaler* pScaler = gisLib->GetLayerManager()->scaler;
        renderHeight = (int)(pScaler->syMax - pScaler->syMin); // GetScreenHeight()는 syMax-syMin+1을 반환하지만 WorldToDevice는 syMax-syMin으로 매핑한다.
        renderWidth = (int)(pScaler->sxMax - pScaler->sxMin);  
    }
    if (renderHeight < TILE_SIZE) renderHeight = TILE_SIZE;
    if (renderWidth < TILE_SIZE) renderWidth = TILE_SIZE;

    // ==========================================
    // 2. Off-Screen 렌더링을 위한 메모리 DC와 DIB 생성
    // ==========================================
    HDC hScreenDC = GetDC(NULL);
    HDC hdcMem = CreateCompatibleDC(hScreenDC);
    ReleaseDC(NULL, hScreenDC);

    //비트맵 속성
    BITMAPINFO bmi;
    ZeroMemory(&bmi, sizeof(BITMAPINFO));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biHeight = renderHeight; // Bottom-Up(아래에서 위로 저장)           // -TILE_SIZE; : Top-Down// 음수 = Top-Down. PlanetView는 텍스처 0번 행을 북쪽(latMax)으로 해석한다.
    bmi.bmiHeader.biWidth = renderWidth;
    bmi.bmiHeader.biPlanes = 1;         // Windows GDI에서는 항상 1
    bmi.bmiHeader.biBitCount = 32;      // 한 픽셀
    bmi.bmiHeader.biCompression = BI_RGB;//압축되지 않은 일반 RGB 포맷 형태로 픽셀 데이터를 다루겠다고 지정

    // 비트맵 생성 및 HDC(hdcMem) 와 연결
    void* pDibBits = nullptr; // 비트맵의 실제 픽셀 데이터가 저장될 메모리 시작 주소
    HBITMAP hBitmap = CreateDIBSection(hdcMem, &bmi, DIB_RGB_COLORS, &pDibBits, NULL, 0);
    HBITMAP hOldBitmap = (HBITMAP)SelectObject(hdcMem, hBitmap);  //HBITMAP을 작업용 메모리 HDC(hMemDC)에 넣으면 HDC와 BIP(실제 픽셀의 메모리)가 구조적으로 연결된다. 

    // ==========================================
    // 3. DIB 메모리 배경 그리기 (RGB(255,255,255) 등)
    // ==========================================
    HBRUSH hSolidBrush = CreateSolidBrush(RGB(255, 255, 255));
    RECT rcFill = { 0, 0, renderWidth, renderHeight };
    FillRect(hdcMem, &rcFill, hSolidBrush);
    DeleteObject(hSolidBrush);

    // ==========================================
    // 4. 지도 드로잉(HDC(hdcMem) 를 가지고 그리기) 실행 및 GDI Flush 처리
    // ==========================================
    // 방법 1 : 전체 드로잉
    //gisLib->Draw(hdcMem, 0); 

    // 방법 2 : S100 데이터셋만 그리도록 명시적 호출
    LayerManager* lm = gisLib->GetLayerManager();
    if (lm)
    {
        lm->DrawS100Datasets(hdcMem, 0); 
    }

    // ==========================================
    // 5.해제
    // ==========================================
    GdiFlush();

    // ==========================================
    // 6. 생성된 32비트 BGRA 원본을 복사 
    // ==========================================

    unsigned char* pSrc = static_cast<unsigned char*>(pDibBits);
    int pitch = TILE_SIZE * 4;

    // 중앙 TILE_SIZE x tileH 영역만 잘라 쓴다.
    const int srcPitch = renderWidth * 4;
    const int k = renderWidth / TILE_SIZE;
    const int cropX = (renderWidth - TILE_SIZE) / 2;
    const int tileH = renderHeight / k;
    const int cropY = (renderHeight - tileH) / 2;

    // renderHeight 행을 TILE_SIZE 행으로 "축소"한다. 잘라내기가 아니다.
    double yStep = (double)tileH / (double)TILE_SIZE;

    for (int y = 0; y < TILE_SIZE; ++y)
    {
        double y0f = cropY + y * yStep;
        double y1f = cropY + (y + 1) * yStep;

        int r0 = (int)y0f;
        int r1 = (int)ceil(y1f) - 1;
        if (r0 < 0) r0 = 0;
        if (r1 > renderHeight - 1) r1 = renderHeight - 1;
        if (r1 < r0) r1 = r0;

        unsigned char* pDst = &outBsqBuffer[y * pitch];

        for (int i = 0; i < pitch; i += 4)
        {
            double acc0 = 0.0, acc1 = 0.0, acc2 = 0.0, wsum = 0.0;
            for (int r = r0; r <= r1; ++r)
            {
                double lo = (r > y0f) ? (double)r : y0f;
                double hi = (r + 1 < y1f) ? (double)(r + 1) : y1f;
                double w = hi - lo;
                if (w <= 0.0) continue;

                const unsigned char* pRow = &pSrc[r * srcPitch + cropX * 4];
                acc0 += pRow[i + 0] * w;
                acc1 += pRow[i + 1] * w;
                acc2 += pRow[i + 2] * w;
                wsum += w;
            }
            if (wsum <= 0.0) wsum = 1.0;

            pDst[i + 0] = (unsigned char)(acc0 / wsum);
            pDst[i + 1] = (unsigned char)(acc1 / wsum);
            pDst[i + 2] = (unsigned char)(acc2 / wsum);
            pDst[i + 3] = 255;
        }
    }

    //// ==========================================
    //// 7. (디버깅용 위한 임시코드) 최종 256x256 타일 테두리에 빨간색 선 추가 
    //// ==========================================
    //const int BORDER_THICKNESS = 1; // 테두리 픽셀 두께
    //for (int y = 0; y < TILE_SIZE; ++y)
    //{
    //    for (int x = 0; x < TILE_SIZE; ++x)
    //    {
    //        if (x < BORDER_THICKNESS || x >= TILE_SIZE - BORDER_THICKNESS ||
    //            y < BORDER_THICKNESS || y >= TILE_SIZE - BORDER_THICKNESS)
    //        {
    //            int index = (y * TILE_SIZE + x) * 4;
    //            outBsqBuffer[index + 0] = 0;   // Blue
    //            outBsqBuffer[index + 1] = 0;   // Green
    //            outBsqBuffer[index + 2] = 255; // Red 
    //            outBsqBuffer[index + 3] = 255; // Alpha
    //        }
    //    }
    //}

    // ==========================================
    // 8. 해제
    // ==========================================
    SelectObject(hdcMem, hOldBitmap);
    DeleteObject(hBitmap);
    DeleteDC(hdcMem);

    return true;
}


bool S101App::GenerateTileDIB_TileTest(double radXMin, double radYMin, double radXMax, double radYMax, unsigned char* outBsqBuffer)
{
    if (outBsqBuffer == nullptr || gisLib == nullptr)
    {
        return false;
    }

    const int NUM_PIXELS = TILE_SIZE * TILE_SIZE;
    const int BAND_SIZE = NUM_PIXELS;

    int renderHeight = TILE_SIZE;
    int renderWidth = TILE_SIZE;
    if (gisLib->GetLayerManager() && gisLib->GetLayerManager()->scaler)
    {
        Scaler* pScaler = gisLib->GetLayerManager()->scaler;
        renderHeight = (int)(pScaler->syMax - pScaler->syMin); // GetScreenHeight()는 syMax-syMin+1을 반환하지만 WorldToDevice는 syMax-syMin으로 매핑한다.
        renderWidth = (int)(pScaler->sxMax - pScaler->sxMin);
    }
    if (renderHeight < TILE_SIZE) renderHeight = TILE_SIZE;
    if (renderWidth < TILE_SIZE) renderWidth = TILE_SIZE;

    // ==========================================
    // 2. Off-Screen 렌더링을 위한 메모리 DC와 DIB 생성
    // ==========================================
    HDC hScreenDC = GetDC(NULL);
    HDC hdcMem = CreateCompatibleDC(hScreenDC);
    ReleaseDC(NULL, hScreenDC);

    //비트맵 속성
    BITMAPINFO bmi;
    ZeroMemory(&bmi, sizeof(BITMAPINFO));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biHeight = renderHeight; // Bottom-Up(아래에서 위로 저장)            // -TILE_SIZE; : Top-Down// 음수 = Top-Down. PlanetView는 텍스처 0번 행을 북쪽(latMax)으로 해석한다.
    bmi.bmiHeader.biWidth = renderWidth;
    bmi.bmiHeader.biPlanes = 1;         // Windows GDI에서는 항상 1
    bmi.bmiHeader.biBitCount = 32;      // 한 픽셀
    bmi.bmiHeader.biCompression = BI_RGB;//압축되지 않은 일반 RGB 포맷 형태로 픽셀 데이터를 다루겠다고 지정

    // 비트맵 생성 및 HDC(hdcMem) 와 연결
    void* pDibBits = nullptr; // 비트맵의 실제 픽셀 데이터가 저장될 메모리 시작 주소
    HBITMAP hBitmap = CreateDIBSection(hdcMem, &bmi, DIB_RGB_COLORS, &pDibBits, NULL, 0);
    HBITMAP hOldBitmap = (HBITMAP)SelectObject(hdcMem, hBitmap);  //HBITMAP을 작업용 메모리 HDC(hMemDC)에 넣으면 HDC와 BIP(실제 픽셀의 메모리)가 구조적으로 연결된다. 

    // ==========================================
    // 3. DIB 메모리 배경 그리기 (RGB(255,255,255) 등)
    // ==========================================
    HBRUSH hSolidBrush = CreateSolidBrush(RGB(255, 255, 255));
    RECT rcFill = { 0, 0, renderWidth, renderHeight };
    FillRect(hdcMem, &rcFill, hSolidBrush);
    DeleteObject(hSolidBrush);

    // ==========================================
    // 4. 지도 드로잉(HDC(hdcMem) 를 가지고 그리기) 실행 및 GDI Flush 처리
    // ==========================================
    // 방법 1 : 전체 드로잉
    //gisLib->Draw(hdcMem, 0); 

    // 방법 2 : S100 데이터셋만 그리도록 명시적 호출
    LayerManager* lm = gisLib->GetLayerManager();
    if (lm)
    {
        lm->DrawS100Datasets(hdcMem, 0);
    }

    // ===== 진단용 테스트 X 패턴 추가 =====
    {
        HPEN hPen = CreatePen(PS_SOLID, 1, RGB(255, 0, 0));
        HPEN hOldPen = (HPEN)SelectObject(hdcMem, hPen);

        // GenerateTileDIB는 TILE_SIZE 대신 렌더링 버퍼 크기인 renderWidth/renderHeight를 사용합니다.
        const int W = renderWidth - 1;
        const int H = renderHeight - 1;

        MoveToEx(hdcMem, 0, 0, NULL);           // 타일 테두리
        LineTo(hdcMem, W, 0);
        LineTo(hdcMem, W, H);
        LineTo(hdcMem, 0, H);
        LineTo(hdcMem, 0, 0);

        MoveToEx(hdcMem, 0, 0, NULL);           // 대각선 2개
        LineTo(hdcMem, W, H);
        MoveToEx(hdcMem, W, 0, NULL);
        LineTo(hdcMem, 0, H);

        SelectObject(hdcMem, hOldPen);
        DeleteObject(hPen);
    }
    // =================================================

    // ==========================================
    // 5.해제
    // ==========================================
    GdiFlush();

    // ==========================================
    // 6. 생성된 32비트 BGRA 원본을 복사 
    // ==========================================

    unsigned char* pSrc = static_cast<unsigned char*>(pDibBits);
    int pitch = TILE_SIZE * 4;

    // 중앙 TILE_SIZE x tileH 영역만 잘라 쓴다.
    const int srcPitch = renderWidth * 4;
    const int k = renderWidth / TILE_SIZE;
    const int cropX = (renderWidth - TILE_SIZE) / 2;
    const int tileH = renderHeight / k;
    const int cropY = (renderHeight - tileH) / 2;

    // renderHeight 행을 TILE_SIZE 행으로 "축소"한다. 잘라내기가 아니다.
    double yStep = (double)tileH / (double)TILE_SIZE;

    for (int y = 0; y < TILE_SIZE; ++y)
    {
        double y0f = cropY + y * yStep;
        double y1f = cropY + (y + 1) * yStep;

        int r0 = (int)y0f;
        int r1 = (int)ceil(y1f) - 1;
        if (r0 < 0) r0 = 0;
        if (r1 > renderHeight - 1) r1 = renderHeight - 1;
        if (r1 < r0) r1 = r0;

        unsigned char* pDst = &outBsqBuffer[y * pitch];

        for (int i = 0; i < pitch; i += 4)
        {
            double acc0 = 0.0, acc1 = 0.0, acc2 = 0.0, wsum = 0.0;
            for (int r = r0; r <= r1; ++r)
            {
                double lo = (r > y0f) ? (double)r : y0f;
                double hi = (r + 1 < y1f) ? (double)(r + 1) : y1f;
                double w = hi - lo;
                if (w <= 0.0) continue;

                const unsigned char* pRow = &pSrc[r * srcPitch + cropX * 4];
                acc0 += pRow[i + 0] * w;
                acc1 += pRow[i + 1] * w;
                acc2 += pRow[i + 2] * w;
                wsum += w;
            }
            if (wsum <= 0.0) wsum = 1.0;

            pDst[i + 0] = (unsigned char)(acc0 / wsum);
            pDst[i + 1] = (unsigned char)(acc1 / wsum);
            pDst[i + 2] = (unsigned char)(acc2 / wsum);
            pDst[i + 3] = 255;
        }
    }

    ////// ==========================================
    ////// 7. (디버깅용 위한 임시코드) 최종 256x256 타일 테두리에 빨간색 선 추가 
    ////// ==========================================
    //{
    //    // BGRA 순서. 격자선(파랑)과 구분되도록 빨강.
    //    for (int x = 0; x < TILE_SIZE; ++x)
    //    {
    //        unsigned char* pTop = &outBsqBuffer[0 * pitch + x * 4];
    //        unsigned char* pBot = &outBsqBuffer[(TILE_SIZE - 1) * pitch + x * 4];
    //        pTop[0] = 0; pTop[1] = 0; pTop[2] = 255; pTop[3] = 255;
    //        pBot[0] = 0; pBot[1] = 0; pBot[2] = 255; pBot[3] = 255;
    //    }
    //    for (int y = 0; y < TILE_SIZE; ++y)
    //    {
    //        unsigned char* pL = &outBsqBuffer[y * pitch + 0 * 4];
    //        unsigned char* pR = &outBsqBuffer[y * pitch + (TILE_SIZE - 1) * 4];
    //        pL[0] = 0; pL[1] = 0; pL[2] = 255; pL[3] = 255;
    //        pR[0] = 0; pR[1] = 0; pR[2] = 255; pR[3] = 255;
    //    }
    //}
    //// ==========================================


    // ==========================================
    // 8. 해제
    // ==========================================
    SelectObject(hdcMem, hOldBitmap);
    DeleteObject(hBitmap);
    DeleteDC(hdcMem);

    return true;
}

std::wstring S101App::GetExecutableDirectory()
{
    // 경로를 담을 버퍼 선언 (Windows 최대 경로 길이 제한인 MAX_PATH 사용)
    wchar_t buffer[MAX_PATH] = { 0, };

    GetModuleFileNameW(NULL, buffer, MAX_PATH); // 2. 현재 실행 파일의 전체 경로,파일명 포함 

    // std::filesystem::path를 사용하여 파일 이름을 제외한 부모 디렉터리 경로만 추출
    std::filesystem::path exePath(buffer);
    std::filesystem::path dirPath = exePath.parent_path().parent_path();

    return dirPath.wstring();
}

