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

#ifndef RME_BRUSH_CHANCES_WINDOW_H_
#define RME_BRUSH_CHANCES_WINDOW_H_

#include "main.h"

#include <wx/filepicker.h>
#include <wx/spinctrl.h>

class Brush;

// One chance of a brush as its XML definition holds it: an item of a ground, wall,
// carpet or table brush, or a single item or a composite (group of tiles) of a doodad.
struct BrushChanceEntry {
	wxString group; // entries of a group share one random pick
	uint16_t itemId = 0; // the item, or the first item of a composite
	int compositeTiles = 0; // > 0 for a doodad composite
	int chance = 0;
};

// The chances of one brush definition (a <brush> node) in a file.
struct BrushChanceSet {
	std::vector<BrushChanceEntry> entries;
	bool hasThickness = false; // doodads: thickness="a/b", the share of tiles that get one
	int thickness = 0;
	int thicknessCeiling = 100;
};

namespace BrushChanceFiles {
	// Whether the chance editor handles this kind of brush.
	bool isSupported(const Brush* brush);
	// Reads the chances of the brush defined in the file.
	bool read(const wxString& path, const std::string& brushName, BrushChanceSet& out, wxString& error);
	// Writes new chances into the file, changing only those attribute values in the text, so the
	// rest of the file keeps its bytes. The file must define the brush with the same items as
	// the set (ids in the same order).
	bool write(const wxString& path, const std::string& brushName, const BrushChanceSet& chances, wxString& error);
}

class BrushChancesWindow : public wxDialog {
public:
	// Opens the editor for the brush, or tells why it can not.
	static void Edit(wxWindow* parent, Brush* brush);

private:
	BrushChancesWindow(wxWindow* parent, Brush* brush, const wxString& path, const BrushChanceSet& chances);

	void OnChanceChanged(wxCommandEvent& event);
	void OnClickSave(wxCommandEvent& event);
	void OnClickCancel(wxCommandEvent& event);

	void UpdateShares();
	BrushChanceSet CollectChances() const;
	// The master copy of the file in the mirror folder, or "" when there is none.
	wxString MirrorPath(const wxString& mirrorDir) const;

	Brush* brush;
	wxString path;
	BrushChanceSet original;
	std::vector<wxSpinCtrl*> chanceFields;
	std::vector<wxStaticText*> shareLabels;
	wxSpinCtrl* thicknessField = nullptr;
	wxSpinCtrl* thicknessCeilingField = nullptr;
	wxStaticText* thicknessLabel = nullptr;
	wxDirPickerCtrl* mirrorPicker = nullptr;
};

#endif
