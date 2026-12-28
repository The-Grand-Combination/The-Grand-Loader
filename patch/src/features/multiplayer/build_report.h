#pragma once

namespace cp::features {

// Part of build_checksum: the host sends the list of its plugin files and settings with its version, and a
// player it does not match reads which options differ under "The host has another version of the game!".
void install_build_report();

}  // namespace cp::features
