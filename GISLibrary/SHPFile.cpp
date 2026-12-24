#include "stdafx.h"
#include "SHPFile.h"
#include "BinaryFile.h"
#include "GeometryPainter.h"
#include "ViewFrame.h"
#include "../GeoMetryLibrary/ChartProjection.h"

SHPFile::SHPFile(void) : SpatialObject()
{
	m_nRecords = 0;
	m_nShapeType = 0;
	m_pSHPObject = nullptr;
}

SHPFile::~SHPFile(void)
{
	for (unsigned int i = 0; i < m_nRecords; i++) {
		delete m_pSHPObject[i];
	}
	delete[] m_pSHPObject;
}

// Read the file and store the data in the layer.
bool SHPFile::Open(const std::wstring& _filepath)
{
	SetFilePath(_filepath);

	m_FileType = S100_FileType::FILE_Shape;

	s100::io::BinaryFileReader fdSHP, fdSHX;

	// Open the SHP file.
	if (!fdSHP.Open(_filepath))
	{
		//OutputDebugString(_T("SHP File Open Error!"));
		return false;
	}

	// Path of the SHX file: same name, extension swapped.
	const std::wstring ShxFilePath = _filepath.substr(0, _filepath.size() - 3) + L"shx";

	// Open the SHX file.
	if (!fdSHX.Open(ShxFilePath))
	{
		//OutputDebugString(_T("SHX File Open Error!"));
		return false;
	}

	// Find out the number of records.
	int tmp;

	fdSHX.Seek(24);
	fdSHX.Read(&tmp, 4);
	SwapWord(4, &tmp);

	int SHXFileSize = tmp * 2;
	m_nRecords = (SHXFileSize - 100) / 8;
	
	// Get shape type
	fdSHP.Seek(32);
	fdSHP.Read(&m_nShapeType, sizeof(int));

	if (!((m_nShapeType == GEOPOINT) || (m_nShapeType == GEOPOLYLINE) || (m_nShapeType == GEOPOLYGON))) {
		//OutputDebugString(_T("Invalid shape type.\n"));
		return false;
	}

	// Get a MBR
	double tmpMBR;
	fdSHP.Read(&tmpMBR, sizeof(double));
	m_pLayer->m_mbr.xmin = tmpMBR;
	fdSHP.Read(&tmpMBR, sizeof(double));
	m_pLayer->m_mbr.ymin = tmpMBR;
	fdSHP.Read(&tmpMBR, sizeof(double));
	m_pLayer->m_mbr.xmax = tmpMBR;
	fdSHP.Read(&tmpMBR, sizeof(double));
	m_pLayer->m_mbr.ymax = tmpMBR;

	projection(m_pLayer->m_mbr);

	// Get shape data
	switch (m_nShapeType) 
	{
		case GEOPOINT:
		{
			m_pSHPObject = new Geometry*[m_nRecords];

			for (unsigned int i = 0; i < m_nRecords; i++) {
				// Finding the location of the record in SHX.
				int offset;

				fdSHX.Seek(100 + (i * 8));
				fdSHX.Read(&offset, 4);
				SwapWord(4, &offset);
				offset *= 2;

				// Read the record and save it.
				double x, y;

				fdSHP.Seek(offset + 12);
				fdSHP.Read(&x, 8);
				fdSHP.Read(&y, 8);

				projection(x, y);

				m_pSHPObject[i] = new GeoPoint(x, y);
			}

			break;
		}
		case GEOPOLYLINE:
		{
			m_pSHPObject = new Geometry*[m_nRecords];

			for (unsigned int i = 0; i < m_nRecords; i++) {
				m_pSHPObject[i] = new GeoPolyline();

				// Finding the location of the record in SHX.
				int offset;

				fdSHX.Seek(100 + (i * 8));
				fdSHX.Read(&offset, 4);
				SwapWord(4, &offset);
				offset *= 2;
				
				// Read the record and save it.
				// MBR 
				MBR polylineMBR;
				fdSHP.Seek(offset + 12);

				fdSHP.Read(&tmpMBR, sizeof(double));
				polylineMBR.xmin = tmpMBR;
				fdSHP.Read(&tmpMBR, sizeof(double));
				polylineMBR.ymin = tmpMBR;
				fdSHP.Read(&tmpMBR, sizeof(double));
				polylineMBR.xmax = tmpMBR;
				fdSHP.Read(&tmpMBR, sizeof(double));
				polylineMBR.ymax = tmpMBR;
			
				projection(polylineMBR);

				// number of parts.
				int numParts;
				fdSHP.Read(&numParts, sizeof(int));
				
				// number of points.
				int numPoints;
				fdSHP.Read(&numPoints, sizeof(int));

				// array of the part
				int *parts = new int[numParts];

				for (int j = 0; j < numParts; j++) {
					fdSHP.Read(&parts[j], sizeof(int));
				}

				// array of the points
				GeoPoint *points = new GeoPoint[numPoints];

				for (int j = 0; j < numPoints; j++) {
					double x, y;

					fdSHP.Read(&x, sizeof(double));
					fdSHP.Read(&y, sizeof(double));
					
					projection(x, y);

					points[j].SetPoint(x, y);
				}

				((GeoPolyline *)m_pSHPObject[i])->m_mbr = polylineMBR;
				((GeoPolyline *)m_pSHPObject[i])->NumParts = numParts;
				((GeoPolyline *)m_pSHPObject[i])->NumPoints = numPoints;
				((GeoPolyline *)m_pSHPObject[i])->Parts = parts;
				((GeoPolyline *)m_pSHPObject[i])->Points = points;
			}

			break;
		}
		case GEOPOLYGON:
		{
			m_pSHPObject = new Geometry*[m_nRecords];

			for (unsigned int i = 0; i < m_nRecords; i++) {
				m_pSHPObject[i] = new GeoPolyline();

				// Finding the location of the record in SHX.
				int offset;

				fdSHX.Seek(100 + (i * 8));
				fdSHX.Read(&offset, 4);
				SwapWord(4, &offset);
				offset *= 2;
				
				// read recoad then save
				// MBR 
				MBR polygonMBR;
				fdSHP.Seek(offset + 12);

				fdSHP.Read(&tmpMBR, sizeof(double));
				polygonMBR.xmin = tmpMBR;
				fdSHP.Read(&tmpMBR, sizeof(double));
				polygonMBR.ymin = tmpMBR;
				fdSHP.Read(&tmpMBR, sizeof(double));
				polygonMBR.xmax = tmpMBR;
				fdSHP.Read(&tmpMBR, sizeof(double));
				polygonMBR.ymax = tmpMBR;
				
				projection(polygonMBR);

				// num of the parts
				int numParts;
				fdSHP.Read(&numParts, sizeof(int));
				
				// num of the points
				int numPoints;
				fdSHP.Read(&numPoints, sizeof(int));

				// array of the parts
				int *parts = new int[numParts];

				for (int j = 0; j < numParts; j++) {
					fdSHP.Read(&parts[j], sizeof(int));
				}

				// array of the points
				GeoPoint *points = new GeoPoint[numPoints];

				for (int j = 0; j < numPoints; j++) {
					double x, y;

					fdSHP.Read(&x, sizeof(double));
					fdSHP.Read(&y, sizeof(double));

					projection(x, y);

					points[j].SetPoint(x, y);
				}

				((GeoPolyline *)m_pSHPObject[i])->m_mbr = polygonMBR;
				((GeoPolyline *)m_pSHPObject[i])->NumParts = numParts;
				((GeoPolyline *)m_pSHPObject[i])->NumPoints = numPoints;
				((GeoPolyline *)m_pSHPObject[i])->Parts = parts;
				((GeoPolyline *)m_pSHPObject[i])->Points = points;
			}

			break;
		}
	}
	

	return true;
}

bool SHPFile::OpenMetadata(const std::wstring& /*_filepath*/)
{
	return true;
}

void SHPFile::Draw(GISLibrary::ViewFrame& frame, Scaler *scaler, double offset)
{
	if (CurrentProjection().WrapPeriod() == 0 && offset != 0)
	{
		return;
	}
	if (!scaler || !frame.Begin(*scaler))
	{
		return;
	}
	if (auto* renderer = frame.Renderer(nullptr))
	{
		DrawOn(*renderer, *scaler, offset);
	}
	frame.End();
}

void SHPFile::DrawOn(s100::render::IRenderer& renderer, Scaler& scaler, double offset, const GISLibrary::GeometryColors& colors,
	bool areas)
{
	// The world a turn of longitude away (degrees): where the world goes round, x is the
	// longitude in radians. Elsewhere there is no such copy.
	if (CurrentProjection().WrapPeriod() == 0 && offset != 0)
	{
		return;
	}
	offset *= ex;

	// Every area before any edge, so that no area lies over the edge of its neighbour.
	if (areas && m_nShapeType == GEOPOLYGON)
	{
		for (unsigned int i = 0; i < m_nRecords; i++) {
			GISLibrary::FillRings(renderer, *m_pSHPObject[i], scaler, offset, colors.fill);
		}
	}
	for (unsigned int i = 0; i < m_nRecords; i++) {
		GISLibrary::DrawGeometry(renderer, *m_pSHPObject[i], scaler, offset, colors);
	}
}

//transforms Big Endian and Little Endian into each other.
void SHPFile::SwapWord(int _length, void *_pData)
{
	//  odd  _length : You don't have to change the median value of "1".
	//  even  _length : A small value of the index of the median two numbers.
	int center_index = _length / 2;
	unsigned char temp;

	// Byte Ordering Conversion
	for (int i = 0; i < center_index; i++) {
		temp = ((unsigned char *)_pData)[i];
		((unsigned char *)_pData)[i] = ((unsigned char *)_pData)[_length - i - 1];
		((unsigned char *)_pData)[_length - i - 1] = temp;
	}
}