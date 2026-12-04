# Run a first plugin

On Windows a portable [Plugin Workbench](plugin-workbench.md) can create, preview, enable and disable plugins without a compiler.

Build the development wheel and Qt host using [the build instructions](build.md). The existing [hello_world.plugin](../LunaEngine/tests/fixtures/hello_world.plugin) demonstrates both lifecycle callbacks. It imports `BasePlugin` from `base_plugin`, declares metadata at module scope and logs through `self.logger`. The same source can use the `.py` extension.

1. Run `python -I -m lunaengine LunaEngine/tests/fixtures` using the installed environment.
2. Read the plugin source, confirm its permissions and dependencies, and take the `sha256` value from the inspected record. Only approve code you trust to run under your OS account.
3. Invoke the native developer host with the approved digest. A Visual Studio multi-config build places it in the Release subdirectory:

```powershell
out/luna-host/Release/LunaLifecycle.exe --approve-sha256 <reviewed-digest> --reload $python LunaEngine/tests/fixtures/hello_world.plugin .local-luna-logs
```

For a single-config Linux build the executable is `out/luna-host/LunaLifecycle`. Supply an absolute interpreter path. The final argument is a private writable directory for logs. Each cycle enables the plugin, waits for the load acknowledgement, requests unload and waits for the process to exit. The reload option repeats the cycle in a fresh interpreter using the same approved digest. A changed source requires a new approval. Look for both greetings in `plugin-hello_world.log`.

The host exits with status 0 after all requested cycles complete, 1 on worker failure and 2 for invalid host arguments. The default load and shutdown deadlines are five seconds each. Developers can use `--timeout-ms` to choose a value between 1 and 60000. Inspection and execution are separate commands. For interactive sessions, use the desktop settings below. [LunaAPI](api.md) · [Security](security.md)

## In the desktop client

In a desktop build with plugin integration enabled, open **Settings → Plugins** and choose a local `.py` or `.plugin` file. Review its identity, path and SHA-256 before approving execution. The preview reads static declarations. A plugin requiring unsupported APIs, dependencies or version ranges can be reviewed but cannot be enabled. Changing the file after preview invalidates the approval.

A successful approval enables the plugin for the current application session. Closing the settings page leaves it running. Reopen the page to disable it. The application requests unload during normal quit and retains Telegram Desktop's existing shutdown deadline. No approval or enablement survives a client restart. Logs are stored in `Lunagram/plugins/logs` under the OS generic data directory. The host exposes no Telegram session APIs in this stage.

## Minecraft Server Status

[Download the single-file example](../LunaEngine/examples/minecraft_status.plugin). In the Windows Plugin Workbench choose **Open plugin…**, select the file and approve it. The plugin sends one HTTPS request to mcsrvstat.us for the Java Edition server `hypixel.net`. Press **Refresh log** after a few seconds to see reachability, player counts and the reported version. A service error is shown separately from an offline result. The service may cache its answers.

To check another server, save its hostname or IPv4 address and optional port on one line in a UTF-8 file called `minecraft-server.txt` beside the plugin. Disable and reopen the plugin to check again. The status service receives the configured address. The example runs with the standard library and has no Telegram account or chat dependency.
