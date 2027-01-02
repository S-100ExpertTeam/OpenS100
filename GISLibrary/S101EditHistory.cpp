#include "stdafx.h"
#include "S101EditHistory.h"

#include "S101Cell.h"
#include "S101VertexEditor.h"
#include "R_CompositeRecord.h"
#include "R_CurveRecord.h"
#include "R_FeatureRecord.h"
#include "R_InformationRecord.h"
#include "R_MultiPointRecord.h"
#include "R_PointRecord.h"
#include "R_SurfaceRecord.h"
#include "F_ATTR.h"
#include "F_FASC.h"
#include "F_INAS.h"
#include "F_MASK.h"
#include "F_SPAS.h"

#include <algorithm>
#include <set>

namespace
{
	enum Kind { Information, Point, MultiPoint, Curve, Composite, Surface, Feature, KindCount };

	int KindOf(std::int64_t name)
	{
		switch (RecordName(name).RCNM)
		{
		case 150: return Information;
		case 110: return Point;
		case 115: return MultiPoint;
		case 120: return Curve;
		case 125: return Composite;
		case 130: return Surface;
		case 100: return Feature;
		default: return KindCount;
		}
	}

	// Calls `use` with the records of a kind in their order.
	template <typename Use>
	void WithRecords(S101Cell& cell, int kind, Use&& use)
	{
		switch (kind)
		{
		case Information: use(cell.GetVecInformation()); break;
		case Point: use(cell.GetVecPoint()); break;
		case MultiPoint: use(cell.GetVecMultiPoint()); break;
		case Curve: use(cell.GetVecCurve()); break;
		case Composite: use(cell.GetVecComposite()); break;
		case Surface: use(cell.GetVecSurface()); break;
		case Feature: use(cell.GetVecFeature()); break;
		default: break;
		}
	}

	Record* Find(S101Cell& cell, std::int64_t name)
	{
		switch (KindOf(name))
		{
		case Information: return cell.GetInformationRecord(name);
		case Point: return cell.GetPointRecord(name);
		case MultiPoint: return cell.GetMultiPointRecord(name);
		case Curve: return cell.GetCurveRecord(name);
		case Composite: return cell.GetCompositeCurveRecord(name);
		case Surface: return cell.GetSurfaceRecord(name);
		case Feature: return cell.GetFeatureRecord(name);
		default: return nullptr;
		}
	}

	template <typename Field>
	void CopyFields(const std::list<Field*>& from, std::list<Field*>& to)
	{
		for (const Field* field : from)
		{
			to.push_back(new Field(*field));
		}
	}

	// The fields of a record. Its attributes, associations and geometry in the feature model are
	// made again from them, and are not shared with the copy.
	Record* Copy(Record& record, int kind)
	{
		switch (kind)
		{
		case Information:
		{
			auto& from = static_cast<R_InformationRecord&>(record);
			auto* copy = new R_InformationRecord();
			copy->m_irid = from.m_irid;
			copy->SetCode(from.GetCode());
			CopyFields(from.m_attr, copy->m_attr);
			CopyFields(from.m_inas, copy->m_inas);
			return copy;
		}
		case Feature:
		{
			auto& from = static_cast<R_FeatureRecord&>(record);
			auto* copy = new R_FeatureRecord();
			copy->m_frid = from.m_frid;
			copy->m_foid = from.m_foid;
			copy->SetCode(from.GetCode());
			CopyFields(from.m_attr, copy->m_attr);
			CopyFields(from.m_inas, copy->m_inas);
			CopyFields(from.m_spas, copy->m_spas);
			CopyFields(from.m_fasc, copy->m_fasc);
			CopyFields(from.m_mask, copy->m_mask);
			return copy;
		}
		case Point: return new R_PointRecord(static_cast<R_PointRecord&>(record));
		case MultiPoint: return new R_MultiPointRecord(static_cast<R_MultiPointRecord&>(record));
		case Curve: return new R_CurveRecord(static_cast<R_CurveRecord&>(record));
		case Composite: return new R_CompositeRecord(static_cast<R_CompositeRecord&>(record));
		case Surface: return new R_SurfaceRecord(static_cast<R_SurfaceRecord&>(record));
		default: return nullptr;
		}
	}

	void TakeOut(S101Cell& cell, std::int64_t name)
	{
		Record* record = Find(cell, name);
		if (record == nullptr)
		{
			return;
		}
		// These three delete the record and take it off the list; the others only forget the name.
		switch (KindOf(name))
		{
		case Information: cell.RemoveInformationRecord(name); return;
		case MultiPoint: cell.RemoveMultiPointRecord(name); return;
		case Feature: cell.RemoveFeatureRecord(name); return;
		case Point: cell.RemovePointRecord(name, nullptr); break;
		case Curve: cell.RemoveCurveRecord(name, nullptr); break;
		case Composite: cell.RemoveCompositeCurveRecord(name, nullptr); break;
		case Surface: cell.RemoveSurfaceRecord(name, nullptr); break;
		default: return;
		}
		WithRecords(cell, KindOf(name), [record](auto& records) {
			records.erase(std::remove_if(records.begin(), records.end(), [record](auto* each) { return static_cast<Record*>(each) == record; }), records.end());
		});
		delete record;
	}

	void PutIn(S101Cell& cell, std::int64_t name, Record& state, std::size_t index)
	{
		const int kind = KindOf(name);
		Record* record = Copy(state, kind);
		switch (kind)
		{
		case Information: cell.InsertInformationRecord(name, static_cast<R_InformationRecord*>(record)); break;
		case Point: cell.InsertPointRecord(name, static_cast<R_PointRecord*>(record)); break;
		case MultiPoint: cell.InsertMultiPointRecord(name, static_cast<R_MultiPointRecord*>(record)); break;
		case Curve: cell.InsertCurveRecord(name, static_cast<R_CurveRecord*>(record)); break;
		case Composite: cell.InsertCompositeCurveRecord(name, static_cast<R_CompositeRecord*>(record)); break;
		case Surface: cell.InsertSurfaceRecord(name, static_cast<R_SurfaceRecord*>(record)); break;
		case Feature: cell.InsertFeatureRecord(name, static_cast<R_FeatureRecord*>(record)); break;
		default: return;
		}
		// It went to the end of the list.
		WithRecords(cell, kind, [index](auto& records) {
			if (index + 1 < records.size())
			{
				std::rotate(records.begin() + static_cast<std::ptrdiff_t>(index), records.end() - 1, records.end());
			}
		});
	}
}

S101EditHistory::S101EditHistory(S101Cell* _cell)
	: cell(_cell)
{
}

S101EditHistory::~S101EditHistory() = default;

void S101EditHistory::Begin()
{
	if (depth++ > 0)
	{
		return;
	}
	touched.clear();
	tables = std::make_shared<R_DSGIR>(cell->m_dsgir);
	for (int kind = 0; kind < KindCount; kind++)
	{
		auto& place = places[static_cast<std::size_t>(kind)];
		place.clear();
		WithRecords(*cell, kind, [&place](auto& records) {
			place.reserve(records.size());
			for (auto* record : records)
			{
				place.push_back({ record, static_cast<std::int64_t>(record->GetRecordName().GetName()) });
			}
		});
	}
}

S101EditHistory::Step S101EditHistory::Collect() const
{
	Step step;
	for (int kind = 0; kind < KindCount; kind++)
	{
		const auto& before = places[static_cast<std::size_t>(kind)];
		WithRecords(*cell, kind, [&](auto& records) {
			// What is left keeps its order and what is new comes after it, so one walk over both
			// lists finds what went and what came.
			std::size_t now = 0;
			for (std::size_t was = 0; was < before.size(); was++)
			{
				const std::int64_t name = before[was].name;
				const bool kept = now < records.size() && static_cast<const void*>(records[now]) == before[was].record
					&& static_cast<std::int64_t>(records[now]->GetRecordName().GetName()) == name;
				const auto state = touched.find(name);
				if (state != touched.end())
				{
					State change;
					change.name = name;
					change.before = state->second;
					change.indexBefore = was;
					if (kept)
					{
						change.after.reset(Copy(*records[now], kind));
						change.indexAfter = now;
					}
					step.records.push_back(std::move(change));
				}
				if (kept)
				{
					now++;
				}
			}
			for (; now < records.size(); now++)
			{
				State change;
				change.name = static_cast<std::int64_t>(records[now]->GetRecordName().GetName());
				change.after.reset(Copy(*records[now], kind));
				change.indexAfter = now;
				step.records.push_back(std::move(change));
			}
		});
	}
	step.tablesBefore = tables;
	step.tablesAfter = std::make_shared<R_DSGIR>(cell->m_dsgir);
	return step;
}

bool S101EditHistory::End()
{
	if (depth == 0 || --depth > 0)
	{
		return false;
	}
	Step step = Collect();
	touched.clear();
	changed.clear();
	if (step.records.empty())
	{
		return false;
	}
	std::set<int> ids;
	S101VertexEditor editor(cell);
	for (const auto& state : step.records)
	{
		const RecordName name(state.name);
		if (!state.after)
		{
			continue;
		}
		if (name.RCNM == 100)
		{
			ids.insert(name.RCID);
		}
		else if (name.RCNM != 150 && state.before)
		{
			for (auto* feature : editor.FeaturesUsing(name.RCNM, name.RCID))
			{
				ids.insert(feature->GetRCID());
			}
		}
	}
	changed.assign(ids.begin(), ids.end());
	done.push_back(std::move(step));
	undone.clear();
	return true;
}

void S101EditHistory::Cancel()
{
	if (depth == 0)
	{
		return;
	}
	depth = 0;
	const Step step = Collect();
	touched.clear();
	Put(step, true);
}

void S101EditHistory::TouchSpatial(std::int64_t name)
{
	if (depth == 0 || touched.contains(name))
	{
		return;
	}
	if (Record* record = Find(*cell, name))
	{
		touched.emplace(name, std::shared_ptr<Record>(Copy(*record, KindOf(name))));
	}
}

void S101EditHistory::Touch(R_FeatureRecord* feature, bool deleted)
{
	if (feature == nullptr)
	{
		return;
	}
	const auto name = static_cast<std::int64_t>(feature->GetRecordName().GetName());
	TouchSpatial(name);
	for (const std::int64_t spatial : cell->SpatialRecordsOf(feature))
	{
		TouchSpatial(spatial);
	}
	if (deleted)
	{
		for (auto* other : cell->GetVecFeature())
		{
			if (std::ranges::any_of(other->m_fasc, [name](F_FASC* field) { return static_cast<std::int64_t>(field->m_name.GetName()) == name; }))
			{
				TouchSpatial(static_cast<std::int64_t>(other->GetRecordName().GetName()));
			}
		}
	}
}

void S101EditHistory::Touch(R_InformationRecord* information, bool deleted)
{
	if (information == nullptr)
	{
		return;
	}
	const auto name = static_cast<std::int64_t>(information->GetRecordName().GetName());
	TouchSpatial(name);
	if (deleted)
	{
		const auto pointing = [this, name](auto& records) {
			for (auto* other : records)
			{
				if (std::ranges::any_of(other->m_inas, [name](F_INAS* field) { return static_cast<std::int64_t>(field->m_name.GetName()) == name; }))
				{
					TouchSpatial(static_cast<std::int64_t>(other->GetRecordName().GetName()));
				}
			}
		};
		pointing(cell->GetVecFeature());
		pointing(cell->GetVecInformation());
	}
}

void S101EditHistory::Put(const Step& step, bool back)
{
	const auto from = [back](const State& state) { return (back ? state.after : state.before).get(); };
	const auto to = [back](const State& state) { return (back ? state.before : state.after).get(); };

	// The features the records that are moved or taken out now belong to. The pointers do not last.
	std::set<int> moved;
	S101VertexEditor editor(cell);
	const auto use = [&](const State& state) {
		const RecordName name(state.name);
		if (name.RCNM != 100 && name.RCNM != 150)
		{
			for (auto* feature : editor.FeaturesUsing(name.RCNM, name.RCID))
			{
				moved.insert(feature->GetRCID());
			}
		}
	};
	for (const auto& state : step.records)
	{
		if (from(state) != nullptr && to(state) != nullptr)
		{
			use(state);
		}
	}

	for (const auto& state : step.records)
	{
		if (from(state) != nullptr)
		{
			TakeOut(*cell, state.name);
		}
	}
	cell->m_dsgir = back ? *step.tablesBefore : *step.tablesAfter;
	// In the order of their places, so that each finds its own.
	std::vector<const State*> coming;
	for (const auto& state : step.records)
	{
		if (to(state) != nullptr)
		{
			coming.push_back(&state);
		}
	}
	const auto place = [back](const State* state) { return back ? state->indexBefore : state->indexAfter; };
	std::ranges::sort(coming, {}, place);
	for (const State* state : coming)
	{
		PutIn(*cell, state->name, *to(*state), place(state));
	}

	for (const State* state : coming)
	{
		const RecordName name(state->name);
		if (name.RCNM == 150)
		{
			auto* information = cell->GetInformationRecord(state->name);
			cell->RebuildAttributes(information);
			cell->RebuildAssociations(information);
		}
		else if (name.RCNM == 100)
		{
			auto* feature = cell->GetFeatureRecord(state->name);
			cell->RebuildAttributes(feature);
			cell->RebuildAssociations(feature);
			moved.insert(name.RCID);
		}
	}
	changed.clear();
	for (const int id : moved)
	{
		if (auto* feature = cell->GetFeatureRecord(static_cast<std::int64_t>(RecordName(100, id).GetName())))
		{
			cell->RebuildGeometry(feature);
			changed.push_back(id);
		}
	}
}

bool S101EditHistory::Undo()
{
	if (depth > 0 || done.empty())
	{
		return false;
	}
	Put(done.back(), true);
	undone.push_back(std::move(done.back()));
	done.pop_back();
	return true;
}

bool S101EditHistory::Redo()
{
	if (depth > 0 || undone.empty())
	{
		return false;
	}
	Put(undone.back(), false);
	done.push_back(std::move(undone.back()));
	undone.pop_back();
	return true;
}

void S101EditHistory::Clear()
{
	if (depth == 0)
	{
		done.clear();
		undone.clear();
	}
}
