// Whether a curve or a surface overlaps a surface (GISLibrary/SGeometricFuc.h): what the viewer
// asks when it picks the features in a rectangle.
#include <gtest/gtest.h>

#include "../GeoMetryLibrary/GeoPoint.h"
#include "SCurve.h"
#include "SGeometricFuc.h"
#include "SSurface.h"
#include "../GeoMetryLibrary/MBR.h"

namespace
{
	void line(SCurve& curve, double x1, double y1, double x2, double y2)
	{
		curve.Init(2);
		curve.Set(0, x1, y1);
		curve.Set(1, x2, y2);
		curve.SetMBR();
	}
}

TEST(SGeometricFuc, ACurveOfFewerPointsThanTheSurfaceIsReadToItsOwnEnd)
{
	MBR box(0, 0, 10, 10);
	SSurface surface(&box);   // five points

	// Inside the surface, crossing nothing.
	SCurve inside;
	line(inside, 2, 2, 4, 5);
	EXPECT_EQ(SGeometricFuc::overlap(&inside, &surface), 1);

	// Crossing its boundary.
	SCurve crossing;
	line(crossing, 5, 5, 15, 5);
	EXPECT_EQ(SGeometricFuc::overlap(&crossing, &surface), 1);

	// Past a corner: the boxes overlap, the curve and the surface do not.
	SCurve outside;
	line(outside, 8, 14, 14, 8);
	EXPECT_NE(SGeometricFuc::overlap(&outside, &surface), 1);
}

TEST(SGeometricFuc, ASurfaceOverlapsTheOneItHoldsAndTheOneThatHoldsIt)
{
	MBR large(0, 0, 10, 10);
	MBR small(4, 4, 6, 6);
	MBR apart(20, 20, 30, 30);
	SSurface outer(&large);
	SSurface inner(&small);
	SSurface other(&apart);

	EXPECT_EQ(SGeometricFuc::overlap(&inner, &outer), 1);
	EXPECT_EQ(SGeometricFuc::overlap(&outer, &inner), 1);
	EXPECT_NE(SGeometricFuc::overlap(&outer, &other), 1);
}
