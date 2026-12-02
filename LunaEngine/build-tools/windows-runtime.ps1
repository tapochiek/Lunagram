param(
    [Parameter(Mandatory)][string]$EngineWheel,
    [Parameter(Mandatory)][string]$Destination
)
$ErrorActionPreference = 'Stop'
$wheel = (Resolve-Path -LiteralPath $EngineWheel).Path
$destinationPath = [IO.Path]::GetFullPath($Destination)
if (Test-Path -LiteralPath $destinationPath) {
    throw "Destination already exists: $destinationPath"
}
$parent = [IO.Path]::GetDirectoryName($destinationPath)
[IO.Directory]::CreateDirectory($parent) | Out-Null
$stage = Join-Path $parent ('.luna-' + [guid]::NewGuid().ToString('N'))
[IO.Directory]::CreateDirectory($stage) | Out-Null
try {
    $archive = Join-Path $stage 'cpython.tar.gz'
    $release = '20261124'
    $asset = "cpython-3.11.18%2B${release}-x86_64-pc-windows-msvc-install_only_stripped.tar.gz"
    Invoke-WebRequest "https://github.com/astral-sh/python-build-standalone/releases/download/$release/$asset" -OutFile $archive
    if ((Get-FileHash $archive -Algorithm SHA256).Hash -ne 'ae1f5a86e700982f23eefec97fd71622a5719b5b7b952c0a43bad94c63a47825') {
        throw 'CPython archive checksum mismatch'
    }
    tar.exe -xf $archive -C $stage
    if ($LASTEXITCODE -ne 0) { throw 'Could not extract CPython' }
    $runtime = Join-Path $stage 'python'
    $packages = Join-Path $runtime 'Lib/site-packages'
    python -m pip install --disable-pip-version-check --no-compile --no-deps --require-hashes --only-binary=:all: --target $packages -r (Join-Path $PSScriptRoot 'runtime-requirements.txt')
    if ($LASTEXITCODE -ne 0) { throw 'Could not install the pinned runtime dependency' }
    python -m pip install --disable-pip-version-check --no-compile --no-index --no-deps --target $packages $wheel
    if ($LASTEXITCODE -ne 0) { throw 'Could not stage LunaEngine' }
    @('.', 'Lib', 'DLLs', 'Lib/site-packages') | Set-Content -Encoding ascii (Join-Path $runtime 'python311._pth')
    & (Join-Path $runtime 'python.exe') -I -c "import sys, ssl, sqlite3, packaging, base_plugin, lunaengine.preview; assert sys.version_info[:3] == (3, 11, 18) and packaging.__version__ == '26.4'"
    if ($LASTEXITCODE -ne 0) { throw 'Bundled interpreter verification failed' }
    [IO.Directory]::Move($runtime, $destinationPath)
} finally {
    Remove-Item -Recurse -Force -LiteralPath $stage
}
