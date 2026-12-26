#include "features/immigration/gui_insert.h"

#include <string>

#include "game/script_text.h"

#include "test.h"

using se::features::immigration::insert_window;

namespace {

const std::string kGui = R"(guiTypes = {
  windowType = {
    name = "province_view" # a } in a comment
    windowType = {
      name = "province_view_header"
      OverlappingElementsBoxType = { name = "state_modifiers" position = { x = 105 y = 5 } }
      guiButtonType = { name = "colony_button" position = { x= 226 y = 6 } }
      guiButtonType = { name = "national_focus" position = { x= 259 y = 3 } }
      iconType = { name = "admin_icon" position = { x= 302 y = -6 } }
    }
    windowType = { name = "national_focus_window" position = { x=5 y=64 } }
    windowType = { name = "province_buildings" }
  }
})";

std::string submod_parts() {
    std::string dir = REPOSITORY_DIR;
    return se::game::read_file(
        std::wstring(dir.begin(), dir.end()) +
        L"/script_extender/submods/se_direct_immigration/interface/direct_immigration.txt");
}

bool has(const std::string& text, const char* part) {
    return text.find(part) != std::string::npos;
}

} // namespace

TEST(the_window_is_put_into_a_mods_gui) {
    std::string why;
    std::string out = insert_window(kGui, submod_parts(), why);
    CHECK(why.empty());
    CHECK(has(out, "\"state_modifiers\" position = { x = 72 y = 5 }"));
    CHECK(has(out, "\"colony_button\" position = { x= 193 y = 6 }"));
    CHECK(has(out, "\"national_focus\" position = { x= 259 y = 3 }"));
    CHECK(has(out, "\"admin_icon\" position = { x= 302 y = -6 }"));
    size_t button = out.find("\"direct_immigration\"");
    size_t window = out.find("\"direct_immigration_window\"");
    CHECK(has(out.substr(button, 200), "position = { x= 226 y = 3 }"));
    CHECK(out.find("national_focus\"") < button && button < out.find("admin_icon"));
    CHECK(out.find("national_focus_window\"") < window && window < out.find("province_buildings"));
    // A second time: the button is there.
    CHECK(insert_window(out, submod_parts(), why).empty() && has(why, "itself"));
}

TEST(a_gui_without_the_focus_button_is_left_alone) {
    std::string why;
    CHECK(insert_window("guiTypes = { windowType = { name = \"province_view\" } }", submod_parts(), why).empty());
    CHECK(!why.empty());
    CHECK(insert_window("", submod_parts(), why).empty());
    CHECK(insert_window(kGui, "", why).empty() && has(why, "direct_immigration.txt"));
    CHECK(insert_window(kGui.substr(0, 500), submod_parts(), why).empty()); // a cut file
}
