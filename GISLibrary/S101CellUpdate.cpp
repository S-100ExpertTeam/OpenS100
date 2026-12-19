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
#include <cwctype>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

// An update dataset (S-100 Part 10a, application profile 2: the ".001", ".002" ... files of a
// cell) put into the base cell.
//
// Every record of an update says what is done with it (RUIN): 1 insert, 2 delete, 3 modify. A
// modified record carries only what changes, each part with an instruction of its own (ATIN, IUIN,
// FAUI, SAUI, MUIN, RAUI, COUI, CCUI). The update has its own numeric codes for the feature
// types, attributes, associations and roles: they are read through its own tables and written
// with the codes of the base.

namespace
{
	const int kInsert = 1;
	const int kDelete = 2;
	const int kModify = 3;

	// The numeric code of the base for the thing that has the numeric code `code` in the update.
	// Something the update's table does not name keeps its code.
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

	// ---- attributes ----

	struct AttributeNode
	{
		int code = 0;
		std::wstring value;
		std::vector<std::unique_ptr<AttributeNode>> children;
	};

	// The place among the children of `parent` of the `index`-th (from 1) child with `code`, or the
	// number of children when there is none.
	size_t PlaceOf(AttributeNode* parent, int code, int index)
	{
		int seen = 0;
		for (size_t i = 0; i < parent->children.size(); i++)
		{
			if (parent->children[i]->code == code && ++seen == index)
			{
				return i;
			}
		}
		return parent->children.size();
	}

	// Where a new `index`-th child with `code` goes: before the one that has that index now, else
	// behind the last one with the code, else at the end.
	size_t PlaceForNew(AttributeNode* parent, int code, int index)
	{
		const auto at = PlaceOf(parent, code, index);
		if (at < parent->children.size())
		{
			return at;
		}
		for (size_t i = parent->children.size(); i > 0; i--)
		{
			if (parent->children[i - 1]->code == code)
			{
				return i;
			}
		}
		return parent->children.size();
	}

	void Flatten(AttributeNode* parent, int parentIndex, std::vector<ATTR*>& out)
	{
		std::vector<std::pair<int, int>> counts; // code, how many so far
		for (auto& child : parent->children)
		{
			int index = 1;
			auto found = std::find_if(counts.begin(), counts.end(), [&](const auto& item) { return item.first == child->code; });
			if (found == counts.end())
			{
				counts.emplace_back(child->code, 1);
			}
			else
			{
				index = ++found->second;
			}

			out.push_back(new ATTR(child->code, index, parentIndex, kInsert, child->value));
			Flatten(child.get(), static_cast<int>(out.size()), out);
		}
	}

	// The attributes of a base record (`base`, flat, each with the place of its parent) changed as
	// the attributes of the update record say. In the update PAIX is a place in the update's own
	// list: a complex attribute is named there (as "modify") so that what is under it can be
	// reached. The number of instructions that found nothing to work on.
	int ApplyAttributes(std::vector<ATTR*>& base, const std::vector<ATTR*>& update, const CodeTables& codes)
	{
		if (update.empty())
		{
			return 0;
		}

		AttributeNode root;
		std::vector<AttributeNode*> baseNodes;
		for (auto attr : base)
		{
			auto parent = &root;
			if (attr->m_paix >= 1 && attr->m_paix <= static_cast<int>(baseNodes.size()))
			{
				parent = baseNodes[attr->m_paix - 1];
			}
			auto node = std::make_unique<AttributeNode>();
			node->code = attr->m_natc;
			node->value = attr->m_atvl;
			baseNodes.push_back(node.get());
			parent->children.push_back(std::move(node));
		}

		int missed = 0;
		std::vector<AttributeNode*> reached; // the base node of each attribute of the update
		for (auto attr : update)
		{
			AttributeNode* parent = &root;
			if (attr->m_paix >= 1)
			{
				parent = attr->m_paix <= static_cast<int>(reached.size()) ? reached[attr->m_paix - 1] : nullptr;
			}
			if (parent == nullptr)
			{
				reached.push_back(nullptr);
				missed++;
				continue;
			}

			const int code = codes.Attribute(attr->m_natc);
			const int index = attr->m_atix < 1 ? 1 : attr->m_atix;

			if (attr->m_atin == kInsert)
			{
				auto node = std::make_unique<AttributeNode>();
				node->code = code;
				node->value = attr->m_atvl;
				reached.push_back(node.get());
				parent->children.insert(parent->children.begin() + PlaceForNew(parent, code, index), std::move(node));
				continue;
			}

			const auto at = PlaceOf(parent, code, index);
			if (at >= parent->children.size())
			{
				reached.push_back(nullptr);
				missed++;
				continue;
			}

			if (attr->m_atin == kDelete)
			{
				parent->children.erase(parent->children.begin() + at);
				reached.push_back(nullptr);
			}
			else
			{
				parent->children[at]->value = attr->m_atvl;
				reached.push_back(parent->children[at].get());
			}
		}

		for (auto attr : base)
		{
			delete attr;
		}
		base.clear();
		Flatten(&root, 0, base);
		return missed;
	}

	int ApplyAttributes(std::list<F_ATTR*>& base, const std::list<F_ATTR*>& update, const CodeTables& codes)
	{
		std::vector<ATTR*> changes;
		for (auto field : update)
		{
			changes.insert(changes.end(), field->m_arr.begin(), field->m_arr.end());
		}
		if (changes.empty())
		{
			return 0;
		}

		// One field holds the attributes of a record: PAIX counts through all of them.
		if (base.empty())
		{
			base.push_back(new F_ATTR());
		}
		auto first = base.front();
		while (base.size() > 1)
		{
			auto extra = base.back();
			first->m_arr.insert(first->m_arr.end(), extra->m_arr.begin(), extra->m_arr.end());
			extra->m_arr.clear();
			delete extra;
			base.pop_back();
		}

		const int missed = ApplyAttributes(first->m_arr, changes, codes);
		if (first->m_arr.empty())
		{
			delete first;
			base.clear();
		}
		return missed;
	}

	// The attributes of an inserted record or association, with the codes of the base.
	void TranslateAttributes(std::vector<ATTR*>& attributes, const CodeTables& codes)
	{
		for (auto attr : attributes)
		{
			attr->m_natc = codes.Attribute(attr->m_natc);
			attr->m_atin = kInsert;
		}
	}

	// ---- associations ----

	bool SameName(RecordName a, RecordName b)
	{
		return a.RCNM == b.RCNM && a.RCID == b.RCID;
	}

	int ApplyInformationAssociations(std::list<F_INAS*>& base, const std::list<F_INAS*>& update, const CodeTables& codes)
	{
		int missed = 0;
		for (auto change : update)
		{
			const int association = codes.InformationAssociation(change->m_niac);
			const int role = codes.Role(change->m_narc);
			auto found = std::find_if(base.begin(), base.end(), [&](F_INAS* item) {
				return SameName(item->m_name, change->m_name) && item->m_niac == association && item->m_narc == role; });

			if (change->m_iuin == kInsert)
			{
				if (found != base.end())
				{
					missed++;
					continue;
				}
				auto copy = new F_INAS(*change);
				copy->m_niac = association;
				copy->m_narc = role;
				TranslateAttributes(copy->m_arr, codes);
				base.push_back(copy);
			}
			else if (found == base.end())
			{
				missed++;
			}
			else if (change->m_iuin == kDelete)
			{
				delete *found;
				base.erase(found);
			}
			else
			{
				missed += ApplyAttributes((*found)->m_arr, change->m_arr, codes);
			}
		}
		return missed;
	}

	int ApplyFeatureAssociations(std::list<F_FASC*>& base, const std::list<F_FASC*>& update, const CodeTables& codes)
	{
		int missed = 0;
		for (auto change : update)
		{
			const int association = codes.FeatureAssociation(change->m_nfac);
			const int role = codes.Role(change->m_narc);
			auto found = std::find_if(base.begin(), base.end(), [&](F_FASC* item) {
				return SameName(item->m_name, change->m_name) && item->m_nfac == association && item->m_narc == role; });

			if (change->m_faui == kInsert)
			{
				if (found != base.end())
				{
					missed++;
					continue;
				}
				auto copy = new F_FASC(*change);
				copy->m_nfac = association;
				copy->m_narc = role;
				TranslateAttributes(copy->m_arr, codes);
				base.push_back(copy);
			}
			else if (found == base.end())
			{
				missed++;
			}
			else if (change->m_faui == kDelete)
			{
				delete *found;
				base.erase(found);
			}
			else
			{
				missed += ApplyAttributes((*found)->m_arr, change->m_arr, codes);
			}
		}
		return missed;
	}

	// ---- geometry of a feature ----

	int ApplySpatialAssociations(std::list<F_SPAS*>& base, const std::list<F_SPAS*>& update)
	{
		int missed = 0;
		for (auto field : update)
		{
			for (auto change : field->m_arr)
			{
				bool found = false;
				for (auto baseField : base)
				{
					auto& items = baseField->m_arr;
					auto at = std::find_if(items.begin(), items.end(), [&](SPAS* item) { return SameName(item->m_name, change->m_name); });
					if (at == items.end())
					{
						continue;
					}
					found = true;
					if (change->m_saui == kDelete)
					{
						delete *at;
						items.erase(at);
					}
					break;
				}

				if (change->m_saui == kDelete)
				{
					missed += found ? 0 : 1;
				}
				else if (found)
				{
					missed++;
				}
				else
				{
					if (base.empty())
					{
						base.push_back(new F_SPAS());
					}
					auto copy = new SPAS(*change);
					copy->m_saui = kInsert;
					base.front()->m_arr.push_back(copy);
				}
			}
		}

		// A field that lost all it had is not written.
		for (auto i = base.begin(); i != base.end(); )
		{
			if ((*i)->m_arr.empty())
			{
				delete *i;
				i = base.erase(i);
			}
			else
			{
				++i;
			}
		}
		return missed;
	}

	int ApplyMasks(std::list<F_MASK*>& base, const std::list<F_MASK*>& update)
	{
		int missed = 0;
		for (auto field : update)
		{
			for (auto change : field->listMask)
			{
				F_MASK* holder = nullptr;
				MASK* existing = nullptr;
				for (auto baseField : base)
				{
					existing = baseField->GetMask(change->m_name);
					if (existing)
					{
						holder = baseField;
						break;
					}
				}

				if (change->m_muin == kDelete)
				{
					if (existing == nullptr)
					{
						missed++;
						continue;
					}
					holder->DeleteMask(change->m_name);
					delete existing;
				}
				else if (existing)
				{
					existing->m_mind = change->m_mind;
				}
				else
				{
					if (base.empty())
					{
						base.push_back(new F_MASK());
					}
					base.front()->AddMask(change->m_name, change->m_mind, kInsert);
				}
			}
		}

		for (auto i = base.begin(); i != base.end(); )
		{
			if ((*i)->getCount() == 0)
			{
				delete *i;
				i = base.erase(i);
			}
			else
			{
				++i;
			}
		}
		return missed;
	}

	// ---- lists with a control field (COCC, CCOC) ----

	// The items of the fields of a record gathered in its first field, where the index of the
	// control field counts.
	template <class FieldT>
	FieldT* Gathered(std::list<FieldT*>& fields)
	{
		if (fields.empty())
		{
			fields.push_back(new FieldT());
		}
		auto first = fields.front();
		while (fields.size() > 1)
		{
			auto extra = fields.back();
			first->m_arr.insert(first->m_arr.end(), extra->m_arr.begin(), extra->m_arr.end());
			extra->m_arr.clear();
			delete extra;
			fields.pop_back();
		}
		return first;
	}

	// `instruction` done on the items of `base`: `count` items from place `index` (from 1) are
	// taken out (delete), put in (insert) or replaced (modify) by copies of those of `update`.
	template <class FieldT, class ItemT>
	bool ApplyControlled(std::list<FieldT*>& base, const std::list<FieldT*>& update, int instruction, int index, int count)
	{
		std::vector<ItemT*> incoming;
		for (auto field : update)
		{
			incoming.insert(incoming.end(), field->m_arr.begin(), field->m_arr.end());
		}

		auto& items = Gathered(base)->m_arr;
		if (index < 1)
		{
			index = 1;
		}
		auto at = items.begin();
		for (int i = 1; i < index && at != items.end(); i++)
		{
			++at;
		}

		if (instruction == kDelete || instruction == kModify)
		{
			const int taken = instruction == kDelete ? count : static_cast<int>(incoming.size());
			for (int i = 0; i < taken && at != items.end(); i++)
			{
				delete *at;
				at = items.erase(at);
			}
		}
		if (instruction == kInsert || instruction == kModify)
		{
			for (auto item : incoming)
			{
				items.insert(at, new ItemT(*item));
			}
		}
		return true;
	}

	// ---- records ----

	template <class RecordT>
	bool TakeOutRecord(s100::RecordMap<RecordT>& map, std::vector<RecordT*>& records, std::int64_t key)
	{
		RecordT* record = nullptr;
		if (!s100::Lookup(map, key, record) || record == nullptr)
		{
			return false;
		}
		map.erase(key);
		records.erase(std::remove(records.begin(), records.end(), record), records.end());
		delete record;
		return true;
	}

	void Count(S101UpdateReport& report, int instruction, bool done)
	{
		if (!done)
		{
			report.skipped++;
		}
		else if (instruction == kInsert)
		{
			report.inserted++;
		}
		else if (instruction == kDelete)
		{
			report.deleted++;
		}
		else
		{
			report.modified++;
		}
	}

	// "2.1" is edition 2, update 1.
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
}

bool S101Cell::Update(S101Cell* cell)
{
	if (cell == nullptr)
	{
		return false;
	}

	// The update belongs to this cell from here on, as before.
	updates.push_back(cell);
	return ApplyUpdate(*cell).applied;
}

S101UpdateReport S101Cell::ApplyUpdateFile(const std::wstring& path)
{
	S101UpdateReport report;

	S101Cell update(GetFC());
	if (!update.Open(path))
	{
		report.message = "the update file could not be read";
		return report;
	}
	return ApplyUpdate(update);
}

std::vector<std::wstring> S101Cell::FindUpdateFiles(const std::wstring& basePath)
{
	std::vector<std::wstring> files;

	std::error_code error;
	std::filesystem::path path(basePath);
	for (int number = 1; number <= 999; number++)
	{
		wchar_t extension[8];
		swprintf(extension, 8, L".%03d", number);
		path.replace_extension(extension);
		if (!std::filesystem::is_regular_file(path, error))
		{
			break;
		}
		files.push_back(path.wstring());
	}
	return files;
}

S101UpdateReport S101Cell::ApplyUpdate(S101Cell& update)
{
	S101UpdateReport report;

	if (&update == this)
	{
		report.message = "a cell is not an update of itself";
		return report;
	}
	if (!update.isUpdate())
	{
		report.message = "the file is not an update dataset (application profile 2)";
		return report;
	}
	if (isUpdate())
	{
		report.message = "an update is applied to a base cell, not to another update";
		return report;
	}

	auto& baseId = m_dsgir.m_dsid;
	auto& updateId = update.m_dsgir.m_dsid;

	if (!baseId.m_dsnm.empty() && !updateId.m_dsnm.empty() && Stem(baseId.m_dsnm) != Stem(updateId.m_dsnm))
	{
		report.message = "the update is of another cell";
		return report;
	}

	int baseEdition = 0, baseUpdate = 0, edition = 0, number = 0;
	if (EditionAndUpdate(baseId.m_dsed, baseEdition, baseUpdate) && EditionAndUpdate(updateId.m_dsed, edition, number))
	{
		if (edition != baseEdition)
		{
			report.message = "the update is of edition " + std::to_string(edition) + ", the cell of edition " + std::to_string(baseEdition);
			return report;
		}
		if (number != baseUpdate + 1)
		{
			report.message = "update " + std::to_string(baseUpdate + 1) + " is the next one of the cell, this is update " + std::to_string(number);
			return report;
		}
	}

	CodeTables codes;
	codes.from = &update.m_dsgir;
	codes.to = &m_dsgir;

	// Information types.
	for (auto change : update.vecInformation)
	{
		const auto key = static_cast<std::int64_t>(change->m_irid.m_name.GetName());
		const int instruction = change->m_irid.m_ruin;
		auto record = GetInformationRecord(key);

		if (instruction == kInsert)
		{
			if (record == nullptr)
			{
				auto copy = new R_InformationRecord(*change);
				copy->m_irid.NITC(codes.InformationType(change->m_irid.NITC()));
				for (auto field : copy->m_attr)
				{
					TranslateAttributes(field->m_arr, codes);
				}
				std::list<F_INAS*> associations;
				associations.swap(copy->m_inas);
				ApplyInformationAssociations(copy->m_inas, associations, codes);
				for (auto field : associations)
				{
					delete field;
				}
				InsertInformationRecord(key, copy);
			}
			Count(report, instruction, record == nullptr);
		}
		else if (instruction == kDelete)
		{
			Count(report, instruction, TakeOutRecord(m_infMap, vecInformation, key));
		}
		else
		{
			if (record)
			{
				record->m_irid.m_rver = change->m_irid.m_rver;
				record->m_irid.NITC(codes.InformationType(change->m_irid.NITC()));
				report.missedParts += ApplyAttributes(record->m_attr, change->m_attr, codes);
				report.missedParts += ApplyInformationAssociations(record->m_inas, change->m_inas, codes);
			}
			Count(report, instruction, record != nullptr);
		}
	}

	// Points.
	for (auto change : update.vecPoint)
	{
		const auto key = static_cast<std::int64_t>(change->m_prid.m_name.GetName());
		const int instruction = change->m_prid.m_ruin;
		auto record = GetPointRecord(key);

		if (instruction == kInsert)
		{
			if (record == nullptr)
			{
				auto copy = new R_PointRecord(*change);
				std::list<F_INAS*> associations;
				associations.swap(copy->m_inas);
				ApplyInformationAssociations(copy->m_inas, associations, codes);
				for (auto field : associations)
				{
					delete field;
				}
				InsertPointRecord(key, copy);
			}
			Count(report, instruction, record == nullptr);
		}
		else if (instruction == kDelete)
		{
			Count(report, instruction, TakeOutRecord(m_ptMap, vecPoint, key));
		}
		else
		{
			if (record)
			{
				record->m_prid.m_rver = change->m_prid.m_rver;
				report.missedParts += ApplyInformationAssociations(record->m_inas, change->m_inas, codes);
				if (change->m_c2it)
				{
					delete record->m_c2it;
					record->m_c2it = new F_C2IT(*change->m_c2it);
				}
				if (change->m_c3it)
				{
					delete record->m_c3it;
					record->m_c3it = new F_C3IT(*change->m_c3it);
				}
			}
			Count(report, instruction, record != nullptr);
		}
	}

	// Multi points.
	for (auto change : update.vecMultiPoint)
	{
		const auto key = static_cast<std::int64_t>(change->m_mrid.m_name.GetName());
		const int instruction = change->m_mrid.m_ruin;
		auto record = GetMultiPointRecord(key);

		if (instruction == kInsert)
		{
			if (record == nullptr)
			{
				auto copy = new R_MultiPointRecord(*change);
				std::list<F_INAS*> associations;
				associations.swap(copy->m_inas);
				ApplyInformationAssociations(copy->m_inas, associations, codes);
				for (auto field : associations)
				{
					delete field;
				}
				InsertMultiPointRecord(key, copy);
			}
			Count(report, instruction, record == nullptr);
		}
		else if (instruction == kDelete)
		{
			Count(report, instruction, TakeOutRecord(m_mpMap, vecMultiPoint, key));
		}
		else
		{
			if (record)
			{
				record->m_mrid.m_rver = change->m_mrid.m_rver;
				report.missedParts += ApplyInformationAssociations(record->m_inas, change->m_inas, codes);
				if (change->m_cocc)
				{
					const auto control = change->m_cocc;
					if (!record->m_c3il.empty() || !change->m_c3il.empty())
					{
						ApplyControlled<F_C3IL, C3IL>(record->m_c3il, change->m_c3il, control->m_coui, control->m_coix, control->m_ncor);
					}
					else
					{
						ApplyControlled<F_C2IL, C2IL>(record->m_c2il, change->m_c2il, control->m_coui, control->m_coix, control->m_ncor);
					}
				}
			}
			Count(report, instruction, record != nullptr);
		}
	}

	// Curves.
	for (auto change : update.vecCurve)
	{
		const auto key = static_cast<std::int64_t>(change->m_crid.m_name.GetName());
		const int instruction = change->m_crid.m_ruin;
		auto record = GetCurveRecord(key);

		if (instruction == kInsert)
		{
			if (record == nullptr)
			{
				auto copy = new R_CurveRecord(*change);
				std::list<F_INAS*> associations;
				associations.swap(copy->m_inas);
				ApplyInformationAssociations(copy->m_inas, associations, codes);
				for (auto field : associations)
				{
					delete field;
				}
				InsertCurveRecord(key, copy);
			}
			Count(report, instruction, record == nullptr);
		}
		else if (instruction == kDelete)
		{
			Count(report, instruction, TakeOutRecord(m_curMap, vecCurve, key));
		}
		else
		{
			if (record)
			{
				record->m_crid.m_rver = change->m_crid.m_rver;
				report.missedParts += ApplyInformationAssociations(record->m_inas, change->m_inas, codes);
				if (change->m_ptas)
				{
					delete record->m_ptas;
					record->m_ptas = new F_PTAS(*change->m_ptas);
				}
				if (change->m_segh)
				{
					delete record->m_segh;
					record->m_segh = new F_SEGH(*change->m_segh);
				}
				// A curve of S-101 has one segment: the coordinates are those of that segment.
				if (change->m_cocc)
				{
					const auto control = change->m_cocc;
					ApplyControlled<F_C2IL, C2IL>(record->m_c2il, change->m_c2il, control->m_coui, control->m_coix, control->m_ncor);
				}
			}
			Count(report, instruction, record != nullptr);
		}
	}

	// Composite curves.
	for (auto change : update.vecComposite)
	{
		const auto key = static_cast<std::int64_t>(change->m_ccid.m_name.GetName());
		const int instruction = change->m_ccid.m_ruin;
		auto record = GetCompositeCurveRecord(key);

		if (instruction == kInsert)
		{
			if (record == nullptr)
			{
				auto copy = new R_CompositeRecord(*change);
				std::list<F_INAS*> associations;
				associations.swap(copy->m_inas);
				ApplyInformationAssociations(copy->m_inas, associations, codes);
				for (auto field : associations)
				{
					delete field;
				}
				InsertCompositeCurveRecord(key, copy);
			}
			Count(report, instruction, record == nullptr);
		}
		else if (instruction == kDelete)
		{
			Count(report, instruction, TakeOutRecord(m_comMap, vecComposite, key));
		}
		else
		{
			if (record)
			{
				record->m_ccid.m_rver = change->m_ccid.m_rver;
				report.missedParts += ApplyInformationAssociations(record->m_inas, change->m_inas, codes);
				if (change->m_ccoc)
				{
					const auto control = change->m_ccoc;
					ApplyControlled<F_CUCO, CUCO>(record->m_cuco, change->m_cuco, control->m_ccui, control->m_ccix, control->m_ncco);
				}
			}
			Count(report, instruction, record != nullptr);
		}
	}

	// Surfaces.
	for (auto change : update.vecSurface)
	{
		const auto key = static_cast<std::int64_t>(change->m_srid.m_name.GetName());
		const int instruction = change->m_srid.m_ruin;
		auto record = GetSurfaceRecord(key);

		if (instruction == kInsert)
		{
			if (record == nullptr)
			{
				auto copy = new R_SurfaceRecord(*change);
				std::list<F_INAS*> associations;
				associations.swap(copy->m_inas);
				ApplyInformationAssociations(copy->m_inas, associations, codes);
				for (auto field : associations)
				{
					delete field;
				}
				InsertSurfaceRecord(key, copy);
			}
			Count(report, instruction, record == nullptr);
		}
		else if (instruction == kDelete)
		{
			Count(report, instruction, TakeOutRecord(m_surMap, vecSurface, key));
		}
		else
		{
			if (record)
			{
				record->m_srid.m_rver = change->m_srid.m_rver;
				report.missedParts += ApplyInformationAssociations(record->m_inas, change->m_inas, codes);
				for (auto field : change->m_rias)
				{
					for (auto ring : field->m_arr)
					{
						bool found = false;
						for (auto baseField : record->m_rias)
						{
							auto& rings = baseField->m_arr;
							auto at = std::find_if(rings.begin(), rings.end(), [&](RIAS* item) { return SameName(item->m_name, ring->m_name); });
							if (at == rings.end())
							{
								continue;
							}
							found = true;
							if (ring->m_raui == kDelete)
							{
								delete *at;
								rings.erase(at);
							}
							break;
						}

						if (ring->m_raui == kDelete || found)
						{
							report.missedParts += (ring->m_raui == kDelete) == found ? 0 : 1;
							continue;
						}
						if (record->m_rias.empty())
						{
							record->m_rias.push_back(new F_RIAS());
						}
						auto copy = new RIAS(*ring);
						copy->m_raui = kInsert;
						record->m_rias.front()->m_arr.push_back(copy);
					}
				}
			}
			Count(report, instruction, record != nullptr);
		}
	}

	// Features.
	for (auto change : update.vecFeature)
	{
		const auto key = static_cast<std::int64_t>(change->m_frid.m_name.GetName());
		const int instruction = change->m_frid.m_ruin;
		auto record = GetFeatureRecord(key);

		if (instruction == kInsert)
		{
			if (record == nullptr)
			{
				auto copy = new R_FeatureRecord();
				copy->m_frid = change->m_frid;
				copy->m_frid.m_nftc = codes.FeatureType(change->m_frid.m_nftc);
				copy->m_foid = change->m_foid;
				copy->SetCode(std::wstring(m_dsgir.GetFeatureCode(copy->m_frid.m_nftc)));
				for (auto field : change->m_attr)
				{
					auto attributes = new F_ATTR(*field);
					TranslateAttributes(attributes->m_arr, codes);
					copy->m_attr.push_back(attributes);
				}
				ApplyInformationAssociations(copy->m_inas, change->m_inas, codes);
				ApplyFeatureAssociations(copy->m_fasc, change->m_fasc, codes);
				ApplySpatialAssociations(copy->m_spas, change->m_spas);
				ApplyMasks(copy->m_mask, change->m_mask);
				InsertFeatureRecord(key, copy);
			}
			Count(report, instruction, record == nullptr);
		}
		else if (instruction == kDelete)
		{
			Count(report, instruction, TakeOutRecord(m_feaMap, vecFeature, key));
		}
		else
		{
			if (record)
			{
				record->m_frid.m_rver = change->m_frid.m_rver;
				record->m_frid.m_nftc = codes.FeatureType(change->m_frid.m_nftc);
				record->SetCode(std::wstring(m_dsgir.GetFeatureCode(record->m_frid.m_nftc)));
				report.missedParts += ApplyAttributes(record->m_attr, change->m_attr, codes);
				report.missedParts += ApplyInformationAssociations(record->m_inas, change->m_inas, codes);
				report.missedParts += ApplyFeatureAssociations(record->m_fasc, change->m_fasc, codes);
				report.missedParts += ApplySpatialAssociations(record->m_spas, change->m_spas);
				report.missedParts += ApplyMasks(record->m_mask, change->m_mask);
			}
			Count(report, instruction, record != nullptr);
		}
	}

	// The identification of the dataset follows the update; the name of the file stays.
	baseId.m_ensp = updateId.m_ensp;
	baseId.m_ened = updateId.m_ened;
	baseId.m_prsp = updateId.m_prsp;
	baseId.m_pred = updateId.m_pred;
	baseId.m_dsed = updateId.m_dsed;
	baseId.m_dsrd = updateId.m_dsrd;

	auto& counts = m_dsgir.m_dssi;
	counts.m_noir = static_cast<int>(vecInformation.size());
	counts.m_nopn = static_cast<int>(vecPoint.size());
	counts.m_nomn = static_cast<int>(vecMultiPoint.size());
	counts.m_nocn = static_cast<int>(vecCurve.size());
	counts.m_noxn = static_cast<int>(vecComposite.size());
	counts.m_nosn = static_cast<int>(vecSurface.size());
	counts.m_nofr = static_cast<int>(vecFeature.size());

	// What is made from the records - attributes, associations and geometry of the feature model -
	// is made again: a spatial record may be shared by features the update does not name.
	SetAllCode();
	for (auto information : vecInformation)
	{
		RebuildAttributes(information);
		RebuildAssociations(information);
	}
	for (auto feature : vecFeature)
	{
		RebuildAttributes(feature);
		RebuildAssociations(feature);
		RebuildGeometry(feature);
	}
	ReMBR();

	report.applied = true;
	report.edition = edition;
	report.updateNumber = number;
	return report;
}
