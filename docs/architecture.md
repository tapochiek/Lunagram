# LunaEngine foundation

The implemented entry point is the standalone source inspector. The following desktop design is based on Lunagram `dev` at `c73cc479c9fb6cb5ac2102933aebb97f5561af50`. The inspector is invoked only on demand, uses private inherited pipes and requires no Telegram account. Its limits and wire format are documented in [metadata.md](metadata.md).

## Runtime decision

Keep the coordinator in C++ and target CPython 3.11 in a worker per enabled plugin. Start workers lazily. Decouple discovery from enablement so that browsing files cannot execute their contents. For the first runtime integration, admit one active worker until measurements justify a higher configurable ceiling. Report capacity explicitly rather than evicting another plugin silently.

| Candidate | Effect on a 3 GB desktop | Failure and cleanup boundary |
| --- | --- | --- |
| Shared Python process | One interpreter and shared imports | A blocked callback, fatal extension or leaked thread can require restarting every plugin. Plugins can access one another's state and bridge handles. |
| Per-plugin process | Each active plugin adds an interpreter and its imports | A deadline can terminate one worker. Different dependencies and IPC capabilities can be assigned per plugin. |
| Hybrid | Sharing can reduce baseline memory for a trusted group | Adds two sets of lifetime and trust rules. Reconsider for bundled audited extensions after profiling. |
| Embedded CPython | Avoids another process, imports still consume client memory | A native extension or interpreter fault can terminate the client. Arbitrary threads complicate interpreter shutdown. |

The admission limit is a design starting point, without a measured Q6600 memory or latency budget. Benchmark startup, private bytes, idle CPU, event latency and manager scrolling on the target machine before release. Use the installed client's rendering path as the baseline and test software rendering separately. Neither Linux interpreter tests nor a hosted Windows runner establish SSSE3-only hardware compatibility.

## Native seams for the next stages

Paths below are relative to `Telegram/SourceFiles`. These are integration candidates, with no registration in the application at this stage.

| Source | Observed flow and intended boundary |
| --- | --- |
| `core/application.cpp`, `main/main_domain.cpp`, `storage/storage_domain.cpp` | `Application::startDomain` checks local storage startup and passcode state. Bind an optional coordinator after successful unlock. Cancel pending work before `_domain->finish()` during teardown. Store approvals and plugin settings in Lunagram's own profile. |
| `main/main_account.cpp`, `main/main_session.cpp` | Domain exposes account membership separately from UI activation. Account publishes session creation and synchronously clears its session value on destruction. Session owns its ApiWrap and Updates. Bind a revocable handle to the account and session generation. Recheck it on dispatch and callback, including after an account slot is reused. |
| `apiwrap.cpp` | `ApiWrap::sendMessage` starts with the history/peer and initiates local send actions before preparing a typed MTProto request. Intercept a supported text command before these side effects. Resume asynchronously with a revalidated session/peer and a recursion guard. |
| `mtproto/scheme/api.tl`, `api/api_updates.cpp` | Native code constructs generated MTP request types and handles typed success/error callbacks. Updates also process differences, PTS and containers. Expose snapshots of supported updates after native ordering checks. Keep permission checks, request construction and transport in C++. |
| `settings/sections/settings_main.cpp`, `history/view/history_view_context_menu.cpp` | Native settings compose sections and buttons. Context menu builders attach actions to the current message and controller. Render declarative plugin descriptors here, scoped to a UI lifetime. Dispatch only validated action IDs. |
| `window/notifications_manager.cpp`, `window/themes/window_theme.cpp`, `lang/lang_instance.cpp` | Use the existing notification manager, palette and language machinery when native plugin UI is added. |
| `core/update_checker.cpp`, `Telegram/CMakeLists.txt` (repository-relative) | The client has a compile-time auto-update switch. A distributable fork needs separate identity, data directories, API credentials and update provenance. |

## Trust and execution

The inspection pipe accepts one source blob. Only the parent and its specifically launched inspector inherit the relevant pipe ends. There is no command channel from a plugin into the application. A future runtime needs separate per-worker endpoints, authenticated sessions, message and queue limits, deadline enforcement, and C++ authorization of every account operation. The inspector protocol must stay independent of the protocol that grants those capabilities.

A worker running ordinary Python with the user's Windows token can read local files, access the network and start other processes. Killing that worker releases its interpreter but does not undo those effects or guarantee cleanup of descendants. Before executing third-party code, evaluate restricted tokens or AppContainer together with a Job Object for process-tree and resource control. Keep plugin enablement opt-in and explain the privileges in the installation UI. The current inspector grants no runtime permissions.
