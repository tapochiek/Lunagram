# LunaAPI development interface

Import `BasePlugin` from `base_plugin`. A single-file plugin must define exactly one local subclass. The worker places the source in its own Python module and instantiates the subclass with no arguments. Imported plugin classes are excluded from entry point selection. Type information is included in the wheel.

| Member | Behavior in the worker |
| --- | --- |
| `on_plugin_load(self) -> None` | Called once after construction. Returning normally signals successful enablement. |
| `on_plugin_unload(self) -> None` | Called on graceful disable after a successful load. Optional cleanup. A crash or a forced termination may skip it. |
| `create_settings(self) -> list` | Returns native form descriptors for command plugins. Defaults to an empty list. |
| `enable_deleted_message_view(self) -> None` | LunaAPI desktop extension. Call during load with the declared and approved `ui.deleted_text_view` permission to activate the native, session-only viewer. A call outside the granted load callback raises `PermissionError`. |
| `log(self, message: str) -> None` | Legacy text logging at INFO. |
| `self.logger` | A Python logger named `plugin.<id>` supporting debug, info, warning, error and exception, including Python formatting arguments. |
| `self.id`, `self.name`, `self.version` | Strings from the approved static metadata, available during construction and both callbacks. |
| `self.metadata` | Desktop extension. Read-only mapping with the original field names and tuples for list values. |

A plugin can use standard Python classes, including dataclasses, with ordinary module identity. Use `self.name` for the human-readable metadata name. A failed import, constructor or callback generates a log entry and fails the cycle. The next enable always starts a fresh worker. Desktop chat commands and their account-scoped settings require a signed-in client. [Public SDK comparison](compatibility.md)

## Desktop chat commands (LunaAPI 0.1.0.dev4)

Declare `__permissions__ = ["chat.commands"]` and a literal `__commands__` list (e.g. `[".osu"]`). The settings panel displays these names and the signed-in account before approval. Implement `handle_chat_command(self, text: str) -> dict` on the plugin. The worker receives only a submitted matching command. Return a Unicode `text` string and optionally `tags` and `photo`. Each span is a three-item list with UTF-16 start, length and kind (`b`, `i`, `code` or an HTTPS URL). A photo is base64-encoded PNG or JPEG up to 2 MiB. The client selects the destination, validates bounds and permissions, and falls back to text when a photo exceeds its limits. One command can be in flight. A 45-second deadline terminates an unresponsive worker.

`create_settings(self)` can return dictionaries with types `header`, `divider`, `text`, `input` and `switch`. Fields support `key`, `text`, `subtext`, `default` and an optional boolean `secret`. Read their values with `get_setting(self, key, default=None)` in the handler. `notify(self, message: str)` displays local progress while handling a command. Each installation's settings are scoped to its approved digest and account. Windows protects saved secret values with the current user's DPAPI key. Other platforms keep secrets in worker-session memory.
