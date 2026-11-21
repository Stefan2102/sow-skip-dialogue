#pragma once

#include <sml/plugin_api.h>

#include "config.h"
#include "stats.h"

namespace sd::panel {

void register_panel(const SmlHost* host, Settings& settings, Stats& stats);

} // namespace sd::panel
