"""Public plugin lifecycle supported by the LunaEngine worker."""

import logging
from typing import Mapping


class BasePlugin:
    id: str
    name: str
    version: str
    metadata: Mapping[str, object]
    logger: logging.Logger

    def on_plugin_load(self) -> None:
        """Override to initialize the plugin when the host enables it."""

    def on_plugin_unload(self) -> None:
        """Override to release plugin resources when the host disables it."""

    def enable_deleted_message_view(self) -> None:
        """Request the account-bound native viewer during on_plugin_load."""
        if not getattr(self, "_may_request_deleted_view", False):
            raise PermissionError("Deleted message view requires desktop consent during load")
        self._deleted_view_requested = True

    def create_settings(self) -> list:
        """Return settings descriptors. The foundation has no settings renderer."""
        return []

    def log(self, message: str) -> None:
        self.logger.info("%s", message)
