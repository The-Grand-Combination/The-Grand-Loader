#include "features/interface/mod_message_settings/version.h"
#include "test.h"

using cp::features::mod_message_settings::settings_version;

TEST(message_settings_version_is_read_from_its_comment) {
    CHECK(settings_version("file_version=5\r\n# cp_message_settings = 3\r\nWEGAINCB={\r\n}") == 3);
    CHECK(settings_version("  #cp_message_settings=12") == 12);
}

TEST(message_settings_without_a_version) {
    CHECK(settings_version("") == 0);
    CHECK(settings_version("file_version=5\r\nWEGAINCB={\r\n}") == 0);
    CHECK(settings_version("cp_message_settings = 3") == 0);
    CHECK(settings_version("# cp_message_settings") == 0);
    CHECK(settings_version("# cp_message_settings = no") == 0);
    CHECK(settings_version("# cp_message_settings = -1") == 0);
}
