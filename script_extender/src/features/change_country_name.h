#pragma once

#include "config.h"

namespace se::features {

// change_country_name: the effect `change_country_name = USA_empire` names the scope's country with the text
// of the localisation key USA_empire, and its adjective with USA_empire_ADJ, whatever its government;
// `change_country_name = default` gives back the government's name. Kept in the save as a country flag.
void install_change_country_name(const Config& config);

}  // namespace se::features
