# Building and testing the foundation

Install the development package in a fresh CPython 3.11 environment from the repository root. PowerShell example for Windows x64:

```powershell
py -3.11 -m venv .venv
.\.venv\Scripts\python -m pip install ./LunaEngine
.\.venv\Scripts\python -I -m unittest discover -s LunaEngine/tests -v
.\.venv\Scripts\python -I -m lunaengine LunaEngine/tests/fixtures
```

On Linux use `python3.11 -m venv .venv` and `.venv/bin/python` for the same commands. The example should print one record with ID `hello_world` and a SHA-256 digest. No Telegram credentials are required. The LunaEngine workflow installs the package on Windows x64 and Linux using CPython 3.11, builds the Qt host, then runs the tests and the inventory command.

## Native lifecycle host

Install a Qt 6 desktop development kit with Qt Core, CMake and a C++17 compiler. Use the same compiler ABI as the Qt kit. From a shell with the kit on the CMake search path, configure the host against the Python environment containing the installed wheel. For example, on Windows in a Visual Studio developer PowerShell:

```powershell
$python = (Resolve-Path .venv/Scripts/python.exe).Path
cmake -S LunaEngine/native -B out/luna-host "-DPython3_EXECUTABLE=$python" -DCMAKE_BUILD_TYPE=Release
cmake --build out/luna-host --config Release
ctest --test-dir out/luna-host -C Release --output-on-failure
```

On Linux, use the absolute path to the venv's `bin/python` as `Python3_EXECUTABLE`. Supply `-DCMAKE_PREFIX_PATH=<Qt kit>` for a non-system Qt installation. Standalone CTest runs the Python unit tests and native IPC tests against the built executable. The Qt DLLs must be on PATH when running it on Windows. For an existing configured Telegram Desktop build, `-DLUNAGRAM_BUILD_LIFECYCLE_HOST=ON` adds the same optional executable target. The normal application build leaves it off.

## Desktop build investigation

The inherited Windows build requires recursive submodules, prepared native dependencies, Visual Studio 2026, Windows SDK 10.0.26100.0 and toolset 14.44 for x64. Upstream uses Python 3.10 for build tooling. The plugin interpreter is a separate dependency. The Windows workflow prepares dependencies, uses caches, invokes configure.bat and builds with CMake. Its matrix includes extra architectures, two generators and a Depot runner for x64 PR builds. That runner requires access from the fork. The inspector workflow uses standard hosted runners. [Upstream build instructions](building-win.md) · [Inherited workflow](../.github/workflows/win.yml)

For an eventual release job, obtain the project's own app credentials and store them in the repository's **Settings → Secrets and variables → Actions** as `TDESKTOP_API_ID` and `TDESKTOP_API_HASH`. Pass them to the matching CMake options in a trusted build job. Values embedded in distributed binaries can be recovered. The inspection workflow uses neither secret. [Telegram API credentials](api_credentials.md)

A Lunagram distribution still requires a verified bundled Python runtime, a separate installer and profile, update infrastructure and testing on the target hardware. The inherited Debug artifacts use upstream branding and updater configuration. They are unsuitable for distribution as Lunagram releases.

## Windows x64 runtime and desktop integration

The foundation workflow produces the artifact `lunagram-runtime-windows-x64`. Extract it into a directory named `lunagram-runtime` beside the desktop executable. The resulting interpreter path must be `lunagram-runtime/python.exe`. The application uses this path independently of PATH or the user's installed Python versions.

Configure the Telegram Desktop project with `-D LUNAGRAM_DESKTOP_PLUGINS=ON` to include the native **Settings → Plugins** section. For a local test installation, use the project's own Telegram API credentials, `-D DESKTOP_APP_DISABLE_AUTOUPDATE=ON`, and a separate working directory, e.g. `Telegram.exe -workdir D:\Lunagram-Test\profile` with an existing empty profile directory. The feature is opt-in during development. Setup requires separate build-time Python and Qt tools. End users of a bundled client only need the staged runtime. On Linux a development venv installed at `lunagram-runtime/bin/python3` serves the same role.

The Windows bundle is assembled from the stripped x86-64 PC Windows MSVC distribution of CPython 3.11.18 from python-build-standalone release 20261124. The build script pins its SHA-256, installs the checked-out engine wheel and a hash-pinned pure-Python packaging wheel, and preserves the distribution's license notices. An explicit `python311._pth` selects the packaged libraries. CI relocates the directory before running native integration tests against its interpreter. This is a runtime artifact for development builds. Installer identity, profile migration policy and testing on Core 2 Quad hardware remain release work. [Python runtime source](https://github.com/astral-sh/python-build-standalone/releases/tag/20261124) · [Build script](../LunaEngine/build-tools/windows-runtime.ps1)

The x64 Visual Studio leg in the inherited Windows workflow enables the section for compilation on a standard Windows runner. This leg uses nonfunctional compile-time API values, disables the Telegram updater, and omits publication of that executable. Connecting a distributable desktop build to Telegram requires the project's registered API credentials.

## Portable client with a project registration

The owner can push a reviewed revision containing the portable build workflow to the dedicated `build/lunagram-windows-x64` branch. Configure repository Actions secrets `TDESKTOP_API_ID` and `TDESKTOP_API_HASH` with the project's own Telegram application registration. Rerun failed jobs after configuring them. The credentials preflight reports missing or malformed configuration without printing values. Pull requests use the compile-check path. [Register an application](https://my.telegram.org/apps)

This build prepares the Release dependencies, enables the native plugin controls, disables upstream automatic updates and crash reporting, and stages `Lunagram.exe`, the bundled interpreter, license notices and `hello_world.plugin`. It publishes `lunagram-desktop-windows-x64` after previewing the sample and running the GUI test on a fresh copy. Windows UI Automation enters the sign-in settings, creates an example file, verifies its bytes, approves it, reads the load greeting, disables it, and checks the unload greeting. The compile-only x64 PR leg uses the same test with nonfunctional credentials. Only the registered build can publish the client. Extract the complete archive to a writable directory. The client uses its sibling `LunagramData` folder and skips legacy data migration. The portable build has a separate Windows application ID, shortcut and toast activator, and skips automatic registration of Telegram URL schemes. Existing Telegram branding is still visible in parts of the UI. This is an unsigned development package.

The x64 client CI builds one MSBuild project at a time with a shared two-compiler budget. An earlier parallel build exhausted the MSVC compiler heap (C1060). This setting applies to the build machine.

The pinned Qt CMake helper links zlib by its legacy Windows filename. Dependency preparation copies each static library under that name in its own configuration directory. Windows x64 CI verifies the matching files have identical hashes before configuring the client.
