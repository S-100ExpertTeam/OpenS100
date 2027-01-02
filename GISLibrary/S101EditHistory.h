#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

class R_DSGIR;
class R_FeatureRecord;
class R_InformationRecord;
class Record;
class S101Cell;

// What was done to the records of an S-101 cell, taken back and done again.
//
// The tools that change a cell (S101Creator, S101VertexEditor) change its records at once. This
// keeps the records as they were: an edit is opened with Begin(), what it will change or take out
// is named with Touch...(), and End() makes one step of everything between the two, whichever
// tools were used. Records that were added are found by themselves. Edits opened within an edit
// are part of it, so that several changes are one step.
//
// The records are put back at the places they had in the cell, so an edit that is undone leaves
// the cell as it was, in the order it is written and drawn.
class S101EditHistory
{
public:
	explicit S101EditHistory(S101Cell* cell);
	~S101EditHistory();
	S101EditHistory(const S101EditHistory&) = delete;
	S101EditHistory& operator=(const S101EditHistory&) = delete;

	void Begin();
	// Ends the edit; the outermost End() makes the step. True when that one changed the cell.
	bool End();
	// Takes back what was done since the outermost Begin(), and ends every edit open.
	void Cancel();
	[[nodiscard]] bool IsOpen() const { return depth > 0; }

	// What is about to be changed or taken out. A feature is named with the spatial records it is
	// made of, and, when it is going to be deleted, with the records that point at it.
	void Touch(R_FeatureRecord* feature, bool deleted = false);
	void Touch(R_InformationRecord* information, bool deleted = false);
	void TouchSpatial(std::int64_t name);

	[[nodiscard]] std::size_t UndoCount() const { return done.size(); }
	[[nodiscard]] std::size_t RedoCount() const { return undone.size(); }
	bool Undo();
	bool Redo();
	void Clear();

	// The RCIDs of the features the last step, undo or redo added, changed or moved. Those it took
	// out are not among them.
	[[nodiscard]] const std::vector<int>& Changed() const { return changed; }

private:
	// A record as it was before the step and after it; null where there was none.
	struct State
	{
		std::int64_t name = 0;
		std::size_t indexBefore = 0;
		std::size_t indexAfter = 0;
		std::shared_ptr<Record> before;
		std::shared_ptr<Record> after;
	};
	struct Step
	{
		std::vector<State> records;
		// The tables of the codes the records use, to which a new type or attribute is added.
		std::shared_ptr<R_DSGIR> tablesBefore;
		std::shared_ptr<R_DSGIR> tablesAfter;
	};

	// The records of one kind in their order, to see afterwards what was added and taken out.
	struct Place
	{
		const void* record = nullptr;
		std::int64_t name = 0;
	};

	void Put(const Step& step, bool back);
	Step Collect() const;

	S101Cell* cell = nullptr;
	int depth = 0;
	std::array<std::vector<Place>, 7> places;
	std::shared_ptr<R_DSGIR> tables;
	std::unordered_map<std::int64_t, std::shared_ptr<Record>> touched;
	std::vector<Step> done;
	std::vector<Step> undone;
	std::vector<int> changed;
};
