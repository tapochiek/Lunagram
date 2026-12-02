# Lunagram Plugin Workbench

Extract the complete Windows x64 development archive to a writable directory and launch **LunagramPluginWorkbench.exe**. The kit includes Qt and CPython 3.11. It runs plugins locally through the same LunaEngine used in the desktop client's Plugins section. It works without Telegram sign-in.

1. Click **New plugin…** and choose a new filename ending in `.plugin`. The workbench copies the Hello World source there. Click **Cancel** in the execution prompt while you edit.
2. Open the file in a UTF-8 text editor. Change the greeting in `on_plugin_load` and save it. Give your plugin its own `__id__` and display `__name__`.
3. Click **Open plugin…**, choose the file and review its path, identity and SHA-256. Click **Yes** if you trust the code to run with your operating system privileges.
4. Read your greeting in the workbench. Use **Refresh log** to see later entries. **Disable** calls `on_plugin_unload`. Edit the file and open it again to run a fresh copy.

The archive also includes an editable `hello_world.plugin`. Both `.plugin` and `.py` contain ordinary Python source. Select the same file under **Settings → Plugins** in a plugin-enabled Lunagram client. Workbench and client approvals are independent. Each supports one enabled plugin at a time. Closing the workbench unloads its plugin. An uncaught plugin exception appears in the log. The native host enforces five-second load and shutdown deadlines. The log window shows the most recent 64 KiB.

The SDK supports BasePlugin lifecycle and logging. Telegram message hooks, sending, third-party dependencies and persisted enablement are future milestones. The worker has your operating system privileges. Review the complete source before enabling a plugin.

The executable is a development tool distributed under GPLv3. The archive includes the project license and the Python distribution's original license files. It dynamically links Qt 6.8.3. Corresponding sources are available in the [Lunagram repository](https://github.com/tapochiek/Lunagram) and the [Qt Base source distribution](https://download.qt.io/official_releases/qt/6.8/6.8.3/submodules/).
