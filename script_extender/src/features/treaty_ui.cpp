#include "features/treaty_ui.h"

#include "features/treaty_ui/internal.h"

namespace se::features::treaty_ui {

bool install(const Config& config) {
    install_editor(config.treaty_log);
    return install_loading() && install_button();
}

} // namespace se::features::treaty_ui
