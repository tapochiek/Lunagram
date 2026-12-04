# LunaAPI development interface

Import `BasePlugin` from `base_plugin`. A single-file plugin must define exactly one local subclass. The worker places the source in its own Python module and instantiates the subclass with no arguments. Imported plugin classes are excluded from entry point selection. Type information is included in the wheel.

| Member | Behavior in the worker |
| --- | --- |
| `on_plugin_load(self) -> None` | Called once after construction. Returning normally signals successful enablement. |
| `on_plugin_unload(self) -> None` | Called on graceful disable after a successful load. Optional cleanup. A crash or a forced termination may skip it. |
| `create_settings(self) -> list` | Defaults to an empty list. Native settings rendering and persistence are pending. |
| `enable_deleted_message_view(self) -> None` | LunaAPI desktop extension. Call during load with the declared and approved `ui.deleted_text_view` permission to activate the native, session-only viewer. A call outside the granted load callback raises `PermissionError`. |
| `log(self, message: str) -> None` | Legacy text logging at INFO. |
| `self.logger` | A Python logger named `plugin.<id>` supporting debug, info, warning, error and exception, including Python formatting arguments. |
| `self.id`, `self.name`, `self.version` | Strings from the approved static metadata, available during construction and both callbacks. |
| `self.metadata` | Desktop extension. Read-only mapping with the original field names and tuples for list values. |

A plugin can use standard Python classes, including dataclasses, with ordinary module identity. Use `self.name` for the human-readable metadata name. A failed import, constructor or callback generates a log entry and fails the cycle. The next enable always starts a fresh worker. There is no settings storage, hook registration, per-account context or Telegram operation in this release of the development host. [Public SDK comparison](compatibility.md)
