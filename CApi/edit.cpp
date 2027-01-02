// Making and changing the records of a dataset through the C API.
#include "opens100.h"

#include "Detail/View.h"

#include "../FeatureCatalog/AttributeBinding.h"
#include "../GISLibrary/ATTR.h"
#include "../GISLibrary/F_ATTR.h"
#include "../GISLibrary/F_FASC.h"
#include "../GISLibrary/F_INAS.h"
#include "../GISLibrary/R_FeatureRecord.h"
#include "../GISLibrary/R_InformationRecord.h"
#include "../GISLibrary/S101Cell.h"
#include "../GISLibrary/S101Creator.h"
#include "../GISLibrary/S101VertexEditor.h"

#include <list>
#include <set>

using namespace opens100_detail;

namespace
{
	// A reason an edit is refused for. What it had changed is taken back.
	struct Refused : std::runtime_error
	{
		using std::runtime_error::runtime_error;
	};

	struct Edited
	{
		S100Layer* layer = nullptr;
		S101Cell* cell = nullptr;
		S101EditHistory* history = nullptr;
	};

	// The dataset of a layer in the record model of S-101, which is the one that is edited.
	Edited EditedAt(const opens100_view* view, int index)
	{
		Layer* layer = LayerAt(view, index);
		if (layer == nullptr || !layer->IsS100Layer())
		{
			throw Refused("no such layer, or not one dataset");
		}
		Edited edited;
		edited.layer = static_cast<S100Layer*>(layer);
		edited.cell = dynamic_cast<S101Cell*>(edited.layer->m_spatialObject);
		if (edited.cell == nullptr || edited.layer->GetFeatureCatalog() == nullptr)
		{
			throw Refused("the dataset of the layer cannot be edited: only S-101 cells and new datasets are");
		}
		auto& history = const_cast<opens100_view*>(view)->histories[edited.cell];
		if (!history)
		{
			history = std::make_unique<S101EditHistory>(edited.cell);
		}
		edited.history = history.get();
		return edited;
	}

	int Number32(const char* id)
	{
		const std::string_view text = id != nullptr ? id : "";
		int number = 0;
		const auto read = std::from_chars(text.data(), text.data() + text.size(), number);
		if (text.empty() || read.ec != std::errc() || read.ptr != text.data() + text.size())
		{
			throw Refused("an identifier is a number");
		}
		return number;
	}

	R_FeatureRecord* FeatureOf(const Edited& edited, const char* id)
	{
		auto* feature = edited.cell->GetFeatureRecord(static_cast<std::int64_t>(RecordName(100, Number32(id)).GetName()));
		if (feature == nullptr)
		{
			throw Refused(std::string("no feature ") + id);
		}
		return feature;
	}

	R_InformationRecord* InformationOf(const Edited& edited, const char* id)
	{
		auto* information = edited.cell->GetInformationRecord(static_cast<std::int64_t>(RecordName(150, Number32(id)).GetName()));
		if (information == nullptr)
		{
			throw Refused(std::string("no information type ") + id);
		}
		return information;
	}

	void Portray(opens100_view* view, const Edited& edited)
	{
		view->app.GetLayerManager()->BuildPortrayalCatalogue(edited.layer);
		view->app.ReMBR();
	}

	// Runs an edit as one step, which the draws that follow show. Within opens100_view_begin_edit
	// it is a part of that step, and the charts are portrayed again at its end.
	template <typename Edit>
	int Editing(opens100_view* view, int layer, Edit&& edit)
	{
		return Guarded(view, [&] {
			const Edited edited = EditedAt(view, layer);
			// A part that is refused is taken back alone only when it is the whole step.
			const bool whole = !edited.history->IsOpen();
			edited.history->Begin();
			try
			{
				S101Creator creator(edited.layer->GetFeatureCatalog(), edited.cell);
				edit(edited, creator);
			}
			catch (...)
			{
				if (whole)
				{
					edited.history->Cancel();
				}
				else
				{
					edited.history->End();
				}
				throw;
			}
			if (edited.history->End())
			{
				Portray(view, edited);
			}
			return 1;
		});
	}

	template <typename Edit>
	const char* EditingText(opens100_view* view, int layer, Edit&& edit)
	{
		std::string text;
		return Editing(view, layer, [&](const Edited& edited, S101Creator& creator) { text = edit(edited, creator); }) ? Keep(view, std::move(text)) : nullptr;
	}

	std::vector<S101Creator::Position> PositionsOf(const double* positions, const double* depths, int count)
	{
		if (positions == nullptr || count < 1)
		{
			throw Refused("no positions");
		}
		std::vector<S101Creator::Position> list(static_cast<std::size_t>(count));
		for (std::size_t i = 0; i < list.size(); i++)
		{
			list[i].lon = positions[2 * i];
			list[i].lat = positions[2 * i + 1];
			list[i].depth = depths != nullptr ? depths[i] : 0.0;
			if (!(std::fabs(list[i].lon) <= 180.0) || !(std::fabs(list[i].lat) <= 90.0) || !std::isfinite(list[i].depth))
			{
				throw Refused("a position that is not on the Earth");
			}
		}
		return list;
	}

	void SetGeometry(S101Creator& creator, R_FeatureRecord* feature, int geometry, const double* positions, const double* depths, int count)
	{
		bool set = false;
		switch (geometry)
		{
		case OPENS100_GEOMETRY_POINT: set = creator.SetPointGeometry(feature, PositionsOf(positions, depths, count).front()); break;
		case OPENS100_GEOMETRY_MULTIPOINT: set = creator.SetMultiPointGeometry(feature, PositionsOf(positions, depths, count)); break;
		case OPENS100_GEOMETRY_CURVE: set = creator.SetCurveGeometry(feature, PositionsOf(positions, depths, count)); break;
		case OPENS100_GEOMETRY_SURFACE: set = creator.SetSurfaceGeometry(feature, PositionsOf(positions, depths, count)); break;
		default: throw Refused("a geometry is one of OPENS100_GEOMETRY_*");
		}
		if (!set)
		{
			throw Refused("the positions do not make such a geometry, or the feature catalogue does not permit it for the type");
		}
	}

	// ---- attributes by their path: "featureName[2]/name", each step the code of an attribute and
	// which of those of the code it is, from 1; the first one without a number.

	struct PathStep
	{
		std::string code;
		int number = 1;
	};

	std::vector<PathStep> StepsOf(const char* path)
	{
		std::vector<PathStep> steps;
		std::string_view rest = path != nullptr ? path : "";
		while (!rest.empty())
		{
			const auto slash = rest.find('/');
			std::string_view part = rest.substr(0, slash);
			rest = slash == std::string_view::npos ? std::string_view() : rest.substr(slash + 1);
			PathStep step;
			if (const auto bracket = part.find('['); bracket != std::string_view::npos)
			{
				const std::string_view number = part.substr(bracket + 1);
				const auto read = std::from_chars(number.data(), number.data() + number.size(), step.number);
				if (read.ec != std::errc() || step.number < 1 || std::string_view(read.ptr, static_cast<std::size_t>(number.data() + number.size() - read.ptr)) != "]")
				{
					throw Refused("an attribute path is like featureName[2]/name");
				}
				part = part.substr(0, bracket);
			}
			if (part.empty())
			{
				throw Refused("an attribute path is like featureName[2]/name");
			}
			step.code = part;
			steps.push_back(step);
		}
		if (steps.empty())
		{
			throw Refused("no attribute path");
		}
		return steps;
	}

	// The attributes of a code under a parent (or none), in the order of the record.
	template <typename RecordT>
	std::vector<ATTR*> AttributesOf(const Edited& edited, RecordT* record, ATTR* parent, const std::string& code)
	{
		std::vector<ATTR*> found;
		const std::wstring name = pugi::as_wide(code);
		for (ATTR* attribute : parent != nullptr ? record->GetChildAttributes(parent) : record->GetRootAttributes())
		{
			if (std::wstring(edited.cell->m_dsgir.GetAttributeCode(attribute->m_natc)) == name)
			{
				found.push_back(attribute);
			}
		}
		return found;
	}

	// The binding of an attribute in its type or in the complex attribute above it; or null.
	AttributeBinding* BindingOf(FeatureCatalogue& catalogue, const std::string& type, const std::vector<PathStep>& steps, std::size_t at)
	{
		std::list<AttributeBinding*>* bindings = nullptr;
		if (at == 0)
		{
			S100ObjectType* object = catalogue.GetFeatureType(type);
			if (object == nullptr)
			{
				object = catalogue.GetInformationType(type);
			}
			bindings = object != nullptr ? &object->GetAttributeBindingPointer() : nullptr;
		}
		else if (auto* complex = catalogue.GetComplexAttribute(steps[at - 1].code))
		{
			bindings = &complex->GetSubAttributeBindingPointer();
		}
		if (bindings != nullptr)
		{
			for (AttributeBinding* binding : *bindings)
			{
				if (binding->GetAttributeCode() == steps[at].code)
				{
					return binding;
				}
			}
		}
		return nullptr;
	}

	template <typename RecordT>
	void SetAttribute(const Edited& edited, S101Creator& creator, RecordT* record, const char* path, const char* value)
	{
		const auto steps = StepsOf(path);
		FeatureCatalogue& catalogue = *edited.layer->GetFeatureCatalog();
		ATTR* parent = nullptr;
		for (std::size_t i = 0; i < steps.size(); i++)
		{
			const auto& step = steps[i];
			const bool last = i + 1 == steps.size();
			const auto present = AttributesOf(edited, record, parent, step.code);
			ATTR* attribute = static_cast<std::size_t>(step.number) <= present.size() ? present[static_cast<std::size_t>(step.number) - 1] : nullptr;
			if (value == nullptr)
			{
				if (attribute == nullptr)
				{
					throw Refused(std::string("no attribute ") + path);
				}
				if (last)
				{
					creator.DeleteAttribute(record, attribute);
					creator.Refresh(record);
					return;
				}
			}
			else if (attribute == nullptr)
			{
				AttributeBinding* binding = BindingOf(catalogue, record->GetCode(), steps, i);
				if (binding == nullptr)
				{
					throw Refused("the feature catalogue has no " + step.code + " there");
				}
				if (static_cast<std::size_t>(step.number) != present.size() + 1)
				{
					throw Refused("the next " + step.code + " is number " + std::to_string(present.size() + 1));
				}
				Multiplicity& multiplicity = binding->GetMultiplicity();
				if (!multiplicity.IsInfinite() && step.number > static_cast<int>(multiplicity.GetUpperCount()))
				{
					throw Refused("no more " + step.code + " may be there");
				}
				const bool complex = catalogue.GetComplexAttribute(step.code) != nullptr;
				attribute = complex ? (parent != nullptr ? creator.AddComplexAttribute(record, parent, step.code) : creator.AddComplexAttribute(record, step.code))
					: (parent != nullptr ? creator.AddSimpleAttribute(record, parent, step.code, std::string()) : creator.AddSimpleAttribute(record, step.code, std::string()));
				if (attribute == nullptr)
				{
					throw Refused("the attribute " + step.code + " cannot be added");
				}
			}
			if (last && catalogue.GetComplexAttribute(step.code) != nullptr)
			{
				if (*value != '\0')
				{
					throw Refused(step.code + " is a complex attribute: the values are of those within it");
				}
			}
			else if (last && !creator.SetAttributeValue(attribute, pugi::as_wide(value)))
			{
				throw Refused(std::string("not a value of ") + step.code + ": " + value);
			}
			else if (!last && catalogue.GetComplexAttribute(step.code) == nullptr)
			{
				throw Refused(step.code + " has no attributes within it");
			}
			parent = attribute;
		}
		creator.Refresh(record);
	}

	std::string VertexJson(const S101VertexEditor::Vertex& vertex)
	{
		return "{\"record\":" + std::to_string(vertex.ref.rcnm) + ",\"number\":" + std::to_string(vertex.ref.rcid) + ",\"index\":" + std::to_string(vertex.ref.index)
			+ ",\"longitude\":" + Number(vertex.lon) + ",\"latitude\":" + Number(vertex.lat) + "}";
	}

	S101VertexEditor::VertexRef VertexOf(int record, int number, int index)
	{
		if (record != 110 && record != 115 && record != 120)
		{
			throw Refused("no such vertex");
		}
		return { record, number, index };
	}

	// ---- what the feature catalogue finds wrong

	struct Problems
	{
		std::string list = "[";

		void Add(const char* kind, const std::string& id, const std::string& code, const std::string& path, const std::string& message)
		{
			Append(list, std::string("{\"kind\":\"") + kind + "\",\"id\":" + Quoted(id) + ",\"code\":" + Quoted(code)
				+ ",\"attribute\":" + (path.empty() ? std::string("null") : Quoted(path)) + ",\"message\":" + Quoted(message) + "}");
		}
	};

	template <typename RecordT>
	void Validate(const Edited& edited, Problems& problems, const char* kind, RecordT* record, ATTR* parent, const std::list<AttributeBinding*>& bindings,
		const std::string& above, int depth = 0)
	{
		FeatureCatalogue& catalogue = *edited.layer->GetFeatureCatalog();
		const std::string id = record->GetID(), type = record->GetCode();
		std::map<std::string, std::vector<ATTR*>> present;
		for (ATTR* attribute : parent != nullptr ? record->GetChildAttributes(parent) : record->GetRootAttributes())
		{
			present[Utf8(std::wstring(edited.cell->m_dsgir.GetAttributeCode(attribute->m_natc)))].push_back(attribute);
		}
		for (AttributeBinding* binding : bindings)
		{
			const std::string code = binding->GetAttributeCode();
			const auto found = present.find(code);
			const std::size_t count = found != present.end() ? found->second.size() : 0;
			Multiplicity& multiplicity = binding->GetMultiplicity();
			if (count < static_cast<std::size_t>((std::max)(0, static_cast<int>(multiplicity.GetLower()))))
			{
				problems.Add(kind, id, type, above + code, "a mandatory attribute is missing");
			}
			if (!multiplicity.IsInfinite() && count > static_cast<std::size_t>(multiplicity.GetUpperCount()))
			{
				problems.Add(kind, id, type, above + code, "more of the attribute than the catalogue permits");
			}
			for (std::size_t i = 0; i < count; i++)
			{
				ATTR* attribute = found->second[i];
				const std::string path = above + code + (count > 1 ? "[" + std::to_string(i + 1) + "]" : std::string());
				if (auto* complex = catalogue.GetComplexAttribute(code))
				{
					if (depth < 8)
					{
						Validate(edited, problems, kind, record, attribute, complex->GetSubAttributeBindingPointer(), path + "/", depth + 1);
					}
				}
				else if (!attribute->m_atvl.empty())
				{
					// The rules of a value are those of setting it.
					ATTR copy(*attribute);
					S101Creator creator(&catalogue, edited.cell);
					const std::wstring value(attribute->m_atvl);
					bool permitted = creator.SetAttributeValue(&copy, value);
					auto& values = binding->GetPermittedValues().GetValuePointer();
					int number = 0;
					const std::string digits = Utf8(value);
					if (permitted && !values.empty() && std::from_chars(digits.data(), digits.data() + digits.size(), number).ec == std::errc())
					{
						permitted = std::find(values.begin(), values.end(), number) != values.end();
					}
					if (!permitted)
					{
						problems.Add(kind, id, type, path, "the value is not one the catalogue permits: " + digits);
					}
				}
			}
			if (found != present.end())
			{
				present.erase(found);
			}
		}
		for (const auto& [code, attributes] : present)
		{
			problems.Add(kind, id, type, above + code, "the catalogue has no such attribute there");
		}
	}

	SpatialPrimitiveType PrimitiveOf(R_FeatureRecord* feature)
	{
		if (feature->m_spas.empty())
		{
			return SpatialPrimitiveType::noGeometry;
		}
		switch (feature->GetSPASRCNM())
		{
		case 110: return SpatialPrimitiveType::point;
		case 115: return SpatialPrimitiveType::pointSet;
		case 130: return SpatialPrimitiveType::surface;
		default: return SpatialPrimitiveType::curve;
		}
	}

	// What an association is between: one of the two at each end.
	struct End
	{
		R_FeatureRecord* feature = nullptr;
		R_InformationRecord* information = nullptr;
	};

	End EndOf(const Edited& edited, int kind, const char* id)
	{
		End end;
		if (kind == OPENS100_RECORD_FEATURE)
		{
			end.feature = FeatureOf(edited, id);
		}
		else if (kind == OPENS100_RECORD_INFORMATION)
		{
			end.information = InformationOf(edited, id);
		}
		else
		{
			throw Refused("a kind is one of OPENS100_RECORD_*");
		}
		return end;
	}

	std::vector<S101Creator::AssociationChoice> ChoicesOf(S101Creator& creator, const End& from, const End& to)
	{
		if (from.information != nullptr && to.feature != nullptr)
		{
			return {};   // an information type is pointed at by features, not the other way
		}
		return from.feature != nullptr
			? to.feature != nullptr ? creator.GetAssociationChoices(from.feature, to.feature) : creator.GetAssociationChoices(from.feature, to.information)
			: creator.GetAssociationChoices(from.information, to.information);
	}

	S101Creator::AssociationChoice ChoiceOf(const char* association, const char* role)
	{
		return { pugi::as_wide(association != nullptr ? association : ""), pugi::as_wide(role != nullptr ? role : "") };
	}
}

const char* opens100_view_add_dataset(opens100_view* view, const char* product, const char* name)
{
	return Text(view, [&]() -> const char* {
		if (product == nullptr || name == nullptr || *name == '\0')
		{
			return NoText(view, "a dataset has a product and a name");
		}
		auto& catalogues = *view->app.GetCatalogManager();
		FeatureCatalogue* fc = catalogues.getFC(std::string(product));
		PortrayalCatalogue* pc = catalogues.getPC(std::string(product));
		if (fc == nullptr || pc == nullptr)
		{
			Fail(view, std::string("no feature and portrayal catalogue of ") + product, OPENS100_ERROR_NO_CATALOGUE);
			return nullptr;
		}
		S101Creator creator;
		std::unique_ptr<S100Layer> layer(creator.CreateLayer(pugi::as_wide(name), fc, pc));
		if (!layer || view->app.GetLayerManager()->AddLayer(layer.get()) < 0)
		{
			return NoText(view, "the dataset cannot be made");
		}
		(void)layer.release();   // the layer manager's
		return Keep(view, std::to_string(view->app.GetLayerManager()->LayerCount() - 1));
	});
}

int opens100_view_save_dataset(opens100_view* view, int layer, const char* file)
{
	return Guarded(view, [&] {
		if (file == nullptr || *file == '\0')
		{
			return Fail(view, "no file");
		}
		const Edited edited = EditedAt(view, layer);
		return edited.cell->Save(Path(file).wstring()) ? 1 : Fail(view, std::string("cannot write ") + file);
	});
}

int opens100_view_begin_edit(opens100_view* view, int layer)
{
	return Guarded(view, [&] {
		EditedAt(view, layer).history->Begin();
		return 1;
	});
}

int opens100_view_end_edit(opens100_view* view, int layer)
{
	return Guarded(view, [&] {
		const Edited edited = EditedAt(view, layer);
		if (!edited.history->IsOpen())
		{
			return Fail(view, "no edit is open");
		}
		if (edited.history->End())
		{
			Portray(view, edited);
		}
		return 1;
	});
}

int opens100_view_cancel_edit(opens100_view* view, int layer)
{
	return Guarded(view, [&] {
		const Edited edited = EditedAt(view, layer);
		if (!edited.history->IsOpen())
		{
			return Fail(view, "no edit is open");
		}
		edited.history->Cancel();
		Portray(view, edited);
		return 1;
	});
}

int opens100_view_undo(opens100_view* view, int layer)
{
	return Guarded(view, [&] {
		const Edited edited = EditedAt(view, layer);
		if (!edited.history->Undo())
		{
			return Fail(view, "nothing to undo");
		}
		Portray(view, edited);
		return 1;
	});
}

int opens100_view_redo(opens100_view* view, int layer)
{
	return Guarded(view, [&] {
		const Edited edited = EditedAt(view, layer);
		if (!edited.history->Redo())
		{
			return Fail(view, "nothing to redo");
		}
		Portray(view, edited);
		return 1;
	});
}

const char* opens100_view_edit_state(const opens100_view* view, int layer)
{
	return Text(view, [&] {
		const Edited edited = EditedAt(view, layer);
		std::string changed = "[";
		for (const int id : edited.history->Changed())
		{
			Append(changed, Quoted(std::to_string(id)));
		}
		return Keep(view, "{\"undo\":" + std::to_string(edited.history->UndoCount()) + ",\"redo\":" + std::to_string(edited.history->RedoCount())
			+ ",\"open\":" + (edited.history->IsOpen() ? "true" : "false") + ",\"changed\":" + changed + "]}");
	});
}

const char* opens100_view_create_feature(opens100_view* view, int layer, const char* code, int geometry, const double* positions, const double* depths, int count)
{
	return EditingText(view, layer, [&](const Edited& edited, S101Creator& creator) {
		FeatureType* type = code != nullptr ? edited.layer->GetFeatureCatalog()->GetFeatureType(std::string(code)) : nullptr;
		if (type == nullptr || type->GetIsAbstract())
		{
			throw Refused(std::string("no feature type ") + (code != nullptr ? code : ""));
		}
		if (geometry == OPENS100_GEOMETRY_NONE && !creator.IsPrimitivePermitted(pugi::as_wide(code), SpatialPrimitiveType::noGeometry))
		{
			throw Refused("the feature catalogue has no such feature without geometry");
		}
		R_FeatureRecord* feature = creator.AddFeature(std::string(code));
		if (feature == nullptr)
		{
			throw Refused("the feature cannot be made");
		}
		if (geometry != OPENS100_GEOMETRY_NONE)
		{
			SetGeometry(creator, feature, geometry, positions, depths, count);
		}
		creator.Refresh(feature);
		return feature->GetID();
	});
}

const char* opens100_view_copy_feature(opens100_view* view, int layer, const char* id)
{
	return EditingText(view, layer, [&](const Edited& edited, S101Creator& creator) { return creator.CopyFeature(FeatureOf(edited, id))->GetID(); });
}

int opens100_view_delete_feature(opens100_view* view, int layer, const char* id)
{
	return Editing(view, layer, [&](const Edited& edited, S101Creator& creator) {
		R_FeatureRecord* feature = FeatureOf(edited, id);
		edited.history->Touch(feature, true);
		creator.DeleteFeature(feature->GetRCID());
	});
}

int opens100_view_set_feature_type(opens100_view* view, int layer, const char* id, const char* code)
{
	return Editing(view, layer, [&](const Edited& edited, S101Creator& creator) {
		R_FeatureRecord* feature = FeatureOf(edited, id);
		edited.history->Touch(feature);
		if (!creator.ChangeFeatureType(feature, pugi::as_wide(code != nullptr ? code : "")))
		{
			throw Refused("no such feature type, or not one with the geometry of the feature");
		}
	});
}

int opens100_view_set_feature_geometry(opens100_view* view, int layer, const char* id, int geometry, const double* positions, const double* depths, int count)
{
	return Editing(view, layer, [&](const Edited& edited, S101Creator& creator) {
		R_FeatureRecord* feature = FeatureOf(edited, id);
		edited.history->Touch(feature);
		SetGeometry(creator, feature, geometry, positions, depths, count);
	});
}

int opens100_view_add_hole(opens100_view* view, int layer, const char* id, const double* positions, int count)
{
	return Editing(view, layer, [&](const Edited& edited, S101Creator& creator) {
		R_FeatureRecord* feature = FeatureOf(edited, id);
		edited.history->Touch(feature);
		if (!creator.AddHole(feature, PositionsOf(positions, nullptr, count)))
		{
			throw Refused("the feature is not an area, or the positions do not make a ring");
		}
	});
}

const char* opens100_view_create_information(opens100_view* view, int layer, const char* code)
{
	return EditingText(view, layer, [&](const Edited&, S101Creator& creator) {
		R_InformationRecord* information = creator.AddInformation(std::string(code != nullptr ? code : ""));
		if (information == nullptr)
		{
			throw Refused(std::string("no information type ") + (code != nullptr ? code : ""));
		}
		creator.Refresh(information);
		return information->GetID();
	});
}

int opens100_view_delete_information(opens100_view* view, int layer, const char* id)
{
	return Editing(view, layer, [&](const Edited& edited, S101Creator& creator) {
		R_InformationRecord* information = InformationOf(edited, id);
		edited.history->Touch(information, true);
		creator.DeleteInformation(information->GetRCID());
	});
}

int opens100_view_set_attribute(opens100_view* view, int layer, int kind, const char* id, const char* path, const char* value)
{
	return Editing(view, layer, [&](const Edited& edited, S101Creator& creator) {
		const End record = EndOf(edited, kind, id);
		edited.history->Touch(record.feature);
		edited.history->Touch(record.information);
		if (record.feature != nullptr)
		{
			SetAttribute(edited, creator, record.feature, path, value);
		}
		else
		{
			SetAttribute(edited, creator, record.information, path, value);
		}
	});
}

const char* opens100_view_association_choices(const opens100_view* view, int layer, int from_kind, const char* from, int to_kind, const char* to)
{
	return Text(view, [&] {
		const Edited edited = EditedAt(view, layer);
		S101Creator creator(edited.layer->GetFeatureCatalog(), edited.cell);
		const End source = EndOf(edited, from_kind, from), target = EndOf(edited, to_kind, to);
		// To look a code up is to add it to the tables of the dataset, which a question does not.
		const R_DSGIR tables(edited.cell->m_dsgir);
		const auto choices = ChoicesOf(creator, source, target);
		edited.cell->m_dsgir = tables;
		std::string list = "[";
		for (const auto& choice : choices)
		{
			Append(list, "{\"association\":" + Quoted(Utf8(choice.association)) + ",\"role\":" + Quoted(Utf8(choice.role)) + "}");
		}
		return Keep(view, list + "]");
	});
}

int opens100_view_add_association(opens100_view* view, int layer, int from_kind, const char* from, int to_kind, const char* to, const char* association, const char* role)
{
	return Editing(view, layer, [&](const Edited& edited, S101Creator& creator) {
		const End source = EndOf(edited, from_kind, from), target = EndOf(edited, to_kind, to);
		for (const End& end : { source, target })
		{
			edited.history->Touch(end.feature);
			edited.history->Touch(end.information);
		}
		const auto choice = ChoiceOf(association, role);
		bool added = false;
		if (source.feature != nullptr && target.feature != nullptr)
		{
			// Both ends of it, as the catalogue has them.
			S101Creator::AssociationChoice back;
			const bool returns = creator.GetReturnChoice(source.feature, target.feature, choice, back);
			added = creator.AddFeatureAssociation(source.feature, target.feature, choice) != nullptr;
			if (added && returns)
			{
				creator.AddFeatureAssociation(target.feature, source.feature, back);
			}
			creator.Refresh(target.feature);
		}
		else if (source.feature != nullptr)
		{
			added = creator.AddInformationAssociation(source.feature, target.information, choice) != nullptr;
		}
		else if (target.information != nullptr)
		{
			added = creator.AddInformationAssociation(source.information, target.information, choice) != nullptr;
		}
		if (!added)
		{
			throw Refused("the feature catalogue does not permit the association");
		}
		creator.Refresh(source.feature);
		creator.Refresh(source.information);
	});
}

int opens100_view_remove_association(opens100_view* view, int layer, int from_kind, const char* from, int to_kind, const char* to, const char* association, const char* role)
{
	return Editing(view, layer, [&](const Edited& edited, S101Creator& creator) {
		const End source = EndOf(edited, from_kind, from), target = EndOf(edited, to_kind, to);
		for (const End& end : { source, target })
		{
			edited.history->Touch(end.feature);
			edited.history->Touch(end.information);
		}
		const auto choice = ChoiceOf(association, role);
		bool removed = false;
		if (source.feature != nullptr && target.feature != nullptr)
		{
			S101Creator::AssociationChoice back;
			if (creator.GetReturnChoice(source.feature, target.feature, choice, back))
			{
				creator.DeleteFeatureAssociation(target.feature, creator.FindFeatureAssociation(target.feature, source.feature, back));
			}
			removed = creator.DeleteFeatureAssociation(source.feature, creator.FindFeatureAssociation(source.feature, target.feature, choice));
			creator.Refresh(target.feature);
		}
		else if (source.feature != nullptr)
		{
			removed = creator.DeleteInformationAssociation(source.feature, creator.FindInformationAssociation(source.feature, target.information, choice));
		}
		else if (target.information != nullptr)
		{
			removed = creator.DeleteInformationAssociation(source.information, creator.FindInformationAssociation(source.information, target.information, choice));
		}
		if (!removed)
		{
			throw Refused("there is no such association");
		}
		creator.Refresh(source.feature);
		creator.Refresh(source.information);
	});
}

const char* opens100_view_vertices(const opens100_view* view, int layer, const char* id)
{
	return Text(view, [&] {
		const Edited edited = EditedAt(view, layer);
		std::string list = "[";
		for (const auto& vertex : S101VertexEditor(edited.cell).Vertices(FeatureOf(edited, id)))
		{
			Append(list, VertexJson(vertex));
		}
		return Keep(view, list + "]");
	});
}

const char* opens100_view_pick_vertex(const opens100_view* view, int layer, const char* id, double x, double y, double radius)
{
	return Text(view, [&] {
		const Edited edited = EditedAt(view, layer);
		R_FeatureRecord* feature = FeatureOf(edited, id);
		const Scaler* scaler = App(view).GetScaler();
		double mapX = 0.0, mapY = 0.0;
		const_cast<Scaler*>(scaler)->DeviceToWorld(std::lround(x), std::lround(y), &mapX, &mapY);
		// The radius in pixels as a distance on the map.
		double besideX = 0.0, besideY = 0.0;
		const_cast<Scaler*>(scaler)->DeviceToWorld(std::lround(x) + 100, std::lround(y), &besideX, &besideY);
		const double tolerance = std::hypot(besideX - mapX, besideY - mapY) / 100.0 * (radius > 0.0 ? radius : 0.0);
		const S101VertexEditor editor(edited.cell);
		const auto vertex = editor.FindVertex(feature, mapX, mapY, tolerance);
		const auto segment = editor.FindSegment(feature, mapX, mapY, tolerance);
		return Keep(view, "{\"vertex\":" + (vertex ? VertexJson(*vertex) : std::string("null")) + ",\"segment\":"
			+ (segment ? VertexJson({ { 120, segment->curve, segment->index }, segment->lon, segment->lat }) : std::string("null")) + "}");
	});
}

int opens100_view_move_vertex(opens100_view* view, int layer, int record, int number, int index, double longitude, double latitude)
{
	return Editing(view, layer, [&](const Edited& edited, S101Creator&) {
		const auto vertex = VertexOf(record, number, index);
		edited.history->TouchSpatial(static_cast<std::int64_t>(RecordName(record, number).GetName()));
		if (!S101VertexEditor(edited.cell).Move(vertex, longitude, latitude))
		{
			throw Refused("no such vertex, or a position that is not on the Earth");
		}
	});
}

int opens100_view_insert_vertex(opens100_view* view, int layer, int record, int number, int index, double longitude, double latitude)
{
	return Editing(view, layer, [&](const Edited& edited, S101Creator&) {
		edited.history->TouchSpatial(static_cast<std::int64_t>(RecordName(120, number).GetName()));
		if (record != 120 || !S101VertexEditor(edited.cell).Insert(number, index, longitude, latitude))
		{
			throw Refused("a vertex goes into a curve (record 120), before one of its vertices, at a position on the Earth");
		}
	});
}

int opens100_view_delete_vertex(opens100_view* view, int layer, int record, int number, int index)
{
	return Editing(view, layer, [&](const Edited& edited, S101Creator&) {
		const auto vertex = VertexOf(record, number, index);
		edited.history->TouchSpatial(static_cast<std::int64_t>(RecordName(record, number).GetName()));
		if (!S101VertexEditor(edited.cell).Delete(vertex))
		{
			throw Refused("no such vertex, or one the geometry cannot do without");
		}
	});
}

const char* opens100_view_validate(const opens100_view* view, int layer)
{
	return Text(view, [&] {
		const Edited edited = EditedAt(view, layer);
		FeatureCatalogue& catalogue = *edited.layer->GetFeatureCatalog();
		S101Creator creator(&catalogue, edited.cell);
		const R_DSGIR tables(edited.cell->m_dsgir);   // as in opens100_view_association_choices
		Problems problems;
		for (R_FeatureRecord* feature : edited.cell->GetVecFeature())
		{
			FeatureType* type = catalogue.GetFeatureType(feature->GetCode());
			if (type == nullptr)
			{
				problems.Add("feature", feature->GetID(), feature->GetCode(), "", "the catalogue has no such feature type");
				continue;
			}
			if (!creator.IsPrimitivePermitted(pugi::as_wide(feature->GetCode()), PrimitiveOf(feature)))
			{
				problems.Add("feature", feature->GetID(), feature->GetCode(), "", "the catalogue does not permit the geometry");
			}
			Validate(edited, problems, "feature", feature, nullptr, type->GetAttributeBindingPointer(), "");
		}
		for (R_InformationRecord* information : edited.cell->GetVecInformation())
		{
			InformationType* type = catalogue.GetInformationType(information->GetCode());
			if (type == nullptr)
			{
				problems.Add("information", information->GetID(), information->GetCode(), "", "the catalogue has no such information type");
				continue;
			}
			Validate(edited, problems, "information", information, nullptr, type->GetAttributeBindingPointer(), "");
		}
		edited.cell->m_dsgir = tables;
		return Keep(view, problems.list + "]");
	});
}
