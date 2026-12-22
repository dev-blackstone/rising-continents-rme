//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////
// Remere's Map Editor is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//////////////////////////////////////////////////////////////////////

#ifndef RME_SPRITE_BATCH_H_
#define RME_SPRITE_BATCH_H_

#include <cstdint>
#include <vector>

// Sprites live in a few big textures ("pages") instead of one texture each, so the map can be
// drawn with a handful of GL calls per frame instead of one bind and one quad per sprite.
class SpriteAtlas {
public:
	// Where a 32x32 sprite sits: page index and top-left pixel inside that page.
	struct Slot {
		uint16_t page = 0;
		uint16_t x = 0;
		uint16_t y = 0;
	};

	SpriteAtlas() = default;
	~SpriteAtlas();
	SpriteAtlas(const SpriteAtlas&) = delete;
	SpriteAtlas& operator=(const SpriteAtlas&) = delete;

	// Reserves a slot and fills it with 32x32 RGBA pixels. Needs a current GL context.
	bool store(const uint8_t* rgba, Slot& slot);
	void release(const Slot& slot);
	// Deletes all pages (every slot becomes invalid).
	void clear();

	unsigned int texture(uint16_t page) const {
		return page < pages.size() ? pages[page].texture : 0;
	}
	int size() const {
		return page_size;
	}
	// A white sprite, used for plain coloured squares so they can share the batch.
	const Slot& white();

private:
	// Each sprite takes 34x34 pixels: the sprite and a copy of its edge pixels around it,
	// so neighbouring sprites never bleed in when the map is zoomed.
	static constexpr int Pitch = 34;

	struct Page {
		unsigned int texture = 0;
		int next_unused = 0;
		std::vector<int> free_slots;
	};

	bool allocate(Slot& slot);
	void upload(const Slot& slot, const uint8_t* rgba);

	std::vector<Page> pages;
	int page_size = 0;
	int slots_per_row = 0;
	int slots_per_page = 0;
	bool has_white = false;
	Slot white_slot;
};

// Collects textured quads and draws them together. Call flush() before any other GL drawing,
// so everything still appears in the order it was drawn.
class SpriteBatch {
public:
	void add(const SpriteAtlas& atlas, const SpriteAtlas::Slot& slot, float x, float y, float w, float h, uint8_t r, uint8_t g, uint8_t b, uint8_t a);
	void flush();

private:
	struct Vertex {
		float x, y, u, v;
		uint8_t r, g, b, a;
	};

	unsigned int current_texture = 0;
	std::vector<Vertex> vertices;
};

#endif
