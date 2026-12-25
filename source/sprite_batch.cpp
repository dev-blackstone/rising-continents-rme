//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////
// Remere's Map Editor is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//////////////////////////////////////////////////////////////////////

#include "main.h"
#include "sprite_batch.h"

#include <algorithm>
#include <cstring>

#ifndef GL_CLAMP_TO_EDGE
	#define GL_CLAMP_TO_EDGE 0x812F
#endif

namespace {
	constexpr int SpritePixels = 32;
	constexpr int MaxPageSize = 4096;
}

SpriteAtlas::~SpriteAtlas() {
	clear();
}

void SpriteAtlas::clear() {
	for (Page& page : pages) {
		if (page.texture != 0) {
			glDeleteTextures(1, &page.texture);
		}
	}
	pages.clear();
	has_white = false;
}

bool SpriteAtlas::allocate(Slot& slot) {
	if (page_size == 0) {
		GLint max_size = 0;
		glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_size);
		page_size = std::clamp<int>(max_size, 1024, MaxPageSize);
		slots_per_row = page_size / Pitch;
		slots_per_page = slots_per_row * slots_per_row;
	}

	int page_index = -1;
	int index = -1;
	for (size_t i = 0; i < pages.size(); ++i) {
		Page& page = pages[i];
		if (!page.free_slots.empty()) {
			index = page.free_slots.back();
			page.free_slots.pop_back();
		} else if (page.next_unused < slots_per_page) {
			index = page.next_unused++;
		} else {
			continue;
		}
		page_index = static_cast<int>(i);
		break;
	}

	if (page_index < 0) {
		if (pages.size() >= 0xFFFF) {
			return false;
		}
		Page page;
		glGenTextures(1, &page.texture);
		if (page.texture == 0) {
			return false;
		}
		glBindTexture(GL_TEXTURE_2D, page.texture);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, page_size, page_size, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		page.next_unused = 1;
		index = 0;
		pages.push_back(std::move(page));
		page_index = static_cast<int>(pages.size() - 1);
	}

	slot.page = static_cast<uint16_t>(page_index);
	slot.x = static_cast<uint16_t>((index % slots_per_row) * Pitch + 1);
	slot.y = static_cast<uint16_t>((index / slots_per_row) * Pitch + 1);
	return true;
}

void SpriteAtlas::upload(const Slot& slot, const uint8_t* rgba) {
	// The sprite plus a one pixel border that repeats its edge pixels
	uint8_t padded[Pitch * Pitch * 4];
	for (int y = 0; y < Pitch; ++y) {
		const int sy = std::clamp(y - 1, 0, SpritePixels - 1);
		for (int x = 0; x < Pitch; ++x) {
			const int sx = std::clamp(x - 1, 0, SpritePixels - 1);
			std::memcpy(&padded[(y * Pitch + x) * 4], &rgba[(sy * SpritePixels + sx) * 4], 4);
		}
	}
	glBindTexture(GL_TEXTURE_2D, pages[slot.page].texture);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexSubImage2D(GL_TEXTURE_2D, 0, slot.x - 1, slot.y - 1, Pitch, Pitch, GL_RGBA, GL_UNSIGNED_BYTE, padded);
}

bool SpriteAtlas::store(const uint8_t* rgba, Slot& slot) {
	if (!rgba || !allocate(slot)) {
		return false;
	}
	upload(slot, rgba);
	return true;
}

void SpriteAtlas::release(const Slot& slot) {
	if (slot.page >= pages.size() || slots_per_row == 0) {
		return;
	}
	const int index = ((slot.y - 1) / Pitch) * slots_per_row + (slot.x - 1) / Pitch;
	pages[slot.page].free_slots.push_back(index);
}

const SpriteAtlas::Slot& SpriteAtlas::white() {
	if (!has_white) {
		uint8_t rgba[SpritePixels * SpritePixels * 4];
		std::memset(rgba, 0xFF, sizeof(rgba));
		has_white = store(rgba, white_slot);
	}
	return white_slot;
}

void SpriteBatch::add(const SpriteAtlas& atlas, const SpriteAtlas::Slot& slot, float x, float y, float w, float h, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
	const unsigned int texture = atlas.texture(slot.page);
	if (texture == 0) {
		return;
	}
	if (texture != current_texture) {
		flush();
		current_texture = texture;
	}

	const float size = static_cast<float>(atlas.size());
	const float u0 = slot.x / size;
	const float v0 = slot.y / size;
	const float u1 = (slot.x + SpritePixels) / size;
	const float v1 = (slot.y + SpritePixels) / size;

	vertices.push_back({ x, y, u0, v0, r, g, b, a });
	vertices.push_back({ x + w, y, u1, v0, r, g, b, a });
	vertices.push_back({ x + w, y + h, u1, v1, r, g, b, a });
	vertices.push_back({ x, y + h, u0, v1, r, g, b, a });
}

void SpriteBatch::flush() {
	if (vertices.empty()) {
		return;
	}

	// The colour array leaves the current colour undefined. Callers set theirs before the flush, so it has to come back.
	GLfloat color[4];
	glGetFloatv(GL_CURRENT_COLOR, color);
	const GLboolean had_texture = glIsEnabled(GL_TEXTURE_2D);
	glEnable(GL_TEXTURE_2D);
	glBindTexture(GL_TEXTURE_2D, current_texture);

	glEnableClientState(GL_VERTEX_ARRAY);
	glEnableClientState(GL_TEXTURE_COORD_ARRAY);
	glEnableClientState(GL_COLOR_ARRAY);
	glVertexPointer(2, GL_FLOAT, sizeof(Vertex), &vertices[0].x);
	glTexCoordPointer(2, GL_FLOAT, sizeof(Vertex), &vertices[0].u);
	glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vertex), &vertices[0].r);
	glDrawArrays(GL_QUADS, 0, static_cast<GLsizei>(vertices.size()));
	glDisableClientState(GL_COLOR_ARRAY);
	glDisableClientState(GL_TEXTURE_COORD_ARRAY);
	glDisableClientState(GL_VERTEX_ARRAY);

	glColor4fv(color);
	if (!had_texture) {
		glDisable(GL_TEXTURE_2D);
	}
	vertices.clear();
}
