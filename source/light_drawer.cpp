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
#include "light_drawer.h"

#include <cmath>

LightDrawer::LightDrawer() {
	texture = 0;
	global_color = wxColor(0, 0, 0, 255);
}

LightDrawer::~LightDrawer() {
	unloadGLTexture();

	lights.clear();
}

void LightDrawer::draw(int map_x, int map_y, int end_x, int end_y, int scroll_x, int scroll_y, bool fog) {
	if (texture == 0) {
		createGLTexture();
	}

	const int w = end_x - map_x;
	const int h = end_y - map_y;
	if (w <= 0 || h <= 0) {
		return;
	}

	buffer.resize(static_cast<size_t>(w * h * PixelFormatRGBA));
	for (int i = 0; i < w * h; ++i) {
		buffer[i * PixelFormatRGBA] = global_color.Red();
		buffer[i * PixelFormatRGBA + 1] = global_color.Green();
		buffer[i * PixelFormatRGBA + 2] = global_color.Blue();
		buffer[i * PixelFormatRGBA + 3] = 255;
	}

	// Which lights may reach each field of the view
	starts.assign(static_cast<size_t>(w * h), 0);
	for (const auto& [key, start] : field_start) {
		const int fx = static_cast<int>(static_cast<uint32_t>(key >> 32)) - map_x;
		const int fy = static_cast<int>(static_cast<uint32_t>(key & 0xFFFFFFFF)) - map_y;
		if (fx >= 0 && fy >= 0 && fx < w && fy < h) {
			starts[fy * w + fx] = start;
		}
	}

	// Only the fields within reach of each light (instead of every light for every field)
	for (uint32_t i = 0; i < lights.size(); ++i) {
		const Light& light = lights[i];
		const wxColor light_color = colorFromEightBit(light.color);
		const int radius = light.intensity;
		const int x0 = std::max(light.field_x - radius, map_x);
		const int x1 = std::min(light.field_x + radius, end_x - 1);
		const int y0 = std::max(light.field_y - radius, map_y);
		const int y1 = std::min(light.field_y + radius, end_y - 1);
		for (int fy = y0; fy <= y1; ++fy) {
			for (int fx = x0; fx <= x1; ++fx) {
				const int index = (fy - map_y) * w + (fx - map_x);
				if (i < starts[index]) {
					continue;
				}
				const int dx = fx - light.field_x;
				const int dy = fy - light.field_y;
				const float distance = std::sqrt(static_cast<float>(dx * dx + dy * dy));
				float intensity = (light.intensity - distance) * 0.2f;
				if (intensity < 0.01f) {
					continue;
				}
				intensity = std::min(intensity, 1.f);
				uint8_t* pixel = &buffer[index * PixelFormatRGBA];
				pixel[0] = std::max(pixel[0], static_cast<uint8_t>(light_color.Red() * intensity));
				pixel[1] = std::max(pixel[1], static_cast<uint8_t>(light_color.Green() * intensity));
				pixel[2] = std::max(pixel[2], static_cast<uint8_t>(light_color.Blue() * intensity));
			}
		}
	}

	const int draw_x = map_x * TileSize - scroll_x;
	const int draw_y = map_y * TileSize - scroll_y;
	int draw_width = w * TileSize;
	int draw_height = h * TileSize;

	glBindTexture(GL_TEXTURE_2D, texture);

	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, buffer.data());

	// Multiply the map by the light (OTClientV8's CompositionMode_Multiply)
	if (!fog) {
		glBlendFunc(GL_DST_COLOR, GL_ONE_MINUS_SRC_ALPHA);
	}

	glColor4ub(255, 255, 255, 255); // reset color
	glEnable(GL_TEXTURE_2D);
	glBegin(GL_QUADS);
	glTexCoord2f(0.f, 0.f);
	glVertex2f(draw_x, draw_y);
	glTexCoord2f(1.f, 0.f);
	glVertex2f(draw_x + draw_width, draw_y);
	glTexCoord2f(1.f, 1.f);
	glVertex2f(draw_x + draw_width, draw_y + draw_height);
	glTexCoord2f(0.f, 1.f);
	glVertex2f(draw_x, draw_y + draw_height);
	glEnd();
	glDisable(GL_TEXTURE_2D);

	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	if (fog) {
		glColor4ub(10, 10, 10, 80);
		glBegin(GL_QUADS);
		glVertex2f(draw_x, draw_y);
		glVertex2f(draw_x + draw_width, draw_y);
		glVertex2f(draw_x + draw_width, draw_y + draw_height);
		glVertex2f(draw_x, draw_y + draw_height);
		glEnd();
	}
}

void LightDrawer::setAmbientLight(uint8_t color, uint8_t level) {
	const wxColor base = colorFromEightBit(color);
	const float factor = level / 255.f;
	global_color = wxColor(static_cast<uint8_t>(base.Red() * factor), static_cast<uint8_t>(base.Green() * factor), static_cast<uint8_t>(base.Blue() * factor));
}

void LightDrawer::beginFloor() noexcept {
	floor_start = static_cast<uint32_t>(lights.size());
}

void LightDrawer::blockField(int field_x, int field_y) {
	field_start[fieldKey(field_x, field_y)] = floor_start;
}

void LightDrawer::addLight(int field_x, int field_y, const SpriteLight& light) {
	const uint8_t intensity = std::min(light.intensity, static_cast<uint8_t>(MaxLightIntensity));
	if (intensity == 0) {
		return;
	}

	if (!lights.empty()) {
		Light& previous = lights.back();
		if (previous.field_x == field_x && previous.field_y == field_y && previous.color == light.color) {
			previous.intensity = std::max(previous.intensity, intensity);
			return;
		}
	}

	lights.push_back(Light { field_x, field_y, light.color, intensity });
}

void LightDrawer::clear() noexcept {
	lights.clear();
	field_start.clear();
	floor_start = 0;
}

void LightDrawer::createGLTexture() {
	glGenTextures(1, &texture);
}

void LightDrawer::unloadGLTexture() {
	if (texture != 0) {
		glDeleteTextures(1, &texture);
		texture = 0;
	}
}
