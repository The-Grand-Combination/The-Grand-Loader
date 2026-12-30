#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

// Sprites the game makes from a picture file (TexturedSprite, docs/re/systems/events.md, "Picture"): the
// size of the file, and drawing one at it.

namespace tgl {

struct PictureSize {
    int width = 0;
    int height = 0;
};

// Of a .dds or .tga file, from its first bytes; 0, 0 when they are neither.
constexpr size_t kPictureHeaderBytes = 20;
PictureSize picture_size(const unsigned char* header, size_t size);

// Of the file the game loads for `path` (PhysFS): it takes a .dds before the .tga of the same name.
PictureSize picture_file_size(const std::string& path);

// The size `sprite` is drawn at (before its scale): that of its sprite type. 0, 0 when it is not a
// TexturedSprite of a plain spriteType.
PictureSize sprite_size(uintptr_t sprite);

// Has `sprite` drawn at `size`, which must be that of its file, instead of its type's. To be called before
// the sprite is given to an element. False when it is not such a sprite. Main thread only.
bool set_sprite_size(uintptr_t sprite, PictureSize size);

} // namespace tgl
