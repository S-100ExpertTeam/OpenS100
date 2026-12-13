#include "stdafx.h"
#include "GeoCommonFuc.h"
#include "ChartProjection.h"
#include "MBR.h"
#include "ENCCommon.h"

#include <algorithm>
#include <cmath>

namespace
{
	// About 96 dots an inch.
	double dotsPerCM = 38.0;

	// The projection of the chart: Mercator until another is set.
	std::shared_ptr<const ChartProjection>& current()
	{
		static std::shared_ptr<const ChartProjection> projection = MakeMercatorProjection();
		return projection;
	}
}

double GetDotsPerCM()
{
	return dotsPerCM;
}

void SetDotsPerCM(double value)
{
	if (value > 0.0)
	{
		dotsPerCM = value;
	}
}

void SetMapProjection(MapProjection value)
{
	if (value != current()->Kind())
	{
		current() = MakeProjection(value);
	}
}

void SetMapProjection(std::shared_ptr<const ChartProjection> value)
{
	if (value)
	{
		current() = std::move(value);
	}
}

MapProjection GetMapProjection()
{
	return current()->Kind();
}

const ChartProjection& CurrentProjection()
{
	return *current();
}

std::shared_ptr<const ChartProjection> GetChartProjection()
{
	return current();
}

bool IsPolarProjection()
{
	return current()->IsPolar();
}

MBR ProjectionLimits()
{
	return current()->Limits();
}

double NorthAngle(double x, double y)
{
	return current()->NorthAngle(x, y);
}

double ProjectionScaleFactor(double x, double y)
{
	return current()->ScaleFactor(x, y);
}

std::vector<std::pair<double, double>> RhumbLinePointsBetween(double longitude1, double latitude1, double longitude2, double latitude2)
{
	std::vector<std::pair<double, double>> points;
	constexpr double step = 2.0;
	const double turn = longitude2 - longitude1;
	const ChartProjection& chart = *current();
	if (chart.DrawsRhumbLinesStraight() || std::fabs(turn) > 180.0)
	{
		return points;
	}
	// About a pole a meridian is straight, and only the turn about the pole bends a segment.
	const double span = chart.IsPolar() ? std::fabs(turn) : (std::max)(std::fabs(turn), std::fabs(latitude2 - latitude1));
	if (span <= step)
	{
		return points;
	}
	// A rhumb line is straight in Mercator's northing.
	const auto northing = [](double latitude) {
		return std::log(std::tan((45.0 + std::clamp(latitude, -89.99, 89.99) / 2.0) * ex));
	};
	const int parts = static_cast<int>(std::ceil(span / step));
	for (int part = 1; part < parts; part++)
	{
		const double t = static_cast<double>(part) / parts;
		const double latitude = latitude1 == latitude2 ? latitude1
			: (2.0 * std::atan(std::exp(northing(latitude1) + (northing(latitude2) - northing(latitude1)) * t)) * (180.0 / M_PI) - 90.0);
		points.emplace_back(longitude1 + turn * t, latitude);
	}
	return points;
}

void projection(double &x, double &y)
{
	current()->Forward(x, y);
}


void projection(float &x, float &y)
{
	double _x = x;
	double _y = y;
	projection(_x, _y);
	x = (float)_x;
	y = (float)_y;
}


void projection(MBR& mbr)
{
	current()->ForwardBox(mbr);
}


void inverseProjection(double& x, double& y)
{
	current()->Inverse(x, y);
}


void inverseProjection(MBR& mbr)
{
	current()->InverseBox(mbr);
}


unsigned getClippingLocation(const MBR *mbr, const double &x, const double &y)
{
	if(mbr == NULL)
		return 0;

	unsigned loc = 0;
	if(x < mbr->xmin)
	{
		if(y < mbr->ymin)
		{
			loc = 1;
		}
		else if(y > mbr->ymin && y < mbr->ymax)
		{
			loc = 4;
		}
		else if(y > mbr->ymax)
		{
			loc = 7;
		}
	}
	else if(x > mbr->xmin && x < mbr->xmax)
	{
		if(y < mbr->ymin)
		{
			loc = 2;
		}
		else if(y > mbr->ymax)
		{
			loc = 8;
		}
	}
	else if(x > mbr->xmax)
	{
		if(y < mbr->ymin)
		{
			loc = 3;
		}
		else if(y > mbr->ymin && y < mbr->ymax)
		{
			loc = 6;
		}
		else if(y > mbr->ymax)
		{
			loc = 9;
		}
	}
	return loc;
}