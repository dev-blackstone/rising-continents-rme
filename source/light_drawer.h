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

#ifndef RME_LIGHDRAWER_H
#define RME_LIGHDRAWER_H

#include "graphics.h"
#include "position.h"

#include <unordered_map>

// Draws light the way OTClientV8 does: the map is multiplied by an ambient light plus the
// light sources, and solid ground on a higher floor hides the light of the floors below it.
// Positions are "fields": map x/y shifted by the floor offset, i.e. where the tile is drawn.
class LightDrawer {
	struct Light {
		int field_x = 0;
		int field_y = 0;
		uint8_t color = 0;
		uint8_t intensity = 0;
	};

public:
	LightDrawer();
	virtual ~LightDrawer();

	void draw(int map_x, int map_y, int end_x, int end_y, int scroll_x, int scroll_y, bool fog);

	// Ambient light like the server's world light: 8-bit colour and level 0-255
	void setAmbientLight(uint8_t color, uint8_t level);
	// Call before the tiles of each floor, from the lowest floor up
	void beginFloor() noexcept;
	// Solid ground on the current floor: lights of lower floors do not reach this field
	void blockField(int field_x, int field_y);
	void addLight(int field_x, int field_y, const SpriteLight& light);
	void clear() noexcept;

private:
	void createGLTexture();
	void unloadGLTexture();

	static uint64_t fieldKey(int field_x, int field_y) {
		return (static_cast<uint64_t>(static_cast<uint32_t>(field_x)) << 32) | static_cast<uint32_t>(field_y);
	}

	GLuint texture;
	std::vector<Light> lights;
	// First light that reaches a field (lights before it are under solid ground)
	std::unordered_map<uint64_t, uint32_t> field_start;
	uint32_t floor_start = 0;
	std::vector<uint8_t> buffer;
	std::vector<uint32_t> starts;
	wxColor global_color;
};

#endif
