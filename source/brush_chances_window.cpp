//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////
// Remere's Map Editor is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// Remere's Map Editor is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program. If not, see <http://www.gnu.org/licenses/>.
//////////////////////////////////////////////////////////////////////

#include "main.h"

#include "brush_chances_window.h"

#include "brush.h"
#include "dcbutton.h"
#include "gui.h"
#include "items.h"
#include "materials.h"
#include "settings.h"

#include <wx/filename.h>

#include <algorithm>
#include <fstream>
#include <sstream>

namespace {
	// A node of the definition that holds a chance, with what it means.
	struct ChanceNode {
		pugi::xml_node node;
		BrushChanceEntry entry;
	};

	enum class BrushKind { Ground, Wall, Carpet, Table, Doodad, Other };

	BrushKind kindOf(const std::string& type) {
		if (type == "ground" || type == "border") {
			return BrushKind::Ground;
		} else if (type == "wall" || type == "wall decoration") {
			return BrushKind::Wall;
		} else if (type == "carpet") {
			return BrushKind::Carpet;
		} else if (type == "table") {
			return BrushKind::Table;
		} else if (type == "doodad") {
			return BrushKind::Doodad;
		}
		return BrushKind::Other;
	}

	// The only <brush> node with children and this name, or an empty node.
	pugi::xml_node findDefinition(const pugi::xml_document& doc, const std::string& brushName, wxString& error) {
		pugi::xml_node found;
		int count = 0;
		for (pugi::xml_node root = doc.first_child(); root; root = root.next_sibling()) {
			for (pugi::xml_node node = root.first_child(); node; node = node.next_sibling()) {
				if (as_lower_str(node.name()) == "brush" && node.first_child() && brushName == node.attribute("name").as_string()) {
					found = node;
					++count;
				}
			}
		}
		if (count == 0) {
			error = "The file does not define the brush \"" + wxstr(brushName) + "\".";
			return pugi::xml_node();
		} else if (count > 1) {
			error = "The file defines the brush \"" + wxstr(brushName) + "\" more than once.";
			return pugi::xml_node();
		}
		return found;
	}

	void addItems(std::vector<ChanceNode>& out, pugi::xml_node parent, const wxString& group, bool onlyWithChance) {
		for (pugi::xml_node node = parent.first_child(); node; node = node.next_sibling()) {
			if (as_lower_str(node.name()) != "item" || (onlyWithChance && !node.attribute("chance"))) {
				continue;
			}
			ChanceNode chanceNode;
			chanceNode.node = node;
			chanceNode.entry.group = group;
			chanceNode.entry.itemId = node.attribute("id").as_ushort();
			chanceNode.entry.chance = node.attribute("chance").as_int();
			out.push_back(chanceNode);
		}
	}

	// The doodad entries of one variation, as DoodadBrush::loadAlternative reads them.
	void addDoodadEntries(std::vector<ChanceNode>& out, const std::vector<pugi::xml_node>& nodes, const wxString& group) {
		for (const pugi::xml_node& node : nodes) {
			const std::string& name = as_lower_str(node.name());
			if (!node.attribute("chance") || (name != "item" && name != "composite")) {
				continue;
			}
			ChanceNode chanceNode;
			chanceNode.node = node;
			chanceNode.entry.group = group;
			chanceNode.entry.chance = node.attribute("chance").as_int();
			if (name == "item") {
				chanceNode.entry.itemId = node.attribute("id").as_ushort();
			} else {
				for (pugi::xml_node tile = node.child("tile"); tile; tile = tile.next_sibling("tile")) {
					++chanceNode.entry.compositeTiles;
					if (chanceNode.entry.itemId == 0) {
						chanceNode.entry.itemId = tile.child("item").attribute("id").as_ushort();
					}
				}
				chanceNode.entry.compositeTiles = std::max(chanceNode.entry.compositeTiles, 1);
			}
			out.push_back(chanceNode);
		}
	}

	// Every chance of the definition, grouped and ordered the same way for any file.
	std::vector<ChanceNode> collect(pugi::xml_node brushNode) {
		std::vector<ChanceNode> out;
		switch (kindOf(brushNode.attribute("type").as_string())) {
			case BrushKind::Ground:
				addItems(out, brushNode, "Ground items", false);
				break;
			case BrushKind::Wall:
				for (pugi::xml_node node = brushNode.child("wall"); node; node = node.next_sibling("wall")) {
					addItems(out, node, wxString("Wall: ") + wxString(node.attribute("type").as_string(), wxConvUTF8), false);
				}
				break;
			case BrushKind::Carpet:
				for (pugi::xml_node node = brushNode.child("carpet"); node; node = node.next_sibling("carpet")) {
					addItems(out, node, wxString("Carpet: ") + wxString(node.attribute("align").as_string(), wxConvUTF8), true);
				}
				break;
			case BrushKind::Table:
				for (pugi::xml_node node = brushNode.child("table"); node; node = node.next_sibling("table")) {
					addItems(out, node, wxString("Table: ") + wxString(node.attribute("align").as_string(), wxConvUTF8), false);
				}
				break;
			case BrushKind::Doodad: {
				std::vector<std::vector<pugi::xml_node>> variations;
				for (pugi::xml_node node = brushNode.child("alternate"); node; node = node.next_sibling("alternate")) {
					variations.emplace_back();
					for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) {
						variations.back().push_back(child);
					}
				}
				// Entries right under the brush belong to the last variation.
				if (variations.empty()) {
					variations.emplace_back();
				}
				for (pugi::xml_node child = brushNode.first_child(); child; child = child.next_sibling()) {
					variations.back().push_back(child);
				}
				for (size_t i = 0; i < variations.size(); ++i) {
					const wxString group = variations.size() > 1 ? wxString::Format("Variation %d", int(i + 1)) : wxString("Items");
					addDoodadEntries(out, variations[i], group);
				}
				break;
			}
			default:
				break;
		}
		return out;
	}

	bool parseThickness(const std::string& text, int& thickness, int& ceiling) {
		const size_t slash = text.find('/');
		if (slash == std::string::npos) {
			return false;
		}
		try {
			thickness = std::stoi(text.substr(0, slash));
			ceiling = std::stoi(text.substr(slash + 1));
		} catch (const std::exception&) {
			return false;
		}
		return true;
	}

	bool readText(const wxString& path, std::string& text, wxString& error) {
		std::ifstream file(path.fn_str(), std::ios::binary);
		if (!file) {
			error = "Can not open " + path + ".";
			return false;
		}
		std::ostringstream stream;
		stream << file.rdbuf();
		text = stream.str();
		return true;
	}

	bool writeText(const wxString& path, const std::string& text, wxString& error) {
		const wxString temporary = path + ".tmp";
		{
			std::ofstream file(temporary.fn_str(), std::ios::binary | std::ios::trunc);
			if (!file || !file.write(text.data(), text.size())) {
				error = "Can not write " + temporary + ".";
				return false;
			}
		}
		if (!wxRenameFile(temporary, path, true)) {
			wxRemoveFile(temporary);
			error = "Can not replace " + path + ".";
			return false;
		}
		return true;
	}

	struct Replacement {
		size_t at;
		size_t length;
		std::string text;
	};

	bool isSpace(char c) {
		return c == ' ' || c == '\t' || c == '\r' || c == '\n';
	}

	// Sets an attribute of the element whose name starts at nameAt in the text: replaces its value,
	// or adds it after the last attribute. Fails when the text there is not that element's start tag.
	bool setAttribute(const std::string& text, size_t nameAt, const char* tagName, const std::string& attribute, const std::string& value, std::vector<Replacement>& out) {
		const size_t nameLength = strlen(tagName);
		if (nameAt == 0 || text.compare(nameAt, nameLength, tagName) != 0 || text[nameAt - 1] != '<') {
			return false;
		}
		size_t at = nameAt + nameLength;
		size_t attributesEnd = std::string::npos;
		while (at < text.size()) {
			while (at < text.size() && isSpace(text[at])) {
				++at;
			}
			if (at >= text.size()) {
				return false;
			}
			if (text[at] == '>' || text[at] == '/') {
				attributesEnd = at;
				break;
			}
			const size_t attributeName = at;
			while (at < text.size() && !isSpace(text[at]) && text[at] != '=' && text[at] != '>' && text[at] != '/') {
				++at;
			}
			const std::string name = text.substr(attributeName, at - attributeName);
			while (at < text.size() && isSpace(text[at])) {
				++at;
			}
			if (at >= text.size() || text[at] != '=') {
				return false;
			}
			++at;
			while (at < text.size() && isSpace(text[at])) {
				++at;
			}
			if (at >= text.size() || (text[at] != '"' && text[at] != '\'')) {
				return false;
			}
			const char quote = text[at++];
			const size_t valueStart = at;
			while (at < text.size() && text[at] != quote) {
				++at;
			}
			if (at >= text.size()) {
				return false;
			}
			if (name == attribute) {
				out.push_back({ valueStart, at - valueStart, value });
				return true;
			}
			++at;
		}
		if (attributesEnd == std::string::npos) {
			return false;
		}
		size_t insertAt = attributesEnd;
		while (insertAt > nameAt && isSpace(text[insertAt - 1])) {
			--insertAt;
		}
		out.push_back({ insertAt, 0, " " + attribute + "=\"" + value + "\"" });
		return true;
	}
}

bool BrushChanceFiles::isSupported(const Brush* brush) {
	return brush && (brush->isGround() || brush->isWall() || brush->isWallDecoration() || brush->isCarpet() || brush->isTable() || brush->isDoodad());
}

bool BrushChanceFiles::read(const wxString& path, const std::string& brushName, BrushChanceSet& out, wxString& error) {
	pugi::xml_document doc;
	const pugi::xml_parse_result result = doc.load_file(path.fn_str());
	if (!result) {
		error = "Can not read " + path + ": " + wxstr(std::string(result.description()));
		return false;
	}
	const pugi::xml_node brushNode = findDefinition(doc, brushName, error);
	if (!brushNode) {
		return false;
	}
	out = BrushChanceSet();
	for (const ChanceNode& chanceNode : collect(brushNode)) {
		out.entries.push_back(chanceNode.entry);
	}
	if (kindOf(brushNode.attribute("type").as_string()) == BrushKind::Doodad) {
		out.hasThickness = true;
		if (!parseThickness(brushNode.attribute("thickness").as_string(), out.thickness, out.thicknessCeiling)) {
			out.thickness = 0;
			out.thicknessCeiling = 100;
		}
	}
	return true;
}

bool BrushChanceFiles::write(const wxString& path, const std::string& brushName, const BrushChanceSet& chances, wxString& error) {
	std::string text;
	if (!readText(path, text, error)) {
		return false;
	}
	pugi::xml_document doc;
	const pugi::xml_parse_result result = doc.load_buffer(text.data(), text.size(), pugi::parse_default, pugi::encoding_utf8);
	if (!result) {
		error = "Can not read " + path + ": " + wxstr(std::string(result.description()));
		return false;
	}
	const pugi::xml_node brushNode = findDefinition(doc, brushName, error);
	if (!brushNode) {
		return false;
	}

	const std::vector<ChanceNode> nodes = collect(brushNode);
	if (nodes.size() != chances.entries.size()) {
		error = path + " has other items in the brush \"" + wxstr(brushName) + "\" than RME loaded; reload the data files first.";
		return false;
	}

	std::vector<Replacement> replacements;
	const wxString changedOutside = path + ": the text around the brush \"" + wxstr(brushName) + "\" could not be edited safely; nothing was written.";
	for (size_t i = 0; i < nodes.size(); ++i) {
		const BrushChanceEntry& wanted = chances.entries[i];
		const ChanceNode& found = nodes[i];
		if (found.entry.itemId != wanted.itemId || found.entry.compositeTiles != wanted.compositeTiles || found.entry.group != wanted.group) {
			error = path + " has other items in the brush \"" + wxstr(brushName) + "\" than RME loaded; reload the data files first.";
			return false;
		}
		if (found.node.attribute("chance") && found.entry.chance == wanted.chance) {
			continue;
		}
		const ptrdiff_t offset = found.node.offset_debug();
		if (offset <= 0 || !setAttribute(text, size_t(offset), found.node.name(), "chance", std::to_string(wanted.chance), replacements)) {
			error = changedOutside;
			return false;
		}
	}

	if (chances.hasThickness) {
		int thickness = 0, ceiling = 0;
		const bool hasValue = parseThickness(brushNode.attribute("thickness").as_string(), thickness, ceiling);
		if (!hasValue || thickness != chances.thickness || ceiling != chances.thicknessCeiling) {
			const ptrdiff_t offset = brushNode.offset_debug();
			const std::string value = std::to_string(chances.thickness) + "/" + std::to_string(chances.thicknessCeiling);
			if (offset <= 0 || !setAttribute(text, size_t(offset), brushNode.name(), "thickness", value, replacements)) {
				error = changedOutside;
				return false;
			}
		}
	}

	if (replacements.empty()) {
		return true;
	}
	std::sort(replacements.begin(), replacements.end(), [](const Replacement& a, const Replacement& b) { return a.at > b.at; });
	for (const Replacement& replacement : replacements) {
		text.replace(replacement.at, replacement.length, replacement.text);
	}

	// The edited text must still be XML with the wanted values before it replaces the file.
	pugi::xml_document check;
	BrushChanceSet written;
	if (!check.load_buffer(text.data(), text.size(), pugi::parse_default, pugi::encoding_utf8)) {
		error = changedOutside;
		return false;
	}
	wxString checkError;
	const pugi::xml_node checkNode = findDefinition(check, brushName, checkError);
	const std::vector<ChanceNode> checkNodes = checkNode ? collect(checkNode) : std::vector<ChanceNode>();
	if (checkNodes.size() != chances.entries.size()) {
		error = changedOutside;
		return false;
	}
	for (size_t i = 0; i < checkNodes.size(); ++i) {
		if (checkNodes[i].entry.chance != chances.entries[i].chance) {
			error = changedOutside;
			return false;
		}
	}
	return writeText(path, text, error);
}

// ============================================================================

void BrushChancesWindow::Edit(wxWindow* parent, Brush* brush) {
	if (!g_gui.IsVersionLoaded()) {
		return;
	}
	if (!brush) {
		g_gui.PopupDialog(parent, "Brush chances", "Select a brush in the palette first.", wxOK);
		return;
	}
	if (!BrushChanceFiles::isSupported(brush)) {
		g_gui.PopupDialog(parent, "Brush chances", "Only ground, wall, carpet, table and doodad brushes have chances.", wxOK);
		return;
	}

	const auto sources = g_materials.brushSources.find(brush->getName());
	if (sources == g_materials.brushSources.end() || sources->second.empty()) {
		g_gui.PopupDialog(parent, "Brush chances", "RME does not know which file defines the brush \"" + wxstr(brush->getName()) + "\".", wxOK);
		return;
	}
	if (sources->second.size() > 1) {
		wxString files;
		for (const wxString& file : sources->second) {
			files << "\n" << file;
		}
		g_gui.PopupDialog(parent, "Brush chances", "The brush \"" + wxstr(brush->getName()) + "\" is defined more than once, so its chances can not be edited here:" + files, wxOK);
		return;
	}

	const wxString path = sources->second.front();
	BrushChanceSet chances;
	wxString error;
	if (!BrushChanceFiles::read(path, brush->getName(), chances, error)) {
		g_gui.PopupDialog(parent, "Brush chances", error, wxOK);
		return;
	}
	if (chances.entries.empty() && !chances.hasThickness) {
		g_gui.PopupDialog(parent, "Brush chances", "The brush \"" + wxstr(brush->getName()) + "\" has no chances to edit.", wxOK);
		return;
	}

	BrushChancesWindow window(parent, brush, path, chances);
	window.ShowModal();
}

BrushChancesWindow::BrushChancesWindow(wxWindow* parent, Brush* brush, const wxString& path, const BrushChanceSet& chances) :
	wxDialog(parent, wxID_ANY, "Brush chances: " + wxstr(brush->getName()), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
	brush(brush),
	path(path),
	original(chances) {
	wxBoxSizer* topSizer = newd wxBoxSizer(wxVERTICAL);

	wxStaticText* intro = newd wxStaticText(this, wxID_ANY, "Chances are weights: in each group, an entry with chance 20 is picked twice as often as one with 10. 0 never picks it.");
	intro->Wrap(460);
	topSizer->Add(intro, 0, wxALL, 8);
	topSizer->Add(newd wxStaticText(this, wxID_ANY, "File: " + path), 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);

	if (original.hasThickness) {
		wxStaticBoxSizer* box = newd wxStaticBoxSizer(wxHORIZONTAL, this, "Density");
		box->Add(newd wxStaticText(box->GetStaticBox(), wxID_ANY, "Thickness"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
		thicknessField = newd wxSpinCtrl(box->GetStaticBox(), wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(80, -1), wxSP_ARROW_KEYS, 0, 1000000, original.thickness);
		box->Add(thicknessField, 0, wxALIGN_CENTER_VERTICAL);
		box->Add(newd wxStaticText(box->GetStaticBox(), wxID_ANY, " of "), 0, wxALIGN_CENTER_VERTICAL);
		thicknessCeilingField = newd wxSpinCtrl(box->GetStaticBox(), wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(80, -1), wxSP_ARROW_KEYS, 1, 1000000, original.thicknessCeiling);
		box->Add(thicknessCeilingField, 0, wxALIGN_CENTER_VERTICAL);
		thicknessLabel = newd wxStaticText(box->GetStaticBox(), wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(170, -1));
		box->Add(thicknessLabel, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 8);
		thicknessField->Bind(wxEVT_SPINCTRL, &BrushChancesWindow::OnChanceChanged, this);
		thicknessField->Bind(wxEVT_TEXT, &BrushChancesWindow::OnChanceChanged, this);
		thicknessCeilingField->Bind(wxEVT_SPINCTRL, &BrushChancesWindow::OnChanceChanged, this);
		thicknessCeilingField->Bind(wxEVT_TEXT, &BrushChancesWindow::OnChanceChanged, this);
		topSizer->Add(box, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);
	}

	wxScrolledWindow* scroll = newd wxScrolledWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL);
	scroll->SetScrollRate(0, 16);
	wxBoxSizer* listSizer = newd wxBoxSizer(wxVERTICAL);
	wxString currentGroup;
	wxFlexGridSizer* grid = nullptr;
	wxWindow* parentWindow = scroll;
	for (const BrushChanceEntry& entry : original.entries) {
		if (!grid || entry.group != currentGroup) {
			currentGroup = entry.group;
			wxStaticBoxSizer* box = newd wxStaticBoxSizer(wxVERTICAL, scroll, entry.group);
			parentWindow = box->GetStaticBox();
			grid = newd wxFlexGridSizer(4, 4, 8);
			grid->AddGrowableCol(1);
			box->Add(grid, 1, wxEXPAND | wxALL, 4);
			listSizer->Add(box, 0, wxEXPAND | wxBOTTOM, 6);
		}
		const ItemType& type = g_items.getItemType(entry.itemId);
		DCButton* icon = newd DCButton(parentWindow, wxID_ANY, wxDefaultPosition, DC_BTN_NORMAL, RENDER_SIZE_32x32, type.clientID);
		icon->SetSprite(type.clientID);
		grid->Add(icon, 0, wxALIGN_CENTER_VERTICAL);

		wxString label = wxString::Format("%d  ", entry.itemId) + wxstr(type.name);
		if (entry.compositeTiles > 0) {
			label = wxString::Format("Group of %d tiles (first item ", entry.compositeTiles) + label + ")";
		}
		grid->Add(newd wxStaticText(parentWindow, wxID_ANY, label), 1, wxALIGN_CENTER_VERTICAL | wxEXPAND);

		wxSpinCtrl* field = newd wxSpinCtrl(parentWindow, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(80, -1), wxSP_ARROW_KEYS, 0, 1000000, entry.chance);
		field->Bind(wxEVT_SPINCTRL, &BrushChancesWindow::OnChanceChanged, this);
		field->Bind(wxEVT_TEXT, &BrushChancesWindow::OnChanceChanged, this);
		grid->Add(field, 0, wxALIGN_CENTER_VERTICAL);
		chanceFields.push_back(field);

		wxStaticText* share = newd wxStaticText(parentWindow, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(60, -1), wxALIGN_RIGHT);
		grid->Add(share, 0, wxALIGN_CENTER_VERTICAL);
		shareLabels.push_back(share);
	}
	scroll->SetSizer(listSizer);
	scroll->FitInside();
	const int listHeight = std::min(listSizer->GetMinSize().GetHeight() + 8, 480);
	scroll->SetMinSize(wxSize(std::max(listSizer->GetMinSize().GetWidth() + 24, 460), std::max(listHeight, 60)));
	topSizer->Add(scroll, 1, wxEXPAND | wxLEFT | wxRIGHT, 8);

	wxStaticBoxSizer* mirrorBox = newd wxStaticBoxSizer(wxVERTICAL, this, "Also save to the master copy in this folder (the same file name)");
	mirrorPicker = newd wxDirPickerCtrl(mirrorBox->GetStaticBox(), wxID_ANY, wxstr(g_settings.getString(Config::BRUSH_CHANCES_MIRROR_DIR)), "Folder with the master copy of the brush files", wxDefaultPosition, wxDefaultSize, wxDIRP_USE_TEXTCTRL | wxDIRP_DIR_MUST_EXIST);
	mirrorBox->Add(mirrorPicker, 0, wxEXPAND | wxALL, 4);
	topSizer->Add(mirrorBox, 0, wxEXPAND | wxALL, 8);

	wxSizer* buttons = newd wxBoxSizer(wxHORIZONTAL);
	wxButton* saveButton = newd wxButton(this, wxID_OK, "Save");
	wxButton* cancelButton = newd wxButton(this, wxID_CANCEL, "Cancel");
	saveButton->Bind(wxEVT_BUTTON, &BrushChancesWindow::OnClickSave, this);
	cancelButton->Bind(wxEVT_BUTTON, &BrushChancesWindow::OnClickCancel, this);
	buttons->Add(saveButton, 0, wxRIGHT, 6);
	buttons->Add(cancelButton);
	topSizer->Add(buttons, 0, wxALIGN_RIGHT | wxLEFT | wxRIGHT | wxBOTTOM, 8);

	SetSizerAndFit(topSizer);
	Centre(wxBOTH);
	UpdateShares();
}

BrushChanceSet BrushChancesWindow::CollectChances() const {
	BrushChanceSet chances = original;
	for (size_t i = 0; i < chances.entries.size(); ++i) {
		chances.entries[i].chance = chanceFields[i]->GetValue();
	}
	if (chances.hasThickness) {
		chances.thickness = thicknessField->GetValue();
		chances.thicknessCeiling = std::max(thicknessCeilingField->GetValue(), 1);
	}
	return chances;
}

void BrushChancesWindow::UpdateShares() {
	std::map<wxString, int> totals;
	for (size_t i = 0; i < original.entries.size(); ++i) {
		totals[original.entries[i].group] += chanceFields[i]->GetValue();
	}
	for (size_t i = 0; i < original.entries.size(); ++i) {
		const int total = totals[original.entries[i].group];
		shareLabels[i]->SetLabel(total > 0 ? wxString::Format("%.1f %%", 100.0 * chanceFields[i]->GetValue() / total) : wxString("-"));
	}
	if (thicknessLabel) {
		const int ceiling = std::max(thicknessCeilingField->GetValue(), 1);
		const double share = std::min(100.0, 100.0 * thicknessField->GetValue() / ceiling);
		thicknessLabel->SetLabel(wxString::Format("= %.1f %% of the tiles", share));
	}
}

void BrushChancesWindow::OnChanceChanged(wxCommandEvent& WXUNUSED(event)) {
	UpdateShares();
}

wxString BrushChancesWindow::MirrorPath(const wxString& mirrorDir) const {
	wxFileName file(path);
	const wxString dataDir = g_gui.GetCurrentVersion().getDataPath().GetPath();
	wxString relative = file.GetFullName();
	wxFileName relativeFile(path);
	if (relativeFile.MakeRelativeTo(dataDir) && !relativeFile.GetFullPath().StartsWith("..")) {
		relative = relativeFile.GetFullPath();
	}
	wxFileName mirror(mirrorDir + wxFileName::GetPathSeparator() + relative);
	mirror.Normalize(wxPATH_NORM_DOTS | wxPATH_NORM_ABSOLUTE);
	if (!mirror.FileExists() || mirror.GetFullPath().IsSameAs(file.GetFullPath(), false)) {
		return wxEmptyString;
	}
	return mirror.GetFullPath();
}

void BrushChancesWindow::OnClickSave(wxCommandEvent& WXUNUSED(event)) {
	const BrushChanceSet chances = CollectChances();
	const std::string name = brush->getName();

	const wxString mirrorDir = mirrorPicker->GetPath();
	g_settings.setString(Config::BRUSH_CHANCES_MIRROR_DIR, nstr(mirrorDir));
	wxString mirror;
	wxString note;
	if (!mirrorDir.empty()) {
		mirror = MirrorPath(mirrorDir);
		if (mirror.empty()) {
			note = "The master folder has no " + wxFileName(path).GetFullName() + ", so only RME's file was changed.";
		} else {
			// The master copy must hold the same items before anything is written.
			BrushChanceSet master;
			wxString error;
			bool same = BrushChanceFiles::read(mirror, name, master, error) && master.entries.size() == chances.entries.size();
			for (size_t i = 0; same && i < master.entries.size(); ++i) {
				same = master.entries[i].itemId == chances.entries[i].itemId && master.entries[i].compositeTiles == chances.entries[i].compositeTiles && master.entries[i].group == chances.entries[i].group;
			}
			if (!same) {
				const wxString reason = error.empty() ? wxString("it has other items in this brush") : error;
				const int answer = g_gui.PopupDialog(this, "Brush chances", "The master copy " + mirror + " can not be updated: " + reason + "\n\nSave only to RME's file?", wxYES_NO);
				if (answer != wxID_YES) {
					return;
				}
				mirror.clear();
			}
		}
	}

	wxString error;
	if (!BrushChanceFiles::write(path, name, chances, error)) {
		g_gui.PopupDialog(this, "Brush chances", error, wxOK);
		return;
	}
	if (!mirror.empty() && !BrushChanceFiles::write(mirror, name, chances, error)) {
		note = "RME's file was saved, but the master copy was not: " + error;
	}

	// Use the new chances right away.
	pugi::xml_document doc;
	if (doc.load_file(path.fn_str())) {
		wxString findError;
		const pugi::xml_node node = findDefinition(doc, name, findError);
		if (node) {
			brush->reloadChances(node);
		}
	}
	if (brush->isDoodad() && g_gui.GetCurrentBrush() == brush) {
		g_gui.FillDoodadPreviewBuffer();
	}

	if (!note.empty()) {
		g_gui.PopupDialog(this, "Brush chances", note, wxOK);
	}
	EndModal(wxID_OK);
}

void BrushChancesWindow::OnClickCancel(wxCommandEvent& WXUNUSED(event)) {
	EndModal(wxID_CANCEL);
}
