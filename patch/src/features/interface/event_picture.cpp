#include "features/interface/event_picture.h"

#include <cstdint>
#include <string>

#include "tgl/support/picture_sprite.h"

#include "game/string.h"
#include "hooks/memory.h"
#include "log.h"

// v2game.exe 3.04, EventWindow_ctor (0x008A8F30), the picture of an event (docs/re/systems/events.md):
//
//   0x008AB32B  CALL TexturedSprite_ctor (0x009C4B50): stdcall (sprite memory, size of the screen, path,
//               sprite type GFX_event_no_image, device), RET 0x14, returns the sprite
//
// The sprite has the texture of the event's file, but is drawn with the quad of GFX_event_no_image (521 x
// 203), so a file of another size comes out cut and stretched. Pictures for the narrow province window had to
// be padded with transparent pixels to 521 x 203.
//
// The call goes to a function that makes the same sprite and, when the file is smaller than the type's
// picture, gives it the size of the file (tgl/support/picture_sprite.h). The rest of the constructor only
// uses EBP, EBX and the returned EAX, all kept. A larger file is left as the game shows it: at its own size
// it would cover the window's text. Display only.

namespace cp::features {

namespace {

constexpr uint32_t kSpriteCtorCallRva = 0x4AB32B;
constexpr uint32_t kSpriteCtorRva = 0x5C4B50;

using CtorFn = uintptr_t(__stdcall*)(void*, uint32_t, const game::GameString*, uintptr_t, uintptr_t);
uintptr_t g_sprite_ctor = 0;

uintptr_t __stdcall make_picture(void* memory, uint32_t screen, const game::GameString* path, uintptr_t type,
                                 uintptr_t device) {
    uintptr_t sprite = reinterpret_cast<CtorFn>(g_sprite_ctor)(memory, screen, path, type, device);
    tgl::PictureSize standard = tgl::sprite_size(sprite);
    tgl::PictureSize file = tgl::picture_file_size(std::string(path->c_str(), path->size));
    bool fits = file.width <= standard.width && file.height <= standard.height;
    if (fits && (file.width != standard.width || file.height != standard.height)) {
        tgl::set_sprite_size(sprite, file);
    }
    return sprite;
}

} // namespace

void install_event_picture(const Config& config) {
    if (!config.fix_event_picture_size) {
        logf("fix_event_picture_size: disabled");
        return;
    }
    g_sprite_ctor = hooks::exe_addr(kSpriteCtorRva);
    if (!hooks::redirect_call(hooks::exe_addr(kSpriteCtorCallRva), g_sprite_ctor,
                              reinterpret_cast<uintptr_t>(&make_picture))) {
        log_off("fix_event_picture_size: site %08X not recognised, off",
                hooks::listing_va(kSpriteCtorCallRva));
        return;
    }
    logf("fix_event_picture_size: active, an event picture smaller than the standard one keeps its size");
}

} // namespace cp::features
