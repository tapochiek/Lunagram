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
