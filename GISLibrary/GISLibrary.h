#pragma once
#include "../GeoMetryLibrary/ScreenTypes.h"

#include "LayerManager.h"
#include "S101Creator.h"
#include "CatalogManager.h"

#include "../GeoMetryLibrary/GeoCommonFuc.h"
#include "../GeoMetryLibrary/Scaler.h"


using namespace GISLibrary;

class CGISLibraryApp
{
public:
	CGISLibraryApp();
	virtual ~CGISLibraryApp();

private:
	Scaler* m_pScaler = nullptr;
	CatalogManager* m_pCatalogManager = nullptr;
	LayerManager* m_pLayerManager = nullptr;

public:
	Scaler* GetScaler();
	LayerManager* GetLayerManager();
	CatalogManager* GetCatalogManager();

	bool AddBackgroundLayer(const std::wstring& _filepath);
	bool AddLayer(const std::wstring& _filepath);
	// Draws the view on a frame.
	void Draw(GISLibrary::ViewFrame& frame, int offset = 0);
	void BuildPortrayalCatalogue(Layer* l);
	void S101RebuildPortrayal();
	Layer* GetLayer(int index);


	std::wstring GetLayerName(int index);
	bool IsOn(int index);
	void DeleteLayer(int index);
	void DeleteLayer(const std::wstring& filepath);
	void ReMBR();

	// Changes the chart projection and reads every layer again in it. The view keeps its centre
	// and scale; going to a polar projection from outside that polar region (60 degrees of
	// latitude to the pole), it shows the region, and going to another that does not show where
	// the view is, all that it shows. The transverse Mercator of a kind is that of the UTM zone
	// the view is in; one about another meridian is given as a projection (ChartProjection.h).
	void SetMapProjection(MapProjection value);
	void SetMapProjection(std::shared_ptr<const ChartProjection> value);

	void SetViewMBR(ScreenRect r);

	MBR* GetMBR();
						
	void DeviceToWorld(long sx, long sy, double *mx, double *my, bool rotate = true);
	void WorldToDevice(double mx, double my, long *sx, long *sy, bool rotate = true);

	// setting screen
	void SetScreen(const ScreenRect& rect);
	int GetCenterXScreen();
	int GetCenterYScreen();

	// Map's information shown on the screen.
	void SetMap(double xmin, double ymin, double xmax, double ymax);
	void SetMap(MBR mbr);

	double GetMapWidth();
	double GetMapHeight();

	void GetMap(MBR *mbr);

	// Scale info
	int GetCurrentScale();
	void SetScale(int scale);
	void UpdateScale();

	/*
	** Zoom in & Zoom out.
	** factor : %
	** Example  : If you want to zoom in 20%, insert "20" into the factor.
	*/
	void ZoomIn(double value);
	void ZoomIn(double value, int x, int y);
	void ZoomOut(double value);
	void ZoomOut(double value, int x, int y);
	void AdjustScreenMap();

	// move screen
	// Use it to move as many pixels as you want (not completed)
	void MoveMap(int x, int y);

	// Use to position a desired point (mx, my) at a desired location (sy, sy)
	void MoveMap(int sx, int sy, double mx, double my);

	bool PtInMap(double _x, double _y);

	void ChangeDisplayFont();

	std::wstring GetColorTable();
};