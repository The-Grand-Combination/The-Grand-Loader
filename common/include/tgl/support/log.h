#pragma once

#include <sal.h>

#include "tgl/plugin_api.h"

namespace tgl {

// Set once from TGL_PluginInit, before anything logs.
void set_host(const TGL_HostApi* host);
const TGL_HostApi& host();

// One line in the_grand_loader.log, tagged with the plugin's name (at most 2047 bytes).
void logf(_Printf_format_string_ const char* fmt, ...);

// logf for a feature that the ini asks for and that cannot run (a site not recognised, a missing
// dependency): the line starts with "<ini key>: " as every install line does, and the key is repeated by
// log_off_summary. Not for a feature the ini turns off ("<ini key>: disabled").
void log_off(_Printf_format_string_ const char* fmt, ...);

// The last line of TGL_PluginInit: the features log_off reported, or that there are none.
void log_off_summary();

}  // namespace tgl
