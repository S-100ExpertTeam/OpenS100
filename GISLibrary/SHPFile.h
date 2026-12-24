#pragma once
#include "../GeoMetryLibrary/ScreenTypes.h"
#include "GeometryPainter.h"
#include "SpatialObject.h"

class Geometry;
class Scaler;

class SHPFile :
	public SpatialObject
{
public:
	SHPFile();
	virtual ~SHPFile();

public:
	unsigned int m_nRecords;					// The number of records
	unsigned int m_nShapeType;					// Shape Type
	Geometry **m_pSHPObject;

public:
	/*
	** Description: Read the file and store the data in the layer.
	*/
	bool Open(const std::wstring& _filepath) override;
	bool OpenMetadata(const std::wstring& _filepath) override;

	void Draw(GISLibrary::ViewFrame& frame, Scaler *scaler, double offset = 0) override;
	// The shapes on a renderer of a frame that is open, in the colours of the one who draws.
	// `offset` is in degrees of longitude, as for Draw. With `areas` the records of a polygon
	// shapefile are filled as well as outlined (the land of the background map).
	void DrawOn(s100::render::IRenderer& renderer, Scaler& scaler, double offset, const GISLibrary::GeometryColors& colors = {},
		bool areas = false);

	/*
	** Description: Translate Big Endian and Little Endian into each other.
	*/
	void SwapWord(int _length, void *_pData);
};