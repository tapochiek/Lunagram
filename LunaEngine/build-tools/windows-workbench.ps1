param(
    [Parameter(Mandatory)][string]$Build,
    [Parameter(Mandatory)][string]$Runtime,
    [Parameter(Mandatory)][string]$Destination
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot/../..").Path
$buildDir = (Resolve-Path $Build).Path
$runtimeDir = (Resolve-Path $Runtime).Path
$kit = [IO.Path]::GetFullPath($Destination)
New-Item -Type Directory -Path $kit -ErrorAction Stop | Out-Null
Copy-Item "$buildDir/LunagramPluginWorkbench.exe" $kit
Copy-Item $runtimeDir "$kit/lunagram-runtime" -Recurse
Copy-Item "$root/LunaEngine/tests/fixtures/hello_world.plugin" $kit
Copy-Item "$root/docs/plugin-workbench.md" "$kit/README.md"
Copy-Item "$root/LICENSE" $kit
$deploy = (Get-Command windeployqt).Source
& $deploy --release --no-translations --no-opengl-sw --no-compiler-runtime "$kit/LunagramPluginWorkbench.exe"
if ($LASTEXITCODE -ne 0) { throw 'Qt deployment failed' }
$vswhere = "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe"
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$crt = Get-ChildItem "$vs/VC/Redist/MSVC/*/x64/Microsoft.VC*.CRT" -Directory |
    Sort-Object { [version]$_.Parent.Parent.Name } -Descending | Select-Object -First 1
if (!$crt) { throw 'MSVC x64 redistributable DLLs missing' }
Copy-Item "$($crt.FullName)/*.dll" $kit
# Exercise the deployed Qt plugins and relocated interpreter with no development kit on PATH.
Copy-Item "$buildDir/luna_workbench_test.exe" $kit
Copy-Item "$(Split-Path $deploy)/Qt6Test.dll" $kit
$env:PATH = "$env:SystemRoot/system32;$env:SystemRoot"
Remove-Item Env:QT_PLUGIN_PATH -ErrorAction SilentlyContinue
$env:LUNA_TEST_PYTHON = "$kit/lunagram-runtime/python.exe"
$env:QT_QPA_PLATFORM = 'windows'
& "$kit/luna_workbench_test.exe"
if ($LASTEXITCODE -ne 0) { throw 'Packaged plugin creation and activation test failed' }
Remove-Item "$kit/luna_workbench_test.exe", "$kit/Qt6Test.dll"
