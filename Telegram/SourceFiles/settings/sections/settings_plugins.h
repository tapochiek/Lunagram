#pragma once

#include "settings/settings_type.h"

namespace Ui { class VerticalLayout; }
namespace Window { class Controller; }

namespace Settings {

void AddPluginControls(not_null<Ui::VerticalLayout*> content, not_null<Window::Controller*> window);

[[nodiscard]] Type PluginsId();
[[nodiscard]] rpl::producer<QString> PluginsTitle();

} // namespace Settings
