#include "stdafx.h"
#include "S101Cell.h"

#include "ATTR.h"
#include "C2IL.h"
#include "C3IL.h"
#include "CUCO.h"
#include "F_ATTR.h"
#include "F_C2IL.h"
#include "F_C2IT.h"
#include "F_C3IL.h"
#include "F_C3IT.h"
#include "F_CCOC.h"
#include "F_COCC.h"
#include "F_CUCO.h"
#include "F_FASC.h"
#include "F_INAS.h"
#include "F_MASK.h"
#include "F_PTAS.h"
#include "F_RIAS.h"
#include "F_SEGH.h"
#include "F_SPAS.h"
#include "MASK.h"
#include "PTAS.h"
#include "RIAS.h"
#include "R_CompositeRecord.h"
#include "R_CurveRecord.h"
#include "R_FeatureRecord.h"
#include "R_InformationRecord.h"
#include "R_MultiPointRecord.h"
#include "R_PointRecord.h"
#include "R_SurfaceRecord.h"
#include "SPAS.h"

#include <algorithm>
#include <chrono>
#include <cwctype>
#include <filesystem>
#include <format>
#include <string>
#include <vector>

// An update dataset (S-100 Part 10a, application profile 2) made from two states of a cell: the
// cell as it was ("before") and the cell as it is now. It is what S101Cell::ApplyUpdate reads,
// the other way round.
//
// A record that is only in the cell now is written whole, as an insert. A record that is only
// in the cell before is written as its identifier, as a delete. A record that is in both and
// differs is written as a modify with only what changed:
//   attributes    when only values changed, the attributes whose value changed, each with the
//                 complex attributes it is under; else every attribute of before deleted and
//                 every attribute of now inserted
//   associations  deleted, inserted, or modified (their attributes, as above)
//   spatial associations, masks, rings   deleted and inserted
//   a point       its coordinate
//   coordinates of a multi point or a curve, curves of a composite curve
//                 one control field (COCC, CCOC) for the stretch that changed: insert, delete
//                 or modify. A stretch that changed its length needs two of them, and a record
//                 has one: it is written as two records of the same name, the second of the
//                 next version.
// The numeric codes of the update are those of the cell now.

namespace
{
	const int kInsert = 1;
	const int kDelete = 2;
	const int kModify = 3;

	// The numeric code the update has for the thing that has `code` in the cell before.
	int Translate(F_CodeWithNumericCode* from, F_CodeWithNumericCode* to, int code)
	{
		if (from == nullptr || to == nullptr)
		{
			return code;
		}
		const std::wstring name = from->GetFeatureCode(code);
		if (name.empty())
		{
			return code;
		}
		// A name the cell now has no use for is added to the table of the update.
		return to->GetNumericCode(name);
	}

	struct CodeTables
	{
		R_DSGIR* from = nullptr;
		R_DSGIR* to = nullptr;

		int Attribute(int code) const { return Translate(from->m_atcs, to->m_atcs, code); }
		int InformationType(int code) const { return Translate(from->m_itcs, to->m_itcs, code); }
		int FeatureType(int code) const { return Translate(from->m_ftcs, to->m_ftcs, code); }
		int InformationAssociation(int code) const { return Translate(from->m_iacs, to->m_iacs, code); }
		int FeatureAssociation(int code) const { return Translate(from->m_facs, to->m_facs, code); }
		int Role(int code) const { return Translate(from->m_arcs, to->m_arcs, code); }
	};

	bool SameName(RecordName a, RecordName b)
	{
		return a.RCNM == b.RCNM && a.RCID == b.RCID;
	}

	// ---- attributes ----

	std::vector<ATTR*> Gathered(const std::list<F_ATTR*>& fields)
	{
		std::vector<ATTR*> all;
		for (auto field : fields)
		{
			all.insert(all.end(), field->m_arr.begin(), field->m_arr.end());
		}
		return all;
	}

	// The instructions that make the attributes `before` into `now`; none when they are the
	// same. The caller owns them.
	std::vector<ATTR*> AttributeChanges(const std::vector<ATTR*>& before, const std::vector<ATTR*>& now, const CodeTables& codes)
	{
		std::vector<ATTR*> changes;

		std::vector<int> beforeCodes;
		for (auto attr : before)
		{
			beforeCodes.push_back(codes.Attribute(attr->m_natc));
		}

		bool sameShape = before.size() == now.size();
		for (size_t i = 0; sameShape && i < now.size(); i++)
		{
			sameShape = beforeCodes[i] == now[i]->m_natc && before[i]->m_atix == now[i]->m_atix && before[i]->m_paix == now[i]->m_paix;
		}

		if (sameShape)
		{
			// The attributes whose value changed, and the ones they are under.
			std::vector<bool> named(now.size(), false);
			bool any = false;
			for (size_t i = 0; i < now.size(); i++)
			{
				if (before[i]->m_atvl != now[i]->m_atvl)
				{
					any = true;
					for (size_t at = i; ; )
					{
						named[at] = true;
						const int parent = now[at]->m_paix;
						if (parent < 1 || parent > static_cast<int>(now.size()) || static_cast<size_t>(parent - 1) >= at)
						{
							break;
						}
						at = static_cast<size_t>(parent - 1);
					}
				}
			}
			if (!any)
			{
				return changes;
			}

			// PAIX in an update is a place in the update's own list.
			std::vector<int> place(now.size(), 0);
			for (size_t i = 0; i < now.size(); i++)
			{
				if (!named[i])
				{
					continue;
				}
				const int parent = now[i]->m_paix;
				const int parentPlace = parent >= 1 && parent <= static_cast<int>(now.size()) ? place[parent - 1] : 0;
				changes.push_back(new ATTR(now[i]->m_natc, now[i]->m_atix, parentPlace, kModify, now[i]->m_atvl));
				place[i] = static_cast<int>(changes.size());
			}
			return changes;
		}

		// Every attribute at the top of before is taken out, with what is under it, and every
		// attribute of now is put in.
		for (size_t i = 0; i < before.size(); i++)
		{
			if (before[i]->m_paix < 1)
			{
				changes.push_back(new ATTR(beforeCodes[i], 1, 0, kDelete, L""));
			}
		}
		const int deleted = static_cast<int>(changes.size());
		for (auto attr : now)
		{
			changes.push_back(new ATTR(attr->m_natc, attr->m_atix, attr->m_paix >= 1 ? attr->m_paix + deleted : 0, kInsert, attr->m_atvl));
		}
		return changes;
	}

	// As a field of a record; nullptr for no change.
	F_ATTR* AttributeChanges(const std::list<F_ATTR*>& before, const std::list<F_ATTR*>& now, const CodeTables& codes)
	{
		auto changes = AttributeChanges(Gathered(before), Gathered(now), codes);
		if (changes.empty())
		{
			return nullptr;
		}
		auto field = new F_ATTR();
		field->m_arr = changes;
		return field;
	}

	// ---- associations (INAS, FASC) ----

	template <class FieldT>
	void AssociationChanges(const std::list<FieldT*>& before, const std::list<FieldT*>& now, int FieldT::* association,
		int FieldT::* instruction, int (CodeTables::* translate)(int) const, const CodeTables& codes, std::list<FieldT*>& changes)
	{
		auto same = [&](FieldT* old, FieldT* current) {
			return SameName(old->m_name, current->m_name) && (codes.*translate)(old->*association) == current->*association
				&& codes.Role(old->m_narc) == current->m_narc; };

		for (auto old : before)
		{
			auto found = std::find_if(now.begin(), now.end(), [&](FieldT* current) { return same(old, current); });
			if (found == now.end())
			{
				auto change = new FieldT();
				change->m_name = old->m_name;
				change->*association = (codes.*translate)(old->*association);
				change->m_narc = codes.Role(old->m_narc);
				change->*instruction = kDelete;
				changes.push_back(change);
				continue;
			}

			auto attributes = AttributeChanges(old->m_arr, (*found)->m_arr, codes);
			if (!attributes.empty())
			{
				auto change = new FieldT();
				change->m_name = old->m_name;
				change->*association = (*found)->*association;
				change->m_narc = (*found)->m_narc;
				change->*instruction = kModify;
				change->m_arr = attributes;
				changes.push_back(change);
			}
		}

		for (auto current : now)
		{
			auto found = std::find_if(before.begin(), before.end(), [&](FieldT* old) { return same(old, current); });
			if (found == before.end())
			{
				auto change = new FieldT(*current);
				change->*instruction = kInsert;
				for (auto attr : change->m_arr)
				{
					attr->m_atin = kInsert;
				}
				changes.push_back(change);
			}
		}
	}

	void InformationAssociationChanges(const std::list<F_INAS*>& before, const std::list<F_INAS*>& now, const CodeTables& codes, std::list<F_INAS*>& changes)
	{
		AssociationChanges<F_INAS>(before, now, &F_INAS::m_niac, &F_INAS::m_iuin, &CodeTables::InformationAssociation, codes, changes);
	}

	void FeatureAssociationChanges(const std::list<F_FASC*>& before, const std::list<F_FASC*>& now, const CodeTables& codes, std::list<F_FASC*>& changes)
	{
		AssociationChanges<F_FASC>(before, now, &F_FASC::m_nfac, &F_FASC::m_faui, &CodeTables::FeatureAssociation, codes, changes);
	}

	// ---- spatial associations, masks, rings: delete and insert ----

	F_SPAS* SpatialAssociationChanges(const std::list<F_SPAS*>& before, const std::list<F_SPAS*>& now)
	{
		std::vector<SPAS*> old;
		std::vector<SPAS*> current;
		for (auto field : before) { old.insert(old.end(), field->m_arr.begin(), field->m_arr.end()); }
		for (auto field : now) { current.insert(current.end(), field->m_arr.begin(), field->m_arr.end()); }

		auto same = [](SPAS* a, SPAS* b) {
			return SameName(a->m_name, b->m_name) && a->m_ornt == b->m_ornt && a->m_smin == b->m_smin && a->m_smax == b->m_smax; };

		std::vector<SPAS*> changes;
		for (auto item : old)
		{
			if (std::none_of(current.begin(), current.end(), [&](SPAS* other) { return same(item, other); }))
			{
				auto change = new SPAS(*item);
				change->m_saui = kDelete;
				changes.push_back(change);
			}
		}
		for (auto item : current)
		{
			if (std::none_of(old.begin(), old.end(), [&](SPAS* other) { return same(other, item); }))
			{
				auto change = new SPAS(*item);
				change->m_saui = kInsert;
				changes.push_back(change);
			}
		}
		if (changes.empty())
		{
			return nullptr;
		}
		auto field = new F_SPAS();
		field->m_arr = changes;
		return field;
	}

	F_MASK* MaskChanges(const std::list<F_MASK*>& before, const std::list<F_MASK*>& now)
	{
		std::vector<MASK*> old;
		std::vector<MASK*> current;
		for (auto field : before) { old.insert(old.end(), field->listMask.begin(), field->listMask.end()); }
		for (auto field : now) { current.insert(current.end(), field->listMask.begin(), field->listMask.end()); }

		auto same = [](MASK* a, MASK* b) { return SameName(a->m_name, b->m_name) && a->m_mind == b->m_mind; };

		auto field = new F_MASK();
		for (auto item : old)
		{
			if (std::none_of(current.begin(), current.end(), [&](MASK* other) { return same(item, other); }))
			{
				field->AddMask(item->m_name, item->m_mind, kDelete);
			}
		}
		for (auto item : current)
		{
			if (std::none_of(old.begin(), old.end(), [&](MASK* other) { return same(other, item); }))
			{
				field->AddMask(item->m_name, item->m_mind, kInsert);
			}
		}
		if (field->getCount() == 0)
		{
			delete field;
			return nullptr;
		}
		return field;
	}

	F_RIAS* RingChanges(const std::list<F_RIAS*>& before, const std::list<F_RIAS*>& now)
	{
		std::vector<RIAS*> old;
		std::vector<RIAS*> current;
		for (auto field : before) { old.insert(old.end(), field->m_arr.begin(), field->m_arr.end()); }
		for (auto field : now) { current.insert(current.end(), field->m_arr.begin(), field->m_arr.end()); }

		auto same = [](RIAS* a, RIAS* b) { return SameName(a->m_name, b->m_name) && a->m_ornt == b->m_ornt && a->m_usag == b->m_usag; };

		auto field = new F_RIAS();
		for (auto item : old)
		{
			if (std::none_of(current.begin(), current.end(), [&](RIAS* other) { return same(item, other); }))
			{
				auto change = new RIAS(*item);
				change->m_raui = kDelete;
				field->m_arr.push_back(change);
			}
		}
		for (auto item : current)
		{
			if (std::none_of(old.begin(), old.end(), [&](RIAS* other) { return same(other, item); }))
			{
				auto change = new RIAS(*item);
				change->m_raui = kInsert;
				field->m_arr.push_back(change);
			}
		}
		if (field->m_arr.empty())
		{
			delete field;
			return nullptr;
		}
		return field;
	}

	// ---- lists with a control field ----

	// One control field: `count` items from place `index` (from 1) deleted, or the items
	// `first` to `last` of now inserted at, or put in the place of, the items from `index`.
	struct Step
	{
		int instruction = 0;
		int index = 0;
		int count = 0;
		size_t first = 0;
		size_t last = 0;
	};

	// The steps that make the list `before` into `now`: none, one, or two when the stretch
	// that changed is not of the same length in both.
	template <class ItemT, class Same>
	std::vector<Step> Steps(const std::vector<ItemT*>& before, const std::vector<ItemT*>& now, Same same)
	{
		size_t prefix = 0;
		while (prefix < before.size() && prefix < now.size() && same(before[prefix], now[prefix]))
		{
			prefix++;
		}
		size_t suffix = 0;
		while (suffix < before.size() - prefix && suffix < now.size() - prefix
			&& same(before[before.size() - 1 - suffix], now[now.size() - 1 - suffix]))
		{
			suffix++;
		}

		const size_t old = before.size() - prefix - suffix;
		const size_t current = now.size() - prefix - suffix;
		const size_t common = (std::min)(old, current);
		const int index = static_cast<int>(prefix) + 1;

		std::vector<Step> steps;
		if (common > 0)
		{
			steps.push_back({ kModify, index, static_cast<int>(common), prefix, prefix + common });
		}
		if (old > common)
		{
			steps.push_back({ kDelete, index + static_cast<int>(common), static_cast<int>(old - common), 0, 0 });
		}
		else if (current > common)
		{
			steps.push_back({ kInsert, index + static_cast<int>(common), static_cast<int>(current - common), prefix + common, prefix + current });
		}
		return steps;
	}

	template <class FieldT, class ItemT>
	std::vector<ItemT*> Items(const std::list<FieldT*>& fields)
	{
		std::vector<ItemT*> all;
		for (auto field : fields)
		{
			all.insert(all.end(), field->m_arr.begin(), field->m_arr.end());
		}
		return all;
	}

	F_COCC* CoordinateControl(const Step& step)
	{
		auto control = new F_COCC();
		control->m_coui = step.instruction;
		control->m_coix = step.index;
		control->m_ncor = step.count;
		return control;
	}

	// ---- what was made ----

	void Count(S101UpdateMade& made, int instruction)
	{
		if (instruction == kInsert)
		{
			made.inserted++;
		}
		else if (instruction == kDelete)
		{
			made.deleted++;
		}
		else
		{
			made.modified++;
		}
	}

	bool EditionAndUpdate(const std::wstring& dsed, int& edition, int& update)
	{
		edition = 0;
		update = 0;
		if (dsed.empty() || !std::iswdigit(dsed.front()))
		{
			return false;
		}
		try
		{
			size_t used = 0;
			edition = std::stoi(dsed, &used);
			if (used < dsed.size() && dsed[used] == L'.' && used + 1 < dsed.size())
			{
				update = std::stoi(dsed.substr(used + 1));
			}
		}
		catch (...)
		{
			return false;
		}
		return true;
	}

	std::wstring Stem(const std::wstring& fileName)
	{
		auto stem = std::filesystem::path(fileName).stem().wstring();
		std::transform(stem.begin(), stem.end(), stem.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towupper(c)); });
		return stem;
	}

	std::wstring Today()
	{
		const std::chrono::year_month_day day{ std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now()) };
		return std::format(L"{:04}{:02}{:02}", static_cast<int>(day.year()), static_cast<unsigned>(day.month()), static_cast<unsigned>(day.day()));
	}
}

std::wstring S101Cell::UpdateFilePath(const std::wstring& basePath, int updateNumber)
{
	wchar_t extension[8];
	swprintf(extension, 8, L".%03d", updateNumber);
	std::filesystem::path path(basePath);
	path.replace_extension(extension);
	return path.wstring();
}

S101UpdateMade S101Cell::MakeUpdateFile(const std::wstring& beforePath, const std::wstring& updatePath, const std::wstring& referenceDate)
{
	S101UpdateMade made;

	S101Cell before(GetFC());
	if (!before.Open(beforePath))
	{
		made.message = "the cell as it was could not be read";
		return made;
	}

	S101Cell update(GetFC());
	made = MakeUpdate(before, update, referenceDate);
	if (!made.made)
	{
		return made;
	}

	// The name of the dataset is the name of its file.
	update.m_dsgir.m_dsid.m_dsnm = std::filesystem::path(updatePath).filename().wstring();
	if (!update.Save(updatePath))
	{
		made.made = false;
		made.message = "the update file could not be written";
	}
	return made;
}

S101UpdateMade S101Cell::MakeUpdate(S101Cell& before, S101Cell& update, const std::wstring& referenceDate)
{
	S101UpdateMade made;

	if (&before == this || &update == this || &update == &before)
	{
		made.message = "the cell before, the cell now and the update are three datasets";
		return made;
	}
	if (isUpdate() || before.isUpdate())
	{
		made.message = "an update is made from two base cells";
		return made;
	}

	auto& beforeId = before.m_dsgir.m_dsid;
	auto& nowId = m_dsgir.m_dsid;
	if (!beforeId.m_dsnm.empty() && !nowId.m_dsnm.empty() && Stem(beforeId.m_dsnm) != Stem(nowId.m_dsnm))
	{
		made.message = "the two cells are not the same dataset";
		return made;
	}

	int edition = 0, number = 0, nowEdition = 0, nowNumber = 0;
	EditionAndUpdate(beforeId.m_dsed, edition, number);
	if (EditionAndUpdate(nowId.m_dsed, nowEdition, nowNumber) && (nowEdition != edition || nowNumber != number))
	{
		made.message = "the two cells are not of the same edition and update";
		return made;
	}
	if (edition < 1)
	{
		edition = 1;
	}

	// The identification and the code tables of the cell now, as an update of the next number.
	update.m_dsgir = m_dsgir;
	auto& id = update.m_dsgir.m_dsid;
	id.m_prof = L"2";
	id.m_dsed = std::to_wstring(edition) + L"." + std::to_wstring(number + 1);
	id.m_dsrd = referenceDate.empty() ? Today() : referenceDate;
	id.m_dsnm = std::filesystem::path(UpdateFilePath(nowId.m_dsnm.empty() ? L"update.000" : nowId.m_dsnm, number + 1)).filename().wstring();

	CodeTables codes;
	codes.from = &before.m_dsgir;
	codes.to = &update.m_dsgir;

	// Information types.
	for (auto old : before.vecInformation)
	{
		const auto key = static_cast<std::int64_t>(old->m_irid.m_name.GetName());
		auto now = GetInformationRecord(key);
		auto change = new R_InformationRecord();
		change->m_irid = old->m_irid;
		change->m_irid.m_rver = old->m_irid.m_rver + 1;
		if (now == nullptr)
		{
			change->m_irid.NITC(codes.InformationType(old->m_irid.NITC()));
			change->m_irid.m_ruin = kDelete;
		}
		else
		{
			change->m_irid.NITC(now->m_irid.NITC());
			change->m_irid.m_ruin = kModify;
			if (auto attributes = AttributeChanges(old->m_attr, now->m_attr, codes))
			{
				change->m_attr.push_back(attributes);
			}
			InformationAssociationChanges(old->m_inas, now->m_inas, codes, change->m_inas);
			if (change->m_attr.empty() && change->m_inas.empty() && codes.InformationType(old->m_irid.NITC()) == now->m_irid.NITC())
			{
				delete change;
				continue;
			}
		}
		Count(made, change->m_irid.m_ruin);
		update.InsertInformationRecord(key, change);
	}
	for (auto now : vecInformation)
	{
		const auto key = static_cast<std::int64_t>(now->m_irid.m_name.GetName());
		if (before.GetInformationRecord(key) == nullptr)
		{
			auto change = new R_InformationRecord(*now);
			change->m_irid.m_ruin = kInsert;
			Count(made, kInsert);
			update.InsertInformationRecord(key, change);
		}
	}

	// Points.
	for (auto old : before.vecPoint)
	{
		const auto key = static_cast<std::int64_t>(old->m_prid.m_name.GetName());
		auto now = GetPointRecord(key);
		auto change = new R_PointRecord();
		change->m_prid = old->m_prid;
		change->m_prid.m_rver = old->m_prid.m_rver + 1;
		if (now == nullptr)
		{
			change->m_prid.m_ruin = kDelete;
		}
		else
		{
			change->m_prid.m_ruin = kModify;
			InformationAssociationChanges(old->m_inas, now->m_inas, codes, change->m_inas);
			if (now->m_c2it && (old->m_c2it == nullptr || old->m_c2it->m_xcoo != now->m_c2it->m_xcoo || old->m_c2it->m_ycoo != now->m_c2it->m_ycoo))
			{
				change->m_c2it = new F_C2IT(*now->m_c2it);
			}
			if (now->m_c3it && (old->m_c3it == nullptr || old->m_c3it->m_xcoo != now->m_c3it->m_xcoo || old->m_c3it->m_ycoo != now->m_c3it->m_ycoo
				|| old->m_c3it->m_zcoo != now->m_c3it->m_zcoo))
			{
				change->m_c3it = new F_C3IT(*now->m_c3it);
			}
			if (change->m_inas.empty() && change->m_c2it == nullptr && change->m_c3it == nullptr)
			{
				delete change;
				continue;
			}
		}
		Count(made, change->m_prid.m_ruin);
		update.InsertPointRecord(key, change);
	}
	for (auto now : vecPoint)
	{
		const auto key = static_cast<std::int64_t>(now->m_prid.m_name.GetName());
		if (before.GetPointRecord(key) == nullptr)
		{
			auto change = new R_PointRecord(*now);
			change->m_prid.m_ruin = kInsert;
			Count(made, kInsert);
			update.InsertPointRecord(key, change);
		}
	}

	// Multi points.
	for (auto old : before.vecMultiPoint)
	{
		const auto key = static_cast<std::int64_t>(old->m_mrid.m_name.GetName());
		auto now = GetMultiPointRecord(key);
		if (now == nullptr)
		{
			auto change = new R_MultiPointRecord();
			change->m_mrid = old->m_mrid;
			change->m_mrid.m_rver = old->m_mrid.m_rver + 1;
			change->m_mrid.m_ruin = kDelete;
			Count(made, kDelete);
			update.InsertMultiPointRecord(key, change);
			continue;
		}

		const bool threeDimensions = !now->m_c3il.empty() || !old->m_c3il.empty();
		std::vector<Step> steps;
		const auto old3 = Items<F_C3IL, C3IL>(old->m_c3il);
		const auto now3 = Items<F_C3IL, C3IL>(now->m_c3il);
		const auto old2 = Items<F_C2IL, C2IL>(old->m_c2il);
		const auto now2 = Items<F_C2IL, C2IL>(now->m_c2il);
		if (threeDimensions)
		{
			steps = Steps(old3, now3, [](C3IL* a, C3IL* b) { return a->m_xcoo == b->m_xcoo && a->m_ycoo == b->m_ycoo && a->m_zcoo == b->m_zcoo; });
		}
		else
		{
			steps = Steps(old2, now2, [](C2IL* a, C2IL* b) { return a->m_xcoo == b->m_xcoo && a->m_ycoo == b->m_ycoo; });
		}

		std::list<F_INAS*> associations;
		InformationAssociationChanges(old->m_inas, now->m_inas, codes, associations);
		if (steps.empty() && associations.empty())
		{
			continue;
		}

		// A record for each step; one with no control field when only associations changed.
		const size_t records = (std::max)(steps.size(), static_cast<size_t>(1));
		for (size_t i = 0; i < records; i++)
		{
			auto change = new R_MultiPointRecord();
			change->m_mrid = old->m_mrid;
			change->m_mrid.m_rver = old->m_mrid.m_rver + 1 + static_cast<int>(i);
			change->m_mrid.m_ruin = kModify;
			if (i == 0)
			{
				change->m_inas = associations;
			}
			if (i < steps.size())
			{
				const Step& step = steps[i];
				change->m_cocc = CoordinateControl(step);
				if (threeDimensions && step.last > step.first)
				{
					auto field = new F_C3IL();
					field->m_vcid = now->m_c3il.empty() ? field->m_vcid : now->m_c3il.front()->m_vcid;
					for (size_t at = step.first; at < step.last; at++)
					{
						field->Insert(now3[at]->m_xcoo, now3[at]->m_ycoo, now3[at]->m_zcoo);
					}
					change->m_c3il.push_back(field);
				}
				else if (step.last > step.first)
				{
					auto field = new F_C2IL();
					for (size_t at = step.first; at < step.last; at++)
					{
						field->Insert(now2[at]->m_xcoo, now2[at]->m_ycoo);
					}
					change->m_c2il.push_back(field);
				}
			}
			update.InsertMultiPointRecord(key, change);
		}
		Count(made, kModify);
	}
	for (auto now : vecMultiPoint)
	{
		const auto key = static_cast<std::int64_t>(now->m_mrid.m_name.GetName());
		if (before.GetMultiPointRecord(key) == nullptr)
		{
			auto change = new R_MultiPointRecord(*now);
			change->m_mrid.m_ruin = kInsert;
			Count(made, kInsert);
			update.InsertMultiPointRecord(key, change);
		}
	}

	// Curves.
	for (auto old : before.vecCurve)
	{
		const auto key = static_cast<std::int64_t>(old->m_crid.m_name.GetName());
		auto now = GetCurveRecord(key);
		if (now == nullptr)
		{
			auto change = new R_CurveRecord();
			change->m_crid = old->m_crid;
			change->m_crid.m_rver = old->m_crid.m_rver + 1;
			change->m_crid.m_ruin = kDelete;
			Count(made, kDelete);
			update.InsertCurveRecord(key, change);
			continue;
		}

		const auto oldCoordinates = Items<F_C2IL, C2IL>(old->m_c2il);
		const auto nowCoordinates = Items<F_C2IL, C2IL>(now->m_c2il);
		const auto steps = Steps(oldCoordinates, nowCoordinates, [](C2IL* a, C2IL* b) { return a->m_xcoo == b->m_xcoo && a->m_ycoo == b->m_ycoo; });

		std::list<F_INAS*> associations;
		InformationAssociationChanges(old->m_inas, now->m_inas, codes, associations);

		// The points the curve begins and ends at.
		bool ends = (old->m_ptas == nullptr) != (now->m_ptas == nullptr);
		if (!ends && now->m_ptas)
		{
			ends = old->m_ptas->m_arr.size() != now->m_ptas->m_arr.size();
			for (size_t i = 0; !ends && i < now->m_ptas->m_arr.size(); i++)
			{
				ends = !SameName(old->m_ptas->m_arr[i]->m_name, now->m_ptas->m_arr[i]->m_name) || old->m_ptas->m_arr[i]->m_topi != now->m_ptas->m_arr[i]->m_topi;
			}
		}
		const bool interpolation = now->m_segh && (old->m_segh == nullptr || old->m_segh->m_intp != now->m_segh->m_intp);

		if (steps.empty() && associations.empty() && !ends && !interpolation)
		{
			continue;
		}

		const size_t records = (std::max)(steps.size(), static_cast<size_t>(1));
		for (size_t i = 0; i < records; i++)
		{
			auto change = new R_CurveRecord();
			change->m_crid = old->m_crid;
			change->m_crid.m_rver = old->m_crid.m_rver + 1 + static_cast<int>(i);
			change->m_crid.m_ruin = kModify;
			if (i == 0)
			{
				change->m_inas = associations;
				if (ends && now->m_ptas)
				{
					change->m_ptas = new F_PTAS(*now->m_ptas);
				}
			}
			// The coordinates are those of the segment: its header goes with them.
			if ((i < steps.size() || (i == 0 && interpolation)) && now->m_segh)
			{
				change->m_segh = new F_SEGH(*now->m_segh);
			}
			if (i < steps.size())
			{
				const Step& step = steps[i];
				change->m_cocc = CoordinateControl(step);
				if (step.last > step.first)
				{
					auto field = new F_C2IL();
					for (size_t at = step.first; at < step.last; at++)
					{
						field->Insert(nowCoordinates[at]->m_xcoo, nowCoordinates[at]->m_ycoo);
					}
					change->m_c2il.push_back(field);
				}
			}
			update.InsertCurveRecord(key, change);
		}
		Count(made, kModify);
	}
	for (auto now : vecCurve)
	{
		const auto key = static_cast<std::int64_t>(now->m_crid.m_name.GetName());
		if (before.GetCurveRecord(key) == nullptr)
		{
			auto change = new R_CurveRecord(*now);
			change->m_crid.m_ruin = kInsert;
			Count(made, kInsert);
			update.InsertCurveRecord(key, change);
		}
	}

	// Composite curves.
	for (auto old : before.vecComposite)
	{
		const auto key = static_cast<std::int64_t>(old->m_ccid.m_name.GetName());
		auto now = GetCompositeCurveRecord(key);
		if (now == nullptr)
		{
			auto change = new R_CompositeRecord();
			change->m_ccid = old->m_ccid;
			change->m_ccid.m_rver = old->m_ccid.m_rver + 1;
			change->m_ccid.m_ruin = kDelete;
			Count(made, kDelete);
			update.InsertCompositeCurveRecord(key, change);
			continue;
		}

		const auto oldCurves = Items<F_CUCO, CUCO>(old->m_cuco);
		const auto nowCurves = Items<F_CUCO, CUCO>(now->m_cuco);
		const auto steps = Steps(oldCurves, nowCurves, [](CUCO* a, CUCO* b) { return SameName(a->m_name, b->m_name) && a->m_ornt == b->m_ornt; });

		std::list<F_INAS*> associations;
		InformationAssociationChanges(old->m_inas, now->m_inas, codes, associations);
		if (steps.empty() && associations.empty())
		{
			continue;
		}

		const size_t records = (std::max)(steps.size(), static_cast<size_t>(1));
		for (size_t i = 0; i < records; i++)
		{
			auto change = new R_CompositeRecord();
			change->m_ccid = old->m_ccid;
			change->m_ccid.m_rver = old->m_ccid.m_rver + 1 + static_cast<int>(i);
			change->m_ccid.m_ruin = kModify;
			if (i == 0)
			{
				change->m_inas = associations;
			}
			if (i < steps.size())
			{
				const Step& step = steps[i];
				change->m_ccoc = new F_CCOC();
				change->m_ccoc->m_ccui = step.instruction;
				change->m_ccoc->m_ccix = step.index;
				change->m_ccoc->m_ncco = step.count;
				if (step.last > step.first)
				{
					auto field = new F_CUCO();
					for (size_t at = step.first; at < step.last; at++)
					{
						field->m_arr.push_back(new CUCO(*nowCurves[at]));
					}
					change->m_cuco.push_back(field);
				}
			}
			update.InsertCompositeCurveRecord(key, change);
		}
		Count(made, kModify);
	}
	for (auto now : vecComposite)
	{
		const auto key = static_cast<std::int64_t>(now->m_ccid.m_name.GetName());
		if (before.GetCompositeCurveRecord(key) == nullptr)
		{
			auto change = new R_CompositeRecord(*now);
			change->m_ccid.m_ruin = kInsert;
			Count(made, kInsert);
			update.InsertCompositeCurveRecord(key, change);
		}
	}

	// Surfaces.
	for (auto old : before.vecSurface)
	{
		const auto key = static_cast<std::int64_t>(old->m_srid.m_name.GetName());
		auto now = GetSurfaceRecord(key);
		auto change = new R_SurfaceRecord();
		change->m_srid = old->m_srid;
		change->m_srid.m_rver = old->m_srid.m_rver + 1;
		if (now == nullptr)
		{
			change->m_srid.m_ruin = kDelete;
		}
		else
		{
			change->m_srid.m_ruin = kModify;
			InformationAssociationChanges(old->m_inas, now->m_inas, codes, change->m_inas);
			if (auto rings = RingChanges(old->m_rias, now->m_rias))
			{
				change->m_rias.push_back(rings);
			}
			if (change->m_inas.empty() && change->m_rias.empty())
			{
				delete change;
				continue;
			}
		}
		Count(made, change->m_srid.m_ruin);
		update.InsertSurfaceRecord(key, change);
	}
	for (auto now : vecSurface)
	{
		const auto key = static_cast<std::int64_t>(now->m_srid.m_name.GetName());
		if (before.GetSurfaceRecord(key) == nullptr)
		{
			auto change = new R_SurfaceRecord(*now);
			change->m_srid.m_ruin = kInsert;
			Count(made, kInsert);
			update.InsertSurfaceRecord(key, change);
		}
	}

	// Features.
	for (auto old : before.vecFeature)
	{
		const auto key = static_cast<std::int64_t>(old->m_frid.m_name.GetName());
		auto now = GetFeatureRecord(key);
		auto change = new R_FeatureRecord();
		change->m_frid = old->m_frid;
		change->m_frid.m_rver = old->m_frid.m_rver + 1;
		change->m_foid = old->m_foid;
		if (now == nullptr)
		{
			change->m_frid.m_nftc = codes.FeatureType(old->m_frid.m_nftc);
			change->m_frid.m_ruin = kDelete;
		}
		else
		{
			change->m_frid.m_nftc = now->m_frid.m_nftc;
			change->m_frid.m_ruin = kModify;
			change->m_foid = now->m_foid;
			if (auto attributes = AttributeChanges(old->m_attr, now->m_attr, codes))
			{
				change->m_attr.push_back(attributes);
			}
			InformationAssociationChanges(old->m_inas, now->m_inas, codes, change->m_inas);
			FeatureAssociationChanges(old->m_fasc, now->m_fasc, codes, change->m_fasc);
			if (auto spatial = SpatialAssociationChanges(old->m_spas, now->m_spas))
			{
				change->m_spas.push_back(spatial);
			}
			if (auto masks = MaskChanges(old->m_mask, now->m_mask))
			{
				change->m_mask.push_back(masks);
			}
			if (change->m_attr.empty() && change->m_inas.empty() && change->m_fasc.empty() && change->m_spas.empty() && change->m_mask.empty()
				&& codes.FeatureType(old->m_frid.m_nftc) == now->m_frid.m_nftc)
			{
				delete change;
				continue;
			}
		}
		Count(made, change->m_frid.m_ruin);
		update.InsertFeatureRecord(key, change);
	}
	for (auto now : vecFeature)
	{
		const auto key = static_cast<std::int64_t>(now->m_frid.m_name.GetName());
		if (before.GetFeatureRecord(key) == nullptr)
		{
			auto change = new R_FeatureRecord();
			change->m_frid = now->m_frid;
			change->m_frid.m_ruin = kInsert;
			change->m_foid = now->m_foid;
			for (auto field : now->m_attr) { change->m_attr.push_back(new F_ATTR(*field)); }
			for (auto field : now->m_inas) { change->m_inas.push_back(new F_INAS(*field)); }
			for (auto field : now->m_spas) { change->m_spas.push_back(new F_SPAS(*field)); }
			for (auto field : now->m_fasc) { change->m_fasc.push_back(new F_FASC(*field)); }
			for (auto field : now->m_mask) { change->m_mask.push_back(new F_MASK(*field)); }
			Count(made, kInsert);
			update.InsertFeatureRecord(key, change);
		}
	}

	if (made.inserted + made.deleted + made.modified == 0)
	{
		made.message = "the cell is as it was: there is nothing to put in an update";
		return made;
	}

	auto& counts = update.m_dsgir.m_dssi;
	counts.m_noir = static_cast<int>(update.vecInformation.size());
	counts.m_nopn = static_cast<int>(update.vecPoint.size());
	counts.m_nomn = static_cast<int>(update.vecMultiPoint.size());
	counts.m_nocn = static_cast<int>(update.vecCurve.size());
	counts.m_noxn = static_cast<int>(update.vecComposite.size());
	counts.m_nosn = static_cast<int>(update.vecSurface.size());
	counts.m_nofr = static_cast<int>(update.vecFeature.size());

	made.made = true;
	made.edition = edition;
	made.updateNumber = number + 1;
	return made;
}
