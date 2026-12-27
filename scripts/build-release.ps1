[CmdletBinding()]
param(
  [string]$Version = "0.6.0",
  [string]$PluginRoot = "",
  [switch]$SkipTests
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root "build"
if (-not $PluginRoot) {
  $PluginRoot = if ($env:OPENCODE_DITADO_PLUGIN_DIR) {
    $env:OPENCODE_DITADO_PLUGIN_DIR
  }
  else {
    "..\..\opencode-plugins\plugins\opencode-ditado"
  }
}
if (-not [IO.Path]::IsPathRooted($PluginRoot)) {
  $PluginRoot = Join-Path $root $PluginRoot
}
$plugin = [IO.Path]::GetFullPath($PluginRoot)
if (-not (Test-Path (Join-Path $plugin "package.json"))) {
  throw "opencode-ditado was not found at $plugin. Clone Dricosr/opencode-plugins or pass -PluginRoot."
}

function Invoke-Checked {
  param(
    [Parameter(Mandatory)][string]$FilePath,
    [Parameter(Mandatory)][AllowEmptyCollection()][string[]]$ArgumentList,
    [string]$WorkingDirectory = $root
  )
  & $FilePath @ArgumentList
  if ($LASTEXITCODE -ne 0) {
    throw "$FilePath failed with exit code $LASTEXITCODE"
  }
}

Push-Location $root
try {
  $cmakeProject = Get-Content -Raw (Join-Path $root "CMakeLists.txt")
  if ($cmakeProject -notmatch "project\(ditado VERSION $([regex]::Escape($Version)) ") {
    throw "CMakeLists.txt is not at version $Version"
  }
  $pluginPackage = Get-Content -Raw (Join-Path $plugin "package.json") | ConvertFrom-Json
  # O plugin tem versao propria (desde a 0.6.0 ele se atualiza sozinho pelo Penseira Hub).
  Write-Host "App $Version com o plugin opencode-ditado $($pluginPackage.version)"

  Invoke-Checked "npm.cmd" @("--prefix", $plugin, "ci")
  Invoke-Checked "npm.cmd" @("--prefix", $plugin, "run", "typecheck")
  if (-not $SkipTests) {
    Invoke-Checked "npm.cmd" @("--prefix", $plugin, "test")
  }
  Invoke-Checked "npm.cmd" @("--prefix", $plugin, "run", "build")

  $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
  $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
  if (-not $vs) { throw "Visual Studio C++ tools were not found" }
  $devCmd = Join-Path $vs "Common7\Tools\VsDevCmd.bat"
  $testArgument = if ($SkipTests) { "" } else { " && ctest --test-dir build --output-on-failure" }
  $command = "`"$devCmd`" -arch=x64 -host_arch=x64 && cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build$testArgument"
  Invoke-Checked "cmd.exe" @("/d", "/c", $command)
  if (-not $SkipTests) {
    Invoke-Checked (Join-Path $build "audio-thread-test.exe") @()
    Invoke-Checked "node.exe" @((Join-Path $root "tools\opencode-bridge-smoke.cjs"))
    Invoke-Checked "node.exe" @((Join-Path $root "tools\opencode-bridge-e2e.cjs"))
    Invoke-Checked "node.exe" @((Join-Path $root "tools\opencode-bridge-hang.cjs"))
    Invoke-Checked "node.exe" @((Join-Path $root "tools\gate-size-test.cjs"), (Join-Path $build "gate-size-test.exe"))
    Invoke-Checked "node.exe" @((Join-Path $root "tools\gate-login-test.cjs"), (Join-Path $build "gate-size-test.exe"))
    $previousNativeExe = $env:DITADO_NATIVE_EXE
    try {
      $env:DITADO_NATIVE_EXE = Join-Path $build "ditado.exe"
      Invoke-Checked "npm.cmd" @("--prefix", $plugin, "run", "test:native")
    }
    finally {
      $env:DITADO_NATIVE_EXE = $previousNativeExe
    }
  }

  $stage = Join-Path $build "plugin-package"
  if (Test-Path $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
  New-Item -ItemType Directory -Force -Path (Join-Path $stage "dist") | Out-Null
  Copy-Item -LiteralPath (Join-Path $plugin "package.json") -Destination $stage
  Copy-Item -LiteralPath (Join-Path $plugin "dist\server.js") -Destination (Join-Path $stage "dist")
  Copy-Item -LiteralPath (Join-Path $plugin "gui") -Destination $stage -Recurse

  $isccCandidates = @(
    "${env:ProgramFiles(x86)}\Inno Setup 7\ISCC.exe",
    "$env:ProgramFiles\Inno Setup 7\ISCC.exe",
    "$env:LOCALAPPDATA\Programs\Inno Setup 7\ISCC.exe",
    "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
    "$env:ProgramFiles\Inno Setup 6\ISCC.exe",
    "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe"
  )
  $iscc = $isccCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1
  if (-not $iscc) {
    $isccCommand = Get-Command ISCC.exe -ErrorAction SilentlyContinue
    if ($isccCommand) { $iscc = $isccCommand.Source }
  }
  if (-not $iscc) { throw "Inno Setup 6 or 7 ISCC.exe was not found" }

  Invoke-Checked $iscc @("/DMyAppVersion=$Version", (Join-Path $root "installer\ditado.iss"))
  $setup = Join-Path $build "installer\ditado-setup.exe"
  if (-not (Test-Path $setup)) { throw "Installer was not created: $setup" }
  $hash = Get-FileHash -Algorithm SHA256 $setup
  $hashPath = "$setup.sha256"
  "$($hash.Hash.ToLowerInvariant())  ditado-setup.exe" | Set-Content -Encoding ascii $hashPath

  Write-Host "Release created: $setup"
  Write-Host "SHA256: $($hash.Hash)"
}
finally {
  Pop-Location
}
