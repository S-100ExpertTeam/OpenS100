#pragma once

#include "GM_OrientableCurve.h"
#include "GM_CurveBoundary.h"
#include "GM_CurveSegment.h"

#include <string>
#include <vector>

namespace GM
{
	class Curve : public OrientableCurve
	{
	public:
		Curve();
		Curve(const Curve& item);
		virtual ~Curve();

	public:
		CurveBoundary boundary;
		std::vector<CurveSegment> segment;

		// The gml:id of the Curve element the positions were read from, kept by every copy of
		// it (an orientable curve, a member of a ring): the curves that have the same one are
		// one curve of the dataset. Empty when the element had none.
		std::string sourceID;

	public:
		GeometryType GetType() override;

		void Add(double x, double y);

		bool IsClosed();
		
		int getPointCount() override;
		double getX(int index) override;
		double getY(int index) override;

		SGeometry* createGeometry();
	};
}