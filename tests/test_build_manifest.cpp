#include "features/multiplayer/build_manifest.h"
#include "test.h"

using cp::features::Manifest;

namespace {

Manifest sample() {
    Manifest m;
    cp::features::add_entry(m, "dll mod\\a\\a.dll", "0000000A");
    cp::features::add_entry(m, "file mod\\a\\common\\x.txt", "0000000B");
    cp::features::add_entry(m, "set mod\\a\\a.dll:fast", "1");
    cp::features::add_entry(m, "set mod\\a\\a.dll:names", "europe; asia = x");
    cp::features::add_entry(m, "treaty", "off");
    return m;
}

}  // namespace

TEST(manifest_travels_behind_the_version_text) {
    std::string message = "checksum={\n\tversion=\"3.04\"\n}\n" + cp::features::encode_manifest(sample());
    size_t at = cp::features::find_manifest(message);
    CHECK(message.substr(0, at) == "checksum={\n\tversion=\"3.04\"\n}\n");
    CHECK(cp::features::decode_manifest(message.substr(at)) == sample());
    CHECK(cp::features::find_manifest("checksum={ }") == std::string::npos);
}

TEST(manifest_names_what_differs) {
    CHECK(cp::features::manifest_differences(sample(), sample()).empty());
    Manifest host = sample();
    host["set mod\\a\\a.dll:fast"] = "0";
    host["dll mod\\a\\a.dll"] = "0000000C";
    host["treaty"] = "on";
    host.erase("set mod\\a\\a.dll:names");
    host.erase("file mod\\a\\common\\x.txt");
    host["file mod\\a\\common\\y.txt"] = "1";
    std::vector<std::string> expected = {
        "fast: host 0, you 1",      "names: host not set, you europe; asia = x",
        "treaty system: host on, you off", "a.dll: another version",
        "x.txt: the host does not have it", "y.txt: only the host has it"};
    CHECK(cp::features::manifest_differences(host, sample()) == expected);
}

TEST(manifest_tells_who_must_restart) {
    Manifest left = sample();
    cp::features::add_entry(left, "restart", "1");
    using Lines = std::vector<std::string>;
    CHECK(cp::features::manifest_differences(sample(), left) ==
          Lines{"You left a game since you started Victoria 2: restart it"});
    CHECK(cp::features::manifest_differences(left, sample()) ==
          Lines{"The host left a game since it started Victoria 2: it must restart"});
    CHECK(cp::features::manifest_differences(left, left).empty());
}

TEST(manifest_from_the_network_is_not_trusted) {
    using cp::features::decode_manifest;
    CHECK(decode_manifest("").empty());
    CHECK(decode_manifest("other text").empty());
    CHECK(decode_manifest("\n#TGL1\t=1\tnoequals\t\t").empty());
    Manifest m = decode_manifest("\n#TGL1\ta=\x01\xA7R\tb=2");  // no separator at the end, control characters
    CHECK(m.size() == 2 && m["a"] == "??R" && m["b"] == "2");
    CHECK(decode_manifest("\n#TGL1\ta=" + std::string(70000, 'x')).empty());
    Manifest big;
    cp::features::add_entry(big, "a", std::string(70000, 'x'));
    CHECK(cp::features::encode_manifest(big).empty());
}
