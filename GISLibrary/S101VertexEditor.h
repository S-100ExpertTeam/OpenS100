#pragma once

#include <optional>
#include <vector>

class S101Cell;
class R_FeatureRecord;

// The vertices of an S-101 cell, moved, inserted and deleted.
//
// A vertex belongs to a spatial record, not to a feature: the point of a point record (which is
// also where curves begin and end), a point of a multi point record, or one of the points between
// the two ends of a curve record. Records are shared, so one edit moves every feature that uses the
// record; their geometry is made again, and AffectedFeatures() says which they were.
//
// Positions are longitude and latitude in degrees. What is looked for on the map (FindVertex,
// FindSegment, Snap) is given in the projected coordinates of the view, as its Scaler has them,
// with a tolerance in the same unit.
class S101VertexEditor
{
public:
	struct VertexRef
	{
		int rcnm = 0;    // 110 point, 115 multi point, 120 curve
		int rcid = 0;
		int index = 0;   // within the record; 0 for a point record

		bool operator==(const VertexRef&) const = default;
	};

	struct Vertex
	{
		VertexRef ref;
		double lon = 0;
		double lat = 0;
	};

	// Where a vertex may be put into a curve: before the vertex `index` of the curve record.
	struct Segment
	{
		int curve = 0;   // RCID of the curve record
		int index = 0;
		double lon = 0;  // the point of the segment nearest to what was asked for
		double lat = 0;
	};

public:
	explicit S101VertexEditor(S101Cell* cell);

	// Every vertex of the feature once, in the order its geometry runs.
	std::vector<Vertex> Vertices(R_FeatureRecord* feature) const;
	std::optional<Vertex> Get(const VertexRef& ref) const;

	// The vertex of the feature nearest to (x, y), and the segment of its curves nearest to it.
	std::optional<Vertex> FindVertex(R_FeatureRecord* feature, double x, double y, double tolerance) const;
	std::optional<Segment> FindSegment(R_FeatureRecord* feature, double x, double y, double tolerance) const;

	// The vertex of any record of the cell nearest to (x, y), other than `moving` itself.
	std::optional<Vertex> Snap(double x, double y, double tolerance, const VertexRef& moving) const;

	// False when there is no such vertex, or the position is not on the globe.
	bool Move(const VertexRef& ref, double lon, double lat);
	// A new vertex of a curve record, before its vertex `index` (after the last when equal to their number).
	std::optional<VertexRef> Insert(int curve, int index, double lon, double lat);
	std::optional<VertexRef> Insert(const Segment& segment);
	// A vertex within a curve or a multi point. Not the point of a point record, not the last point
	// of a multi point, and a closed curve keeps two.
	bool CanDelete(const VertexRef& ref) const;
	bool Delete(const VertexRef& ref);

	bool CanUndo() const;
	bool CanRedo() const;
	bool Undo();
	bool Redo();
	// Forgets what was done, for instance when records were added or taken out of the cell.
	void ClearHistory();

	// The features whose geometry the last edit, undo or redo made again.
	const std::vector<R_FeatureRecord*>& AffectedFeatures() const;
	// The features that use the record, directly or through a curve, a composite curve or a surface.
	std::vector<R_FeatureRecord*> FeaturesUsing(int rcnm, int rcid) const;

private:
	struct Coordinate
	{
		int x = 0;
		int y = 0;
		int z = 0;
		bool operator==(const Coordinate&) const = default;
	};

	struct Change
	{
		int rcnm = 0;
		int rcid = 0;
		std::vector<Coordinate> before;
		std::vector<Coordinate> after;
	};

	bool Read(int rcnm, int rcid, std::vector<Coordinate>& coordinates) const;
	bool Write(int rcnm, int rcid, const std::vector<Coordinate>& coordinates);
	bool Apply(int rcnm, int rcid, const std::vector<Coordinate>& before, const std::vector<Coordinate>& after);
	void Rebuild(int rcnm, int rcid);
	bool ToCoordinate(double lon, double lat, Coordinate& coordinate) const;
	Vertex ToVertex(const VertexRef& ref, const Coordinate& coordinate) const;
	bool IsClosed(int curve) const;
	void CurvesOf(R_FeatureRecord* feature, std::vector<int>& curves) const;

private:
	S101Cell* cell = nullptr;
	std::vector<Change> done;
	std::vector<Change> undone;
	std::vector<R_FeatureRecord*> affected;
};
