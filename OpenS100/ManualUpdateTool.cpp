#include "pch.h"
#include "ManualUpdateTool.h"

#include "DeviceContextTarget.h"

#include "../FeatureCatalog/AttributeBinding.h"
#include "../FeatureCatalog/FeatureCatalogue.h"
#include "../FeatureCatalog/FeatureType.h"
#include "../FeatureCatalog/ListedValue.h"
#include "../FeatureCatalog/SimpleAttribute.h"
#include "../GISLibrary/CatalogManager.h"
#include "../GISLibrary/GISLibrary.h"
#include "../GISLibrary/IRenderer.h"
#include "../GISLibrary/Layer.h"
#include "../GISLibrary/LayerManager.h"
#include "../GISLibrary/PortrayalRenderCache.h"
#include "../GISLibrary/RouteLayer.h"
#include "../GISLibrary/S100Layer.h"
#include "../GISLibrary/SkiaViewFrame.h"
#include "../GeoMetryLibrary/ENCCommon.h"
#include "../GeoMetryLibrary/GeoCommonFuc.h"
#include "../GeoMetryLibrary/Scaler.h"
#include "../PortrayalCatalogue/PortrayalCatalogue.h"

#include <algorithm>
#include <cmath>
#include <cwchar>

using GISLibrary::ManualUpdate;
using GISLibrary::ManualUpdatePrimitive;
using GISLibrary::ManualUpdateSymbols;

namespace
{
	const wchar_t* PrimitiveName(ManualUpdatePrimitive primitive)
	{
		switch (primitive)
		{
		case ManualUpdatePrimitive::Curve:
			return L"line";
		case ManualUpdatePrimitive::Surface:
			return L"area";
		default:
			return L"point";
		}
	}

	// The name of the symbol of Appendix A an update is.
	std::wstring SymbolNameOf(const ManualUpdate& update)
	{
		for (const auto& symbol : ManualUpdateSymbols())
		{
			if (update.feature == symbol.feature && update.primitive == symbol.primitive)
			{
				return std::wstring(symbol.name) + L" (" + PrimitiveName(symbol.primitive) + L")";
			}
		}
		return pugi::as_wide(update.feature);
	}

	std::wstring Wide(const std::string& text)
	{
		return pugi::as_wide(text);
	}

	CPoint DeviceOf(Scaler& scaler, double lon, double lat)
	{
		double x = lon;
		double y = lat;
		projection(x, y);
		long sx = 0;
		long sy = 0;
		scaler.WorldToDevice(x, y, &sx, &sy);
		return CPoint(sx, sy);
	}

	double DistanceToSegment(CPoint p, CPoint a, CPoint b)
	{
		const double dx = b.x - a.x;
		const double dy = b.y - a.y;
		const double length2 = dx * dx + dy * dy;
		double t = length2 > 0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / length2 : 0.0;
		t = std::clamp(t, 0.0, 1.0);
		return std::hypot(p.x - (a.x + t * dx), p.y - (a.y + t * dy));
	}

	bool Inside(CPoint p, const std::vector<CPoint>& ring)
	{
		bool inside = false;
		for (std::size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++)
		{
			if ((ring[i].y > p.y) != (ring[j].y > p.y)
				&& p.x < static_cast<double>(ring[j].x - ring[i].x) * (p.y - ring[i].y) / (ring[j].y - ring[i].y) + ring[i].x)
			{
				inside = !inside;
			}
		}
		return inside;
	}

	// A dialog without a resource: an empty frame of the size given (in dialog units) that makes
	// its controls itself.
	class FrameDialog : public CDialog
	{
	public:
		FrameDialog(CWnd* parent, const wchar_t* title, short width, short height) : title(title)
		{
			auto* frame = reinterpret_cast<DLGTEMPLATE*>(buffer);
			frame->style = DS_MODALFRAME | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU;
			frame->cx = width;
			frame->cy = height;
			InitModalIndirect(frame, parent);
		}

	protected:
		// A rectangle of dialog units, in pixels.
		CRect Units(int x, int y, int width, int height)
		{
			CRect rect(x, y, x + width, y + height);
			MapDialogRect(&rect);
			return rect;
		}

		void Label(CStatic& control, const std::wstring& text, int x, int y, int width, int height = 9)
		{
			control.Create(text.c_str(), WS_CHILD | WS_VISIBLE | SS_NOPREFIX, Units(x, y, width, height), this);
		}

		void Button(CButton& control, const wchar_t* text, UINT id, int x, int y, int width, bool isDefault = false)
		{
			control.Create(text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | (isDefault ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON), Units(x, y, width, 14), this, id);
		}

		// Called at the end of OnInitDialog of the dialog: the caption and the font of the controls.
		void Dress()
		{
			SetWindowText(title.c_str());
			SendMessageToDescendants(WM_SETFONT, reinterpret_cast<WPARAM>(::GetStockObject(DEFAULT_GUI_FONT)), TRUE);
		}

	private:
		// DLGTEMPLATE, then no menu, the class of a dialog and no title.
		alignas(DWORD) BYTE buffer[sizeof(DLGTEMPLATE) + 4 * sizeof(WORD)] = {};
		std::wstring title;
	};

	enum : UINT
	{
		kName = 2001,
		kText,
		kAttributes,
		kValue,
		kList,
		kDetails,
		kRemove,
		kRestore,
		kVoyage,
	};

	struct AttributeRow
	{
		std::string code;
		SimpleAttribute* type = nullptr;
		std::wstring value;
	};

	// What may be written for the attribute.
	std::wstring HintOf(SimpleAttribute& type)
	{
		using FCD::S100_CD_AttributeValueType;
		switch (type.GetValueType())
		{
		case S100_CD_AttributeValueType::enumeration:
		{
			std::wstring hint;
			for (auto* value : type.GetListedValuePointer())
			{
				if (value)
				{
					hint += (hint.empty() ? L"" : L",  ") + std::to_wstring(value->GetCode()) + L" " + value->GetLabelW();
				}
			}
			return hint;
		}
		case S100_CD_AttributeValueType::boolean:
			return L"1 (true) or 0 (false)";
		case S100_CD_AttributeValueType::integer:
			return L"a whole number";
		case S100_CD_AttributeValueType::real:
			return L"a number";
		case S100_CD_AttributeValueType::date:
		case S100_CD_AttributeValueType::S100_TruncatedDate:
			return L"a date, YYYYMMDD";
		default:
			return L"text";
		}
	}

	// The value as it is kept, or nothing when it is not one of the attribute.
	bool Normalised(SimpleAttribute& type, std::wstring& value)
	{
		using FCD::S100_CD_AttributeValueType;
		const auto first = value.find_first_not_of(L" \t\r\n");
		if (first == std::wstring::npos)
		{
			value.clear();
			return true;
		}
		value = value.substr(first, value.find_last_not_of(L" \t\r\n") - first + 1);
		wchar_t* end = nullptr;
		switch (type.GetValueType())
		{
		case S100_CD_AttributeValueType::enumeration:
		{
			const long code = std::wcstol(value.c_str(), &end, 10);
			for (auto* listed : type.GetListedValuePointer())
			{
				if (listed && ((*end == L'\0' && listed->GetCode() == code) || _wcsicmp(listed->GetLabelW().c_str(), value.c_str()) == 0))
				{
					value = std::to_wstring(listed->GetCode());
					return true;
				}
			}
			return false;
		}
		case S100_CD_AttributeValueType::boolean:
			if (value == L"1" || _wcsicmp(value.c_str(), L"true") == 0)
			{
				value = L"1";
				return true;
			}
			if (value == L"0" || _wcsicmp(value.c_str(), L"false") == 0)
			{
				value = L"0";
				return true;
			}
			return false;
		case S100_CD_AttributeValueType::integer:
			(void)std::wcstol(value.c_str(), &end, 10);
			return *end == L'\0';
		case S100_CD_AttributeValueType::real:
			(void)std::wcstod(value.c_str(), &end);
			return *end == L'\0';
		default:
			return true;
		}
	}

	// The attribution of one update: its name, what the mariner writes about it and the simple
	// attributes the feature catalogue gives its feature.
	class ManualUpdateDialog final : public FrameDialog
	{
	public:
		ManualUpdateDialog(CWnd* parent, FeatureCatalogue& fc, ManualUpdate& update, bool isNew)
			: FrameDialog(parent, isNew ? L"Manual update: add" : L"Manual update", 300, 262), fc(fc), update(update)
		{
			if (auto* type = fc.GetFeatureType(update.feature))
			{
				for (auto* binding : type->GetAttributeBindingPointer())
				{
					if (!binding)
					{
						continue;
					}
					const std::string code = binding->GetAttributeCodeAsWstring();
					if (auto* simple = fc.GetSimpleAttribute(code))
					{
						AttributeRow row{ code, simple, L"" };
						for (const auto& [had, value] : update.attributes)
						{
							if (had == code)
							{
								row.value = value;
							}
						}
						rows.push_back(row);
					}
				}
			}
		}

	protected:
		BOOL OnInitDialog() override
		{
			CDialog::OnInitDialog();
			Label(symbol, L"Symbol:  " + SymbolNameOf(update), 8, 8, 284);
			Label(source, L"Source of update:  manual update" + (update.entered.empty() ? std::wstring() : L"        Entered (UTC):  " + Wide(update.entered))
				+ (update.removed.empty() ? std::wstring() : L"        Removed (UTC):  " + Wide(update.removed)), 8, 20, 284);
			if (!update.positions.empty())
			{
				wchar_t at[96];
				swprintf_s(at, L"Position:  %.5f\u00b0, %.5f\u00b0%s", update.positions.front().second, update.positions.front().first,
					update.positions.size() > 1 ? (L"   (" + std::to_wstring(update.positions.size()) + L" points)").c_str() : L"");
				Label(position, at, 8, 32, 284);
			}

			Label(nameLabel, L"Name", 8, 48, 40);
			name.CreateEx(WS_EX_CLIENTEDGE, L"EDIT", update.name.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, Units(52, 46, 240, 13), this, kName);
			Label(textLabel, L"Text", 8, 66, 40);
			std::wstring lines = update.text;
			for (std::size_t at = 0; (at = lines.find(L'\n', at)) != std::wstring::npos; at += 2)
			{
				lines.replace(at, 1, L"\r\n");
			}
			text.CreateEx(WS_EX_CLIENTEDGE, L"EDIT", lines.c_str(),
				WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN, Units(52, 64, 240, 40), this, kText);

			Label(attributesLabel, L"Attributes of the feature (select one to give it a value)", 8, 110, 284);
			attributes.CreateEx(WS_EX_CLIENTEDGE, WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
				Units(8, 121, 284, 78), this, kAttributes);
			attributes.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
			CRect list;
			attributes.GetClientRect(&list);
			attributes.InsertColumn(0, L"Attribute", LVCFMT_LEFT, list.Width() * 55 / 100);
			attributes.InsertColumn(1, L"Value", LVCFMT_LEFT, list.Width() * 40 / 100);
			for (int i = 0; i < static_cast<int>(rows.size()); i++)
			{
				attributes.InsertItem(i, Wide(rows[i].code).c_str());
				attributes.SetItemText(i, 1, rows[i].value.c_str());
			}

			Label(valueLabel, L"Value", 8, 205, 40);
			value.CreateEx(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, Units(52, 203, 240, 13), this, kValue);
			value.EnableWindow(FALSE);
			hint.Create(L"", WS_CHILD | WS_VISIBLE | SS_NOPREFIX | SS_ENDELLIPSIS, Units(52, 219, 240, 18), this);

			Button(ok, L"OK", IDOK, 186, 242, 50, true);
			Button(cancel, L"Cancel", IDCANCEL, 242, 242, 50);
			Dress();
			name.SetFocus();
			return FALSE;
		}

		void OnOK() override
		{
			CString read;
			name.GetWindowText(read);
			update.name = static_cast<const wchar_t*>(read);
			text.GetWindowText(read);
			read.Replace(L"\r\n", L"\n");
			update.text = static_cast<const wchar_t*>(read);

			std::vector<std::pair<std::string, std::wstring>> given;
			for (int i = 0; i < static_cast<int>(rows.size()); i++)
			{
				std::wstring written = rows[i].value;
				if (!Normalised(*rows[i].type, written))
				{
					attributes.SetItemState(i, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
					attributes.EnsureVisible(i, FALSE);
					AfxMessageBox((L"\"" + rows[i].value + L"\" is not a value of " + Wide(rows[i].code) + L".\n\nIt takes: " + HintOf(*rows[i].type)).c_str());
					return;
				}
				if (!written.empty())
				{
					given.emplace_back(rows[i].code, written);
				}
			}
			update.attributes = std::move(given);
			CDialog::OnOK();
		}

		afx_msg void OnAttributeSelected(NMHDR*, LRESULT* result)
		{
			*result = 0;
			const int row = attributes.GetNextItem(-1, LVNI_SELECTED);
			selected = -1;      // the change of the text below is not one of the mariner
			if (row < 0 || row >= static_cast<int>(rows.size()))
			{
				value.SetWindowText(L"");
				value.EnableWindow(FALSE);
				hint.SetWindowText(L"");
				return;
			}
			value.EnableWindow(TRUE);
			value.SetWindowText(rows[row].value.c_str());
			hint.SetWindowText(HintOf(*rows[row].type).c_str());
			selected = row;
		}

		afx_msg void OnValueChanged()
		{
			if (selected < 0 || selected >= static_cast<int>(rows.size()))
			{
				return;
			}
			CString read;
			value.GetWindowText(read);
			rows[selected].value = static_cast<const wchar_t*>(read);
			attributes.SetItemText(selected, 1, read);
		}

		DECLARE_MESSAGE_MAP()

	private:
		FeatureCatalogue& fc;
		ManualUpdate& update;
		std::vector<AttributeRow> rows;
		int selected = -1;

		CStatic symbol, source, position, nameLabel, textLabel, attributesLabel, valueLabel, hint;
		CEdit name, text, value;
		CListCtrl attributes;
		CButton ok, cancel;
	};

	BEGIN_MESSAGE_MAP(ManualUpdateDialog, CDialog)
		ON_NOTIFY(LVN_ITEMCHANGED, kAttributes, &ManualUpdateDialog::OnAttributeSelected)
		ON_EN_CHANGE(kValue, &ManualUpdateDialog::OnValueChanged)
	END_MESSAGE_MAP()
}

// The updates there are, those removed from the display with them.
class ManualUpdateListDialog final : public FrameDialog
{
public:
	ManualUpdateListDialog(CWnd* parent, ManualUpdateTool& tool, CGISLibraryApp& gis)
		: FrameDialog(parent, L"Manual updates", 380, 220), tool(tool), gis(gis)
	{
	}

protected:
	BOOL OnInitDialog() override
	{
		CDialog::OnInitDialog();
		list.CreateEx(WS_EX_CLIENTEDGE, WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS, Units(8, 8, 364, 170), this, kList);
		list.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
		CRect client;
		list.GetClientRect(&client);
		const int widths[] = { 6, 24, 22, 22, 24 };
		const wchar_t* titles[] = { L"No", L"Symbol", L"Name", L"Entered (UTC)", L"Display" };
		for (int i = 0; i < 5; i++)
		{
			list.InsertColumn(i, titles[i], LVCFMT_LEFT, client.Width() * widths[i] / 100);
		}
		Button(details, L"Details...", kDetails, 8, 184, 60);
		Button(remove, L"Remove from display", kRemove, 72, 184, 84);
		Button(restore, L"Display again", kRestore, 160, 184, 60);
		Button(voyage, L"Begin next voyage", kVoyage, 224, 184, 76);
		Button(close, L"Close", IDCANCEL, 322, 184, 50, true);
		note.Create(L"A removed update is kept here until the next voyage begins.", WS_CHILD | WS_VISIBLE | SS_NOPREFIX, Units(8, 204, 364, 9), this);
		Dress();
		Fill(0);
		return TRUE;
	}

	void Fill(int select)
	{
		list.DeleteAllItems();
		int row = 0;
		for (const auto& update : tool.updates.All())
		{
			list.InsertItem(row, std::to_wstring(update.id).c_str());
			list.SetItemText(row, 1, SymbolNameOf(update).c_str());
			list.SetItemText(row, 2, update.name.c_str());
			list.SetItemText(row, 3, Wide(update.entered).c_str());
			list.SetItemText(row, 4, update.Displayed() ? L"displayed" : (L"removed " + Wide(update.removed)).c_str());
			list.SetItemData(row, static_cast<DWORD_PTR>(update.id));
			if (update.id == select)
			{
				list.SetItemState(row, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
			}
			row++;
		}
		Enable();
	}

	const ManualUpdate* Selected()
	{
		const int row = list.GetNextItem(-1, LVNI_SELECTED);
		return row < 0 ? nullptr : tool.updates.Find(static_cast<int>(list.GetItemData(row)));
	}

	void Enable()
	{
		const auto* update = Selected();
		details.EnableWindow(update != nullptr);
		remove.EnableWindow(update && update->Displayed());
		restore.EnableWindow(update && !update->Displayed());
		voyage.EnableWindow(tool.updates.DisplayedCount() < static_cast<int>(tool.updates.All().size()));
	}

	afx_msg void OnSelected(NMHDR*, LRESULT* result)
	{
		*result = 0;
		Enable();
	}

	afx_msg void OnDoubleClick(NMHDR*, LRESULT* result)
	{
		*result = 0;
		OnDetails();
	}

	afx_msg void OnDetails()
	{
		if (const auto* update = Selected())
		{
			ManualUpdate copy = *update;
			if (tool.Edit(*this, copy, false) && tool.updates.Modify(copy))
			{
				tool.Changed(gis);
				Fill(copy.id);
			}
		}
	}

	afx_msg void OnRemove()
	{
		if (const auto* update = Selected())
		{
			const int id = update->id;
			if (tool.updates.Remove(id, GISLibrary::ManualUpdateTimeNow()))
			{
				tool.Changed(gis);
				Fill(id);
			}
		}
	}

	afx_msg void OnRestore()
	{
		if (const auto* update = Selected())
		{
			const int id = update->id;
			if (tool.updates.Restore(id))
			{
				tool.Changed(gis);
				Fill(id);
			}
		}
	}

	afx_msg void OnVoyage()
	{
		if (AfxMessageBox(L"Begin the next voyage?\n\nThe updates removed from the display are no longer kept. This cannot be undone.",
			MB_OKCANCEL | MB_ICONQUESTION) == IDOK)
		{
			if (tool.updates.StartNewVoyage() > 0)
			{
				tool.Changed(gis);
			}
			Fill(0);
		}
	}

	DECLARE_MESSAGE_MAP()

private:
	ManualUpdateTool& tool;
	CGISLibraryApp& gis;
	CListCtrl list;
	CButton details, remove, restore, voyage, close;
	CStatic note;
};

BEGIN_MESSAGE_MAP(ManualUpdateListDialog, CDialog)
	ON_NOTIFY(LVN_ITEMCHANGED, kList, &ManualUpdateListDialog::OnSelected)
	ON_NOTIFY(NM_DBLCLK, kList, &ManualUpdateListDialog::OnDoubleClick)
	ON_BN_CLICKED(kDetails, &ManualUpdateListDialog::OnDetails)
	ON_BN_CLICKED(kRemove, &ManualUpdateListDialog::OnRemove)
	ON_BN_CLICKED(kRestore, &ManualUpdateListDialog::OnRestore)
	ON_BN_CLICKED(kVoyage, &ManualUpdateListDialog::OnVoyage)
END_MESSAGE_MAP()

void ManualUpdateTool::Open(CGISLibraryApp& gis, const std::filesystem::path& catalogueFolder, const std::filesystem::path& listFile)
{
	file = listFile;
	if (auto* manager = gis.GetCatalogManager())
	{
		catalogues = GISLibrary::OpenManualUpdateCatalogues(*manager, catalogueFolder);
		if (catalogues.Ready())
		{
			// The palette the other catalogues are in.
			for (auto* other : manager->PCs)
			{
				if (other && other != catalogues.pc)
				{
					GISLibrary::PortrayalRender::ChangePalette(catalogues.pc, other->GetCurrentPaletteName());
					break;
				}
			}
		}
	}
	updates.Load(file);
	Sync(gis);
}

void ManualUpdateTool::Sync(CGISLibraryApp& gis)
{
	auto* layers = gis.GetLayerManager();
	if (!layers || !catalogues.Ready())
	{
		return;
	}
	for (int i = layers->LayerCount() - 1; i >= 0; i--)
	{
		auto* layer = layers->GetLayer(i);
		if (layer && layer->m_spatialObject && layer->GetLayerName() == GISLibrary::ManualUpdateLayerName())
		{
			layers->DeleteLayer(i);
		}
	}
	if (updates.DisplayedCount() == 0)
	{
		return;
	}
	GISLibrary::SetManualUpdateSafetyContour(catalogues.pc, ENCCommon::SAFETY_CONTOUR);
	auto* layer = GISLibrary::NewManualUpdateLayer(updates, catalogues);
	if (!layer)
	{
		return;
	}
	// The view stays where it is.
	const bool fit = layers->m_isScreenFitEnabled;
	layers->m_isScreenFitEnabled = false;
	layers->AddLayer(layer);
	layers->m_isScreenFitEnabled = fit;
	layers->BuildPortrayalCatalogue(layer);
}

void ManualUpdateTool::Changed(CGISLibraryApp& gis)
{
	if (!file.empty() && !updates.Save(file))
	{
		AfxMessageBox((L"The manual updates could not be saved to\n" + file.wstring()).c_str());
	}
	Sync(gis);
	if (onChanged)
	{
		onChanged();
	}
}

void ManualUpdateTool::Menu(CGISLibraryApp& gis, CWnd& view)
{
	if (!catalogues.Ready())
	{
		AfxMessageBox(L"The Manual Updates catalogues of S-98 were not found.\n\n"
			L"They belong in ProgramData\\ManualUpdates (S-98-Manual-Updates-FC-3.0.0.xml and S-98_Portrayal).");
		return;
	}
	const auto& symbols = ManualUpdateSymbols();
	CMenu points, curves, surfaces, menu;
	points.CreatePopupMenu();
	curves.CreatePopupMenu();
	surfaces.CreatePopupMenu();
	for (std::size_t i = 0; i < symbols.size(); i++)
	{
		CMenu& into = symbols[i].primitive == ManualUpdatePrimitive::Point ? points
			: symbols[i].primitive == ManualUpdatePrimitive::Curve ? curves : surfaces;
		into.AppendMenu(MF_STRING, 1 + static_cast<UINT>(i), symbols[i].name);
	}
	const UINT list = 1 + static_cast<UINT>(symbols.size());
	menu.CreatePopupMenu();
	menu.AppendMenu(MF_POPUP, reinterpret_cast<UINT_PTR>(points.m_hMenu), L"Add a point");
	menu.AppendMenu(MF_POPUP, reinterpret_cast<UINT_PTR>(curves.m_hMenu), L"Add a line");
	menu.AppendMenu(MF_POPUP, reinterpret_cast<UINT_PTR>(surfaces.m_hMenu), L"Add an area");
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, list, (L"Manual updates (" + std::to_wstring(updates.All().size()) + L")...").c_str());

	CPoint at;
	::GetCursorPos(&at);
	CRect window;
	view.GetWindowRect(&window);
	if (!window.PtInRect(at))
	{
		at = window.TopLeft() + CSize(40, 40);
	}
	const UINT chosen = static_cast<UINT>(menu.TrackPopupMenu(TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN, at.x, at.y, &view));
	// The sub menus belong to the menu now.
	points.Detach();
	curves.Detach();
	surfaces.Detach();
	if (chosen == list)
	{
		ShowList(gis, view);
	}
	else if (chosen >= 1 && chosen < list)
	{
		adding = static_cast<int>(chosen - 1);
		positions.clear();
		view.Invalidate(FALSE);
	}
}

void ManualUpdateTool::ShowList(CGISLibraryApp& gis, CWnd& view)
{
	ManualUpdateListDialog dialog(&view, *this, gis);
	dialog.DoModal();
}

bool ManualUpdateTool::Edit(CWnd& view, ManualUpdate& update, bool isNew)
{
	if (!catalogues.Ready())
	{
		return false;
	}
	ManualUpdateDialog dialog(&view, *catalogues.fc, update, isNew);
	return dialog.DoModal() == IDOK;
}

void ManualUpdateTool::Finish(CGISLibraryApp& gis, CWnd& view)
{
	const auto& symbol = ManualUpdateSymbols()[adding];
	ManualUpdate update;
	update.feature = symbol.feature;
	update.primitive = symbol.primitive;
	update.positions = positions;
	adding = -1;
	positions.clear();
	view.Invalidate(FALSE);
	if (!Edit(view, update, true))
	{
		return;
	}
	if (updates.Add(update, GISLibrary::ManualUpdateTimeNow()) > 0)
	{
		Changed(gis);
	}
}

bool ManualUpdateTool::Click(CGISLibraryApp& gis, CWnd& view, CPoint point)
{
	if (Adding())
	{
		const auto at = GISLibrary::RoutePositionAt(*gis.GetScaler(), point.x, point.y);
		if (positions.empty() || positions.back() != std::pair{ at.lon, at.lat })
		{
			positions.emplace_back(at.lon, at.lat);
		}
		if (ManualUpdateSymbols()[adding].primitive == ManualUpdatePrimitive::Point)
		{
			Finish(gis, view);
		}
		else
		{
			view.Invalidate(FALSE);
		}
		return true;
	}

	const int id = UpdateAt(gis, point);
	if (id == 0)
	{
		return false;
	}
	const auto* update = updates.Find(id);
	CMenu menu;
	menu.CreatePopupMenu();
	menu.AppendMenu(MF_STRING | MF_DISABLED, 0, (L"Manual update " + std::to_wstring(id) + L":  " + SymbolNameOf(*update)).c_str());
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, 1, L"Details...");
	menu.AppendMenu(MF_STRING, 2, L"Remove from display");
	CPoint screen = point;
	view.ClientToScreen(&screen);
	const UINT chosen = static_cast<UINT>(menu.TrackPopupMenu(TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN, screen.x, screen.y, &view));
	if (chosen == 1)
	{
		ManualUpdate copy = *update;
		if (Edit(view, copy, false) && updates.Modify(copy))
		{
			Changed(gis);
		}
	}
	else if (chosen == 2 && updates.Remove(id, GISLibrary::ManualUpdateTimeNow()))
	{
		Changed(gis);
	}
	return true;
}

bool ManualUpdateTool::RightClick(CGISLibraryApp& gis, CWnd& view, CPoint)
{
	if (!Adding())
	{
		return false;
	}
	const auto primitive = ManualUpdateSymbols()[adding].primitive;
	const std::size_t needed = primitive == ManualUpdatePrimitive::Surface ? 3 : 2;
	if (positions.size() >= needed)
	{
		Finish(gis, view);
	}
	else
	{
		adding = -1;
		positions.clear();
		view.Invalidate(FALSE);
	}
	return true;
}

bool ManualUpdateTool::PointerMove(CPoint point)
{
	pointer = point;
	return Adding();
}

bool ManualUpdateTool::Key(CGISLibraryApp& gis, CWnd& view, UINT key)
{
	if (!Adding())
	{
		return false;
	}
	switch (key)
	{
	case VK_ESCAPE:
		adding = -1;
		positions.clear();
		view.Invalidate(FALSE);
		return true;
	case VK_BACK:
		if (!positions.empty())
		{
			positions.pop_back();
			view.Invalidate(FALSE);
		}
		return true;
	case VK_RETURN:
		RightClick(gis, view, pointer);
		return true;
	}
	return false;
}

int ManualUpdateTool::UpdateAt(CGISLibraryApp& gis, CPoint point) const
{
	Scaler* scaler = gis.GetScaler();
	if (!scaler)
	{
		return 0;
	}
	// The one entered last is on top.
	const auto& all = updates.All();
	for (auto update = all.rbegin(); update != all.rend(); ++update)
	{
		if (!update->Displayed())
		{
			continue;
		}
		std::vector<CPoint> device;
		for (const auto& [lon, lat] : update->positions)
		{
			device.push_back(DeviceOf(*scaler, lon, lat));
		}
		if (update->primitive == ManualUpdatePrimitive::Point)
		{
			if (std::hypot(point.x - device.front().x, point.y - device.front().y) <= 14)
			{
				return update->id;
			}
			continue;
		}
		const bool closed = update->primitive == ManualUpdatePrimitive::Surface;
		for (std::size_t i = 0; i + 1 < device.size() || (closed && i < device.size()); i++)
		{
			if (DistanceToSegment(point, device[i], device[(i + 1) % device.size()]) <= 6)
			{
				return update->id;
			}
		}
		if (closed && Inside(point, device))
		{
			return update->id;
		}
	}
	return 0;
}

void ManualUpdateTool::Draw(CGISLibraryApp& gis, HDC deviceContext)
{
	if (!Adding())
	{
		return;
	}
	Scaler* scaler = gis.GetScaler();
	auto& frame = GISLibrary::SkiaViewFrame::Shared();
	if (!scaler || !frame.Begin(*scaler))
	{
		return;
	}
	if (auto* renderer = frame.Renderer(catalogues.pc))
	{
		using namespace s100::render;
		const auto& symbol = ManualUpdateSymbols()[adding];
		const GISLibrary::ColorF orange{ 0.89f, 0.50f, 0.22f, 1.0f };
		if (!positions.empty())
		{
			PathFigure figure;
			const CPoint first = DeviceOf(*scaler, positions.front().first, positions.front().second);
			figure.start = { static_cast<float>(first.x), static_cast<float>(first.y) };
			for (std::size_t i = 1; i < positions.size(); i++)
			{
				const CPoint next = DeviceOf(*scaler, positions[i].first, positions[i].second);
				figure.lines.push_back({ static_cast<float>(next.x), static_cast<float>(next.y) });
			}
			if (pointer.x >= 0)
			{
				figure.lines.push_back({ static_cast<float>(pointer.x), static_cast<float>(pointer.y) });
			}
			figure.closed = symbol.primitive == ManualUpdatePrimitive::Surface && figure.lines.size() >= 2;
			Path path;
			path.figures.push_back(figure);
			Stroke stroke;
			stroke.width = 2.0f;
			stroke.dashes = { 4.0f, 3.0f };
			renderer->StrokePath(path, orange, stroke);
		}
		if (pointer.x >= 0)
		{
			const std::string prompt = pugi::as_utf8(std::wstring(L"Manual update: ") + symbol.name
				+ (symbol.primitive == ManualUpdatePrimitive::Point ? L" - click where it is (Esc cancels)"
					: L" - click its points; right click or Enter ends (Esc cancels)"));
			TextFont font;
			font.size = 14.0f;
			renderer->FillText(prompt, { static_cast<float>(pointer.x + 14), static_cast<float>(pointer.y + 14) }, font, GISLibrary::ColorF{ 0.0f, 0.0f, 0.0f, 1.0f });
		}
	}
	frame.End(&SharedDeviceContextTarget(deviceContext));
}
