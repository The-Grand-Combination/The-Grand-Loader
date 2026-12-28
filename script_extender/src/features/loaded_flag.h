#pragma once

namespace se::features {

// The global flag `script_extender_loaded`, set in every game the plugin runs in. No ini key: a mod reads
// it to warn the player when the plugin is missing, so a setting that turns it off would only be wrong.
void install_loaded_flag();

}  // namespace se::features
