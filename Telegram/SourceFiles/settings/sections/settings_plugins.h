#pragma once

#include "settings/settings_type.h"

namespace Settings {

[[nodiscard]] Type PluginsId();
[[nodiscard]] rpl::producer<QString> PluginsTitle();

} // namespace Settings
