#include "game/gui.h"

namespace se::game {

namespace {

constexpr uint32_t kGlueVtable = 0x00E086E0;       // CButtonObserverGlue<CEU3Dialog>
constexpr uint32_t kStringAssignFrom = 0x00408ED0; // thiscall (const std::string*, pos, count)

// Buttons
constexpr uint32_t kButtonShow = 0x34;
constexpr uint32_t kButtonHide = 0x38;
constexpr uint32_t kButtonSetFrame = 0x48;
constexpr uint32_t kButtonEnable = 0xB8;
constexpr uint32_t kButtonDisable = 0xBC;
constexpr uint32_t kButtonSetText = 0xCC;   // (const std::string*, font 0)
constexpr uint32_t kButtonObservers = 0x54; // vt[4] add, vt[8] remove

constexpr uint32_t kButtonSetSprite = 0xE0; // Button_SetSprite 0x009EF5B0: keeps position and frame
constexpr uint32_t kButtonSprite = 0xA0;

// Sprite types: the table in g_renderDevice, and the method that makes a sprite of one
constexpr uint32_t kRenderDevice = 0x01258A74;
constexpr uint32_t kSpriteTypes = 0xA0;
constexpr uint32_t kSpriteTypesFind = 0x005C2AD0; // EAX = table, (const std::string* name), RET 4
constexpr uint32_t kSpriteTypeMake = 0x48;

// Text boxes: the string shown, and the text sprite that draws it
constexpr uint32_t kTextBoxString = 0xDC;
constexpr uint32_t kTextBoxSprite = 0xA0;
constexpr uint32_t kTextSpriteSetText = 0x00A5ECC0; // ESI = sprite, (const std::string*, 0)

// Edit boxes (vtable 0x00E39878): the text widget at +0x54 (vtable 0x00E39938)
constexpr uint32_t kEditUnfocus = 0x54; // 0x009B66C0: +0x164 (has the keyboard) = 0, hides the cursor
constexpr uint32_t kEditText = 0x54;
constexpr uint32_t kEditTextValue = 0x18;    // std::string, what vt[0x4C] (0x009F5950) copies out
constexpr uint32_t kEditTextSet = 0x40;      // thiscall (const std::string*): 0x009F5290
constexpr uint32_t kEditRedraw = 0x009B6400; // stdcall (edit box): SetText alone leaves the old text drawn

// Windows: the embedded object whose vt[0x34] shows the window and vt[0x38] hides it
constexpr uint32_t kWindowChildren = 0x18;
constexpr uint32_t kChildrenShow = 0x34;
constexpr uint32_t kChildrenHide = 0x38;
constexpr uint32_t kWindowShown = 0x67; // u8

using PlainFn = void(__fastcall*)(uintptr_t, void*);

// CInGameIdler: +0x1C input, whose methods tell whether a key is held
constexpr uint32_t kIdlerInput = 0x1C;
constexpr uint32_t kInputCtrl = 0x30;
constexpr uint32_t kInputShift = 0x28;

bool key_held(uint32_t slot) {
    uintptr_t idler = read<uintptr_t>(world() + kWorldIdler);
    uintptr_t input = idler ? read<uintptr_t>(idler + kIdlerInput) : 0;
    return input && vt<bool(__fastcall*)(uintptr_t, void*)>(input, slot)(input, nullptr);
}

} // namespace

uintptr_t find(uintptr_t window, uint32_t finder, const std::string& name) {
    GameString game_name(name);
    using FindFn = uintptr_t(__fastcall*)(uintptr_t, void*, const GameString*);
    return vt<FindFn>(window, finder)(window, nullptr, &game_name);
}

void button_call(uintptr_t button, uint32_t slot) {
    if (button) {
        vt<PlainFn>(button, slot)(button, nullptr);
    }
}

void button_text(uintptr_t button, const std::string& text) {
    if (!button) {
        return;
    }
    GameString value(text);
    using TextFn = void(__fastcall*)(uintptr_t, void*, const GameString*, int);
    vt<TextFn>(button, kButtonSetText)(button, nullptr, &value, 0);
}

void set_text(uintptr_t textbox, const std::string& text) {
    if (!textbox) {
        return;
    }
    GameString value(text);
    assign_string(textbox + kTextBoxString, text);
    uintptr_t sprite = read<uintptr_t>(textbox + kTextBoxSprite);
    const GameString* value_ptr = &value;
    uintptr_t set = hooks::exe_va(kTextSpriteSetText);
    __asm {
        push esi
        mov esi, sprite
        push 0
        push value_ptr
        call set
        pop esi
    }
}

void show(uintptr_t button, bool visible) {
    button_call(button, visible ? kButtonShow : kButtonHide);
}

void enable(uintptr_t button, bool on) {
    button_call(button, on ? kButtonEnable : kButtonDisable);
}

void set_frame(uintptr_t button, int frame) {
    if (button) {
        vt<void(__fastcall*)(uintptr_t, void*, int)>(button, kButtonSetFrame)(button, nullptr, frame);
    }
}

uintptr_t find_sprite_type(const std::string& name) {
    uintptr_t device = read<uintptr_t>(hooks::exe_va(kRenderDevice));
    if (!device) {
        return 0;
    }
    GameString game_name(name);
    const GameString* name_ptr = &game_name;
    uintptr_t table = device + kSpriteTypes;
    uintptr_t find_type = hooks::exe_va(kSpriteTypesFind);
    uintptr_t found; // `type` is reserved in inline asm
    __asm {
        push name_ptr
        mov eax, table
        call find_type
        mov found, eax
    }
    return found;
}

uintptr_t new_sprite(const std::string& type_name) {
    uintptr_t sprite_type = find_sprite_type(type_name);
    using MakeFn = uintptr_t(__fastcall*)(uintptr_t, void*);
    return sprite_type ? vt<MakeFn>(sprite_type, kSpriteTypeMake)(sprite_type, nullptr) : 0;
}

uintptr_t button_sprite(uintptr_t button) {
    return button ? read<uintptr_t>(button + kButtonSprite) : 0;
}

void set_button_sprite(uintptr_t button, uintptr_t sprite) {
    if (button && sprite) {
        vt<void(__fastcall*)(uintptr_t, void*, uintptr_t)>(button, kButtonSetSprite)(button, nullptr, sprite);
    }
}

std::string edit_text(uintptr_t edit) {
    return edit ? GameString::copy(edit + kEditText + kEditTextValue) : std::string();
}

void set_edit_text(uintptr_t edit, const std::string& text) {
    if (!edit) {
        return;
    }
    GameString value(text);
    uintptr_t widget = edit + kEditText;
    vt<void(__fastcall*)(uintptr_t, void*, const GameString*)>(widget, kEditTextSet)(widget, nullptr, &value);
    fn<void(__stdcall*)(uintptr_t)>(kEditRedraw)(edit);
}

void unfocus_edit(uintptr_t edit) {
    button_call(edit, kEditUnfocus);
}

bool ctrl_held() {
    return key_held(kInputCtrl);
}

bool shift_held() {
    return key_held(kInputShift);
}

void show_window(uintptr_t window, bool visible) {
    if (window) {
        button_call(window + kWindowChildren, visible ? kChildrenShow : kChildrenHide);
    }
}

bool window_shown(uintptr_t window) {
    return window && read<uint8_t>(window + kWindowShown) != 0;
}

void assign_string(uintptr_t at, const std::string& text) {
    GameString value(text);
    using AssignFn = void(__fastcall*)(uintptr_t, void*, const GameString*, size_t, size_t);
    fn<AssignFn>(kStringAssignFrom)(at, nullptr, &value, 0, static_cast<size_t>(-1));
}

void init_glue(Glue& glue, uintptr_t owner, ClickHandler on_click) {
    glue.vtable = hooks::exe_va(kGlueVtable);
    glue.owner = owner;
    glue.handlers[kGlueClickWithButton] = reinterpret_cast<uintptr_t>(on_click);
}

void observe(uintptr_t button, Glue* glue, bool add) {
    if (!button) {
        return;
    }
    uintptr_t list = button + kButtonObservers;
    using ObserveFn = void(__fastcall*)(uintptr_t, void*, Glue*);
    vt<ObserveFn>(list, add ? 4 : 8)(list, nullptr, glue);
}

} // namespace se::game
