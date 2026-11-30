# Run a first plugin

Build the development wheel and Qt host using [the build instructions](build.md). The existing [hello_world.plugin](../LunaEngine/tests/fixtures/hello_world.plugin) demonstrates both lifecycle callbacks. It imports `BasePlugin` from `base_plugin`, declares metadata at module scope and logs through `self.logger`. The same source can use the `.py` extension.

1. Run `python -I -m lunaengine LunaEngine/tests/fixtures` using the installed environment.
2. Read the plugin source, confirm its permissions and dependencies, and take the `sha256` value from the inspected record. Only approve code you trust to run under your OS account.
3. Invoke the native developer host with the approved digest. A Visual Studio multi-config build places it in the Release subdirectory:

```powershell
out/luna-host/Release/LunaLifecycle.exe --approve-sha256 <reviewed-digest> --reload $python LunaEngine/tests/fixtures/hello_world.plugin .local-luna-logs
```

For a single-config Linux build the executable is `out/luna-host/LunaLifecycle`. Supply an absolute interpreter path. The final argument is a private writable directory for logs. Each cycle enables the plugin, waits for the load acknowledgement, requests unload and waits for the process to exit. The reload option repeats the cycle in a fresh interpreter using the same approved digest. A changed source requires a new approval. Look for both greetings in `plugin-hello_world.log`.

The host exits with status 0 after all requested cycles complete, 1 on worker failure and 2 for invalid host arguments. The default load and shutdown deadlines are five seconds each. Developers can use `--timeout-ms` to choose a value between 1 and 60000. Inspection and execution are separate commands. The desktop UI currently has no enable switch. [LunaAPI](api.md) · [Security](security.md)
