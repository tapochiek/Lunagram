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

In a desktop build with plugin integration enabled, open **Settings → Plugins**. Before signing in, advance past the welcome cover to the sign-in screen, open **Settings**, and scroll to **Plugins**. Both screens use the same application-wide runtime.

Select **Create example plugin** to write an editable `.plugin` or `.py` template to a new path. Cancel the review while you edit it in a UTF-8 text editor. Select **Choose a plugin file** to open your edited source. Review its identity, path and SHA-256 before approving execution. The preview reads static declarations. A plugin requiring unsupported APIs, dependencies or version ranges can be reviewed but cannot be enabled. Changing the file after preview invalidates the approval.

A successful approval enables the plugin for the current application session. Closing the settings page leaves it running. Reopen the page to disable it. The application requests unload during normal quit and retains Telegram Desktop's existing shutdown deadline. No approval or enablement survives a client restart. Use **Open plugin logs** to read the load greeting and the unload entry. Logs are stored in `Lunagram/plugins/logs` under the OS generic data directory. The host exposes no Telegram session APIs in this stage.

## Deleted messages viewer

The included [deleted_text_view.plugin](../LunaEngine/examples/deleted_text_view.plugin) runs on a Lunagram desktop build with LunaAPI 0.1.0.dev3 and the native viewer. Sign in, open **Settings → Plugins → Choose a plugin file**, select the file and confirm the account named in the dialog. Select **View deleted messages** to see a snapshot, newest first. Reopen it to refresh.

The client keeps the last 50 eligible deletions for that activation in memory, with the local deletion time, chat name and up to 4096 UTF-16 code units of text per entry. The server deletion update must reach the client while the plugin is active and the message is still loaded. A cold start cannot recover earlier deletions. Media, service messages, protected content and expiring messages are excluded. Turning off the plugin, worker exit, account logout or client exit clears the list. This feature does not write deleted text to the plugin log or send it to Python. Workbench does not have a signed-in account.

## Game Stat Informer in the chat composer

Open Settings → Plugins in a signed-in account on the dev4 client, select [game_stat_informer.plugin](../LunaEngine/examples/game_stat_informer.plugin) and approve its three command names. Open **Plugin settings** to enter your own osu! OAuth application Client ID and Client Secret, default player and server, nick/map aliases, image options and profile fields. Minecraft works without osu! credentials. The plugin uses mcsrvstat.us and the osu! API v2 public OAuth scope.

Type and send a command in a regular chat or topic. The client consumes the typed command and sends the resulting card to the same conversation with the original reply target. Try `.mc hypixel.net`, `.osu Cookiezi mania`, `.osu recent Player`, `.osu top Player`, `.osu vs Player Rival std`, `.osumap 123`, `.osumap top 123`, `.osumap set https://osu.ppy.sh/beatmapsets/15`, `.osumap similar 123` and `.osumap random 5-6 std`. The pre-sign-in Workbench has no chat session. Paid messages, send-as and ephemeral modes are excluded.
