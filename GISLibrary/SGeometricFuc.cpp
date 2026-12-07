#include "stdafx.h"
#include "SGeometricFuc.h"

#include <utility>

int SGeometricFuc::overlap(SAbstractCurve* objPoly, SSurface* comPoly)
{
	if (objPoly->GetType() == SGeometryType::Curve) {
		auto curve = (SCurve*)objPoly;
		return overlap(curve, comPoly);
	}
	else if (objPoly->GetType() == SGeometryType::CompositeCurve) {
		auto curve = (SCompositeCurve*)objPoly;
		return overlap(curve, comPoly);
	}

	return -1;
}

int SGeometricFuc::overlap(SCurve *objPoly, SSurface *comPoly)
{
	int ret = -1;

	if (!MBR::CheckOverlap(objPoly->m_mbr, comPoly->m_mbr))
	{
		return ret;
	}

	int i = 0, j = 0;
	for (i = 0; i < objPoly->m_numPoints - 1 && ret != 1; i++)
	{
		for (j = 0; j < comPoly->getNumPoint() - 1 && ret != 1; j++)
		{

			ret = GeometricFuc::intersect_ccw(objPoly->m_pPoints[i].x, objPoly->m_pPoints[i].y, objPoly->m_pPoints[i + 1].x, objPoly->m_pPoints[i + 1].y,
				comPoly->m_pPoints[j].x, comPoly->m_pPoints[j].y, comPoly->m_pPoints[j + 1].x, comPoly->m_pPoints[j + 1].y);
		}
	}

	// No segment crosses the boundary: the curve overlaps when one of its own points is inside.
	if (ret <= 0)
	{
		for (j = 0; j < objPoly->m_numPoints && ret <= 0; j++)
		{
			ret = inside(objPoly->m_pPoints[j].x, objPoly->m_pPoints[j].y, comPoly);
		}
	}

	return ret;
}

int SGeometricFuc::overlap(SCompositeCurve *objPoly, SSurface *comPoly)
{
	int ret = -1;

	if (!MBR::CheckOverlap(objPoly->m_mbr, comPoly->m_mbr))
	{
		return ret;
	}

	int curveCnt = objPoly->GetCurveCount();
	for (int i = 0; i < curveCnt; i++)
	{
		auto c = objPoly->GetCurve(i);

		int fret = overlap(c, comPoly);

		if (fret != -1)
		{
			ret = fret;
		}
	}
	
	return ret;
}

int SGeometricFuc::overlap(SSurface *objPoly, SSurface *comPoly)
{
	int ret = -1;

	if (!MBR::CheckOverlap(objPoly->m_mbr, comPoly->m_mbr))
	{
		return ret;
	}

	int i = 0, j = 0;
	for (i = 0; i < objPoly->getNumPoint() - 1 && ret != 1; i++)
	{
		for (j = 0; j < comPoly->getNumPoint() - 1 && ret != 1; j++)
		{
			ret = GeometricFuc::intersect_ccw(objPoly->m_pPoints[i].x, objPoly->m_pPoints[i].y, objPoly->m_pPoints[i + 1].x, objPoly->m_pPoints[i + 1].y,
				comPoly->m_pPoints[j].x, comPoly->m_pPoints[j].y, comPoly->m_pPoints[j + 1].x, comPoly->m_pPoints[j + 1].y);
		}
	}

	// No segments cross: the surfaces overlap when one holds the other, either way round.
	if (ret <= 0)
	{
		for (i = 0; i < objPoly->getNumPoint() && ret <= 0; i++)
		{
			ret = inside(objPoly->m_pPoints[i].x, objPoly->m_pPoints[i].y, comPoly);
		}
	}
	if (ret <= 0)
	{
		for (j = 0; j < comPoly->getNumPoint() && ret <= 0; j++)
		{
			ret = inside(comPoly->m_pPoints[j].x, comPoly->m_pPoints[j].y, objPoly);
		}
	}

	return ret;
}

int SGeometricFuc::overlap(double p1x, double p1y, SCurve *comPoly)
{
	int r341;

	int ret = -1;

	MBR p_mbr;
	p_mbr.xmax = p1x;
	p_mbr.xmin = p1x;
	p_mbr.ymax = p1y;
	p_mbr.ymin = p1y;
	if (!MBR::CheckOverlap(p_mbr, comPoly->m_mbr))
	{
		return ret;
	}

	int j = 0;


	for (j = 0; j < comPoly->m_numPoints - 1 && ret != 1; j++)
	{
		double p3x = comPoly->m_pPoints[j].x;
		double p3y = comPoly->m_pPoints[j].y;
		double p4x = comPoly->m_pPoints[j + 1].x;
		double p4y = comPoly->m_pPoints[j + 1].y;

		if (p3x > p4x)
		{
			std::swap(p3x, p4x);
			std::swap(p3y, p4y);
		}

		r341 = GeometricFuc::ccw(p3x, p3y, p4x, p4y, p1x, p1y);

		if (r341 == 0) // If a point is inside the line segment or extension in the direction of the line segment progression,
		{
			if ((p3x == p1x && p3y == p1y)
				|| (p4x == p1x && p4y == p1y))
			{
				ret = 1;
			}
			else if (p3x <= p1x && p1x <= p4x && (std::min)(p3y, p4y) <= p1y && (std::max)(p3y, p4y) >= p1y)
			{
				ret = 1;
			}
		}
	}

	return ret;
}

int SGeometricFuc::overlap(SPoint *objPoint, SCurve *comPoly)
{
	int ret = -1;

	if (overlap(objPoint->x, objPoint->y, comPoly) == 1)
	{
		ret = 1;
	}

	return ret;
}

int SGeometricFuc::inside(SPoint *point, SSurface *poly)
{
	return inside(point->x, point->y, poly);
}

//  -1 : outside
//  1 : inside
int SGeometricFuc::inside(double x, double y, SSurface *poly)
{
	if (poly == NULL)
		return -1;
	int i;
	int count = 0;
	int ic;
	count = 0;

	int lastExteriorIdx = poly->getLastPointIndexOfExterior();

	int obj2PartIndex = 0;

	int entryIc = -1;


	for (i = 0; i < poly->getNumPoint() - 1; i++)
	{
		if (poly->GetNumPart() > obj2PartIndex + 1)
		{
			if (poly->getPart(obj2PartIndex + 1) == i + 1)
			{
				obj2PartIndex++;
				continue;
			}
		}

		double max_px = (std::max)((std::max)(poly->m_pPoints[i].x, poly->m_pPoints[i + 1].x) + 1, x + 1);

		ic = GeometricFuc::intersect_ccw(x, y, max_px, y, poly->m_pPoints[i].x, poly->m_pPoints[i].y, poly->m_pPoints[i + 1].x, poly->m_pPoints[i + 1].y);

		if (ic == -1)
		{
		}
		if (ic == 0)
		{
			if (x > (std::min)(poly->m_pPoints[i].x, poly->m_pPoints[i + 1].x))
			{
				count = 0;
				break;
			}
		}
		else if (ic == 1)
		{
			count++;
		}
		else if (ic >= 20 || ic == 12)
		{
			count = 0;
			break;
		}
		else if (ic == 10) // counterclockwise (in/out)
		{
			if (entryIc == 11)
			{
				count++;
				entryIc = -1;
			}
			else if (lastExteriorIdx < i)
			{
				entryIc = ic;
			}
			else
				entryIc = ic;
		}
		else if (ic == 11) // clockwise (in/out)
		{
			if (entryIc == 10)
			{
				count++;
				entryIc = -1;
			}
			else if (lastExteriorIdx < i)
			{
				entryIc = ic;
			}
			else
				entryIc = ic;
		}
	}
	if (count & 1)
		return 1;
	else
		return -1;
}

double SGeometricFuc::GetAngle(LongPoint _p1, LongPoint _p2)
{
	return GetAngle(_p1.x, _p1.y, _p2.x, _p2.y);
}

double SGeometricFuc::GetAngle(double p1x, double p1y, double p2x, double p2y)
{
	double x = p2x - p1x;
	double y = p2y - p1y;

	double d = sqrt(((double)(x)* x) + (y * y));
	double temp = x / d;

	if (y < 0)
	{
		return (acos(-1.0) * 2) - acos(temp);
	}

	return acos(temp);
}