#include "stdafx.h"
#include "S101VertexEditor.h"
#include "S101Cell.h"
#include "R_FeatureRecord.h"
#include "R_PointRecord.h"
#include "R_MultiPointRecord.h"
#include "R_CurveRecord.h"
#include "R_CompositeRecord.h"
#include "R_SurfaceRecord.h"
#include "F_SPAS.h"
#include "SPAS.h"
#include "F_PTAS.h"
#include "PTAS.h"
#include "F_CUCO.h"
#include "CUCO.h"
#include "F_RIAS.h"
#include "RIAS.h"
#include "F_C2IT.h"
#include "F_C3IT.h"
#include "F_C2IL.h"
#include "C2IL.h"
#include "F_C3IL.h"
#include "C3IL.h"
#include "RecordName.h"
#include "../GeoMetryLibrary/GeoCommonFuc.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <unordered_set>

namespace
{
	constexpr int Point = 110;
	constexpr int MultiPoint = 115;
	constexpr int Curve = 120;
	constexpr int CompositeCurve = 125;
	constexpr int Surface = 130;

	constexpr size_t HistoryLimit = 200;

	std::int64_t Name(int rcnm, int rcid)
	{
		return RecordName(rcnm, rcid).GetName();
	}

	template <typename FieldT>
	void DeleteFields(std::list<FieldT*>& fields)
	{
		for (auto field : fields)
		{
			delete field;
		}
		fields.clear();
	}

	// The square of the distance of (x, y) to the segment a-b, and the point of the segment nearest to it.
	double DistanceToSegment(double x, double y, double ax, double ay, double bx, double by, double& nx, double& ny)
	{
		const double dx = bx - ax;
		const double dy = by - ay;
		const double length = dx * dx + dy * dy;
		double t = length > 0 ? ((x - ax) * dx + (y - ay) * dy) / length : 0;
		t = (std::max)(0.0, (std::min)(1.0, t));
		nx = ax + t * dx;
		ny = ay + t * dy;
		return (x - nx) * (x - nx) + (y - ny) * (y - ny);
	}
}

S101VertexEditor::S101VertexEditor(S101Cell* cell) : cell(cell)
{
}

// ---- the coordinates of a record ----

bool S101VertexEditor::Read(int rcnm, int rcid, std::vector<Coordinate>& coordinates) const
{
	coordinates.clear();
	if (cell == nullptr)
	{
		return false;
	}

	if (rcnm == Point)
	{
		auto record = cell->GetPointRecord(Name(rcnm, rcid));
		if (record == nullptr)
		{
			return false;
		}
		if (record->m_c2it)
		{
			coordinates.push_back({ record->m_c2it->m_xcoo, record->m_c2it->m_ycoo, 0 });
		}
		else if (record->m_c3it)
		{
			coordinates.push_back({ record->m_c3it->m_xcoo, record->m_c3it->m_ycoo, record->m_c3it->m_zcoo });
		}
		return !coordinates.empty();
	}

	if (rcnm == MultiPoint)
	{
		auto record = cell->GetMultiPointRecord(Name(rcnm, rcid));
		if (record == nullptr)
		{
			return false;
		}
		for (auto field : record->m_c3il)
		{
			for (auto c : field->m_arr)
			{
				coordinates.push_back({ c->m_xcoo, c->m_ycoo, c->m_zcoo });
			}
		}
		if (record->m_c3il.empty())
		{
			for (auto field : record->m_c2il)
			{
				for (auto c : field->m_arr)
				{
					coordinates.push_back({ c->m_xcoo, c->m_ycoo, 0 });
				}
			}
		}
		return true;
	}

	if (rcnm == Curve)
	{
		auto record = cell->GetCurveRecord(Name(rcnm, rcid));
		if (record == nullptr)
		{
			return false;
		}
		for (auto field : record->m_c2il)
		{
			for (auto c : field->m_arr)
			{
				coordinates.push_back({ c->m_xcoo, c->m_ycoo, 0 });
			}
		}
		return true;
	}

	return false;
}

// The coordinates are written into one field: what reads a record takes them in order, whatever
// the number of fields they came in.
bool S101VertexEditor::Write(int rcnm, int rcid, const std::vector<Coordinate>& coordinates)
{
	if (cell == nullptr)
	{
		return false;
	}

	auto write2D = [&](std::list<F_C2IL*>& fields)
	{
		DeleteFields(fields);
		if (coordinates.empty())
		{
			return;
		}
		auto field = new F_C2IL();
		for (const auto& c : coordinates)
		{
			auto item = new C2IL();
			item->m_xcoo = c.x;
			item->m_ycoo = c.y;
			field->m_arr.push_back(item);
		}
		fields.push_back(field);
	};

	if (rcnm == Point)
	{
		auto record = cell->GetPointRecord(Name(rcnm, rcid));
		if (record == nullptr || coordinates.size() != 1)
		{
			return false;
		}
		if (record->m_c2it)
		{
			record->m_c2it->m_xcoo = coordinates[0].x;
			record->m_c2it->m_ycoo = coordinates[0].y;
			return true;
		}
		if (record->m_c3it)
		{
			record->m_c3it->m_xcoo = coordinates[0].x;
			record->m_c3it->m_ycoo = coordinates[0].y;
			record->m_c3it->m_zcoo = coordinates[0].z;
			return true;
		}
		return false;
	}

	if (rcnm == MultiPoint)
	{
		auto record = cell->GetMultiPointRecord(Name(rcnm, rcid));
		if (record == nullptr)
		{
			return false;
		}
		if (record->m_c3il.empty())
		{
			write2D(record->m_c2il);
			return true;
		}

		const int vcid = record->m_c3il.front()->m_vcid;
		DeleteFields(record->m_c3il);
		auto field = new F_C3IL();
		field->m_vcid = vcid;
		for (const auto& c : coordinates)
		{
			auto item = new C3IL();
			item->m_xcoo = c.x;
			item->m_ycoo = c.y;
			item->m_zcoo = c.z;
			field->m_arr.push_back(item);
		}
		record->m_c3il.push_back(field);
		return true;
	}

	if (rcnm == Curve)
	{
		auto record = cell->GetCurveRecord(Name(rcnm, rcid));
		if (record == nullptr)
		{
			return false;
		}
		write2D(record->m_c2il);
		return true;
	}

	return false;
}

bool S101VertexEditor::ToCoordinate(double lon, double lat, Coordinate& coordinate) const
{
	if (cell == nullptr || !std::isfinite(lon) || !std::isfinite(lat) || lon < -180 || lon > 180 || lat < -90 || lat > 90)
	{
		return false;
	}
	const int cmfx = cell->m_dsgir.m_dssi.m_cmfx ? cell->m_dsgir.m_dssi.m_cmfx : 10000000;
	const int cmfy = cell->m_dsgir.m_dssi.m_cmfy ? cell->m_dsgir.m_dssi.m_cmfy : 10000000;
	coordinate.x = (int)std::llround(lon * cmfx);
	coordinate.y = (int)std::llround(lat * cmfy);
	return true;
}

S101VertexEditor::Vertex S101VertexEditor::ToVertex(const VertexRef& ref, const Coordinate& coordinate) const
{
	const int cmfx = cell->m_dsgir.m_dssi.m_cmfx ? cell->m_dsgir.m_dssi.m_cmfx : 10000000;
	const int cmfy = cell->m_dsgir.m_dssi.m_cmfy ? cell->m_dsgir.m_dssi.m_cmfy : 10000000;
	return { ref, coordinate.x / (double)cmfx, coordinate.y / (double)cmfy };
}

// ---- what a feature is made of ----

void S101VertexEditor::CurvesOf(R_FeatureRecord* feature, std::vector<int>& curves) const
{
	std::unordered_set<std::int64_t> seen;
	auto add = [&](auto&& self, RecordName name) -> void
	{
		if (!seen.insert(name.GetName()).second)
		{
			return;
		}
		if (name.RCNM == Curve)
		{
			if (cell->GetCurveRecord(name.GetName()))
			{
				curves.push_back(name.RCID);
			}
		}
		else if (name.RCNM == CompositeCurve)
		{
			if (auto composite = cell->GetCompositeCurveRecord(name.GetName()))
			{
				for (auto field : composite->m_cuco)
				{
					for (auto part : field->m_arr)
					{
						self(self, part->m_name);
					}
				}
			}
		}
		else if (name.RCNM == Surface)
		{
			if (auto surface = cell->GetSurfaceRecord(name.GetName()))
			{
				for (auto field : surface->m_rias)
				{
					for (auto ring : field->m_arr)
					{
						self(self, ring->m_name);
					}
				}
			}
		}
	};

	for (auto field : feature->m_spas)
	{
		for (auto spas : field->m_arr)
		{
			add(add, spas->m_name);
		}
	}
}

std::vector<S101VertexEditor::Vertex> S101VertexEditor::Vertices(R_FeatureRecord* feature) const
{
	std::vector<Vertex> vertices;
	if (cell == nullptr || feature == nullptr)
	{
		return vertices;
	}

	std::unordered_set<std::int64_t> points;
	std::vector<Coordinate> coordinates;
	auto addRecord = [&](int rcnm, int rcid)
	{
		if (rcnm == Point && !points.insert(Name(rcnm, rcid)).second)
		{
			return;
		}
		if (Read(rcnm, rcid, coordinates))
		{
			for (int i = 0; i < (int)coordinates.size(); i++)
			{
				vertices.push_back(ToVertex({ rcnm, rcid, i }, coordinates[i]));
			}
		}
	};

	for (auto field : feature->m_spas)
	{
		for (auto spas : field->m_arr)
		{
			if (spas->m_name.RCNM == Point || spas->m_name.RCNM == MultiPoint)
			{
				addRecord(spas->m_name.RCNM, spas->m_name.RCID);
			}
		}
	}

	std::vector<int> curves;
	CurvesOf(feature, curves);
	for (int rcid : curves)
	{
		auto curve = cell->GetCurveRecord(Name(Curve, rcid));
		const bool ends = curve->m_ptas && !curve->m_ptas->m_arr.empty();
		if (ends)
		{
			addRecord(Point, curve->m_ptas->m_arr.front()->m_name.RCID);
		}
		addRecord(Curve, rcid);
		if (ends)
		{
			addRecord(Point, curve->m_ptas->m_arr.back()->m_name.RCID);
		}
	}

	return vertices;
}

std::optional<S101VertexEditor::Vertex> S101VertexEditor::Get(const VertexRef& ref) const
{
	std::vector<Coordinate> coordinates;
	if (!Read(ref.rcnm, ref.rcid, coordinates) || ref.index < 0 || ref.index >= (int)coordinates.size())
	{
		return std::nullopt;
	}
	return ToVertex(ref, coordinates[ref.index]);
}

bool S101VertexEditor::IsClosed(int curve) const
{
	auto record = cell ? cell->GetCurveRecord(Name(Curve, curve)) : nullptr;
	return record && record->m_ptas && !record->m_ptas->m_arr.empty()
		&& record->m_ptas->m_arr.front()->m_name.RCID == record->m_ptas->m_arr.back()->m_name.RCID;
}

// ---- looking for a vertex on the map ----

std::optional<S101VertexEditor::Vertex> S101VertexEditor::FindVertex(R_FeatureRecord* feature, double x, double y, double tolerance) const
{
	std::optional<Vertex> found;
	double nearest = tolerance * tolerance;
	for (const auto& vertex : Vertices(feature))
	{
		double vx = vertex.lon;
		double vy = vertex.lat;
		projection(vx, vy);
		const double distance = (vx - x) * (vx - x) + (vy - y) * (vy - y);
		if (distance <= nearest)
		{
			nearest = distance;
			found = vertex;
		}
	}
	return found;
}

std::optional<S101VertexEditor::Segment> S101VertexEditor::FindSegment(R_FeatureRecord* feature, double x, double y, double tolerance) const
{
	std::optional<Segment> found;
	if (cell == nullptr || feature == nullptr)
	{
		return found;
	}

	double nearest = tolerance * tolerance;
	std::vector<int> curves;
	CurvesOf(feature, curves);

	std::vector<Coordinate> coordinates;
	std::vector<Coordinate> end;
	for (int rcid : curves)
	{
		auto curve = cell->GetCurveRecord(Name(Curve, rcid));
		if (!curve->m_ptas || curve->m_ptas->m_arr.empty() || !Read(Curve, rcid, coordinates))
		{
			continue;
		}

		// The line of the curve: where it begins, what is between, where it ends.
		std::vector<Coordinate> line;
		if (!Read(Point, curve->m_ptas->m_arr.front()->m_name.RCID, end))
		{
			continue;
		}
		line.push_back(end[0]);
		line.insert(line.end(), coordinates.begin(), coordinates.end());
		if (!Read(Point, curve->m_ptas->m_arr.back()->m_name.RCID, end))
		{
			continue;
		}
		line.push_back(end[0]);

		double ax = 0;
		double ay = 0;
		for (int i = 0; i < (int)line.size(); i++)
		{
			auto vertex = ToVertex({}, line[i]);
			double bx = vertex.lon;
			double by = vertex.lat;
			projection(bx, by);
			if (i > 0)
			{
				double nx = 0;
				double ny = 0;
				const double distance = DistanceToSegment(x, y, ax, ay, bx, by, nx, ny);
				if (distance <= nearest)
				{
					nearest = distance;
					inverseProjection(nx, ny);
					found = Segment{ rcid, i - 1, nx, ny };
				}
			}
			ax = bx;
			ay = by;
		}
	}
	return found;
}

std::optional<S101VertexEditor::Vertex> S101VertexEditor::Snap(double x, double y, double tolerance, const VertexRef& moving) const
{
	std::optional<Vertex> found;
	if (cell == nullptr)
	{
		return found;
	}

	// What is near is told in degrees first: projecting every vertex of a cell is what costs.
	double lon = x;
	double lat = y;
	inverseProjection(lon, lat);
	double edgeLon = x + tolerance;
	double edgeLat = y + tolerance;
	inverseProjection(edgeLon, edgeLat);
	const double reachLon = std::abs(edgeLon - lon) * 1.5;
	const double reachLat = std::abs(edgeLat - lat) * 1.5;

	double nearest = tolerance * tolerance;
	std::vector<Coordinate> coordinates;
	auto look = [&](int rcnm, int rcid)
	{
		if (!Read(rcnm, rcid, coordinates))
		{
			return;
		}
		for (int i = 0; i < (int)coordinates.size(); i++)
		{
			const VertexRef ref{ rcnm, rcid, i };
			if (ref == moving)
			{
				continue;
			}
			const auto vertex = ToVertex(ref, coordinates[i]);
			if (std::abs(vertex.lon - lon) > reachLon || std::abs(vertex.lat - lat) > reachLat)
			{
				continue;
			}
			double vx = vertex.lon;
			double vy = vertex.lat;
			projection(vx, vy);
			const double distance = (vx - x) * (vx - x) + (vy - y) * (vy - y);
			if (distance <= nearest)
			{
				nearest = distance;
				found = vertex;
			}
		}
	};

	for (auto record : cell->GetVecPoint())
	{
		look(Point, record->GetRCID());
	}
	for (auto record : cell->GetVecCurve())
	{
		look(Curve, record->GetRCID());
	}
	for (auto record : cell->GetVecMultiPoint())
	{
		look(MultiPoint, record->GetRCID());
	}
	return found;
}

// ---- edits ----

bool S101VertexEditor::Apply(int rcnm, int rcid, const std::vector<Coordinate>& before, const std::vector<Coordinate>& after)
{
	if (before == after)
	{
		return true;
	}
	if (!Write(rcnm, rcid, after))
	{
		return false;
	}

	done.push_back({ rcnm, rcid, before, after });
	if (done.size() > HistoryLimit)
	{
		done.erase(done.begin());
	}
	undone.clear();
	Rebuild(rcnm, rcid);
	return true;
}

bool S101VertexEditor::Move(const VertexRef& ref, double lon, double lat)
{
	std::vector<Coordinate> before;
	Coordinate moved;
	if (!Read(ref.rcnm, ref.rcid, before) || ref.index < 0 || ref.index >= (int)before.size() || !ToCoordinate(lon, lat, moved))
	{
		return false;
	}

	auto after = before;
	after[ref.index].x = moved.x;
	after[ref.index].y = moved.y;
	return Apply(ref.rcnm, ref.rcid, before, after);
}

std::optional<S101VertexEditor::VertexRef> S101VertexEditor::Insert(int curve, int index, double lon, double lat)
{
	std::vector<Coordinate> before;
	Coordinate added;
	if (!Read(Curve, curve, before) || index < 0 || index > (int)before.size() || !ToCoordinate(lon, lat, added))
	{
		return std::nullopt;
	}

	auto after = before;
	after.insert(after.begin() + index, added);
	if (!Apply(Curve, curve, before, after))
	{
		return std::nullopt;
	}
	return VertexRef{ Curve, curve, index };
}

std::optional<S101VertexEditor::VertexRef> S101VertexEditor::Insert(const Segment& segment)
{
	return Insert(segment.curve, segment.index, segment.lon, segment.lat);
}

bool S101VertexEditor::CanDelete(const VertexRef& ref) const
{
	std::vector<Coordinate> coordinates;
	if (!Read(ref.rcnm, ref.rcid, coordinates) || ref.index < 0 || ref.index >= (int)coordinates.size())
	{
		return false;
	}
	if (ref.rcnm == Curve)
	{
		// A curve that ends where it begins is a ring: it stays a triangle at least.
		return !IsClosed(ref.rcid) || coordinates.size() > 2;
	}
	return ref.rcnm == MultiPoint && coordinates.size() > 1;
}

bool S101VertexEditor::Delete(const VertexRef& ref)
{
	if (!CanDelete(ref))
	{
		return false;
	}

	std::vector<Coordinate> before;
	Read(ref.rcnm, ref.rcid, before);
	auto after = before;
	after.erase(after.begin() + ref.index);
	return Apply(ref.rcnm, ref.rcid, before, after);
}

// ---- undo ----

bool S101VertexEditor::CanUndo() const
{
	return !done.empty();
}

bool S101VertexEditor::CanRedo() const
{
	return !undone.empty();
}

bool S101VertexEditor::Undo()
{
	if (done.empty())
	{
		return false;
	}
	auto change = done.back();
	done.pop_back();
	if (!Write(change.rcnm, change.rcid, change.before))
	{
		// The record is gone: what was done to it cannot be taken back.
		return false;
	}
	undone.push_back(change);
	Rebuild(change.rcnm, change.rcid);
	return true;
}

bool S101VertexEditor::Redo()
{
	if (undone.empty())
	{
		return false;
	}
	auto change = undone.back();
	undone.pop_back();
	if (!Write(change.rcnm, change.rcid, change.after))
	{
		return false;
	}
	done.push_back(change);
	Rebuild(change.rcnm, change.rcid);
	return true;
}

void S101VertexEditor::ClearHistory()
{
	done.clear();
	undone.clear();
}

// ---- the features of a record ----

const std::vector<R_FeatureRecord*>& S101VertexEditor::AffectedFeatures() const
{
	return affected;
}

std::vector<R_FeatureRecord*> S101VertexEditor::FeaturesUsing(int rcnm, int rcid) const
{
	std::vector<R_FeatureRecord*> features;
	if (cell == nullptr)
	{
		return features;
	}

	std::unordered_set<std::int64_t> names{ Name(rcnm, rcid) };

	if (rcnm == Point)
	{
		for (auto curve : cell->GetVecCurve())
		{
			if (curve->m_ptas == nullptr)
			{
				continue;
			}
			for (auto end : curve->m_ptas->m_arr)
			{
				if (end->m_name.RCNM == Point && end->m_name.RCID == rcid)
				{
					names.insert(curve->GetRecordName().GetName());
					break;
				}
			}
		}
	}

	// A composite curve may be made of composite curves: until none is added.
	for (bool added = true; added; )
	{
		added = false;
		for (auto composite : cell->GetVecComposite())
		{
			const auto name = composite->GetRecordName().GetName();
			if (names.count(name))
			{
				continue;
			}
			for (auto field : composite->m_cuco)
			{
				if (std::any_of(field->m_arr.begin(), field->m_arr.end(), [&](CUCO* part) { return names.count(part->m_name.GetName()) != 0; }))
				{
					names.insert(name);
					added = true;
					break;
				}
			}
		}
	}

	for (auto surface : cell->GetVecSurface())
	{
		for (auto field : surface->m_rias)
		{
			if (std::any_of(field->m_arr.begin(), field->m_arr.end(), [&](RIAS* ring) { return names.count(ring->m_name.GetName()) != 0; }))
			{
				names.insert(surface->GetRecordName().GetName());
				break;
			}
		}
	}

	for (auto feature : cell->GetVecFeature())
	{
		for (auto field : feature->m_spas)
		{
			if (std::any_of(field->m_arr.begin(), field->m_arr.end(), [&](SPAS* spas) { return names.count(spas->m_name.GetName()) != 0; }))
			{
				features.push_back(feature);
				break;
			}
		}
	}

	return features;
}

void S101VertexEditor::Rebuild(int rcnm, int rcid)
{
	affected = FeaturesUsing(rcnm, rcid);
	for (auto feature : affected)
	{
		cell->RebuildGeometry(feature);
	}
}
